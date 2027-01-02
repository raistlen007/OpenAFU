// SPDX-License-Identifier: GPL-3.0-or-later
// The bridge screen; see afu/bridge/bridge.h. Addresses refer to the original program.
#include "afu/language.h"
#include "afu/chart_text.h"
#include "afu/bridge/bridge.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "afu/away/panel.h"
#include "afu/away/speech.h"
#include "afu/palette.h"
#include "afu/sprite.h"

namespace afu::bridge {

using away::Actor;
using away::LoadedRoom;

const std::array<Hotspot, 11> kHotspots = {{
    {"Conf. Lounge", 0, 0, 70, 50, 140, 0x30},
    {"Turbolift", 0, 568, 56, 72, 119, 0x31},
    {"Comms", 0, 231, 141, 64, 50, 2},
    {"Tactical", 0, 315, 141, 117, 50, 7},
    {"Astrogation", 0, 165, 212, 195, 34, 4},
    {"Computer", 0, 424, 212, 191, 34, 5},
    {"Talk to Riker", 0x5f0500, 90, 100, 98, 68, 0x33},
    {"Talk to Troi", 0x5f0502, 368, 181, 25, 30, 0x34},
    {"Talk to Data", 0x5f0501, 433, 145, 48, 57, 0x36},
    {"Talk to Worf", 0x5f0504, 332, 98, 60, 35, 0x35},
    {"Replay Conv", 0, 58, 423, 52, 48, 0x32},
}};

namespace {

// table 0x160c20: object, sprite, x, y, depth
struct CrewPlace { std::int32_t object; const char* sprite; int x, y, depth; };
constexpr CrewPlace kCrew[5] = {{4, "brdgworf.spr", 355, 220, -10}, {1, "brdgrikr.spr", 135, 354, -10},
                                {0, "brdgpica.spr", 265, 365, 0},   {3, "brdgtroi.spr", 380, 235, -90},
                                {2, "brdgdata.spr", 472, 191, -99}};

std::int32_t i32(const std::vector<std::uint8_t>& v, std::size_t at) {
  if (at + 4 > v.size()) return 0;
  std::int32_t x;
  std::memcpy(&x, &v[at], 4);
  return x;
}
std::int16_t i16(const std::vector<std::uint8_t>& v, std::size_t at) {
  if (at + 2 > v.size()) return 0;
  std::int16_t x;
  std::memcpy(&x, &v[at], 2);
  return x;
}

// A sprite placed as the original's window: anchor (x, y), depth (SetField10AndFlag), picture set.
int add_sprite(LoadedRoom& r, const std::string& file, int x, int y, int depth, int set) {
  const int f = r.bank->load(file);
  if (f < 0) return -1;
  Actor a = away::make_actor(*r.bank, f, r.room.clock);
  if (x != 0 || y != 0) away::move_to(a, x, y);
  a.depth = depth;
  away::start_animation(*r.bank, a, set);
  r.room.actors.push_back(std::move(a));
  return int(r.room.actors.size()) - 1;
}

void show(LoadedRoom& r, int actor, bool on) {
  if (actor < 0 || actor >= int(r.room.actors.size())) return;
  std::uint8_t& f = r.room.actors[std::size_t(actor)].s[sprite::spr::kFlags];
  f = on ? std::uint8_t(f | sprite::spr::kVisible) : std::uint8_t(f & ~sprite::spr::kVisible);
}

void copy(sprite::Canvas& c, const IndexedBitmap& b, int x, int y) { away::blit(c, b, x, y); }

}  // namespace

ShipState parse_ship_state(const std::vector<std::uint8_t>& a) {
  ShipState s;
  if (a.size() < 0x250) return s;
  s.travelling = a[0xc] != 0;
  s.warp = i32(a, 0x10);
  s.x = i32(a, 0x14);
  s.y = i32(a, 0x18);
  s.z = i32(a, 0x1c);
  s.system = i16(a, 0x5e);  // (0x5028f reads it as the dword at +0x5c shifted right 16: the short at +0x5e)
  s.destination = std::string(reinterpret_cast<const char*>(&a[0x7c]), strnlen(reinterpret_cast<const char*>(&a[0x7c]), 0x13));
  s.at_warp_picture = a[0x23e] == 0;
  s.impulse = a[0x23e] != 0;
  std::memcpy(&s.progress, &a[8], 4);
  s.length = i32(a, 0x240);
  return s;
}

std::vector<SensorRecord> parse_sensor_records(const std::vector<std::uint8_t>& b) {
  // 0x65544: a 0 byte, then (u32 size, record) until the block ends; the record is a 0x28-byte header
  // (0x58 when +0xa is 0x10: with a place) and the title and text, each ending in 0
  std::vector<SensorRecord> out;
  std::size_t at = 1;
  while (at + 4 <= b.size()) {
    const std::uint32_t n = std::uint32_t(i32(b, at));
    at += 4;
    if (n < 0x28 || at + n > b.size()) break;
    SensorRecord r;
    r.raw.assign(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(at + n));
    r.kind = std::uint16_t(i16(r.raw, 0xa));
    for (int k = 0; k < 5; ++k) r.place[std::size_t(k)] = i16(r.raw, 0x1c + 2 * std::size_t(k));
    const std::size_t head = r.kind == 0x10 ? 0x58 : 0x28;
    r.has_text = i32(r.raw, 4) != 0;
    if (head < n) {
      const char* p = reinterpret_cast<const char*>(&r.raw[head]);
      r.title = std::string(p, strnlen(p, n - head));
      const std::size_t t = head + r.title.size() + 1;
      if (i32(r.raw, 4) != 0 && t < n) r.text = std::string(reinterpret_cast<const char*>(&r.raw[t]), strnlen(reinterpret_cast<const char*>(&r.raw[t]), n - t));
    }
    out.push_back(std::move(r));
    at += n;
  }
  return out;
}

std::vector<std::uint8_t> build_sensor_block(const std::vector<SensorRecord>& records) {
  std::vector<std::uint8_t> out{0};
  for (const SensorRecord& rec : records) {
    const std::size_t head = rec.kind == 0x10 ? 0x58 : 0x28;
    std::vector<std::uint8_t> h(head, 0);
    std::copy_n(rec.raw.begin(), std::min(head, rec.raw.size()), h.begin());
    const std::int32_t has_text = rec.has_text ? 1 : 0;  // +4: the text's pointer (0 for none)
    if (!has_text) std::memset(&h[4], 0, 4);
    else if (h[4] == 0 && h[5] == 0 && h[6] == 0 && h[7] == 0) std::memcpy(&h[4], &has_text, 4);
    std::memcpy(&h[0xa], &rec.kind, 2);
    for (std::size_t k = 0; k < 5; ++k) std::memcpy(&h[0x1c + 2 * k], &rec.place[k], 2);
    const std::uint32_t n = std::uint32_t(head + rec.title.size() + 1 + (has_text ? rec.text.size() + 1 : 0));
    for (int k = 0; k < 4; ++k) out.push_back(std::uint8_t(n >> (8 * k)));
    out.insert(out.end(), h.begin(), h.end());
    out.insert(out.end(), rec.title.begin(), rec.title.end());
    out.push_back(0);
    if (has_text) {
      out.insert(out.end(), rec.text.begin(), rec.text.end());
      out.push_back(0);
    }
  }
  return out;
}

bool open_bridge(BridgeScreen& b, LoadedRoom& r, const ShipState& ship, std::vector<SensorRecord> records) {
  auto t = away::find_game_file(r.folders, "transp.mrg");
  auto s = away::find_game_file(r.folders, "sensor.mrg");
  if (!t || !s) return false;
  if (auto p = parse_mrg(*t)) b.transp = std::move(*p);
  if (auto p = parse_mrg(*s)) b.sensor = std::move(*p);
  if (b.transp.size() < 0x14 || b.sensor.size() < 4) return false;
  if (auto f = away::find_game_file(r.folders, "font2.fon")) b.font = language::font(*f);
  if (auto f = away::find_game_file(r.folders, "font3.fon")) b.lit = language::font(*f);
  if (auto f = away::find_game_file(r.folders, "sector.ast")) {  // 0x48ec6: lines
    std::string line;
    for (std::uint8_t ch : *f) {
      if (ch == '\r') continue;
      if (ch == '\n') { b.sectors.push_back(line); line.clear(); }
      else line += char(ch);
    }
    if (!line.empty()) b.sectors.push_back(line);
  }
  b.ship = ship;
  b.records = std::move(records);
  // 0x61d75: the doors, then the crew (0x61c20): picture set 0, Riker's set 5 one time in four
  b.lift_door = add_sprite(r, "brdgdoor.spr", 0, 0, 0, 0);
  b.lounge_door = add_sprite(r, "brdgldor.spr", 0, 0, 0, 0);
  for (int k = 0; k < 5; ++k) {
    const CrewPlace& c = kCrew[k];
    int set = 0;
    if (k == 1) {
      r.room.rand_state = r.room.rand_state * 0x41c64e6du + 0x3039u;
      if (((r.room.rand_state >> 16) & 3) == 3) set = 5;
    }
    b.crew_actor[k] = add_sprite(r, c.sprite, c.x, c.y, c.depth, set);
    if (b.crew_actor[k] >= 0) r.room.actors[std::size_t(b.crew_actor[k])].object = c.object;
  }
  b.advice = add_sprite(r, "advice.spr", 0x53, 0x1da, 1000, 0);  // 0x61012 + 0x1df4a(0x53, 0x1da)
  return true;
}

int hotspot_at(const BridgeScreen& b, int x, int y) {
  if (b.viewscreen) return -1;
  for (std::size_t k = 0; k < kHotspots.size(); ++k) {
    const Hotspot& h = kHotspots[k];
    if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return int(k);
  }
  return -1;
}

int panel_at(const BridgeScreen& b, int x, int y) {
  (void)b;
  auto in = [&](int x0, int y0, int x1, int y1) { return x >= x0 && x <= x1 && y >= y0 && y <= y1; };
  if (in(3, 0x1a5, 0x30, 0x1df)) return 0;
  if (in(0x1e4, 0x1aa, 0x25c, 0x1d3)) return 1;
  if (in(0x75, 0x1aa, 0xa4, 0x1c1)) return 2;
  if (in(0x75, 0x1c2, 0xa4, 0x1d9)) return 3;
  for (int k = 0; k < 3; ++k)
    if (in(0xab, 0x1a7 + 0x14 * k, 0x1d1, 0x1b6 + 0x14 * k)) return 10 + k;
  return -1;
}

namespace {
// 0x16824: letters come off the end until the writing fits in the width
std::string fit(const Font& f, std::string s, int width) {
  while (!s.empty() && away::text_width(f, s) > width) pop_letter(s);
  return s;
}
}  // namespace

std::string shown_destination(const BridgeScreen& b) {
  const std::string& d = b.ship.destination;
  if (language::pack.messages.empty()) return d;
  if (d.size() == 0x13)
    for (const SensorRecord& rec : b.records)
      if (rec.title.size() > d.size() && rec.title.compare(0, d.size(), d) == 0)
        if (std::string whole = language::chart(rec.title); whole != rec.title) return whole;
  return language::chart(d);
}

void draw_panel(sprite::Canvas& c, BridgeScreen& b, LoadedRoom& r, std::int32_t clock) {
  (void)r;
  const bool held = b.pressed >= 0 && clock < b.pressed_until;
  // the computer button (transp 0x12 / 0x13), VIEWSCREEN (sensor 3/2, on the viewer 1/0), the list arrows
  copy(c, b.transp[held && b.pressed == 0 ? 0x13 : 0x12], 3, 0x1a5);
  const int vs = b.viewscreen ? (held && b.pressed == 1 ? 0 : 1) : (held && b.pressed == 1 ? 2 : 3);
  copy(c, b.sensor[std::size_t(vs)], 0x1e4, 0x1aa);
  const int n = int(b.records.size());
  const bool up_off = b.list_offset == 0, down_off = b.list_offset + 3 >= n;
  copy(c, b.transp[up_off ? 2 : (held && b.pressed == 2 ? 1 : 0)], 0x75, 0x1aa);
  copy(c, b.transp[down_off ? 5 : (held && b.pressed == 3 ? 4 : 3)], 0x75, 0x1c2);
  if (!b.font) return;
  // the status line (0x60ac3)
  const int sector = sector_of(b.ship);
  std::string text = language::pack.get("SECTOR:") + " " + (sector >= 0 && sector < int(b.sectors.size()) ? b.sectors[std::size_t(sector)] : std::string());
  away::draw_text(c, *b.font, kTextX + 5, 0x187 + kTextY, text);
  char w[32];
  const char* unit = b.show_ly ? "LY:" : b.ship.impulse ? "IMPL:" : "WARP:";
  if (b.show_ly) std::snprintf(w, sizeof w, "%5.1f", double((1.0f - b.ship.progress) * float(b.ship.length)));
  else if (!b.ship.impulse) std::snprintf(w, sizeof w, " %.1f", double(b.ship.warp) / 100.0);
  else std::snprintf(w, sizeof w, " %.1f", double(b.ship.warp) / 10.0);
  away::draw_text(c, *b.font, kTextX + 0xa4, 0x187 + kTextY, language::pack.get(unit) + w);
  if (b.ship.travelling || !b.ship.destination.empty()) {
    if (b.ship.travelling || b.dest_seen) {
      const std::string d = language::pack.get(b.ship.travelling ? "DEST:" : "ARR:") + " " + shown_destination(b);
      away::draw_text(c, *b.font, kTextX + 0xfb, 0x187 + kTextY, fit(*b.font, d, 0xd0));
    }
  }
  // the three record rows (0x608f1): each written at the top left corner of its row window,
  // (0xab, 0x1a7), (0xab, 0x1bb), (0xab, 0x1cf) (made at 0x61469..0x615c3), cut to 0x122 wide
  for (int k = 0; k < 3; ++k) {
    const int i = b.list_offset + k;
    if (i >= n) break;
    away::draw_text(c, *b.font, 0xab + kRowX, 0x1a7 + 0x14 * k + kRowY, fit(*b.font, language::chart(b.records[std::size_t(i)].title), 0x122));
  }
  // the name of the place under the pointer, centred in (0x1ec,0x188)-(0x251,0x197) (0x5f459)
  if (!b.status.empty()) {
    const int tw = away::text_width(*b.font, b.status);
    away::draw_text(c, *b.font, 0x1ec + (0x66 - tw) / 2 + kStatusX, 0x188 + kStatusY, b.status);
  }
}

void toggle_viewscreen(BridgeScreen& b, LoadedRoom& r, std::int32_t ship_frame) {
  if (!b.viewscreen) {
    // 0x5f5b1: the bridge goes, the viewer shows space: at warp VWWARPED, else the ship object's picture,
    // else (0x5028f) VWSPACE in open space, a planet picture at a star system
    int picture;
    if (b.ship.travelling) picture = b.ship.at_warp_picture ? 0x30b : 0x30f;
    else if (ship_frame != -1) picture = ship_frame;
    else picture = b.ship.system == -1 ? 0x30f : 0x336;
    for (int a : b.crew_actor) show(r, a, false);
    show(r, b.lift_door, false);
    show(r, b.lounge_door, false);
    if (b.view_frame < 0) {
      b.view_frame = add_sprite(r, "viewscr.spr", 0, 0, -0x5dc, 0);
      b.view_scan = add_sprite(r, "viewscan.spr", 0, 0, -0x5dd, 0);
    } else {
      show(r, b.view_frame, true);
      show(r, b.view_scan, true);
    }
    if (b.view_space >= 0) show(r, b.view_space, false);
    if (picture >= 0 && picture < int(r.sprite_names.size()))
      b.view_space = add_sprite(r, r.sprite_names[std::size_t(picture)] + ".SPR", 0, 0, -0x5dd, 0);
    b.saved_background = r.room.background;
    b.saved_palette = r.palette;
    std::fill(r.room.background.begin(), r.room.background.begin() + 640 * 0x16c, std::uint8_t(0));
    b.viewscreen = true;
    b.status.clear();
  } else {
    show(r, b.view_frame, false);
    show(r, b.view_scan, false);
    show(r, b.view_space, false);
    for (int a : b.crew_actor) show(r, a, true);
    show(r, b.lift_door, true);
    show(r, b.lounge_door, true);
    if (!b.saved_background.empty()) {  // 0x1499c("bridge.rm", 0x23): the bridge's picture and colours again
      r.room.background = b.saved_background;
      r.palette = b.saved_palette;
    }
    b.viewscreen = false;
  }
}

std::vector<std::uint8_t> viewer_opening(away::SpriteBank& bank, std::array<int, 4>& box) {
  constexpr int kW = 640, kH = 364;
  const int f = bank.load("viewscr.spr");
  if (f < 0) return {};
  const auto file = bank.file(f);
  const auto sprite = parse_sprite(file);
  if (!sprite) return {};
  for (const SpriteBlock& b : sprite->blocks) {
    if (b.name != "COMP") continue;
    const auto img = decode_sprite_image(file, b.offset);
    if (!img || img->width != kW || img->height != kH) return {};
    // the area of one colour around the middle
    std::vector<std::uint8_t> open(std::size_t(kW * kH), 0);
    std::vector<int> todo{180 * kW + 320};
    const std::uint8_t hole = img->pixels[std::size_t(todo[0])];
    open[std::size_t(todo[0])] = 1;
    box = {kW, kH, 0, 0};
    while (!todo.empty()) {
      const int i = todo.back(), x = i % kW, y = i / kW;
      todo.pop_back();
      box = {std::min(box[0], x), std::min(box[1], y), std::max(box[2], x + 1), std::max(box[3], y + 1)};
      auto go = [&](int j, bool inside) {
        if (!inside || open[std::size_t(j)] || img->pixels[std::size_t(j)] != hole) return;
        open[std::size_t(j)] = 1;
        todo.push_back(j);
      };
      go(i - 1, x > 0), go(i + 1, x + 1 < kW), go(i - kW, y > 0), go(i + kW, y + 1 < kH);
    }
    std::vector<std::uint8_t> soft(open.size(), 0);  // (3 x 3 average: its half-way line cuts the steps' corners)
    for (int y = 1; y + 1 < kH; ++y)
      for (int x = 1; x + 1 < kW; ++x) {
        int n = 0;
        for (int j = -1; j <= 1; ++j)
          for (int k = -1; k <= 1; ++k) n += open[std::size_t((y + j) * kW + x + k)];
        soft[std::size_t(y * kW + x)] = std::uint8_t(n * 255 / 9);
      }
    return soft;
  }
  return {};
}

std::vector<std::uint8_t> viewer_sky(std::span<const std::uint8_t> picture, const FullPalette& colours,
                                     std::span<const std::uint8_t> opening) {
  constexpr int kW = 640, kH = 364, kN = kW * kH;
  if (picture.size() < std::size_t(kN) || opening.size() != std::size_t(kN)) return {};
  std::array<bool, 256> lit{};
  for (int k = 0; k < 256; ++k) {
    const Rgb& c = colours[std::size_t(k)];
    lit[std::size_t(k)] = std::max({c.r, c.g, c.b}) >= 12;
  }
  auto open = [&](int i) { return opening[std::size_t(i)] != 0; };
  // what is lit and joined together, larger than a star: a ship, a station, a glow
  constexpr std::size_t kStar = 24;
  std::vector<std::uint8_t> thing(std::size_t(kN), 0), seen(std::size_t(kN), 0);
  std::vector<int> part;
  for (int from = 0; from < kN; ++from) {
    if (seen[std::size_t(from)] || !open(from) || !lit[picture[std::size_t(from)]]) continue;
    part.assign(1, from);
    seen[std::size_t(from)] = 1;
    for (std::size_t k = 0; k < part.size(); ++k) {
      const int x = part[k] % kW, y = part[k] / kW;
      for (int v = std::max(0, y - 1); v <= std::min(kH - 1, y + 1); ++v)
        for (int u = std::max(0, x - 1); u <= std::min(kW - 1, x + 1); ++u) {
          const int i = v * kW + u;
          if (seen[std::size_t(i)] || !open(i) || !lit[picture[std::size_t(i)]]) continue;
          seen[std::size_t(i)] = 1;
          part.push_back(i);
        }
    }
    if (part.size() > kStar)
      for (int i : part) thing[std::size_t(i)] = 1;
  }
  // its dark places count too: gaps of a pixel or two are closed, and what it encloses is filled
  auto grown = [&](const std::vector<std::uint8_t>& a, std::uint8_t what) {
    std::vector<std::uint8_t> out = a;
    for (int y = 1; y + 1 < kH; ++y)
      for (int x = 1; x + 1 < kW; ++x) {
        const std::size_t i = std::size_t(y * kW + x);
        if (a[i] != what && (a[i - 1] == what || a[i + 1] == what || a[i - kW] == what || a[i + kW] == what)) out[i] = what;
      }
    return out;
  };
  thing = grown(thing, 1);
  std::vector<std::uint8_t> sky(std::size_t(kN), 0);
  std::vector<int> todo;
  auto reach = [&](int i) {
    if (sky[std::size_t(i)] || thing[std::size_t(i)]) return;
    sky[std::size_t(i)] = 1;
    todo.push_back(i);
  };
  for (int i = 0; i < kN; ++i)
    if (!open(i)) reach(i);
  while (!todo.empty()) {
    const int i = todo.back(), x = i % kW, y = i / kW;
    todo.pop_back();
    if (x > 0) reach(i - 1);
    if (x + 1 < kW) reach(i + 1);
    if (y > 0) reach(i - kW);
    if (y + 1 < kH) reach(i + kW);
  }
  sky = grown(sky, 1);  // (back over the pixel added above)
  std::vector<std::uint8_t> soft(std::size_t(kN), 0);
  for (int y = 1; y + 1 < kH; ++y)
    for (int x = 1; x + 1 < kW; ++x) {
      int n = 0;
      for (int j = -1; j <= 1; ++j)
        for (int k = -1; k <= 1; ++k) n += sky[std::size_t((y + j) * kW + x + k)];
      const std::size_t i = std::size_t(y * kW + x);
      soft[i] = std::min(opening[i], std::uint8_t(n * 255 / 9));
    }
  return soft;
}

bool open_view_talk(BridgeScreen& b, LoadedRoom& r, std::int32_t object, int picture, std::int32_t ship_frame) {
  auto pal_file = away::find_game_file(r.folders, "standard.pal");
  auto file = away::find_game_file(r.folders, "viewscr.rm");
  if (!pal_file || !file || file->size() < 384 + 640 * 480) return false;
  auto global = parse_half_palette(*pal_file);
  auto local = parse_half_palette(std::span<const std::uint8_t>(file->data(), 384));
  if (!global || !local) return false;
  auto& t = b.talk;
  t.on = true;
  t.object = object;
  t.palette = r.palette;
  t.background = r.room.background;
  r.palette = combine_palettes(*local, *global);
  r.room.background.assign(file->begin() + 384, file->begin() + 384 + 640 * 480);
  for (int y = 0x18a; y <= 0x1bc; ++y)  // ClearRows(9, 0x18a, 0x38, 0x1bc): the head's place, black
    for (int x = 9; x <= 0x38; ++x) r.room.background[std::size_t(y * 640 + x)] = 0;
  t.hidden.clear();
  for (int a = 0; a < int(r.room.actors.size()); ++a)
    if (r.room.actors[std::size_t(a)].s[sprite::spr::kFlags] & sprite::spr::kVisible) {
      show(r, a, false);
      t.hidden.push_back(a);
    }
  if (t.scan < 0) t.scan = add_sprite(r, "viewscan.spr", 0, 0, 0, 0);
  else show(r, t.scan, true);
  // 0x634ee: the one called, else the ship's own picture, VWWARPED at warp or VWSPACE
  // (the object's world position becomes (320, 240); the sprite keeps its own place)
  const int x = 0, y = 0;
  if (picture == -1 || picture == -2) {
    if (ship_frame != -1) picture = ship_frame;
    else picture = b.ship.travelling && b.ship.at_warp_picture ? 0x30b : 0x30f;
  }
  if (t.target >= 0) show(r, t.target, false);
  t.target = -1;
  if (picture >= 0 && picture < int(r.sprite_names.size())) {
    const std::string name = r.sprite_names[std::size_t(picture)] + ".SPR";
    t.target = add_sprite(r, name, x, y, 1000, 0);
    // its colours (the RGBP its animation starts with) at once, not on its first step: the picture
    // must never be shown with the viewer's own colours
    if (const int f = r.bank->load(name); f >= 0) {
      const auto d = r.bank->file(f);
      auto find = [&](const char* tag) -> std::size_t {
        for (std::size_t k = 0; k + 4 <= d.size(); ++k)
          if (std::memcmp(&d[k], tag, 4) == 0) return k;
        return d.size();
      };
      const std::size_t rgbp = find("PBGR"), comp = find("PMOC");
      if (rgbp < comp && rgbp + 8 + 768 <= d.size())
        for (int i = 0; i < 256; ++i)
          r.palette[std::size_t(i)] = {std::uint8_t(d[rgbp + 8 + 3 * i] << 2), std::uint8_t(d[rgbp + 9 + 3 * i] << 2),
                                       std::uint8_t(d[rgbp + 10 + 3 * i] << 2)};
    }
  }
  return true;
}

void close_view_talk(BridgeScreen& b, LoadedRoom& r) {
  auto& t = b.talk;
  if (!t.on) return;
  show(r, t.scan, false);
  show(r, t.target, false);
  for (int a : t.hidden) show(r, a, true);
  r.palette = t.palette;
  r.room.background = t.background;
  t.on = false;
  t.object = -1;
}

bool begin_ship_room(ShipRoom& s, LoadedRoom& r, const std::string& rm) {
  auto file = away::find_game_file(r.folders, rm);
  if (!file || file->size() < 384 + 640 * 480) return false;
  auto local = parse_half_palette(std::span<const std::uint8_t>(file->data(), 384));
  if (!local) return false;
  s.on = true;
  s.palette = r.palette;
  s.background = r.room.background;
  for (int k = 0; k < 128; ++k) r.palette[std::size_t(k)] = (*local)[std::size_t(k)];
  r.room.background.assign(file->begin() + 384, file->begin() + 384 + 640 * 480);
  s.hidden.clear();
  for (int a = 0; a < int(r.room.actors.size()); ++a)
    if (r.room.actors[std::size_t(a)].s[sprite::spr::kFlags] & sprite::spr::kVisible) {
      show(r, a, false);
      s.hidden.push_back(a);
    }
  return true;
}

int add_title(LoadedRoom& r) { return add_sprite(r, "brdgtitl.spr", 0, 0, -100, 0); }

void remove_title(LoadedRoom& r, int& actor) {
  if (actor >= 0) show(r, actor, false);
  actor = -1;
}

void end_ship_room(ShipRoom& s, LoadedRoom& r) {
  if (!s.on) return;
  for (int a : s.hidden) show(r, a, true);
  r.palette = s.palette;
  r.room.background = s.background;
  s.on = false;
}

void draw_style_frame(sprite::Canvas& c, const away::SpeechArt& art, int x0, int y0, int x1, int y1) {
  // 0x1cd1d with the style at 0x102f34: dialog.mrg 17..20 corners (TL 44x19, TR 20x19, BL, BR), 21/22 the
  // top and bottom edges every 8 pixels, 23/24 the left and right edges every 6; insets 40 left, 16 right,
  // 16 top and bottom; the inside cleared to 0x80. Each picture is drawn centred on its point (0x329bc).
  const auto& d = art.dialog;
  if (d.size() < 25) return;
  auto put = [&](int k, int cx, int cy) {
    const auto& b = d[std::size_t(k)];
    away::blit(c, b, cx - b.width / 2, cy - b.height / 2);
  };
  for (int y = y0 + 16; y <= y1 - 16; ++y)
    for (int x = x0 + 40; x <= x1 - 16; ++x)
      c.put(x, y, 0x80);
  for (int x = x0 + 40 + 4; x <= x1 - 16 - 4 + 1; x += 8) {
    put(21, x, y0 + 8);
    put(22, x, y1 - 8 + 1);
  }
  for (int y = y0 + 16 + 3; y <= y1 - 16 - 3 + 1; y += 6) {
    put(23, x0 + 20, y);
    put(24, x1 - 8 + 1, y);
  }
  put(17, x0 + 22, y0 + 9);
  put(18, x1 - 10 + 1, y0 + 9);
  put(19, x0 + 22, y1 - 9);
  put(20, x1 - 10 + 1, y1 - 9);
}

std::vector<std::array<int, 4>> draw_menu(sprite::Canvas& c, const away::SpeechArt& art, const Font* lit, int x,
                                          int y, const std::vector<std::string>& items, int hover, std::array<int, 4>* frame) {
  // 0x1da38: rows 16 high with 4 between, the inside rounded up to 8 wide and 6 high (0x1d5cb, 2 pixels
  // of room at each side and 4 above and below), the frame around it; kept on the screen
  int w = 0;
  for (const auto& s : items) w = std::max(w, away::text_width(art.font, s));
  const int n = int(items.size());
  const int inner_w = (w + 4 + 7) / 8 * 8, inner_h = (n * 20 - 4 + 8 + 5) / 6 * 6;
  const int width = inner_w + 56, height = inner_h + 32;
  x = c.box_left(x, width);
  if (y + height >= 480) y = 480 - height;
  draw_style_frame(c, art, x, y, x + width - 1, y + height - 1);
  if (frame) *frame = {x, y, x + width - 1, y + height - 1};
  std::vector<std::array<int, 4>> boxes;
  for (int k = 0; k < n; ++k) {
    const int bx = x + 40, by = y + 18 + 20 * k;
    const Font& f = (hover == k && lit) ? *lit : art.font;
    away::draw_text(c, f, bx + kMenuTextDx, by + kMenuTextDy, items[std::size_t(k)]);
    boxes.push_back({bx, by, bx + w, by + 19});
  }
  return boxes;
}

}  // namespace afu::bridge
