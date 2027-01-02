// SPDX-License-Identifier: GPL-3.0-or-later
// Text beyond Latin-1: its encoding, where its lines end, and a language pack's own font. The font is Antonio, which the
// repository has; it lacks Chinese, so those letters stand in for a font without them.
#include <chrono>
#include <fstream>
#include <iostream>

#include "afu/away/speech.h"
#include "afu/language.h"
#include "afu/letters.h"
#include "afu/ui_text.h"

#define CHECK(x) do { if (!(x)) { std::cerr << "Failed at " << __LINE__ << ": " #x "\n"; return 1; } } while (0)

namespace {
afu::Font game_font(int height, int type) {  // every letter a block with a soft edge, on a height of 12
  afu::Font f;
  f.height = std::uint8_t(height), f.first = 32, f.last = 122, f.type = std::uint8_t(type);
  for (int c = 32; c <= 122; ++c) {
    afu::FontGlyph g;
    g.width = 8;
    g.pixels.assign(std::size_t(8 * height), std::uint8_t(type ? 128 : 0));
    if (c != 32)
      for (int y = 0; y < height * 3 / 4; ++y)
        for (int x = 0; x < 7; ++x) g.pixels[std::size_t(y * 8 + x)] = std::uint8_t(type ? (x == 0 ? 170 : 173) : 1);
    f.glyphs.push_back(std::move(g));
  }
  return f;
}
std::string wide(std::u32string_view s) {
  std::string out;
  for (const char32_t c : s) if (c < 0x100) out += char(c); else afu::append_wide(out, c);
  return out;
}
}  // namespace

int main(int, char** argv) {
  using namespace afu;
  namespace fs = std::filesystem;

  // the encoding
  for (const char32_t c : {U'\u0142', U'\u4f01', U'\uffff', U'\U00020000', U'\U0010ffff'}) {
    std::string s = "a";
    append_wide(s, c);
    CHECK(s.size() == 5 && letter_at(s, 1).code == c && letter_at(s, 1).wide && letter_at(s, 1).bytes == 4);
    CHECK(s.find(' ') == s.npos && s.find('\0') == s.npos && s.find('{') == s.npos);
    pop_letter(s);
    CHECK(s == "a");
    std::string u;
    append_utf8(u, c);
    std::size_t at = 0;
    CHECK(next_utf8(u, at) == c && at == u.size());
  }
  std::string plain = "\xc3\xa4\xfc";  // the game's bytes, which are also UTF-8 of something else
  CHECK(letter_at(plain, 0).code == 0xc3 && !letter_at(plain, 0).wide);
  pop_letter(plain);
  CHECK(plain == "\xc3\xa4");
  for (const char* bad : {"\xc0\x80", "\xe4\xbc", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xff", "\x80"}) {
    std::size_t at = 0;
    CHECK(next_utf8(bad, at) == 0xfffd);
  }
  std::string cut = wide(U"\u4f01").substr(0, 3);  // never read past the end
  CHECK(!letter_at(cut, 0).wide);

  // capitals, scripts
  CHECK(language::upper_utf8("Приём ёж ά łąż źdź ÿ ß") == "ПРИЁМ ЁЖ Ά ŁĄŻ ŹDŹ Ÿ ß");
  CHECK(simple_script(U'企') && simple_script(U'가') && simple_script(U'Ж') && simple_script(U'ł') && simple_script(U'。'));
  CHECK(!simple_script(U'\u05d0') && !simple_script(U'\u0627') && !simple_script(U'\u0e01') && !simple_script(U'\u0915') && !simple_script(U'\u0301') && !simple_script(U'\u200f'));

  // lines
  const auto five = [](std::string_view s) {
    return [s](std::size_t a, std::size_t b) { int n = 0; each_letter(s.substr(a, b - a), [&](const Letter&) { ++n; }); return n <= 5; };
  };
  auto lines = [&](const std::u32string& s) {
    const std::string t = wide(s);
    std::vector<std::string> out;
    for (std::size_t at = 0; at < t.size();) {
      const std::size_t to = line_end(t, at, five(t));
      if (to <= at) { out.push_back("stuck"); break; }
      out.push_back(t.substr(at, to - at));
      at = to;
      while (at < t.size() && t[at] == ' ') ++at;
    }
    return out;
  };
  CHECK((lines(U"企業號回報艦長在") == std::vector{wide(U"企業號回報"), wide(U"艦長在")}));
  CHECK((lines(U"企業號回報。艦長") == std::vector{wide(U"企業號回"), wide(U"報。艦長")}));  // no full stop at the start
  CHECK((lines(U"企業號回「艦長」") == std::vector{wide(U"企業號回"), wide(U"「艦長」")}));  // no bracket left behind
  CHECK((lines(U"ем до дома") == std::vector{wide(U"ем до"), wide(U"дома")}));
  CHECK((lines(U"абвгдежз и") == std::vector{wide(U"абвгд"), wide(U"ежз и")}));  // a word longer than a line
  CHECK((lines(U"艦長Data在") == std::vector{wide(U"艦長"), wide(U"Data在")}));

  // a pack with its own font
  auto& pack = language::pack;
  const auto root = fs::temp_directory_path() / ("afu-letters-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(root / "pl" / "fonts");
  fs::create_directories(root / "pl" / "films");
  const fs::path antonio = fs::path(argv[1]) / "Antonio-Regular.ttf";
  std::ofstream(root / "pl" / "dialogue.po", std::ios::binary)
      << "msgid \"Yes\"\nmsgstr \"Żółw “ś” ü\"\n\nmsgid \"No\"\nmsgstr \"企業\"\n\nmsgid \"Maybe\"\nmsgstr \"vielleicht\"\n\n"
         "msgctxt \"launcher\"\nmsgid \"BACK\"\nmsgstr \"Wróć\"\n";
  std::ofstream(root / "pl" / "films" / "teaser.srt", std::ios::binary) << "1\n00:00:01,000 --> 00:00:02,000\nŻółw\n\n";
  std::ofstream(root / "pl" / "fonts" / "broken.ttf") << "not a font";
  pack.load(root, "pl", "original");
  CHECK(!pack.letters && pack.rejected == 3 && pack.get("Yes") == "Yes" && pack.get("Maybe") == "vielleicht" && pack.subtitles("teaser.fvf").empty());
  fs::copy_file(antonio, root / "pl" / "fonts" / "text.TTF");
  pack.load(root, "pl", "original");
  CHECK(pack.letters && pack.all_latin && pack.rejected == 1);
  CHECK(pack.missing == "企業");
  CHECK(pack.get("No") == "No");  // the font lacks it: the original text rather than holes
  CHECK(pack.get("Yes") == wide(U"Żółw “ś” ü") && language::to_utf8(pack.get("Yes")) == "Żółw “ś” ü");
  CHECK(pack.subtitles("teaser.fvf").size() == 1 && pack.subtitles("teaser.fvf")[0].text == wide(U"Żółw"));
  CHECK(language::ui("BACK") == "Wróć" && language::ui_outline() == pack.letters.get());
  CHECK(language::game_letters("ł企x") == wide(U"łx"));

  // its letters in the game's sizes and colours
  for (const int type : {0, 1}) {
    Font f = game_font(16, type);
    const Font before = f;
    add_outline_letters(f, pack.letters, false);
    const std::string s = wide(U"ł");
    const FontGlyph* g = f.glyph(letter_at(s, 0));
    CHECK(g && g->width > 2 && f.rows(*g) == 16 && g->top == 0 && g->pixels.size() == std::size_t(g->width) * 16);
    int ink = 0;
    for (const std::uint8_t v : g->pixels) {
      CHECK(type ? v == 128 || v == 170 || v == 173 : v <= 1);
      ink += v == (type ? 173 : 1);
    }
    CHECK(ink > 8);
    CHECK(f.glyph('a')->pixels == before.glyph('a')->pixels && !f.glyph(letter_at(wide(U"企"), 0)));
    CHECK(away::text_width(f, "a" + s) == 8 + g->width);
    add_outline_letters(f, pack.letters, true);
    CHECK(f.glyph('a')->pixels != before.glyph('a')->pixels && f.glyph('1')->pixels == before.glyph('1')->pixels);
  }
  Font capitals = game_font(19, 1);  // (as font 4)
  capitals.last = 'Z';
  capitals.glyphs.resize('Z' - 32 + 1);
  CHECK(!capitals.glyph(Letter{'a'}));
  add_outline_letters(capitals, pack.letters, false);
  CHECK(capitals.glyph(Letter{'a'}) && !capitals.glyph(Letter{'\n'}) && !capitals.glyph(Letter{0x90}));
  Font small = game_font(8, 0);  // a letter that does not fit goes above and below
  add_outline_letters(small, pack.letters, true);
  const FontGlyph* g = small.glyph(letter_at(wide(U"Ż"), 0));
  CHECK(g && g->top < 0 && small.rows(*g) > 8);
  sprite::Canvas c;
  c.width = 40, c.height = 20;
  c.pixels.assign(800, 0);
  away::draw_text(c, small, 2, 0, wide(U"Żż"), 7);  // cut at the edge
  CHECK(std::count(c.pixels.begin(), c.pixels.end(), 7) > 8);

  Font f = game_font(16, 1);
  add_outline_letters(f, pack.letters, true);
  const std::string text = wide(U"Żółw i jeż idą przez długą łąkę\nDom");
  for (const auto& l : away::wrap(f, text, 90)) CHECK(away::text_width(f, l) < 90 && (l.empty() || (l.front() != ' ' && l.back() != ' ')));
  const auto wrapped = away::wrap(f, text, 90);
  CHECK(wrapped.size() > 3 && wrapped.back() == "Dom" && wrapped[wrapped.size() - 2].empty());
  CHECK(away::wrap_words(f, text, 90).back() == "Dom");

  pack.load(root, "original", "original");
  fs::remove_all(root);
  std::cout << "letters: ok\n";
  return 0;
}
