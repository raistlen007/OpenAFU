// SPDX-License-Identifier: GPL-3.0-or-later
// The letters of a text for the game's fonts. The original has one byte for each; a language pack's letters beyond
// Latin-1 are kWide and three bytes of 7 bits each (with the top bit set), which no text of the game contains. So
// every other text stays byte for byte as it is, and looking for a space, a line break or a '{' still works.
#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace afu {

inline constexpr char kWide = 0x1e;

struct Letter {
  char32_t code = 0;
  std::size_t at = 0, bytes = 1;  // where it is in the text
  bool wide = false;              // not one of the game's bytes: `code` is Unicode (else the byte itself)
};

// The letter at `at` (which must be within the text). A cut-off wide letter counts as that one byte.
Letter letter_at(std::string_view text, std::size_t at);
void append_wide(std::string& text, char32_t code);
void pop_letter(std::string& text);  // takes the last one off
inline bool has_wide(std::string_view text) { return text.find(kWide) != text.npos; }

template <class F>
void each_letter(std::string_view text, F f) {
  for (std::size_t at = 0; at < text.size();) {
    const Letter l = letter_at(text, at);
    f(l);
    at += l.bytes;
  }
}

// The next character of UTF-8 text from `at`, which moves past it; 0xfffd for what is not valid.
char32_t next_utf8(std::string_view text, std::size_t& at);
void append_utf8(std::string& text, char32_t code);

// Chinese, Japanese: written without spaces, so a line may end after any letter but for a few.
bool is_ideographic(char32_t c);
bool may_break(char32_t before, char32_t after);
// A capital of Latin, Greek or Cyrillic.
char32_t to_capital(char32_t c);
// Whether letters can be drawn one after the other: no right-to-left scripts, and none whose letters join or stack.
bool simple_script(char32_t c);

// For texts with wide letters: the end of the line that starts at `from`, at the latest at a '\r' or '\n'.
// `fits(from, to)` tells whether that piece is narrow enough. Ends at a space, or where may_break allows it, else after
// as many letters as fit (at least one).
template <class Fits>
std::size_t line_end(std::string_view text, std::size_t from, Fits fits) {
  std::size_t good = from, at = from;
  Letter before;
  while (at < text.size() && text[at] != '\r' && text[at] != '\n') {
    const Letter l = letter_at(text, at);
    const bool space = !l.wide && l.code == ' ';
    if (at > from && (space || may_break(before.wide ? before.code : 0, l.wide ? l.code : 0))) good = at;
    if (!space && !fits(from, at + l.bytes)) return good > from ? good : at > from ? at : at + l.bytes;
    before = l;
    at += l.bytes;
  }
  return at;
}

}  // namespace afu
