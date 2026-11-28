// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace afu {

// Returns the bytes of a game file by name (case-insensitive lookup is the caller's business).
using FileLoader = std::function<std::optional<std::vector<std::uint8_t>>(const std::string& name)>;

// One entry of a world's screen list (engine routine 0xa0da4). Field names carry the offset of
// the field in the original in-memory structure until the meaning of each is known.
struct ScreenEntry {
  std::int32_t id = 0;          // +0x00: screen number from w_XXscrn.bst
  std::int32_t object_count = 0;  // +0x04: number of w<world><screen>obj.bst records
  std::uint16_t f08 = 0;        // +0x08: w_XXstrt.bst record +6
  std::int32_t f0c = 0;         // +0x0c: strt +8
  std::uint8_t f10 = 0;         // +0x10: strt +0xc
  std::int32_t f14 = 0;         // +0x14: strt +0xd
  std::int32_t f18 = 0;         // +0x18: strt +0x11
  std::int32_t f1c = 0;         // +0x1c: strt +0x15 (signed 16 bit)
  std::int32_t f20 = 0;         // +0x20: strt +0x17 (signed 16 bit)
  std::uint16_t f24 = 0;        // +0x24: strt +0
  std::uint16_t f26 = 0;        // +0x26: strt +2
  std::uint8_t f28 = 0;         // +0x28: strt +4
  std::uint8_t f29 = 0;         // +0x29: strt +5
  std::uint8_t f2a = 0;         // +0x2a: strt +0x19
  std::vector<std::int32_t> objects;  // +0x2c..: object ids (obj.bst record +2), in file order
};

struct ScreenList {
  std::vector<ScreenEntry> screens;  // in file order (the original appends to a linked list)
  // Worlds 1-9 also load these two files (empty for other worlds). `entrance` is the raw
  // sl%03d.scr: the original rewrites its offset table into pointers in place; here the offsets
  // stay as stored.
  std::vector<std::uint8_t> entrance;
  std::vector<std::uint8_t> advice;  // w%03da000.dat
};

// Port of 0xa0da4. Returns nullopt (with a reason in *error) where the original would call its
// fatal-error routine (a file is missing), would hang (a record id of -1 in w_XXscrn.bst or
// w<world><screen>obj.bst never advances the original's loop), or would read outside the file
// (a truncated record or a start-table index past the end of w_XXstrt.bst).
std::optional<ScreenList> load_screen_list(int world, const FileLoader& load, std::string* error = nullptr);

}  // namespace afu
