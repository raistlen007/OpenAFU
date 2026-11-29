// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/machine/fpu.h"

#include <cmath>
#include <cstring>

namespace afu::machine {

uint16_t Fpu::tag_word() const {
  uint16_t w = 0;
  for (int i = 0; i < 8; ++i) {
    if ((empty >> i) & 1) w |= uint16_t(3u << (2 * i));
  }
  return w;
}

void Fpu::set_tag_word(uint16_t w) {
  empty = 0;
  for (int i = 0; i < 8; ++i) {
    if (((w >> (2 * i)) & 3) == 3) empty |= uint8_t(1u << i);
  }
}

void Fpu::compare(Real a, Real b) {
  if (std::isnan(a) || std::isnan(b)) set_cc(true, true, true);
  else if (a > b) set_cc(false, false, false);
  else if (a < b) set_cc(true, false, false);
  else set_cc(false, false, true);
}

Fpu::Real Fpu::round_int(Real v) const {
  switch ((control >> 10) & 3) {
    case 0: return std::nearbyint(v);  // host default is round-to-nearest-even
    case 1: return std::floor(v);
    case 2: return std::ceil(v);
    default: return std::trunc(v);
  }
}

Fpu::Real Fpu::from_ext(const uint8_t b[10]) {
  uint64_t mant;
  std::memcpy(&mant, b, 8);
  int exp = (b[8] | (b[9] << 8)) & 0x7fff;
  bool neg = (b[9] & 0x80) != 0;
  Real v;
  if (exp == 0 && mant == 0) v = 0.0;
  else if (exp == 0x7fff) v = (mant << 1) ? NAN : INFINITY;
  else v = std::ldexp(Real(mant), exp - 16383 - 63);
  return neg ? -v : v;
}

void Fpu::to_ext(Real v, uint8_t b[10]) {
  uint64_t mant = 0;
  int exp = 0;
  bool neg = std::signbit(v);
  if (std::isnan(v)) { exp = 0x7fff; mant = 0xc000000000000000ull; }
  else if (std::isinf(v)) { exp = 0x7fff; mant = 0x8000000000000000ull; }
  else if (v != 0.0) {
    int e;
    Real f = std::frexp(std::fabs(v), &e);  // f in [0.5, 1)
    mant = uint64_t(std::ldexp(f, 64));
    exp = e - 1 + 16383;
  }
  std::memcpy(b, &mant, 8);
  uint16_t se = uint16_t(exp | (neg ? 0x8000 : 0));
  b[8] = uint8_t(se);
  b[9] = uint8_t(se >> 8);
}

}  // namespace afu::machine
