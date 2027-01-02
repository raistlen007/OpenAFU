// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/font_letters.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace afu {
namespace {

enum class Mark { None, Grave, Acute, Circumflex, Tilde, Dots, Ring, Cedilla, Slash, Bar, Turned, Pair, Sharp };

struct Accented { std::uint8_t code; char base; Mark mark; char second = 0; };

// Latin-1, as language.cpp hands text to the fonts.
constexpr Accented kLetters[] = {
    {0xa1, '!', Mark::Turned}, {0xaa, 'a', Mark::None}, {0xab, '"', Mark::None}, {0xb0, 'o', Mark::None},
    {0xb4, '\'', Mark::None}, {0xb7, '.', Mark::None}, {0xba, 'o', Mark::None}, {0xbb, '"', Mark::None},
    {0xbf, '?', Mark::Turned}, {0xc0, 'A', Mark::Grave}, {0xc1, 'A', Mark::Acute}, {0xc2, 'A', Mark::Circumflex},
    {0xc3, 'A', Mark::Tilde}, {0xc4, 'A', Mark::Dots}, {0xc5, 'A', Mark::Ring}, {0xc6, 'A', Mark::Pair, 'E'},
    {0xc7, 'C', Mark::Cedilla}, {0xc8, 'E', Mark::Grave}, {0xc9, 'E', Mark::Acute}, {0xca, 'E', Mark::Circumflex},
    {0xcb, 'E', Mark::Dots}, {0xcc, 'I', Mark::Grave}, {0xcd, 'I', Mark::Acute}, {0xce, 'I', Mark::Circumflex},
    {0xcf, 'I', Mark::Dots}, {0xd0, 'D', Mark::Bar}, {0xd1, 'N', Mark::Tilde}, {0xd2, 'O', Mark::Grave},
    {0xd3, 'O', Mark::Acute}, {0xd4, 'O', Mark::Circumflex}, {0xd5, 'O', Mark::Tilde}, {0xd6, 'O', Mark::Dots},
    {0xd7, 'x', Mark::None}, {0xd8, 'O', Mark::Slash}, {0xd9, 'U', Mark::Grave}, {0xda, 'U', Mark::Acute},
    {0xdb, 'U', Mark::Circumflex}, {0xdc, 'U', Mark::Dots}, {0xdd, 'Y', Mark::Acute}, {0xde, 'P', Mark::None},
    {0xdf, 'B', Mark::Sharp}, {0xe0, 'a', Mark::Grave}, {0xe1, 'a', Mark::Acute}, {0xe2, 'a', Mark::Circumflex},
    {0xe3, 'a', Mark::Tilde}, {0xe4, 'a', Mark::Dots}, {0xe5, 'a', Mark::Ring}, {0xe6, 'a', Mark::Pair, 'e'},
    {0xe7, 'c', Mark::Cedilla}, {0xe8, 'e', Mark::Grave}, {0xe9, 'e', Mark::Acute}, {0xea, 'e', Mark::Circumflex},
    {0xeb, 'e', Mark::Dots}, {0xec, 'i', Mark::Grave}, {0xed, 'i', Mark::Acute}, {0xee, 'i', Mark::Circumflex},
    {0xef, 'i', Mark::Dots}, {0xf0, 'd', Mark::Bar}, {0xf1, 'n', Mark::Tilde}, {0xf2, 'o', Mark::Grave},
    {0xf3, 'o', Mark::Acute}, {0xf4, 'o', Mark::Circumflex}, {0xf5, 'o', Mark::Tilde}, {0xf6, 'o', Mark::Dots},
    {0xf8, 'o', Mark::Slash}, {0xf9, 'u', Mark::Grave}, {0xfa, 'u', Mark::Acute}, {0xfb, 'u', Mark::Circumflex},
    {0xfc, 'u', Mark::Dots}, {0xfd, 'y', Mark::Acute}, {0xfe, 'p', Mark::None}, {0xff, 'y', Mark::Dots}};

using Mask = std::vector<std::string_view>;

Mask mask_of(Mark m, bool small) {
  switch (m) {
    case Mark::Grave: return small ? Mask{"#.", ".#"} : Mask{"##..", ".##.", "..##"};
    case Mark::Acute: return small ? Mask{".#", "#."} : Mask{"..##", ".##.", "##.."};
    case Mark::Circumflex: return small ? Mask{".#.", "#.#"} : Mask{"..#..", ".###.", "##.##"};
    case Mark::Tilde: return small ? Mask{".#.#", "#.#."} : Mask{".##..#", "#..##."};
    case Mark::Dots: return small ? Mask{"#.#"} : Mask{"##.##", "##.##"};
    case Mark::Ring: return small ? Mask{"##", "##"} : Mask{".##.", "#..#", ".##."};
    case Mark::Cedilla: return small ? Mask{"##"} : Mask{".#..", "..#.", "###."};
    case Mark::Sharp:
      return small ? Mask{".##.", "#..#", "#..#", "#.#.", "#..#", "#..#", "#.#."}
                   : Mask{".####..", "##..##.", "##..##.", "##..##.", "##.##..", "##.##..", "##..##.", "##...##", "##...##", "##...##", "##.####", "##.###."};
    default: return {};
  }
}

// One character's picture: `height` rows of its own width.
struct Picture {
  int w = 0, h = 0;
  std::vector<std::uint8_t> px;
  std::uint8_t back = 0;
  std::uint8_t& at(int x, int y) { return px[std::size_t(y * w + x)]; }
  bool ink(int x, int y) const { return px[std::size_t(y * w + x)] != back; }
  bool row(int y) const { for (int x = 0; x < w; ++x) if (ink(x, y)) return true; return false; }
  int top() const { int y = 0; while (y < h && !row(y)) ++y; return y; }
  int bottom() const { int y = h; while (y > 0 && !row(y - 1)) --y; return y; }  // one past the last row with ink
  int left() const { for (int x = 0; x < w; ++x) for (int y = 0; y < h; ++y) if (ink(x, y)) return x; return w; }
  int right() const { for (int x = w; x > 0; --x) for (int y = 0; y < h; ++y) if (ink(x - 1, y)) return x; return 0; }
  void drop_row(int y) {  // rows above it move down
    for (; y > 0; --y) std::copy_n(px.begin() + (y - 1) * w, w, px.begin() + y * w);
    std::fill_n(px.begin(), w, back);
  }
};

std::uint8_t strongest(const Picture& p) {  // the colour most of its ink has
  std::array<int, 256> n{};
  for (const std::uint8_t v : p.px) if (v != p.back) ++n[v];
  return std::uint8_t(std::max_element(n.begin(), n.end()) - n.begin());
}

void stamp(Picture& p, const Mask& m, int x, int y, std::uint8_t ink) {
  for (std::size_t r = 0; r < m.size(); ++r)
    for (std::size_t c = 0; c < m[r].size(); ++c) {
      const int px = x + int(c), py = y + int(r);
      if (m[r][c] == '#' && px >= 0 && px < p.w && py >= 0 && py < p.h) p.at(px, py) = ink;
    }
}

// The letter without what stands apart above it (the dot of an i).
void take_dot(Picture& p) {
  const int top = p.top();
  int gap = top;
  while (gap < p.h && p.row(gap)) ++gap;
  if (gap >= p.bottom()) return;
  std::fill(p.px.begin(), p.px.begin() + gap * p.w, p.back);
}

// Makes room for `need` rows above the letter: first the empty rows below it are used, as the original's German
// fonts do for capitals, then rows that repeat the one above them are taken out.
int make_room(Picture& p, int need) {
  while (p.top() < need && p.bottom() < p.h) p.drop_row(p.h - 1);
  for (int taken = 0; p.top() < need && taken < p.h / 4; ++taken) {
    int same = -1;
    for (int y = p.top() + 1; y < p.bottom(); ++y)
      if (std::equal(p.px.begin() + y * p.w, p.px.begin() + (y + 1) * p.w, p.px.begin() + (y - 1) * p.w)) same = y;
    if (same < 0) break;
    p.drop_row(same);
  }
  return p.top();
}

}  // namespace

void add_accented_letters(Font& font) {
  if (font.first >= 0x80 || font.height == 0) return;
  const int h = font.height, data_w = font.type ? font.data_width : 8;
  const bool small = h < 12;

  std::uint8_t back = 0;
  if (font.type) {  // the colour around the letters
    std::array<int, 256> n{};
    for (const FontGlyph& g : font.glyphs) if (g.width && !g.pixels.empty()) ++n[g.pixels[0]];
    back = std::uint8_t(std::max_element(n.begin(), n.end()) - n.begin());
  }
  auto letter = [&](char c) -> std::optional<Picture> {
    const FontGlyph* g = font.glyph(static_cast<unsigned char>(c));
    if (!g || !g->width) return std::nullopt;
    Picture p{g->width, h, g->pixels, back};
    if (p.top() == h) return std::nullopt;
    return p;
  };
  auto store = [&](unsigned code, FontGlyph g) {
    const std::size_t at = code - font.first;
    if (font.glyphs.size() <= at) font.glyphs.resize(at + 1);
    font.glyphs[at] = std::move(g);
    font.last = std::max(font.last, std::uint8_t(code));
  };
  if (const FontGlyph* space = font.glyph(' '); space && !(font.glyph(0xa0) && font.glyph(0xa0)->width)) store(0xa0, FontGlyph(*space));

  for (const Accented& l : kLetters) {
    if (const FontGlyph* g = font.glyph(l.code); g && g->width) {
      const Picture own{g->width, h, g->pixels, back};
      if (own.top() < h) continue;
    }
    auto base = letter(l.base);
    if (!base) continue;
    Picture p = std::move(*base);
    const std::uint8_t ink = strongest(p);
    const Mask m = mask_of(l.mark, small);
    const int mw = m.empty() ? 0 : int(m[0].size()), mh = int(m.size());
    if (l.base == 'i') take_dot(p);
    switch (l.mark) {
      case Mark::None: break;
      case Mark::Turned: std::reverse(p.px.begin(), p.px.end()); break;
      case Mark::Pair: {
        auto other = letter(l.second);
        const int left = other ? p.right() : 0, from = other ? other->left() : 0;
        if (!other || left + other->w - from > data_w) break;  // no room for both: the first alone
        Picture both{left + other->w - from, h, {}, back};
        both.px.assign(std::size_t(both.w * h), back);
        for (int y = 0; y < h; ++y) {
          for (int x = 0; x < left; ++x) both.at(x, y) = p.at(x, y);
          for (int x = from; x < other->w; ++x) both.at(left + x - from, y) = other->at(x, y);
        }
        p = std::move(both);
        break;
      }
      case Mark::Sharp: {  // drawn, as tall as a capital
        const int top = p.top(), tall = p.bottom() - top, wide = std::min(data_w, std::max(mw, mw * tall / mh));
        const int margin = std::max(1, p.w - p.right());
        Picture s{std::min(data_w, wide + margin), h, {}, back};
        s.px.assign(std::size_t(s.w * h), back);
        for (int y = 0; y < tall; ++y)
          for (int x = 0; x < wide && x < s.w; ++x)
            if (m[std::size_t(y * mh / tall)][std::size_t(x * mw / wide)] == '#') s.at(x, top + y) = ink;
        p = std::move(s);
        break;
      }
      case Mark::Slash: {
        const int x0 = p.left(), x1 = p.right() - 1, y0 = p.top(), y1 = p.bottom() - 1;
        for (int y = y0; y <= y1 && y1 > y0; ++y) p.at(x1 - (x1 - x0) * (y - y0) / (y1 - y0), y) = ink;
        break;
      }
      case Mark::Bar: {  // L, l: a stroke through the stem; D, d: a short bar
        if ((l.base == 'L' || l.base == 'l') && p.w + 2 <= data_w) {  // a narrow letter: room for the stroke's ends
          Picture wide{p.w + 2, h, {}, back};
          wide.px.assign(std::size_t(wide.w * h), back);
          for (int y = 0; y < h; ++y)
            for (int x = 0; x < p.w; ++x) wide.at(x + 1, y) = p.at(x, y);
          p = std::move(wide);
        }
        const bool lower_d = l.base == 'd';
        const int y = lower_d ? p.top() + (small ? 1 : 2) : (p.top() + p.bottom()) / 2;
        const int from = lower_d ? p.w / 2 - 1 : p.left() - 1, len = small ? 3 : lower_d || l.base == 'D' ? 4 : 5;
        for (int k = 0; k < len; ++k) {
          const int x = from + k, yy = l.base == 'L' || l.base == 'l' ? y - k / 2 : y;
          if (x >= 0 && x < p.w && yy >= 0 && yy < h) p.at(x, yy) = ink;
        }
        break;
      }
      case Mark::Cedilla: {
        const int x = (p.left() + p.right() - mw + 1) / 2;
        if (p.bottom() + 1 <= h) stamp(p, m, x, p.bottom(), ink);
        break;
      }
      default: {  // above the letter, one empty row between them if there is room
        const int top = make_room(p, mh + 1);
        const int x = std::clamp((p.left() + p.right() - mw + 1) / 2, 0, std::max(0, p.w - mw));
        stamp(p, m, x, std::max(0, top - mh - 1), ink);
        break;
      }
    }
    store(l.code, FontGlyph{std::uint8_t(p.w), std::move(p.px)});
  }
}

}  // namespace afu