// SPDX-License-Identifier: GPL-3.0-or-later
// Moving the game to native code one function at a time, with the original as the judge.
//
// A native function stands in for one function of the original program (by its address). Each
// one is in one of three modes:
//   - off:     the original runs, the native one is not used;
//   - shadow:  the original runs and the game uses its result; at the return, the native function
//              runs on memory as it was at the call (its writes go to a scratch area) and the two
//              are compared: the return value, and every byte the original changed outside its own
//              stack frame against every byte the native one wrote. Calls during which the game
//              touched the outside world (DOS, ports, interrupts) are skipped, not compared;
//   - replace: the native function runs instead of the original.
// Counts and the first differences go to the log; report() sums them up.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "afu/dos/dos_machine.h"

namespace afu::dos {

// Guest memory as native code sees it.
class Guest {
 public:
  virtual ~Guest() = default;
  virtual uint8_t r8(uint32_t a) = 0;
  virtual void w8(uint32_t a, uint8_t v) = 0;
  uint16_t r16(uint32_t a) { return uint16_t(r8(a) | r8(a + 1) << 8); }
  uint32_t r32(uint32_t a) { return uint32_t(r16(a)) | uint32_t(r16(a + 2)) << 16; }
  void w16(uint32_t a, uint16_t v) { w8(a, uint8_t(v)); w8(a + 1, uint8_t(v >> 8)); }
  void w32(uint32_t a, uint32_t v) { w16(a, uint16_t(v)); w16(a + 2, uint16_t(v >> 16)); }
};

// Thrown by a native function for a case it does not handle (the original then decides).
struct NotHandled {
  std::string why;
};

// One call: its arguments and memory.
struct NativeCall {
  Guest& mem;
  uint32_t esp = 0;               // at the call: [esp] is the return address
  uint32_t eax = 0, edx = 0, ebx = 0, ecx = 0;  // registers at the call (Watcom register calls)
  uint32_t shift = 0;             // where the program is loaded: original address + shift = guest address
  uint32_t arg(int i) { return mem.r32(esp + 4 + 4 * uint32_t(i)); }  // stack argument i (cdecl)
  uint32_t at(uint32_t original) const { return original + shift; }    // guest address of a program address
};

// Returns EAX, and EDX in the upper half for functions that return EDX:EAX.
using NativeFn = std::function<uint64_t(NativeCall&)>;

// How a function is called, so that the comparison knows what belongs to the caller.
struct Signature {
  enum class Returns { Nothing, Eax, EdxEax };
  int stack_args = 0;            // dword arguments on the stack (the function may change these slots)
  Returns returns = Returns::Eax;
  bool callee_pops = false;      // the function removes its stack arguments (else the caller: cdecl)
};

class Shadow {
 public:
  enum class Mode { Off, Shadow, Replace };
  struct Stats {
    uint64_t calls = 0, same = 0, different = 0, outside = 0, nested = 0, not_handled = 0, replaced = 0, abandoned = 0;
  };

  explicit Shadow(DosMachine& machine) : m_(machine) {}
  // Where messages go (first differences per function, ...).
  void set_log(std::function<void(const std::string&)> log) { log_ = std::move(log); }

  // Register a native stand-in for the original function at `original` (program address).
  void add(uint32_t original, std::string name, Signature sig, NativeFn fn, Mode mode);
  // Call regularly (each frame): gives up a comparison whose call has not returned within 2 s of
  // game time (the game shut down inside it, a long loop of its own, ...).
  void tick();
  // After loading a machine state: forget a comparison in progress.
  void reset();
  // One line per function with calls: counts.
  std::string report() const;
  const std::map<uint32_t, Stats>& stats() const;

 private:
  struct Entry {
    std::string name;
    Signature sig;
    NativeFn fn;
    Mode mode = Mode::Off;
    Stats stats;
    int logged = 0;
  };
  void on_entry(uint32_t original);
  void on_return(uint32_t original);

  DosMachine& m_;
  std::function<void(const std::string&)> log_;
  std::map<uint32_t, Entry> entries_;
  mutable std::map<uint32_t, Stats> stats_view_;
  // The call being compared (one at a time; calls inside it are counted as nested).
  bool active_ = false;
  uint32_t active_fn_ = 0, entry_esp_ = 0;
  uint32_t entry_regs_[4] = {};
  uint64_t entry_outside_ = 0;
  double entry_ms_ = 0;
  machine::Memory::Journal journal_;
};

// The native functions written so far (see natives.cpp), each in the mode chosen for it by name in
// `modes` ("name" -> mode; "*" for all others; none: off).
void add_natives(Shadow& shadow, const std::map<std::string, Shadow::Mode>& modes);

}  // namespace afu::dos
