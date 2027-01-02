// Simple indexed-colour bitmap containers: .mrg collections, cursor.dat, and .fon bitmap fonts.
// All pixels are palette indices; the "transparent" index is 13 for cursors and .mrg images.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "afu/letters.h"

namespace afu {

inline constexpr std::uint8_t kBitmapTransparent = 13;

struct IndexedBitmap {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint8_t> pixels;  // width*height palette indices
};

// .mrg: u16 count, u32 offsets[count], u32 end-of-file, then padded images (u16 w, u16 h, w*h bytes).
std::optional<std::vector<IndexedBitmap>> parse_mrg(std::span<const std::uint8_t> file);

// cursor.dat: a plain run of (u16 w, u16 h, w*h bytes) records to the end of the file.
std::optional<std::vector<IndexedBitmap>> parse_cursors(std::span<const std::uint8_t> file);

struct FontGlyph {
  std::uint8_t width = 0;
  std::vector<std::uint8_t> pixels;  // width*height; type 0: 1 = ink, 0 = none; type 1: palette indices
  // A letter from a language pack's own font may be higher than the others: 0 or its rows, and where the first is.
  std::uint8_t height = 0;
  std::int8_t top = 0;
};

// Draws the letters a font has no pictures for (outline_font.h). What it returns stays valid as long as it lives.
class WideLetters {
 public:
  virtual ~WideLetters() = default;
  virtual const FontGlyph* letter(char32_t code) const = 0;
};

struct Font {
  std::uint8_t height = 0, first = 0, last = 0, type = 0, data_width = 0;
  std::uint16_t size = 0;
  std::vector<FontGlyph> glyphs;  // glyph i is character first+i; may be fewer than last-first+1 if file is truncated
  const FontGlyph* glyph(unsigned char c) const {
    return (c >= first && static_cast<std::size_t>(c - first) < glyphs.size()) ? &glyphs[c - first] : nullptr;
  }
  std::shared_ptr<const WideLetters> wide;
  const FontGlyph* glyph(const Letter& l) const {
    if (l.wide) return wide ? wide->letter(l.code) : nullptr;
    const FontGlyph* g = glyph(static_cast<unsigned char>(l.code));
    // (font 4 has no small letters)
    return !g && wide && l.code > ' ' && (l.code < 0x7f || l.code >= 0xa0) ? wide->letter(l.code) : g;
  }
  int rows(const FontGlyph& g) const { return g.height ? g.height : height; }
};

std::optional<Font> parse_font(std::span<const std::uint8_t> file);

}  // namespace afu
