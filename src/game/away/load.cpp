// SPDX-License-Identifier: GPL-3.0-or-later
// Building an away-team screen from the game files; see afu/away/load.h.
#include "afu/away/load.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <unordered_map>

#include "afu/asset_import.h"
#include "afu/language.h"
#include "afu/background.h"
#include "afu/records.h"

namespace afu::away {

namespace {

std::int16_t i16(std::span<const std::uint8_t> s, std::size_t at) { std::int16_t v; std::memcpy(&v, &s[at], 2); return v; }
std::int32_t i32(std::span<const std::uint8_t> s, std::size_t at) { std::int32_t v; std::memcpy(&v, &s[at], 4); return v; }

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

}  // namespace

// Each folder is listed once (names in lower case); looking a file up afterwards costs a map lookup
// instead of walking thousands of directory entries (the game folders hold ~13,000 files).
std::optional<std::filesystem::path> locate_game_file(const std::vector<std::filesystem::path>& folders, const std::string& name) {
  static std::unordered_map<std::string, std::unordered_map<std::string, std::filesystem::path>> listed;
  const std::string want = lower(name);
  auto listing = [&](const std::filesystem::path& dir) -> const std::unordered_map<std::string, std::filesystem::path>& {
    auto [it, fresh] = listed.try_emplace(dir.string());
    if (fresh) {
      std::error_code ec;
      for (const auto& e : std::filesystem::directory_iterator(dir, ec)) it->second.emplace(lower(e.path().filename().string()), e.path());
    }
    return it->second;
  };
  // The original (ResourceOpen 0x1636c / ZipFind) takes a loose file next to sttng.zip before the archive's
  // copy: the CD's ENG00A.PIC (English) replaces the zip's eng00a.pic (German). So folders holding
  // sttng.zip come first; the others (the archive's contents unpacked) after, in their order.
  for (int pass = 0; pass < 2; ++pass)
    for (const auto& dir : folders) {
      const auto& files = listing(dir);
      if ((files.count("sttng.zip") != 0) != (pass == 0)) continue;
      if (auto f = files.find(want); f != files.end()) return f->second;
    }
  return std::nullopt;
}

namespace {
GameFileSource& game_file_source() {
  static GameFileSource source;
  return source;
}
}  // namespace

void set_game_file_source(GameFileSource source) { game_file_source() = std::move(source); }

namespace {
struct Missing {
  std::mutex lock;
  std::deque<std::string> names;
};
Missing& missing() {
  static auto* m = new Missing;
  return *m;
}
void note_missing(const std::string& name) {
  std::lock_guard<std::mutex> l(missing().lock);
  auto& names = missing().names;
  if (std::find(names.begin(), names.end(), name) != names.end()) return;
  names.push_back(name);
  if (names.size() > 12) names.pop_front();
}
}  // namespace

std::string missing_game_files() {
  std::lock_guard<std::mutex> l(missing().lock);
  std::string out;
  for (const auto& n : missing().names) out += (out.empty() ? "" : ", ") + n;
  return out.empty() ? "none" : out;
}

static std::optional<std::vector<std::uint8_t>> original_file(const std::vector<std::filesystem::path>& folders, const std::string& name) {
  const auto path = locate_game_file(folders, name);
  if (!path) {
    std::optional<std::vector<std::uint8_t>> found;
    if (const auto& source = game_file_source()) found = source(name);
    if (!found) note_missing(name);
    return found;
  }
  std::ifstream in(*path, std::ios::binary);
  if (!in) {
    note_missing(name + " (there, but cannot be opened)");
    return std::nullopt;
  }
  return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::optional<std::vector<std::uint8_t>> find_game_file(const std::vector<std::filesystem::path>& folders, const std::string& name) {
  auto file = language::pack.resource(name);
  if (file.empty()) return original_file(folders, name);
  std::ifstream in(file, std::ios::binary);
  std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)), {});
  if (!data.empty() && file.extension() == ".vac") return data;
  auto original = original_file(folders, name);
  if (!original || data.empty()) return original;
  // Keep the layout expected by the original controls and art blitters.
  if (file.extension() == ".mrg" || file.filename() == "compute1.pic") {
    auto a = parse_mrg(*original), b = parse_mrg(data);
    if (!a || !b || a->size() != b->size()) return original;
    for (std::size_t i = 0; i < a->size(); ++i)
      if ((*a)[i].width != (*b)[i].width || (*a)[i].height != (*b)[i].height) return original;
  } else if (file.extension() == ".fon") {
    auto a = parse_font(*original), b = parse_font(data);
    if (!a || !b || a->height != b->height || b->first > a->first ||
        b->first + b->glyphs.size() < a->first + a->glyphs.size()) return original;
    for (const auto& g : b->glyphs) if (g.width > 32) return original;
  } else if (file.extension() == ".spr") {
    if (!same_sprite_layout(*original, data)) return original;
  } else if (data.size() != original->size()) return original;
  return data;
}

std::string icon_file(const LoadedRoom& r, std::int32_t id) {
  auto it = r.icons.find(id);
  return it == r.icons.end() ? std::string("deficon.spr") : it->second;
}

void add_crew(LoadedRoom& r, int who, int x, int y) {
  if (who < 0 || who >= int(r.sprite_names.size())) return;
  const int file = r.bank->load(r.sprite_names[std::size_t(who)] + ".SPR");
  if (file < 0) return;
  Actor a = make_actor(*r.bank, file, r.room.clock);
  std::int32_t region = -1;
  const auto size = size_at(r.room.regions, x, y, 2, &region);
  set_size(a, size.value_or(256));
  move_to(a, x, y);
  start_animation(*r.bank, a, 0x4e);
  a.depth = -y;
  a.object = who;
  a.crew = true;
  a.obj_x = x;
  a.obj_y = y;
  a.last_region = region;
  r.room.actors.push_back(std::move(a));
  char line[96];
  std::snprintf(line, sizeof line, "crew %d at %d,%d: region %x, size %d/256", who, x, y, unsigned(region), size.value_or(-1));
  r.log.push_back(line);
}

std::optional<LoadedRoom> load_room(const std::vector<std::filesystem::path>& folders, int world, int screen,
                                    const std::vector<CrewSpot>& crew, const std::vector<std::int32_t>& active, bool objects,
                                    std::unique_ptr<SpriteBank>* bank) {
  LoadedRoom r;
  r.folders = folders;
  char name[32];
  auto pal_file = find_game_file(folders, "standard.pal");
  // 0x3fbb7: the picture and the regions are named by the world's screen table (sl%03d.scr, kept at
  // world +0xd0 by 0xa0da4): u16 count, then {u32 screen, u32 offset}; at the offset a byte, the picture's
  // name at +1 and the regions' at +0xf. A screen may show another's picture (world 2's 14 uses 10's, its
  // 19 uses 18's). Worlds without the table (0, 10 and above) keep the names made from the numbers.
  std::string bg_name, regions_name;
  if (world > 0 && world < 10) {
    std::snprintf(name, sizeof name, "sl%03d.scr", world);
    if (auto sl = find_game_file(folders, name); sl && sl->size() >= 2) {
      std::int16_t n;
      std::memcpy(&n, sl->data(), 2);
      for (int k = 0; k < n && std::size_t(2 + k * 8 + 8) <= sl->size(); ++k) {
        if (i32(*sl, std::size_t(2 + k * 8)) != screen) continue;
        const std::size_t off = std::size_t(i32(*sl, std::size_t(6 + k * 8)));
        auto str_at = [&](std::size_t at) {
          std::string out;
          while (at < sl->size() && (*sl)[at] != 0) out += char((*sl)[at++]);
          return out;
        };
        if (off + 0xf < sl->size()) {
          bg_name = str_at(off + 1);
          regions_name = str_at(off + 0xf);
        }
        break;
      }
    }
  }
  if (bg_name.empty()) {
    std::snprintf(name, sizeof name, "sb%03d%03d.scr", world, screen);
    bg_name = name;
    std::snprintf(name, sizeof name, "st%03d%03d.scr", world, screen);
    regions_name = name;
  }
  auto bg_file = find_game_file(folders, bg_name);
  auto global = pal_file ? parse_half_palette(*pal_file) : std::nullopt;
  auto bg = (bg_file && global) ? parse_background(*bg_file, *global) : std::nullopt;
  if (!bg) return std::nullopt;
  r.palette = bg->palette;
  r.room.background.assign(640 * 480, 0);
  std::copy(bg->pixels.begin(), bg->pixels.end(), r.room.background.begin());

  if (auto f = find_game_file(folders, regions_name))
    if (auto regions = parse_regions(*f)) r.room.regions = *regions;

  // sprite.lst: u32 count, then that many zero-terminated names in index order
  if (auto f = find_game_file(folders, "sprite.lst"); f && f->size() >= 4) {
    const std::uint32_t count = std::uint32_t(i32(*f, 0));
    std::string cur;
    for (std::size_t k = 4; k < f->size() && r.sprite_names.size() < count; ++k) {
      if ((*f)[k] == 0) { r.sprite_names.push_back(cur); cur.clear(); }
      else cur += char((*f)[k]);
    }
  }
  if (bank && *bank) r.bank = std::move(*bank);
  else r.bank = std::make_unique<SpriteBank>(folders);

  // icon.map: lines "hexid file  # comment"
  if (auto f = find_game_file(folders, "icon.map")) {
    std::string text(f->begin(), f->end()), line;
    for (std::size_t p = 0; p <= text.size(); ++p) {
      if (p < text.size() && text[p] != '\n') { line += text[p]; continue; }
      char file[64] = {};
      unsigned id = 0;
      if (std::sscanf(line.c_str(), "%x %63s", &id, file) == 2 && file[0] != '#') r.icons.emplace(std::int32_t(id), file);  // the first line for an id counts (0x1cb23 searches in order)
      line.clear();
    }
  }

  std::snprintf(name, sizeof name, "w%02x%02xobj.bst", world, screen);
  if (auto list = objects ? find_game_file(folders, name) : std::nullopt) {
    for (std::size_t at = 0; at + 0x128 <= list->size(); at += 0x128) {
      const std::int32_t id = i32(*list, at + 2);
      std::snprintf(name, sizeof name, "o_%06x.bst", id);
      auto of = find_game_file(folders, name);
      if (!of) continue;
      auto obj = parse_object_file(*of);
      if (!obj) continue;
      const auto& h = obj->header;
      const bool on = active.empty() ? (h[0x04] & 0x20) != 0 : std::find(active.begin(), active.end(), id) != active.end();
      const int sprite_index = i16(h, 0x0e), x = i32(h, 0x10), y = i32(h, 0x14);
      if (!on || sprite_index < 0 || sprite_index >= int(r.sprite_names.size())) continue;
      const int file = r.bank->load(r.sprite_names[std::size_t(sprite_index)] + ".SPR");
      if (file < 0) continue;
      // 0xa1c49: create, place, size from the region, animation 0x4e
      Actor a = make_actor(*r.bank, file, r.room.clock);
      a.object = id;
      const int size = size_at(r.room.regions, x, y, 2).value_or(0);
      set_size(a, size);
      if (x != -1 && y != -1) move_to(a, x, y);
      start_animation(*r.bank, a, 0x4e);
      // depth: the object's priority (header i16 +0x0a) when it has one, else -y
      a.depth = i16(h, 0x0a) != -1 ? -i16(h, 0x0a) : -y;
      a.obj_x = x;
      a.obj_y = y;
      r.room.actors.push_back(std::move(a));
      char line[128];
      std::snprintf(line, sizeof line, "object %06x %s at %d,%d sprite %s", id, reinterpret_cast<const char*>(&h[0x48]), x, y,
                    r.sprite_names[std::size_t(sprite_index)].c_str());
      r.log.push_back(line);
    }
  }
  for (const CrewSpot& c : crew) add_crew(r, c.who, c.x, c.y);
  return r;
}

std::optional<LoadedRoom> load_ship_room(const std::vector<std::filesystem::path>& folders, const std::string& rm) {
  // 0x1499c(name, 0x23): 128 colours (6-bit) for entries 0..127, then the 640x480 picture
  auto pal_file = find_game_file(folders, "standard.pal");
  auto file = find_game_file(folders, rm);
  if (!pal_file || !file || file->size() < 384 + 640 * 480) return std::nullopt;
  auto global = parse_half_palette(*pal_file);
  auto local = parse_half_palette(std::span<const std::uint8_t>(file->data(), 384));
  if (!global || !local) return std::nullopt;
  LoadedRoom r;
  r.folders = folders;
  r.palette = combine_palettes(*local, *global);
  r.room.background.assign(file->begin() + 384, file->begin() + 384 + 640 * 480);
  if (auto f = find_game_file(folders, "sprite.lst"); f && f->size() >= 4) {
    const std::uint32_t count = std::uint32_t(i32(*f, 0));
    std::string cur;
    for (std::size_t k = 4; k < f->size() && r.sprite_names.size() < count; ++k) {
      if ((*f)[k] == 0) { r.sprite_names.push_back(cur); cur.clear(); }
      else cur += char((*f)[k]);
    }
  }
  r.bank = std::make_unique<SpriteBank>(folders);
  if (auto f = find_game_file(folders, "icon.map")) {
    std::string text(f->begin(), f->end()), line;
    for (std::size_t p = 0; p <= text.size(); ++p) {
      if (p < text.size() && text[p] != '\n') { line += text[p]; continue; }
      char name[64] = {};
      unsigned id = 0;
      if (std::sscanf(line.c_str(), "%x %63s", &id, name) == 2 && name[0] != '#') r.icons.emplace(std::int32_t(id), name);
      line.clear();
    }
  }
  return r;
}

}  // namespace afu::away
