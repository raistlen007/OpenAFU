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
};

}  // namespace afu::script
