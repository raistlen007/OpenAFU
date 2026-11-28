// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "afu/palette.h"

namespace afu {

// Full-screen 640-wide pictures (.rm room backgrounds, .scr world-screen backgrounds).
// The file is a local palette, optionally a second palette, then one byte per pixel.
struct Background {
  static constexpr int kWidth = 640;
  static constexpr int kScreenHeight = 480;

  int rows = 0;                         // 400 or 480 rows are stored in the file
  FullPalette palette;                  // local half + global half
  std::vector<std::uint8_t> pixels;     // rows * 640 palette indices

  // 640x480 RGB, three bytes per pixel, row by row; rows not stored in the file are black.
  std::vector<std::uint8_t> to_rgb() const;
};

// `global` is used when the file has no second palette of its own (normally standard.pal).
// Returns nullopt for an unsupported file size.
std::optional<Background> parse_background(std::span<const std::uint8_t> file,
                                           const HalfPalette& global);

}  // namespace afu
