// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace afu {

// savegame\options.dat, read by the routine at 0x9a387 and written by 0x9a277 (module space/help.cpp):
// magic 0x41322314, four 32-bit values, sixteen 32-bit values, the magic again (88 bytes, little endian).
// Field names are the addresses of the engine globals they fill until their meaning is settled
// (0x211488 feeds the global at 0x210e08, 0x168384 == 0 feeds 0x210e48, 0x21148c feeds 0x211388 and every
// window's +4 field).
struct Options {
  std::int32_t g211488 = 0, g168384 = 0, g21148c = 0, g211484 = 0;
  std::array<std::int32_t, 16> g211404{};
  bool operator==(const Options&) const = default;
};

constexpr std::uint32_t kOptionsMagic = 0x41322314;
constexpr std::size_t kOptionsFileSize = 88;

// nullopt where the original reports "... is unreadable" (wrong magic at the start or the end). A file shorter than
// 88 bytes is also refused: the original accepts it and keeps whatever was in memory, which is not reproducible.
std::optional<Options> parse_options(std::span<const std::uint8_t> file);

std::vector<std::uint8_t> serialize_options(const Options& o);

}  // namespace afu
