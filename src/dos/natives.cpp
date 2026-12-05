// SPDX-License-Identifier: GPL-3.0-or-later
// Native versions of functions of the original program (English 1.01a addresses), checked
// against the original by Shadow. Each one says which original routine it stands for and how it
// was understood (decompile + disassembly).
#include <cstdint>
#include <string>

#include "afu/dos/natives_script.h"
#include "afu/dos/shadow.h"

namespace afu::dos {

namespace {

// ---------------------------------------------------------------- Watcom C runtime

// rand (0xb1b57): the state lives at 0x1687f4 (0xb1b51 returns its guest address 0x81587f4).
uint64_t native_rand(NativeCall& c) {
  const uint32_t at = c.at(0x1687f4);
  const uint32_t state = c.mem.r32(at) * 0x41c64e6du + 0x3039u;
  c.mem.w32(at, state);
  return (state >> 16) & 0x7fff;
}

// toupper for ASCII letters only (0xb2de9), on an int.
int32_t upper(int32_t ch) { return ch >= 'a' && ch <= 'z' ? ch - 0x20 : ch; }

// stricmp (0xb2e10): ASCII letters compared as lower case; returns the difference of the first
// bytes that differ (as the original: low byte of the first minus low byte of the second).
int32_t stricmp_guest(Guest& m, uint32_t a, uint32_t b) {
  for (;;) {
    uint8_t x = m.r8(a), y = m.r8(b);
    if (x >= 'A' && x <= 'Z') x = uint8_t(x + 0x20);
    if (y >= 'A' && y <= 'Z') y = uint8_t(y + 0x20);
    if (x != y || y == 0) return int32_t(x) - int32_t(y);
    ++a;
    ++b;
  }
}

// ---------------------------------------------------------------- lib/util.cpp

// Random(n) (0x281dd): ((rand() & 0xff) * n + 0x80) >> 8. The original stops the game if that is
// larger than n (cannot happen for sensible n); left to the original.
uint64_t native_random(NativeCall& c) {
  const uint32_t n = c.arg(0);
  const uint32_t v = ((uint32_t(native_rand(c)) & 0xff) * n + 0x80) >> 8;
  if (v > n) throw NotHandled{"Random: result above n"};
  return v;
}

// ---------------------------------------------------------------- lib/dounzip.cpp

// The zip directory hash (0x15f48): sum of toupper(signed char) x position (from 1), low 24 bits,
// modulo 0x1000.
uint32_t zip_hash(Guest& m, uint32_t name) {
  int32_t sum = 0;
  for (int32_t i = 1;; ++i) {
    const int8_t ch = int8_t(m.r8(name + uint32_t(i - 1)));
    if (!ch) break;
    sum += upper(ch) * i;
  }
  return uint32_t((sum & 0xffffff) % 0x1000);
}

// ZipFind(table, name) (0x15f90): the bucket list at table + 4 x hash; entries start with their
// name, the next entry is at +0x1c. Returns the entry or 0.
uint64_t native_zip_find(NativeCall& c) {
  const uint32_t table = c.arg(0), name = c.arg(1);
  uint32_t link = table + 4 * zip_hash(c.mem, name);
  while (c.mem.r32(link) != 0) {
    const uint32_t entry = c.mem.r32(link);
    if (stricmp_guest(c.mem, entry, name) == 0) return entry;
    link = entry + 0x1c;
  }
  return 0;
}

struct Known {
  uint32_t address;
  const char* name;
  Signature sig;
  NativeFn fn;
};

const Known kNatives[] = {
    {0xb1b57, "rand", {0, Signature::Returns::Eax, false}, native_rand},
    {0x281dd, "Random", {1, Signature::Returns::Eax, false}, native_random},
    {0x15f90, "ZipFind", {2, Signature::Returns::Eax, false}, native_zip_find},
    {0xa5939, "EvaluateCondition", {2, Signature::Returns::Eax, false}, native_evaluate_condition},
    {0xa49bb, "ExecBeamDown", {2, Signature::Returns::Eax, false}, native_exec_beam_down},
    {0xa4a86, "ExecTrigger", {2, Signature::Returns::Eax, false}, native_exec_trigger},
    {0xa5047, "ExecPlanet", {2, Signature::Returns::Eax, false}, native_exec_planet},
    {0xa50a6, "ExecEncounter", {0, Signature::Returns::Eax, false}, native_exec_encounter},
};

}  // namespace

void add_natives(Shadow& shadow, const std::map<std::string, Shadow::Mode>& modes) {
  for (const Known& k : kNatives) {
    auto it = modes.find(k.name);
    if (it == modes.end()) it = modes.find("*");
    shadow.add(k.address, k.name, k.sig, k.fn, it == modes.end() ? Shadow::Mode::Off : it->second);
  }
}

}  // namespace afu::dos
