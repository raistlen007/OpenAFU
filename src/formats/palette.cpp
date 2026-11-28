// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/palette.h"

namespace afu {

std::optional<HalfPalette> parse_half_palette(std::span<const std::uint8_t> data) {
  if (data.size() < static_cast<std::size_t>(kHalfPaletteBytes)) return std::nullopt;
  HalfPalette p;
  for (int i = 0; i < kHalfPaletteSize; ++i) {
    p[i].r = static_cast<std::uint8_t>(data[i * 3 + 0] << 2);
    p[i].g = static_cast<std::uint8_t>(data[i * 3 + 1] << 2);
    p[i].b = static_cast<std::uint8_t>(data[i * 3 + 2] << 2);
  }
  return p;
}

FullPalette combine_palettes(const HalfPalette& local, const HalfPalette& global) {
  FullPalette full;
  for (int i = 0; i < kHalfPaletteSize; ++i) {
    full[i] = local[i];
    full[kHalfPaletteSize + i] = global[i];
  }
  return full;
}

}  // namespace afu
