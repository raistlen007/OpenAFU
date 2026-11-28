// SPDX-License-Identifier: GPL-3.0-or-later
// Conversation files (w<world:3 hex>c<number:3 decimal>.bst), read by the routine at 0x9c05f (newobj/converse.cpp).
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "afu/records.h"

namespace afu {

struct ConvChange {            // original: 8-byte node {u16, u16, next}
  std::uint16_t a = 0, b = 0;
  bool operator==(const ConvChange&) const = default;
};

struct ConvText {              // original: 0x14-byte node {text, i32, i32, i16, next}
  std::string text;
  std::int32_t f04 = 0, f08 = 0;
  std::int16_t f0c = 0;
};

// One response (original: 0x44-byte structure). Field names carry the structure offset until the runner gives them meaning.
struct ConvResponse {
  std::int32_t id = 0;                         // +0x00
  std::string text;                            // +0x04
  std::int32_t f08 = 0, f0c = 0;               // +0x08, +0x0c (file +0x130, +0x134)
  std::uint16_t f10 = 0;                       // +0x10 (file +0x138)
  std::uint32_t who_can_say = 0;               // +0x14: bit per character id; all ones = anyone (id 0x10)
  std::int32_t f18 = 0, f1c = 0;               // +0x18, +0x1c (signed 16-bit in the file, +0x10a, +0x10c)
  std::array<std::vector<ConvChange>, 4> changes;  // +0x20..+0x2c (records 0x1130..0x1133), newest first as in the original lists
  std::vector<ResultBlock> results;            // +0x30 (record 0x1135)
  std::int32_t f34 = 0, f38 = 0;               // +0x34 (file +0x122), +0x38 (signed 16-bit, file +0x126)
  std::vector<ConvText> texts;                 // +0x3c (records 0x1134), in file order
};

struct ConvSituation {         // original: 0xc-byte entry {i16 count, i16 pool offset, state bytes, response list}
  std::int16_t state_count = 0;
  std::int16_t pool_offset = 0;                // set when the conversation is put away (0x9c9fd)
  bool has_states = false;                     // the original's state pointer is non-null
  std::vector<std::uint8_t> states;            // one byte per response id
  std::vector<ConvResponse> responses;         // newest first, as in the original list
};

struct Conversation {
  std::int8_t world = 0, number = 0;           // +0, +1: select the file
  std::vector<ConvSituation> situations;       // +2 count, +8 array
};

// The file name the original builds for a conversation.
std::string conversation_file_name(std::int8_t world, std::int8_t number);

// Port of 0x9c05f: adds the file's responses to `conv`. `initial` (the original's second argument) also stores each
// response's starting state byte; a reload leaves the states alone. Returns false where the original reports a fatal
// error ("Unknown record", "Confused ...") or would read outside the file or through a null pointer.
bool load_conversation(Conversation& conv, std::span<const std::uint8_t> file, bool initial);

}  // namespace afu
