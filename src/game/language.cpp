// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/language.h"
#include "afu/font_letters.h"
#include "afu/letters.h"
#include <algorithm>
#include <fstream>
#include <iterator>

namespace afu::language {
Pack pack;
namespace {
namespace fs = std::filesystem;
bool identifier(const std::string& s) {
  return !s.empty() && s.size() <= 64 &&
      s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos;
}

bool encode(Pack& p, std::string& s) {
  const bool ok = to_game(s, p.letters.get(), p.missing.size() < 64 ? &p.missing : nullptr);
  if (ok && !p.all_latin && has_wide(s))
    each_letter(s, [&](const Letter& l) {
      if (l.wide && ((l.code >= 0x100 && l.code < 0x250) || (l.code >= 0x1e00 && l.code < 0x1f00))) p.all_latin = true;
    });
  return ok;
}

bool quoted(std::string_view line, std::string& out) {
  if (line.size() < 2 || line.front() != '"' || line.back() != '"') return false;
  line.remove_prefix(1);
  line.remove_suffix(1);
  while (!line.empty()) {
    char c = line.front();
    line.remove_prefix(1);
    if (c == '"') return false;
    if (c == '\\') {
      if (line.empty()) return false;
      c = line.front();
      line.remove_prefix(1);
      if (c == 'n') c = '\n';
      else if (c == 't') c = '\t';
      else if (c == 'r') c = '\r';
      else if (c != '"' && c != '\\') return false;
    }
    out += c;
  }
  return true;
}

void read_po(Pack& p, std::istream& in) {
  std::string context, id, value;
  std::string* field = nullptr;
  bool skip = false, bad = false;
  auto finish = [&] {
    if (id.empty() && context.empty() && p.language.empty())  // the header
      if (const auto at = value.find("Language: "); at != value.npos && (at == 0 || value[at - 1] == '\n'))
        p.language = value.substr(at + 10, value.find_first_of("_-@\r\n ", at + 10) - at - 10);
    if (!skip && !id.empty() && !value.empty()) {
      if (bad || value.size() > 4096 || !encode(p, id) || !encode(p, value)) ++p.rejected;
      else p.messages[context.empty() ? id : context + '\004' + id] = value;
    }
    context.clear();
    id.clear();
    value.clear();
    field = nullptr;
    skip = bad = false;
  };
  for (std::string line; std::getline(in, line);) {
    if (line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
    if (line.empty()) { finish(); continue; }
    if (field == &value && (line.starts_with("msgid ") || line.starts_with("msgctxt ") || line[0] == '#')) finish();
    if (line[0] == '#') {
      if (line.starts_with("#,") && line.find("fuzzy") != std::string::npos) skip = true;
      continue;
    }
    std::string_view part(line);
    if (part.starts_with("msgid ")) { field = &id; part.remove_prefix(6); }
    else if (part.starts_with("msgstr ")) { field = &value; part.remove_prefix(7); }
    else if (part.starts_with("msgctxt ")) { field = &context; part.remove_prefix(8); }
    else if (line[0] != '"') { bad = true; continue; }
    if (!field || !quoted(part, *field)) bad = true;
  }
  finish();
}
// The description of a ship ("Garidian Shuttle.\\nPilot unknown.", with a written \n) goes into the battle's log in
// pieces (0x932db), each cut off at 50 characters.
std::vector<std::string> log_lines(const std::string& text) {
  std::vector<std::string> out;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find("\\n", at), text.size());
    if (end > at) out.push_back(text.substr(at, end - at));
    at = end + 2;
    while (at < text.size() && text[at] == ' ') ++at;
  }
  return out;
}

void add_log_lines(Pack& p) {
  std::vector<std::pair<std::string, std::string>> lines;
  for (const auto& [id, text] : p.messages) {
    if (id.find('\004') != id.npos || id.find("\\n") == id.npos) continue;
    const auto from = log_lines(id), to = log_lines(text);
    if (from.size() != to.size()) continue;
    for (std::size_t k = 0; k < from.size(); ++k) lines.emplace_back("tactical\004" + from[k].substr(0, 50), to[k]);
  }
  for (auto& [id, text] : lines) p.messages.emplace(std::move(id), std::move(text));
}
}  // namespace

void Pack::load(const fs::path& root, std::string text_id, std::string voice_id) {
  *this = {};
  auto directory = [&](const std::string& id) {
    std::error_code ec;
    return identifier(id) && id != "original" && fs::is_directory(root / id, ec) ? root / id : fs::path{};
  };
  voice_dir = directory(voice_id);
  text_dir = directory(text_id);
  if (text_dir.empty()) return;
  letters = load_outline_fonts(text_dir / "fonts");
  for (auto name : {"dialogue.po", "interface.po", "actions.po", "captions.po"}) {
    std::ifstream in(text_dir / name);
    if (in) read_po(*this, in);
  }
  add_log_lines(*this);
  own = own_texts(language);
}

std::string Pack::get(const std::string& source, std::string_view context) const {
  if (messages.empty() || source.empty()) return source;
  const std::string key = context.empty() ? source : std::string(context) + '\004' + source;
  for (const auto* texts : {&messages, &own}) {
    if (auto it = texts->find(key); it != texts->end()) return it->second;
    if (auto it = texts->find(source); it != texts->end()) return it->second;
  }
  return source;
}

fs::path Pack::resource(std::string name) const {
  if (text_dir.empty() && voice_dir.empty()) return {};
  auto dot = name.find('.');
  if (!identifier(name.substr(0, dot)) || dot == name.npos) return {};
  for (auto& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  const auto ext = name.substr(dot);
  fs::path file;
  if ((ext == ".wav" || ext == ".vac") && !voice_dir.empty()) file = voice_dir / "voices" / name;
  if (ext == ".fon" && !text_dir.empty()) file = text_dir / "fonts" / name;
  if ((ext == ".mrg" || ext == ".spr" || ext == ".ast" || ext == ".img" || ext == ".pic" || ext == ".rm" ||
       (ext == ".scr" && name.starts_with("sb") && dot == 8 && name.find_first_not_of("0123456789", 2) == dot)) && !text_dir.empty()) file = text_dir / "graphics" / name;
  std::error_code ec;
  if (file.empty() || !fs::is_regular_file(file, ec)) return {};
  auto size = fs::file_size(file, ec);
  return !ec && size && size <= 32 * 1024 * 1024 ? file : fs::path{};
}

std::vector<Subtitle> Pack::subtitles(const std::string& film) const {
  std::string name = film.substr(0, film.find('.'));
  for (auto& c : name) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  if (text_dir.empty() || !identifier(name)) return {};
  std::error_code ec;
  const auto path = text_dir / "films" / (name + ".srt");
  if (!fs::is_regular_file(path, ec) || fs::file_size(path, ec) > 1024 * 1024 || ec) return {};
  std::ifstream in(path, std::ios::binary);
  auto list = parse_srt(std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
  std::erase_if(list, [&](Subtitle& s) { return s.text.size() > 4096 || !to_game(s.text, letters.get()); });
  return list;
}

bool to_game(std::string& s, const OutlineFonts* letters, std::string* missing) {
  std::string out;
  bool ok = true;
  for (std::size_t at = 0; at < s.size();) {
    const char32_t c = next_utf8(s, at);
    if ((c >= 32 && c < 127) || c == '\n' || c == '\r' || c == '\t') out += char(c);
    else if (c >= 0xa0 && c < 0x100) out += char(c);
    else if (c >= 0x100 && c != 0xfffd && letters && simple_script(c) && letters->has(c)) append_wide(out, c);
    else {
      ok = false;
      if (!missing) break;
      std::string one;
      append_utf8(one, c);
      if (c >= 0x80 && c != 0xfffd && missing->find(one) == missing->npos) *missing += one;
    }
  }
  if (ok) s = std::move(out);
  return ok;
}

std::string to_utf8(const std::string& game) {
  std::string out;
  each_letter(game, [&](const Letter& l) { append_utf8(out, l.code); });
  return out;
}

std::string action(const std::string& verb, const std::string& item,
                   const std::string& prep, const std::string& target) {
  const bool pair = !prep.empty();
  const auto key = verb + " {item}" + (pair ? " " + prep + " {target}" : "");
  const auto a = pack.get(item, "object"), b = pack.get(target, "object");
  const auto pattern = pack.get(key, "action");
  const auto i = pattern.find("{item}"), j = pattern.find("{target}");
  if (i == pattern.npos || pair != (j != pattern.npos) || pattern.rfind("{item}") != i || pattern.rfind("{target}") != j)
    return verb + " " + a + (pair ? " " + prep + " " + b : "");
  std::string out = pattern;
  if (pair && j > i) out.replace(j, 8, b);
  out.replace(i, 6, a);
  if (pair && j < i) out.replace(j, 8, b);
  return out;
}

// Build missing German glyphs from the actual face and palette. A pack may
// supply an extended native .fon instead. Never modify the original font data.
std::optional<Font> font(std::span<const std::uint8_t> bytes) {
  auto result = parse_font(bytes);
  if (!result || pack.text_dir.empty()) return result;
  auto& f = *result;
  if (f.height < 7 || f.first > 'A') return result;
  auto put = [&](unsigned code, FontGlyph g) {
    if (auto old = f.glyph(static_cast<unsigned char>(code)); old && old->width) return;
    if (f.glyphs.size() <= code - f.first) f.glyphs.resize(code - f.first + 1);
    f.glyphs[code - f.first] = std::move(g);
    f.last = std::max(f.last, static_cast<unsigned char>(code));
  };
  // The colour fonts use palette index 128 for black, not transparent zero.
  const std::uint8_t bg = f.type ? 128 : 0;
  auto visible = [bg](std::uint8_t v) { return v && v != bg; };
  for (auto [code, ch] : {std::pair{196,'A'}, {214,'O'}, {220,'U'}, {228,'a'}, {246,'o'}, {252,'u'}}) {
    const auto* base = f.glyph(ch);
    if (!base || base->width < 4) continue;
    auto g = *base;
    const int w = g.width, h = f.height;
    int top = h, bottom = 0;
    std::uint8_t ink = 0;
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const auto v = g.pixels[y*w+x];
        if (!visible(v)) continue;
        ink = std::max(ink, v);
        top = std::min(top, y);
        bottom = y+1;
      }
    }
    if (!ink) continue;
    const int dots = w >= 8 ? 2 : 1;
    if (top < dots+1 && bottom > dots+1) {
      auto old = g.pixels;
      std::fill(g.pixels.begin(), g.pixels.end(), bg);
      for (int y = dots+1; y < bottom; ++y) {
        int from = top + (y-dots-1)*(bottom-top-1)/std::max(1, bottom-dots-2);
        std::copy_n(old.begin()+from*w, w, g.pixels.begin()+y*w);
      }
      top = dots+1;
    }
    for (int y = std::max(0, top-dots-1); y < top-1; ++y)
      for (int x : {w/4-1, 3*w/4-dots}) std::fill_n(g.pixels.begin()+y*w+x, dots, ink);
    put(code, std::move(g));
  }
  if (auto b = f.glyph('B'); b && b->width >= 5) {
    auto g = *b;
    const int w = g.width;
    int top = f.height, bottom = 0;
    std::uint8_t ink = 0;
    for (int y = 0; y < f.height; ++y)
      for (int x = 0; x < w; ++x) {
        auto v = g.pixels[y*w+x];
        if (!visible(v)) continue;
        ink = std::max(ink, v);
        top = std::min(top, y);
        bottom = y+1;
      }
    if (ink) {
      static constexpr unsigned sharp_s[] = {0x3c,0x7e,0x66,0x66,0x6c,0x78,0x6c,0x66,0x63,0x63,0x6e,0x6c};
      int width = w >= 9 ? w-2 : w;
      std::fill(g.pixels.begin(), g.pixels.end(), bg);
      for (int y = top; y < bottom; ++y)
        for (int x = 0; x < width; ++x)
          if (sharp_s[(y-top)*12/(bottom-top)] & (64 >> (x*7/width))) g.pixels[y*w+x] = ink;
      put(223, std::move(g));
    }
  }
  add_accented_letters(f);
  add_outline_letters(f, pack.letters, pack.all_latin);
  return result;
}
}  // namespace afu::language
