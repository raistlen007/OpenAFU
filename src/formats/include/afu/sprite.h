// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "afu/palette.h"

namespace afu {

// A decoded sprite picture: one palette index per pixel, row by row.
// Pixels that are "blank" hold the blank index (the image's `encoding` value); the game draws
// them as transparent, so a renderer should skip pixels equal to `blank()`.
struct SpriteImage {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint16_t encoding = 0;  // low byte = the blank (transparent) colour index
  std::uint16_t type = 0;      // storage type 1, 2, 3 (reference) or 4 as stored
  std::vector<std::uint8_t> pixels;
  std::uint8_t blank() const { return static_cast<std::uint8_t>(encoding & 0xFF); }
};

// Sprite files (.spr, .spt) are a "SPRT" block holding a sequence of small command blocks
// (the sprite's animation script) and picture blocks.
struct SpriteBlock {
  std::string name;           // four letters, e.g. "COMP", "TIME", "POSN"
  std::uint32_t offset = 0;   // position of the block header in the file
  std::uint32_t length = 0;   // whole block length including its 8-byte header
  bool well_formed = true;    // length matches what the block type needs
};

struct Sprite {
  std::vector<SpriteBlock> blocks;
  std::vector<std::uint32_t> list_offsets;   // LIST: file offsets of jump targets
  std::optional<FullPalette> palette;        // RGBP block, if present
  std::span<const std::uint8_t> file;        // the file bytes (must outlive the Sprite)

  // Block-specific values (little-endian dwords after the header). index counts dwords from 0.
  std::uint32_t block_dword(const SpriteBlock& b, int index) const;
};

// Parses the block structure. Returns nullopt if the file is not a sprite file.
std::optional<Sprite> parse_sprite(std::span<const std::uint8_t> file);

// Decodes the picture in the COMP or SCOM block at `block_offset`. Type 3 blocks follow their
// reference to the earlier picture. Returns nullopt on malformed data.
std::optional<SpriteImage> decode_sprite_image(std::span<const std::uint8_t> file,
                                               std::uint32_t block_offset);

}  // namespace afu
