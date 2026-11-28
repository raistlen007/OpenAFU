// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace afu {

struct Rgb {
  std::uint8_t r = 0, g = 0, b = 0;
  bool operator==(const Rgb&) const = default;
};

// The game uses a 256-colour screen made of two 128-colour halves: a "local" half
// (colours 0-127, specific to a picture) and a "global" half (colours 128-255, shared,
// normally from standard.pal). Files store VGA DAC values (0-63, three bytes per colour).
constexpr int kHalfPaletteSize = 128;
constexpr int kHalfPaletteBytes = kHalfPaletteSize * 3;

using HalfPalette = std::array<Rgb, kHalfPaletteSize>;
using FullPalette = std::array<Rgb, 256>;

// Reads 128 colours from the start of `data`, scaling 6-bit DAC values to 8 bits (x4).
// Returns nullopt if there are fewer than 384 bytes.
std::optional<HalfPalette> parse_half_palette(std::span<const std::uint8_t> data);

FullPalette combine_palettes(const HalfPalette& local, const HalfPalette& global);

}  // namespace afu
