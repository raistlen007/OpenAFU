// SPDX-License-Identifier: GPL-3.0-or-later
// The tricorder (objects/tricord.cpp 0x4158d and its windows 0x40d2c) and the computer library it
// reads from (astro/computer.cpp, computer.db).
#pragma once
#include <array>
#include <functional>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "afu/away/room.h"
#include "afu/bitmaps.h"
#include "afu/sprite/render.h"

namespace afu::away {

// computer.db: u32 count, u32 offsets[count + 1], then the entries; an entry starts with five u32
// (+0 ?, +4 short name, +8 heading, +0xc text, +0x10 picture: u16 w, u16 h, pixels), the pointers
// counted from the file's data start (0 = none).
struct LibraryEntry {
  std::string name, heading, text;
  std::optional<IndexedBitmap> picture;
};
std::optional<LibraryEntry> library_entry(const std::vector<std::uint8_t>& db, int index);

// 0x15a288: the 35 tricorder readings: id (sector * 10000 + reading), library entry marked as seen,
// library entry shown
struct TricorderReading { std::int32_t id, seen, entry; };
const std::vector<TricorderReading>& tricorder_readings();
const TricorderReading* find_reading(std::int32_t id);

// The computer's state (save block 0, 0x21c bytes from computer +300): 0x100 bytes of "new" bits
// per library entry, then u32 count and (u32, u32 id) pairs, newest first.
struct ComputerState {
  std::array<std::uint8_t, 0x100> bits{};
  std::vector<std::int32_t> readings;  // ids, newest first
  std::vector<std::uint8_t> raw;       // the block as loaded and kept up to date (the pairs' first words)
};
ComputerState parse_computer_block(const std::vector<std::uint8_t>& block);
// 0x5760f: the computer learns reading `id` (newest first; its two "new" bits cleared), once
void computer_learn(ComputerState& c, std::int32_t id);
// 0x57279: library entry n's "new" bit
void computer_set_bit(ComputerState& c, int n, bool on);
// 0x574ee: save block 0 (0x21c bytes)
std::vector<std::uint8_t> computer_block(const ComputerState& c);

// 0x56d4e: the heading's lines, then the text's, cut at `chars` characters (8 pixels each) at a space;
// "\r" ends a line, "\r\r" leaves an empty one.
// `measure` (a language pack with its own font): lines as wide as that many pixels instead of `chars` long.
std::vector<std::string> library_lines(const LibraryEntry& e, int chars, const Font* measure = nullptr, int width = 0);

// The tricorder screen. Coordinates are the original's, relative to the device (drawn at `origin`).
struct Tricorder {
  bool open = false;
  std::vector<IndexedBitmap> pictures;  // tricord.mrg
  std::optional<Actor> device;          // tricord.spr
  int origin_x = 115, origin_y = 0;
  int sector = 0;
  std::vector<std::int32_t> list;       // 0x210098: the readings of this sector
  int index = 0;                        // 0x2101b8
  int page = 0, pages = 0;              // 0x210080, 0x2101b0 (last page index)
  int offset = 0;                       // 0x210084: the first line shown
  int first_lines = 9;                  // 0x2101bc: lines on the first page (fewer under a picture)
  bool conversations = false;           // 0x21007c: the A/B switch on B
  std::vector<std::string> lines;       // 0x210088
  std::optional<IndexedBitmap> picture; // 0x21008c
  int pressed = -1;                     // the button held down
  // B: the conversation record (0x9d5f6), wrapped to the window in the text font
  std::function<std::string(int)> conversation_text;
  int conversation_count = 0;
  const Font* font = nullptr;
};
// 0x4158d(sector, reading): reading 0x8000 = the newest reading of this sector; otherwise the
// readings sector*10000 + reading*10 + 9..0 are added to the computer (0x5760f) and the last shown.
// A negative reading only adds them (no screen).
void tricorder_open(Tricorder& t, ComputerState& c, const std::vector<std::uint8_t>& db, int sector, int reading);
// Draws the screen over the canvas (fonts: text, numbers).
void tricorder_draw(sprite::Canvas& c, Tricorder& t, SpriteBank& bank, const Font& text, const Font& numbers);
// A press / release at screen (x, y); returns false when RESUME closed it. `sound` names a click to play.
bool tricorder_press(Tricorder& t, ComputerState& c, const std::vector<std::uint8_t>& db, int x, int y,
                     std::string& sound);
void tricorder_release(Tricorder& t);
// The pointer is the arrow over the device's buttons.

}  // namespace afu::away
