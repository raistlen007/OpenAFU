// SPDX-License-Identifier: GPL-3.0-or-later
// Loader for the game program STTNG.OVL: a DOS/4G "bound" executable, i.e. a DOS stub
// followed by a Linear Executable (LE). The loader copies the two objects (code and data)
// into guest memory at their preferred addresses plus a shift, and applies the fixups.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "afu/machine/memory.h"

namespace afu::dos {

struct LoadedProgram {
  struct Object { uint32_t base, size; bool code; };
  std::vector<Object> objects;
  uint32_t entry = 0;      // flat address of the program entry point
  uint32_t stack_top = 0;  // initial ESP
  uint32_t shift = 0;      // added to every preferred address
  size_t fixups = 0;
};

// Loads `file` (bytes of STTNG.OVL) into `mem`. Throws std::runtime_error on a bad file.
// `shift` moves the whole program (the original addresses overlap the VGA window).
LoadedProgram load_le(const std::vector<uint8_t>& file, machine::Memory& mem, uint32_t shift);

}  // namespace afu::dos
