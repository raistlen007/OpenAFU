// SPDX-License-Identifier: GPL-3.0-or-later
// x87 floating point unit state. Values are kept as host doubles (53-bit mantissa);
// the real chip uses 80 bits internally. If that ever shows up as a visible difference,
// only this file and fpu.cpp need to change.
#pragma once

#include <cstdint>

namespace afu::machine {

class Fpu {
 public:
  using Real = double;

  Real st_regs[8] = {};
  uint16_t control = 0x037f;  // all exceptions masked, 64-bit precision, round to nearest
  uint16_t status = 0;        // C0..C3 and other bits; TOP is kept separately
  uint8_t empty = 0xff;       // bit i set: physical register i is empty
  int top = 0;

  void reset() { control = 0x037f; status = 0; empty = 0xff; top = 0; }

  Real& st(int i) { return st_regs[(top + i) & 7]; }
  bool is_empty(int i) const { return (empty >> ((top + i) & 7)) & 1; }
  void push(Real v) { top = (top - 1) & 7; st_regs[top] = v; empty &= uint8_t(~(1u << top)); }
  Real pop() { Real v = st_regs[top]; empty |= uint8_t(1u << top); top = (top + 1) & 7; return v; }

  // Status word as FNSTSW stores it (TOP in bits 11-13).
  uint16_t status_word() const { return uint16_t((status & ~0x3800) | (top << 11)); }
  void set_status_word(uint16_t w) { status = w & ~0x3800; top = (w >> 11) & 7; }
  // Tag word: 11 for empty, 00 otherwise (valid/zero/special are not told apart here).
  uint16_t tag_word() const;
  void set_tag_word(uint16_t w);

  // Condition codes C0 (bit 8), C1 (9), C2 (10), C3 (14).
  void set_cc(bool c0, bool c2, bool c3) {
    status = uint16_t((status & ~0x4700) | (c0 ? 0x100 : 0) | (c2 ? 0x400 : 0) | (c3 ? 0x4000 : 0));
  }
  void compare(Real a, Real b);  // sets C0/C2/C3 like FCOM

  // Round to an integer using the rounding mode in the control word.
  Real round_int(Real v) const;

  // 80-bit extended format conversion (memory form of FLD/FSTP m80, FSAVE).
  static Real from_ext(const uint8_t bytes[10]);
  static void to_ext(Real v, uint8_t bytes[10]);
};

}  // namespace afu::machine
