// Runtime object: the original 0x108-byte structure plus the lists the original hangs off it by pointer.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "afu/records.h"

namespace afu::script {

struct Entry {                      // one "use/get/look/timer" entry (original: 0x18-byte structure)
  std::optional<RecordImage> condition;
  std::vector<Result> results;
  std::int32_t order = 0;           // original field at +0x0c
};

struct Object {
  RecordImage m = RecordImage(0x108, 0);          // original layout; pointer fields hold opaque handles
  std::array<std::vector<Entry>, 4> lists;        // use, get, look, timer (original +0xd8..+0xe4)
  // Original: pointer at +0x44 to a 0x28-byte structure (see docs/formats/phaser-data.md); byte 7 is the stun
  // threshold, byte 9 the damage taken so far. Its three list pointers (+0x10 stun, +0x14 gtp, +0x18 kill) are
  // held in phaser_lists; an empty list is the original's null pointer.
  std::optional<std::array<std::uint8_t, 0x28>> phaser;
  std::array<std::vector<Entry>, 3> phaser_lists;
};

}  // namespace afu::script
