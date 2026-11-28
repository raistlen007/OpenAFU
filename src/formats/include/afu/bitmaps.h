// Simple indexed-colour bitmap containers: .mrg collections, cursor.dat, and .fon bitmap fonts.
// All pixels are palette indices; the "transparent" index is 13 for cursors and .mrg images.
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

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
};

struct Font {
  std::uint8_t height = 0, first = 0, last = 0, type = 0, data_width = 0;
  std::uint16_t size = 0;
  std::vector<FontGlyph> glyphs;  // glyph i is character first+i; may be fewer than last-first+1 if file is truncated
  const FontGlyph* glyph(unsigned char c) const {
    return (c >= first && static_cast<std::size_t>(c - first) < glyphs.size()) ? &glyphs[c - first] : nullptr;
  }
};

std::optional<Font> parse_font(std::span<const std::uint8_t> file);

}  // namespace afu
