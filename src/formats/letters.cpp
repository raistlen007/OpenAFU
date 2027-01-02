// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/letters.h"

#include <algorithm>
#include <iterator>

namespace afu {
namespace {
unsigned char byte(std::string_view s, std::size_t k) { return static_cast<unsigned char>(s[k]); }

bool in(std::u32string_view set, char32_t c) { return set.find(c) != set.npos; }
// What does not begin a line, and what does not end one (the common part of the Chinese and Japanese rules).
constexpr std::u32string_view kNotFirst =
    U"\u3001\u3002\uff0c\uff0e\u30fb\uff1a\uff1b\uff1f\uff01\uff09\u300d\u300f\u3011\u3015\u3009\u300b\u3017\uff3d\uff5d"
    U"\u201d\u2019\u2026\u2025\u2014\u30fc\u3005\u309d\u309e\u30fd\u30fe\uff5e\u301c\uff05"
    U"\u3041\u3043\u3045\u3047\u3049\u3063\u3083\u3085\u3087\u308e\u30a1\u30a3\u30a5\u30a7\u30a9\u30c3\u30e3\u30e5\u30e7\u30ee\u30f5\u30f6";
constexpr std::u32string_view kNotLast = U"\uff08\u300c\u300e\u3010\u3014\u3008\u300a\u3016\uff3b\uff5b\u201c\u2018";
}  // namespace

Letter letter_at(std::string_view s, std::size_t at) {
  if (s[at] == kWide && at + 3 < s.size() && byte(s, at + 1) & byte(s, at + 2) & byte(s, at + 3) & 0x80)
    return {char32_t(byte(s, at + 1) & 127) << 14 | char32_t(byte(s, at + 2) & 127) << 7 | char32_t(byte(s, at + 3) & 127), at, 4, true};
  return {byte(s, at), at, 1, false};
}

void append_wide(std::string& s, char32_t c) {
  s += kWide;
  for (const int shift : {14, 7, 0}) s += char(0x80 | ((c >> shift) & 127));
}

void pop_letter(std::string& s) {
  if (s.empty()) return;
  const std::size_t n = s.size();
  s.resize(n >= 4 && letter_at(s, n - 4).wide ? n - 4 : n - 1);
}

char32_t next_utf8(std::string_view s, std::size_t& at) {
  const unsigned char c = byte(s, at++);
  if (c < 0x80) return c;
  const int more = c >= 0xf0 && c < 0xf5 ? 3 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xc2 && c < 0xe0 ? 1 : 0;
  if (!more) return 0xfffd;
  char32_t out = c & (0x3f >> more);
  for (int k = 0; k < more; ++k) {
    if (at >= s.size() || (byte(s, at) & 0xc0) != 0x80) return 0xfffd;
    out = out << 6 | (byte(s, at++) & 0x3f);
  }
  const char32_t least = more == 3 ? 0x10000 : more == 2 ? 0x800 : 0x80;
  return out < least || out > 0x10ffff || (out >= 0xd800 && out < 0xe000) ? 0xfffd : out;
}

void append_utf8(std::string& s, char32_t c) {
  if (c < 0x80) { s += char(c); return; }
  const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
  s += char((more == 1 ? 0xc0 : more == 2 ? 0xe0 : 0xf0) | c >> (6 * more));
  for (int k = more - 1; k >= 0; --k) s += char(0x80 | ((c >> (6 * k)) & 0x3f));
}

bool is_ideographic(char32_t c) {  // Korean is not here: it has spaces
  return (c >= 0x2e80 && c < 0x3130) || (c >= 0x3190 && c < 0xa4d0) || (c >= 0xf900 && c < 0xfb00) || (c >= 0xfe30 && c < 0xfe50) ||
         (c >= 0xff00 && c < 0xfff0) || (c >= 0x20000 && c < 0x40000);
}

bool may_break(char32_t before, char32_t after) {
  return (is_ideographic(before) || is_ideographic(after)) && !in(kNotFirst, after) && !in(kNotLast, before);
}

char32_t to_capital(char32_t c) {
  if ((c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7)) return c - 32;
  if (c == 0xff) return 0x178;
  if (c >= 0x100 && c < 0x180) {  // pairs, in two stretches the other way round
    if (c == 0x131) return 'I';
    if (c == 0x138 || c == 0x149 || c == 0x17f) return c;
    const bool odd_capitals = (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17e);
    return odd_capitals ? c - (c % 2 == 0) : c - (c % 2);
  }
  if (c >= 0x1ea0 && c < 0x1f00) return c - (c % 2);  // Vietnamese
  if (c == 0x1a1 || c == 0x1b0) return c - 1;
  if (c == 0x3ac) return 0x386;
  if (c >= 0x3ad && c <= 0x3af) return c - 37;
  if (c == 0x3c2) return 0x3a3;
  if (c >= 0x3b1 && c <= 0x3cb) return c - 32;
  if (c == 0x3cc) return 0x38c;
  if (c == 0x3cd || c == 0x3ce) return c - 63;
  if (c >= 0x430 && c < 0x450) return c - 32;
  if (c >= 0x450 && c < 0x460) return c - 80;
  if (c >= 0x48a && c < 0x4c0) return c - (c % 2);
  return c;
}

bool simple_script(char32_t c) {
  struct Range { char32_t from, to; };
  static constexpr Range kNot[] = {
      {0x80, 0x9f}, {0x300, 0x36f}, {0x483, 0x489}, {0x590, 0x109f}, {0x1100, 0x11ff}, {0x1700, 0x18af}, {0x1900, 0x1cff},
      {0x1dc0, 0x1dff}, {0x200b, 0x200f}, {0x2028, 0x202e}, {0x2060, 0x206f}, {0x20d0, 0x20ff}, {0x302a, 0x302f}, {0x3099, 0x309a},
      {0xa800, 0xabff}, {0xd7b0, 0xf8ff}, {0xfb1d, 0xfe2f}, {0xfe70, 0xfeff}, {0xfff0, 0x1ffff}, {0x40000, 0x10ffff}};
  return std::none_of(std::begin(kNot), std::end(kNot), [c](const Range& r) { return c >= r.from && c <= r.to; });
}

}  // namespace afu
