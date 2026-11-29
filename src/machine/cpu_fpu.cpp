// SPDX-License-Identifier: GPL-3.0-or-later
// x87 instructions (opcodes D8-DF). Exceptions are always treated as masked: a division
// by zero gives infinity, an invalid operation gives NaN, just like the game's setup.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "afu/machine/cpu.h"

namespace afu::machine {

namespace {
using Real = Fpu::Real;

// Integer store with the x87's "integer indefinite" for out-of-range values.
template <typename T>
T to_int(Real v) {
  constexpr Real lo = Real(std::numeric_limits<T>::min());
  constexpr Real hi = -lo;  // one past the maximum
  if (std::isnan(v) || v < lo || v >= hi) return std::numeric_limits<T>::min();
  return T(v);
}

Real arith(int op, Real a, Real b) {  // op: 0 add, 1 mul, 4 sub, 5 subr, 6 div, 7 divr
  switch (op) {
    case 0: return a + b;
    case 1: return a * b;
    case 4: return a - b;
    case 5: return b - a;
    case 6: return a / b;
    default: return b / a;
  }
}
}  // namespace

void Cpu::execute_fpu(uint8_t op) {
  ModRM m = decode_modrm();
  Fpu& f = fpu;
  const int sub = m.reg;

  if (!m.is_reg) {
    const uint32_t a = m.address;
    switch (op) {
      case 0xd8: case 0xdc: case 0xda: case 0xde: {  // arithmetic with a memory operand
        Real v;
        if (op == 0xd8) { float x; uint32_t bits = mem.read32(a); std::memcpy(&x, &bits, 4); v = x; }
        else if (op == 0xdc) { double x; uint64_t bits = mem.read64(a); std::memcpy(&x, &bits, 8); v = x; }
        else if (op == 0xda) v = Real(int32_t(mem.read32(a)));
        else v = Real(int16_t(mem.read16(a)));
        if (sub == 2 || sub == 3) { f.compare(f.st(0), v); if (sub == 3) f.pop(); }
        else f.st(0) = arith(sub, f.st(0), v);
        return;
      }
      case 0xd9:
        switch (sub) {
          case 0: { float x; uint32_t bits = mem.read32(a); std::memcpy(&x, &bits, 4); f.push(x); return; }
          case 2: case 3: {
            float x = float(f.st(0)); uint32_t bits; std::memcpy(&bits, &x, 4); mem.write32(a, bits);
            if (sub == 3) f.pop();
            return;
          }
          case 4: {  // FLDENV (32-bit layout)
            f.control = mem.read16(a); f.set_status_word(mem.read16(a + 4)); f.set_tag_word(mem.read16(a + 8));
            return;
          }
          case 5: f.control = mem.read16(a); return;  // FLDCW
          case 6:  // FNSTENV
            mem.write32(a, f.control | 0xffff0000u); mem.write32(a + 4, f.status_word() | 0xffff0000u);
            mem.write32(a + 8, f.tag_word() | 0xffff0000u);
            for (int i = 12; i < 28; i += 4) mem.write32(a + i, 0);
            return;
          case 7: mem.write16(a, f.control); return;  // FNSTCW
          default: break;
        }
        break;
      case 0xdb:
        switch (sub) {
          case 0: f.push(Real(int32_t(mem.read32(a)))); return;
          case 1: mem.write32(a, uint32_t(to_int<int32_t>(std::trunc(f.st(0))))); f.pop(); return;  // FISTTP
          case 2: case 3: mem.write32(a, uint32_t(to_int<int32_t>(f.round_int(f.st(0))))); if (sub == 3) f.pop(); return;
          case 5: { uint8_t b[10]; mem.read(a, b, 10); f.push(Fpu::from_ext(b)); return; }
          case 7: { uint8_t b[10]; Fpu::to_ext(f.st(0), b); mem.write(a, b, 10); f.pop(); return; }
          default: break;
        }
        break;
      case 0xdd:
        switch (sub) {
          case 0: { double x; uint64_t bits = mem.read64(a); std::memcpy(&x, &bits, 8); f.push(x); return; }
          case 1: mem.write64(a, uint64_t(to_int<int64_t>(std::trunc(f.st(0))))); f.pop(); return;
          case 2: case 3: {
            double x = f.st(0); uint64_t bits; std::memcpy(&bits, &x, 8); mem.write64(a, bits);
            if (sub == 3) f.pop();
            return;
          }
          case 4: {  // FRSTOR
            f.control = mem.read16(a); f.set_status_word(mem.read16(a + 4)); f.set_tag_word(mem.read16(a + 8));
            for (int i = 0; i < 8; ++i) { uint8_t b[10]; mem.read(a + 28 + 10 * i, b, 10); f.st(i) = Fpu::from_ext(b); }
            return;
          }
          case 6: {  // FNSAVE, then FNINIT
            mem.write32(a, f.control | 0xffff0000u); mem.write32(a + 4, f.status_word() | 0xffff0000u);
            mem.write32(a + 8, f.tag_word() | 0xffff0000u);
            for (int i = 12; i < 28; i += 4) mem.write32(a + i, 0);
            for (int i = 0; i < 8; ++i) { uint8_t b[10]; Fpu::to_ext(f.st(i), b); mem.write(a + 28 + 10 * i, b, 10); }
            f.reset();
            return;
          }
          case 7: mem.write16(a, f.status_word()); return;  // FNSTSW m16
          default: break;
        }
        break;
      case 0xdf:
        switch (sub) {
          case 0: f.push(Real(int16_t(mem.read16(a)))); return;
          case 1: mem.write16(a, uint16_t(to_int<int16_t>(std::trunc(f.st(0))))); f.pop(); return;
          case 2: case 3: mem.write16(a, uint16_t(to_int<int16_t>(f.round_int(f.st(0))))); if (sub == 3) f.pop(); return;
          case 5: f.push(Real(int64_t(mem.read64(a)))); return;
          case 7: mem.write64(a, uint64_t(to_int<int64_t>(f.round_int(f.st(0))))); f.pop(); return;
          default: break;
        }
        break;
    }
  } else {
    const int i = m.rm;
    switch (op) {
      case 0xd8:  // st0 = st0 op st(i)
        if (sub == 2 || sub == 3) { f.compare(f.st(0), f.st(i)); if (sub == 3) f.pop(); }
        else f.st(0) = arith(sub, f.st(0), f.st(i));
        return;
      case 0xdc:  // st(i) = st(i) op st0; note the sub/subr and div/divr swap of this form
        if (sub == 2 || sub == 3) { f.compare(f.st(0), f.st(i)); if (sub == 3) f.pop(); return; }
        f.st(i) = arith(sub < 4 ? sub : (sub ^ 1), f.st(i), f.st(0));
        return;
      case 0xde:  // same as DC, then pop
        if (sub == 3 && i == 1) { f.compare(f.st(0), f.st(1)); f.pop(); f.pop(); return; }  // FCOMPP
        if (sub == 2 || sub == 3) break;
        f.st(i) = arith(sub < 4 ? sub : (sub ^ 1), f.st(i), f.st(0));
        f.pop();
        return;
      case 0xd9:
        switch (sub) {
          case 0: { Real v = f.st(i); f.push(v); return; }
          case 1: { Real t = f.st(0); f.st(0) = f.st(i); f.st(i) = t; return; }
          case 2: return;  // FNOP
          case 3: f.st(i) = f.st(0); f.pop(); return;  // FSTP1: undocumented alias of FSTP ST(i), used after FPTAN
          case 4:
            switch (i) {
              case 0: f.st(0) = -f.st(0); return;
              case 1: f.st(0) = std::fabs(f.st(0)); return;
              case 4: f.compare(f.st(0), 0.0); return;
              case 5: {  // FXAM
                Real v = f.st(0);
                bool c0, c2, c3;
                if (f.is_empty(0)) { c3 = true; c2 = false; c0 = true; }
                else if (std::isnan(v)) { c3 = false; c2 = false; c0 = true; }
                else if (std::isinf(v)) { c3 = false; c2 = true; c0 = true; }
                else if (v == 0) { c3 = true; c2 = false; c0 = false; }
                else { c3 = false; c2 = true; c0 = false; }
                f.set_cc(c0, c2, c3);
                f.status = uint16_t((f.status & ~0x200) | (std::signbit(v) ? 0x200 : 0));
                return;
              }
              default: break;
            }
            break;
          case 5: {
            static const Real constants[7] = {1.0, 3.321928094887362347870, 1.442695040888963407360,
                                              3.141592653589793238463, 0.301029995663981195214,
                                              0.693147180559945309417, 0.0};
            if (i < 7) { f.push(constants[i]); return; }
            break;
          }
          case 6:
            switch (i) {
              case 0: f.st(0) = std::exp2(f.st(0)) - 1; return;                    // F2XM1
              case 1: f.st(1) = f.st(1) * std::log2(f.st(0)); f.pop(); return;      // FYL2X
              case 2: f.st(0) = std::tan(f.st(0)); f.push(1.0); f.set_cc(false, false, false); return;  // FPTAN
              case 3: f.st(1) = std::atan2(f.st(1), f.st(0)); f.pop(); return;      // FPATAN
              case 4: {                                                              // FXTRACT
                Real v = f.st(0);
                int e = 0;
                Real m2 = std::frexp(v, &e);
                f.st(0) = Real(e - 1);
                f.push(m2 * 2);
                return;
              }
              case 6: f.top = (f.top - 1) & 7; return;  // FDECSTP
              case 7: f.top = (f.top + 1) & 7; return;  // FINCSTP
              default: break;
            }
            break;
          case 7:
            switch (i) {
              case 0: {  // FPREM (one step is always enough for doubles here)
                Real a = f.st(0), b = f.st(1);
                Real q = std::trunc(a / b);
                f.st(0) = std::fmod(a, b);
                uint64_t qi = uint64_t(std::fabs(q));
                f.set_cc((qi >> 2) & 1, false, (qi >> 1) & 1);
                f.status = uint16_t((f.status & ~0x200) | ((qi & 1) ? 0x200 : 0));
                return;
              }
              case 1: f.st(1) = f.st(1) * std::log2(f.st(0) + 1); f.pop(); return;  // FYL2XP1
              case 2: f.st(0) = std::sqrt(f.st(0)); return;
              case 3: { Real v = f.st(0); f.st(0) = std::sin(v); f.push(std::cos(v)); f.set_cc(false, false, false); return; }
              case 4: f.st(0) = f.round_int(f.st(0)); return;
              case 5: f.st(0) = std::ldexp(f.st(0), int(std::trunc(f.st(1)))); return;  // FSCALE
              case 6: f.st(0) = std::sin(f.st(0)); f.set_cc(false, false, false); return;
              case 7: f.st(0) = std::cos(f.st(0)); f.set_cc(false, false, false); return;
              default: break;
            }
            break;
          default: break;
        }
        break;
      case 0xda:
        if (sub == 5 && i == 1) { f.compare(f.st(0), f.st(1)); f.pop(); f.pop(); return; }  // FUCOMPP
        break;
      case 0xdb:
        if (sub == 4 && i == 2) { f.status &= 0x7f00; return; }  // FNCLEX
        if (sub == 4 && i == 3) { f.reset(); return; }           // FNINIT
        break;
      case 0xdd:
        switch (sub) {
          case 1: { Real t = f.st(0); f.st(0) = f.st(i); f.st(i) = t; return; }  // FXCH4 (undocumented alias)
          case 0: f.empty |= uint8_t(1u << ((f.top + i) & 7)); return;  // FFREE
          case 2: f.st(i) = f.st(0); return;
          case 3: f.st(i) = f.st(0); f.pop(); return;
          case 4: f.compare(f.st(0), f.st(i)); return;
          case 5: f.compare(f.st(0), f.st(i)); f.pop(); return;
          default: break;
        }
        break;
      case 0xdf:
        if (sub == 4 && i == 0) { set_reg(EAX, 2, f.status_word()); return; }  // FNSTSW AX
        if (sub == 0) { f.empty |= uint8_t(1u << ((f.top + i) & 7)); f.pop(); return; }  // FFREEP
        if (sub == 1) { Real t = f.st(0); f.st(0) = f.st(i); f.st(i) = t; return; }     // FXCH7 (alias)
        if (sub == 2 || sub == 3) { f.st(i) = f.st(0); f.pop(); return; }               // FSTP8/9 (aliases)
        break;
    }
  }
  char buf[64];
  std::snprintf(buf, sizeof buf, "unsupported FPU instruction %02x /%d%s", op, sub, m.is_reg ? " (register)" : "");
  raise(buf);
}

}  // namespace afu::machine
