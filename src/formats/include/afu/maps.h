// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace afu {

// The three plain-text tables the engine reads at start-up: phaser.map (routine 0xa0a45), icon.map (0x1a85c) and
// movie.map (0x19998). Lines starting with '#' are comments. The ports keep the original scanners' behaviour on
// odd input (see docs/formats/text-maps.md); where the original would read past the end of its buffer they return
// nullopt and put the reason in *error.

// phaser.map: one hexadecimal object id per line. An empty vector is what the original reports as "no table".
std::optional<std::vector<std::uint32_t>> parse_phaser_map(std::span<const std::uint8_t> file, std::string* error = nullptr);

// icon.map: "<hex id> <sprite file> [# comment]" per line.
struct IconEntry {
  std::uint32_t id = 0;
  std::string name;  // raw bytes of the file name
};
std::optional<std::vector<IconEntry>> parse_icon_map(std::span<const std::uint8_t> file, std::string* error = nullptr);

// movie.map: "<decimal id> <video file> <comment to end of line>" per line.
struct MovieEntry {
  std::int32_t id = 0;
  std::string file;
  std::string comment;
  bool flag = false;  // the original stores (global byte at 0x18955b == 0x7e) in every entry
};
std::optional<std::vector<MovieEntry>> parse_movie_map(std::span<const std::uint8_t> file, bool flag, std::string* error = nullptr);

}  // namespace afu
