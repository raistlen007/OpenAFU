// SPDX-License-Identifier: GPL-3.0-or-later
// The bridge's library computer (astro/computer.cpp 0x55723): compupnl.ast, the topic list on the
// left (15 rows), the entry on the right (heading, picture, text), BRIDGE / ASTROGATION / TACTICAL.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "afu/away/room.h"
#include "afu/bitmaps.h"
#include "afu/sprite/render.h"

namespace afu::away {
struct LoadedRoom;
struct ComputerState;
}  // namespace afu::away

namespace afu::bridge {

// computer.db as a tree (0x55b4f / 0x57381): u32 count, u32 offsets[count + 1], then the entries,
// each: i16 children, u8 flags (+2: 1 hidden, 2 picture, 4 a place for astrogation), u32 name,
// heading, text, picture (or the place as text), then the children; pointers from the data start.
struct LibraryNode {
  int children_count = 0;
  std::uint8_t flags = 0;
  std::string name, heading, text, place;
  bool has_heading = false;  // +8 is set (0x563b9 shows an entry by this; an analysis's heading is "")
  std::optional<IndexedBitmap> picture;
  std::vector<int> children;  // entry numbers
};
struct Library {
  std::vector<LibraryNode> nodes;  // by entry number; 0 the root (PRIMARY CORE)
};
Library load_library(const std::vector<std::uint8_t>& db);

// A row of the list (computer +0xb4 + 8 * row): the entry, it has children (+4), it is shown (+5),
// it is one of the children shown (+6; 0: one of the entries above them, the path)
struct ComputerRow {
  int entry = -1;
  bool expandable = false, shown = false, child = false;
};

struct Computer {
  bool open = false;
  Library lib;
  std::vector<IndexedBitmap> pictures;  // compute1.pic: 0/1 row, 2..5 arrows, 6..11 the three buttons, 12/13 off
  std::array<ComputerRow, 15> rows{};
  int top = 0;           // +0xa: the first child shown
  int top_max = 0;       // +0xc
  int selected = 0;      // +0x34 (-1 none)
  int shown = -1;        // +0: the entry on the right
  int heading_lines = 0; // +0x30
  int text_offset = 0;   // +0x10: the first text line shown
  int visible = 16;      // +0x14: text lines that fit
  std::vector<std::string> heading, text;  // 0x56aa6
  std::optional<Font> font;  // with a language pack that has its own font: what the lines are measured with
  int pressed = -1;      // a button held: 0..3 the arrows, 4 BRIDGE, 5 ASTROGATION, 6 TACTICAL
  int pressed_until = 0;
  bool spoke = false;    // +0x350: the computer has greeted
  std::string target;    // a place picked for astrogation (+0x10 of an entry with flag 4)
  // the screen as the original leaves it: it redraws only parts, so pictures stamped outside them
  // (the rows' tabs, 0x5707d / 0x5515f) stay
  sprite::Canvas screen;
};

// 0x55723 up to the window loop: the hidden entries (bits set in the computer's state; the ship's
// systems below 100 hide others at random), the list at the root, the root shown.
bool open_computer(Computer& c, away::LoadedRoom& r, const std::vector<std::uint8_t>& db, const away::ComputerState& state);
// Draws the list, the entry and the buttons over compupnl.ast (fonts: font2 blue, font3 white).
void draw_computer(sprite::Canvas& canvas, Computer& c, const Font& blue, const Font& white, int clock);
// A press. Returns 0 nothing, 1 BRIDGE, 2 ASTROGATION, 3 TACTICAL; `sound` names a click to play.
int computer_press(Computer& c, int x, int y, int clock, std::string& sound);

}  // namespace afu::bridge
