// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/background.h"

namespace afu {

namespace {
// File sizes the game ships: rows and whether a second palette follows the first.
struct Layout {
  std::size_t size;
  int rows;
  bool own_global_palette;
};
constexpr Layout kLayouts[] = {
    {256384, 400, false},
    {307584, 480, false},
    {307968, 480, true},
};
}  // namespace

std::vector<std::uint8_t> Background::to_rgb() const {
  std::vector<std::uint8_t> out(static_cast<std::size_t>(kWidth) * kScreenHeight * 3, 0);
  const std::size_t n = static_cast<std::size_t>(kWidth) * rows;
  for (std::size_t i = 0; i < n; ++i) {
    const Rgb& c = palette[pixels[i]];
    out[i * 3 + 0] = c.r;
    out[i * 3 + 1] = c.g;
    out[i * 3 + 2] = c.b;
  }
  return out;
}

std::optional<Background> parse_background(std::span<const std::uint8_t> file,
                                           const HalfPalette& global) {
  const Layout* layout = nullptr;
  for (const Layout& l : kLayouts)
    if (l.size == file.size()) layout = &l;
  if (!layout) return std::nullopt;

  auto local = parse_half_palette(file);
  if (!local) return std::nullopt;
  std::size_t pos = kHalfPaletteBytes;

  HalfPalette upper = global;
  if (layout->own_global_palette) {
    auto own = parse_half_palette(file.subspan(pos));
    if (!own) return std::nullopt;
    upper = *own;
    pos += kHalfPaletteBytes;
  }

  Background bg;
  bg.rows = layout->rows;
  bg.palette = combine_palettes(*local, upper);
  const std::size_t n = static_cast<std::size_t>(Background::kWidth) * bg.rows;
  if (file.size() - pos != n) return std::nullopt;
  bg.pixels.assign(file.begin() + pos, file.end());
  return bg;
}

}  // namespace afu
