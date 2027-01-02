// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/tactics.h"

#include <cmath>
#include <cstring>
#include <utility>

#include "afu/space/ai.h"
#include "afu/space/camera.h"
#include "afu/space/gfx.h"
#include "afu/space/menu.h"
#include "afu/space/math3d.h"
#include "afu/space/flight.h"
#include "afu/space/fx.h"
#include "afu/space/lists.h"
#include "afu/space/scanner.h"
#include "afu/space/weapons.h"
#include "afu/space/stars.h"

namespace afu::space {

namespace {

bool debug_on(Mem& m) { return m.r32(m.g(0x210d90)) != 0; }
std::uint32_t turn_ship(Mem& m) { return m.r32(m.g(0x210d9c)); }

// A float of a script record as the debug print passes it (a double: two dwords).
std::uint64_t double_bits(float f) {
  const double d = f;
  std::uint64_t b;
  std::memcpy(&b, &d, 8);
  return b;
}
// fldz; fcompp; jne: zero or unordered.
bool zero_or_nan(float f) { return f == 0.0f || std::isnan(f); }
float flip_sign(float f) {
  std::uint32_t b;
  std::memcpy(&b, &f, 4);
  b ^= 0x80000000u;
  std::memcpy(&f, &b, 4);
  return f;
}

// MonoPrint(format, a 0xf8-byte record by value): the debug print of 0x7f2b1 / 0x7fcda.
template <std::size_t... I>
void print_record(Fallback& fb, std::uint32_t format, const std::uint32_t* d, std::index_sequence<I...>) {
  fb.call(0x27eac, {format, d[I]...});
}
void print_record(Mem& m, Fallback& fb, std::uint32_t format, std::uint32_t record) {
  std::uint32_t d[0x3e];
  for (std::uint32_t i = 0; i < 0x3e; ++i) d[i] = m.r32(record + 4 * i);
  print_record(fb, format, d, std::make_index_sequence<0x3e>{});
}

// The subject of a script number (+4 of the record, its sign negating it): 0 the record's own
// value, 0x19 the ship, 0x18 / 0x1a its target; the returned base is the ship's or target's
// address plus `field` (0 for the record's own value, or when the subject is unknown).
std::uint32_t subject_base(Mem& m, std::uint32_t subject, std::uint32_t field, bool& own, bool& known) {
  own = false;
  known = true;
  if (subject == 0) {
    own = true;
    return 0;
  }
  if (subject == 0x18 || subject == 0x1a) return m.r32(m.g(0x210da0)) + field;
  if (subject == 0x19) return turn_ship(m) + field;
  known = false;
  return 0;
}
// The subject is the ship's target and it has none: every enemy gone, or none picked yet. The original
// then read the first bytes of the computer's memory as if a ship were there. Here commands do nothing
// and conditions are not met.
bool no_target(Mem& m, std::uint32_t subject) { return (subject == 0x18 || subject == 0x1a) && m.r32(m.g(0x210da0)) == 0; }
std::uint32_t magnitude(std::uint32_t v) { return std::int32_t(v) > 0 ? v : std::uint32_t(-std::int32_t(v)); }

// 0x7ea1b (position +0x12c, prints 0xfa476..) and 0x7ec6f (the point to go to +0x1b8, prints
// 0xfa529..): a coordinate set or changed by a number, the record's or the ship's / target's.
void vector_command(Mem& m, Fallback& fb, std::uint32_t a, bool waypoint) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  if (debug_on(m)) {
    print({m.g(waypoint ? 0xfa529 : 0xfa476)});
    print({m.g(waypoint ? 0xfa53a : 0xfa48c), m.r32(a + 0xc)});
    print({m.g(waypoint ? 0xfa552 : 0xfa4a4), m.r32(a)});
    const std::uint64_t b = double_bits(m.rf(a + 8));
    print({m.g(waypoint ? 0xfa565 : 0xfa4b7), std::uint32_t(b), std::uint32_t(b >> 32)});
  }
  const std::uint32_t ship = turn_ship(m);
  if (no_target(m, magnitude(m.r32(a + 4)))) {
    if (waypoint) m.w8(ship + 0x1c4, 0);  // nowhere to go, as with a target that is cloaked
    return;
  }
  if (waypoint) m.w8(ship + 0x1c4, 1);
  const std::uint32_t base = ship + (waypoint ? 0x1b8 : 0x12c);
  const bool negative = std::int32_t(m.r32(a + 4)) < 0;
  float v = 0.0f;
  std::uint32_t src = 0;
  bool own, known;
  const std::uint32_t u = magnitude(m.r32(a + 4));
  src = subject_base(m, u, 0x12c, own, known);
  if (own) {
    v = m.rf(a + 8);
  } else if (!known) {
    print({m.g(waypoint ? 0xfa578 : 0xfa4ca), m.r32(a + 4)});
  } else if (waypoint && u != 0x19 && heavy_impact(m, m.r32(m.g(0x210da0)))) {  // 0x8ac6f
    m.w8(ship + 0x1c4, 0);
    return;
  }
  std::uint32_t dest = 0;
  const std::uint32_t axis = m.r32(a);
  if (axis >= 1 && axis <= 3) {
    if (zero_or_nan(v)) v = m.rf(src + 4 * (axis - 1));
    dest = base + 4 * (axis - 1);
  }
  if (negative) v = flip_sign(v);
  switch (m.r32(a + 0xc)) {
    case 10: m.wf(dest, v); break;
    case 11: m.wf(dest, float(double(m.rf(dest)) + double(v))); break;
    case 12: m.wf(dest, float(double(m.rf(dest)) - double(v))); break;
    case 13: m.wf(dest, float(double(m.rf(dest)) * double(v))); break;
    case 14: m.wf(dest, float(double(m.rf(dest)) / double(v))); break;
    default: print({m.g(waypoint ? 0xfa5ab : 0xfa4fc)});
  }
  if (!waypoint) return;
  // 0x7ef26: is the point inside some ship (distance < its size +0x2c times [0xfa5d8])?
  bool inside = false;
  const std::uint32_t list = m.r32(m.g(0x211380));
  for (std::uint32_t i = 0; i < m.r32(list); ++i) {
    const std::uint32_t s = m.r32(list + 0x10 + 4 * i);
    const float r = float(double(m.rf(s + 0x2c)) * double(m.rf(m.g(0xfa5d8))));
    float p[3], q[3];
    for (int k = 0; k < 3; ++k) {
      p[k] = m.rf(s + 0x12c + 4 * k);
      q[k] = m.rf(base + 4 * k);
    }
    if (!(distance(p, q) >= r)) {
      inside = true;
      break;
    }
  }
  if (!inside) push_camera_request(m, fb, ship, 4, std::int32_t(m.r32(ship + 0xc8) | 0x2000));  // 0x8f45c
}

// 0x7efc6: a turn rate (+0x160 x/y/z, whole numbers -100..100) set or changed.
void turn_command(Mem& m, Fallback& fb, std::uint32_t a) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  if (debug_on(m)) {
    print({m.g(0xfa5dc)});
    print({m.g(0xfa5f5), m.r32(a)});
    print({m.g(0xfa60d), m.r32(a + 8)});
    print({m.g(0xfa625), m.r32(a + 4)});
    print({m.g(0xfa63d), m.r32(a + 0xc)});
  }
  if (no_target(m, magnitude(m.r32(a + 8)))) return;
  const std::uint32_t base = turn_ship(m) + 0x160;
  const bool negative = std::int32_t(m.r32(a + 8)) < 0;
  std::int32_t v = 0;
  bool own, known;
  const std::uint32_t src = subject_base(m, magnitude(m.r32(a + 8)), 0x150, own, known);
  if (own) v = std::int32_t(m.r32(a + 0xc));
  else if (!known) print({m.g(0xfa655)});
  std::int32_t cur = 0;
  std::uint32_t out = 0;
  const std::uint32_t axis = m.r32(a + 4);
  if (axis >= 0xb && axis <= 0xd) {
    const std::uint32_t k = 4 * (axis - 0xb);
    if (v == 0) v = std::int32_t(m.r32(src + k));
    cur = truncate_to_int(double(m.rf(base + k)));  // 0xb6dca, fistp
    out = base + k;
  } else {
    print({m.g(0xfa685)});
  }
  if (negative) v = -v;
  switch (m.r32(a)) {
    case 10: cur = v; break;
    case 11: cur += v; break;
    case 12: cur -= v; break;
    case 13: cur *= v; break;
    case 14: if (v != 0) cur /= v; break;  // the original faults on 0
    case 15: cur >>= (v & 31); break;
    case 16: cur = std::int32_t(std::uint32_t(cur) << (v & 31)); break;
    default: print({m.g(0xfa6b2)});
  }
  cur = cur > -100 ? cur : -100;
  cur = cur < 100 ? cur : 100;
  m.wf(out, float(cur));
}

// The engineering system a record names (+0 index, +4: 0 its +0x60, 1 its +0x34): 0x7f2b1 sets
// it, 0x7fcda compares it. `stale` is the original's uninitialised local for an unknown field.
std::uint32_t system_field(Mem& m, Fallback& fb, std::uint32_t a, std::uint32_t base, std::uint32_t unknown_text, std::uint32_t stale) {
  switch (m.r32(a + 4)) {
    case 0: return m.r32(a) * 0x9c + base + 0x60;
    case 1: return m.r32(a) * 0x9c + base + 0x34;
    default:
      fb.call(0x27eac, {m.g(unknown_text)});
      return stale;
  }
}

void system_command(Mem& m, Fallback& fb, std::uint32_t a, std::uint32_t esp) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  if (debug_on(m)) {
    print({m.g(0xfa6e5)});
    print({m.g(0xfa6f9), m.r32(a)});
    print_record(m, fb, m.g(0xfa710), m.r32(esp - 0x14) + m.r32(a + 4) * 0xf8);  // its -4 not yet set
    print({m.g(0xfa727), m.g(0x165fa4) + m.r32(a + 0xc) * 0x18});
    print({m.g(0xfa73e), m.r32(a + 8)});
  }
  const std::uint32_t sys = m.r32(turn_ship(m) + 0x564);
  if (sys == 0) {
    print({m.g(0xfa755)});
    return;
  }
  const std::uint32_t base = m.r32(sys + 0x20);
  if (std::int32_t(m.r32(a)) > std::int32_t(m.r32(sys + 0x24)) || std::int32_t(m.r32(a)) < 0) {
    print({m.g(0xfa78a)});
    return;
  }
  const std::uint32_t f = system_field(m, fb, a, base, 0xfa7be, m.r32(esp - 0x18));
  const std::int32_t v = std::int32_t(m.r32(a + 8));
  const std::int32_t cur = std::int32_t(m.r32(f));
  switch (m.r32(a + 0xc)) {
    case 10: m.w32(f, std::uint32_t(v)); break;
    case 11: m.w32(f, std::uint32_t(cur + v)); break;
    case 12: m.w32(f, std::uint32_t(cur - v)); break;
    case 13: m.w32(f, std::uint32_t(cur * v)); break;
    case 14: if (v != 0) m.w32(f, std::uint32_t(cur / v)); break;  // the original faults on 0
    default: print({m.g(0xfa7e4)});
  }
}

std::uint8_t system_condition(Mem& m, Fallback& fb, std::uint32_t a, std::uint32_t esp) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  if (debug_on(m)) {
    print({m.g(0xfab85)});
    print({m.g(0xfab9a), m.r32(a)});
    print_record(m, fb, m.g(0xfabb1), m.r32(esp - 0x20) + m.r32(a + 4) * 0xf8);  // its -0x10 not yet set
    print({m.g(0xfabc8), m.g(0x165fa4) + m.r32(a + 0xc) * 0x18});
    print({m.g(0xfabdf), m.r32(a + 8)});
  }
  if (m.r32(turn_ship(m) + 0x564) == 0) print({m.g(0xfabf6)});
  const std::uint32_t sys = m.r32(turn_ship(m) + 0x564);
  const std::uint32_t base = m.r32(sys + 0x20);
  if (std::int32_t(m.r32(a)) > std::int32_t(m.r32(sys + 0x24))) print({m.g(0xfac2b)});
  const std::uint32_t f = system_field(m, fb, a, base, 0xfac5f, m.r32(esp - 0x18));
  const std::int32_t cur = std::int32_t(m.r32(f)), v = std::int32_t(m.r32(a + 8));
  switch (m.r32(a + 0xc)) {
    case 1: return cur > v;
    case 2: return cur >= v;
    case 3: return cur == v;
    case 4: return cur < v;
    case 5: return cur <= v;
    case 6: return cur != v;
    default: print({m.g(0xfac85)}); return 0;
  }
}

// 0x7ff9c: the ship's position coordinate (+0x12c) against a number.
std::uint8_t position_condition(Mem& m, Fallback& fb, std::uint32_t a) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  if (debug_on(m)) {
    print({m.g(0xfacb3)});
    print({m.g(0xfacca), m.g(0x165fa4) + m.r32(a + 0xc) * 0x18});
    print({m.g(0xfacdd), m.r32(a + 4)});
    print({m.g(0xfacf0), m.r32(a)});
    const std::uint64_t b = double_bits(m.rf(a + 8));
    print({m.g(0xfad03), std::uint32_t(b), std::uint32_t(b >> 32)});
  }
  if (no_target(m, magnitude(m.r32(a + 4)))) return 0;
  const std::uint32_t base = turn_ship(m) + 0x12c;
  const bool negative = std::int32_t(m.r32(a + 4)) < 0;
  float v = 0.0f;
  bool own, known;
  const std::uint32_t src = subject_base(m, magnitude(m.r32(a + 4)), 0x12c, own, known);
  if (own) v = m.rf(a + 8);
  else if (!known) print({m.g(0xfad16), m.r32(a + 4)});
  std::uint32_t dest = 0;
  const std::uint32_t axis = m.r32(a);
  if (axis >= 1 && axis <= 3) {
    if (zero_or_nan(v)) v = m.rf(src + 4 * (axis - 1));
    dest = base + 4 * (axis - 1);
  }
  if (negative) v = flip_sign(v);
  const float f = m.rf(dest);
  switch (m.r32(a + 0xc)) {
    case 1: return f > v;
    case 2: return f >= v;
    case 3: return f == v || std::isnan(f) || std::isnan(v);
    case 4: return !(f >= v);
    case 5: return !(f > v);
    case 6: return f < v || f > v;
    default: print({m.g(0xfad48)}); return 0;
  }
}

// 0x80700: the ship's turn rate (+0x150, compared as whole dwords) against a number.
std::uint8_t turn_condition(Mem& m, Fallback& fb, std::uint32_t a) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  if (debug_on(m)) {
    print({m.g(0xfae1e)});
    print({m.g(0xfae38), m.r32(a + 8)});
    print({m.g(0xfae4b), m.r32(a + 4)});
    print({m.g(0xfae5e), m.r32(a + 0xc)});
  }
  if (no_target(m, magnitude(m.r32(a + 8)))) return 0;
  const std::uint32_t base = turn_ship(m) + 0x150;
  const bool negative = std::int32_t(m.r32(a + 8)) < 0;
  std::int32_t v = 0;
  bool own, known;
  const std::uint32_t src = subject_base(m, magnitude(m.r32(a + 8)), 0x150, own, known);
  if (own) v = std::int32_t(m.r32(a + 0xc));
  else if (!known) print({m.g(0xfae71)});
  std::uint32_t dest = 0;
  const std::uint32_t axis = m.r32(a + 4);
  if (axis >= 0xb && axis <= 0xd) {
    const std::uint32_t k = 4 * (axis - 0xb);
    if (v == 0) v = std::int32_t(m.r32(src + k));
    dest = base + k;
  } else {
    print({m.g(0xfaea1)});
  }
  if (negative) v = -v;
  const std::int32_t cur = std::int32_t(m.r32(dest));
  switch (m.r32(a)) {
    case 1: return cur > v;
    case 2: return cur >= v;
    case 3: return cur == v;
    case 4: return cur < v;
    case 5: return cur <= v;
    default: print({m.g(0xfaece)}); return 0;
  }
}

// 0x809d1: a speed (the record's, the ship's or its target's, whole) against the ship's (+0x190).
std::uint8_t speed_condition(Mem& m, Fallback& fb, std::uint32_t a, std::uint32_t esp) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  if (debug_on(m)) {
    print({m.g(0xfaf1b)});
    print({m.g(0xfaf2f), m.g(0x165fa4) + m.r32(a + 8) * 0x18, m.r32(a)});
  }
  if (no_target(m, magnitude(m.r32(a + 4)))) return 0;
  const bool negative = std::int32_t(m.r32(a + 4)) < 0;
  std::int32_t v = std::int32_t(m.r32(esp - 0x18));  // its -8: uninitialised, kept for an unknown subject
  const std::uint32_t u = magnitude(m.r32(a + 4));
  if (u == 0) v = std::int32_t(m.r32(a));
  else if (u == 0x19) v = truncate_to_int(double(m.rf(turn_ship(m) + 0x190)));
  else if (u == 0x18 || u == 0x1a) v = truncate_to_int(double(m.rf(m.r32(m.g(0x210da0)) + 0x190)));
  else print({m.g(0xfaf44)});
  if (negative) v = -v;
  const double x = double(v), sp = double(m.rf(turn_ship(m) + 0x190));
  switch (m.r32(a + 8)) {
    case 1: return !(x >= sp);
    case 2: return !(x > sp);
    case 3: return x == sp || std::isnan(sp);
    case 4: return x > sp;
    case 5: return x >= sp;
    default: print({m.g(0xfaf73)}); return 0;
  }
}

// 0x80be4: the distance from the ship to its target against a number.
std::uint8_t range_condition(Mem& m, Fallback& fb, std::uint32_t a) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  const std::uint32_t ship = turn_ship(m) + 0x12c, target = m.r32(m.g(0x210da0)) + 0x12c;
  if (debug_on(m)) {
    print({m.g(0xfafa9)});
    print({m.g(0xfafbc), m.g(0x165fa4) + m.r32(a) * 0x18});
    const std::uint64_t b = double_bits(m.rf(a + 4));
    print({m.g(0xfafd5), std::uint32_t(b), std::uint32_t(b >> 32)});
  }
  if (no_target(m, 0x18)) return 0;
  const std::uint32_t op = m.r32(a);
  if (op < 1 || op > 5) {
    print({m.g(0xfafee)});
    return 0;
  }
  float p[3], q[3];
  for (int k = 0; k < 3; ++k) {
    p[k] = m.rf(ship + 4 * k);
    q[k] = m.rf(target + 4 * k);
  }
  const float d = distance(p, q), x = m.rf(a + 4);  // 0xb81ec
  switch (op) {
    case 1: return d > x;
    case 2: return d >= x;
    case 3: return d == x || std::isnan(d) || std::isnan(x);
    case 4: return !(d >= x);
    default: return !(d > x);
  }
}

}  // namespace

bool tactic_command(Mem& m, Fallback& fb, std::uint32_t fn, std::uint32_t a, std::uint32_t esp) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  switch (fn) {
    case 0x7e7f0:  // unknown DO command
      print({m.g(0xfa397)});
      return true;
    case 0x7e80f:  // set bearing (nothing)
      if (debug_on(m)) print({m.g(0xfa3cd)});
      return true;
    case 0x7f88c:  // debug on / off
      m.w32(m.g(0x210d90), m.r32(a));
      return true;
    case 0x7f4d3:  // print
      print({m.g(0xfa812), a + 4});
      return true;
    case 0x7f62b:  // set story (nothing)
      if (debug_on(m)) print({m.g(0xfa849)});
      return true;
    case 0x7f4f9:  // message into the ship's log
      if (debug_on(m)) print({m.g(0xfa81f), a + 4});
      log_message(m, fb, m.r32(turn_ship(m) + 0x1c), a + 4);  // 0x92bc8
      return true;
    case 0x7f5d3:  // evade on / off
      if (m.r32(a) != 0)
        start_evasion(m, fb, turn_ship(m));  // 0x7c554
      else
        effect_ends(m, fb, turn_ship(m));  // 0x7c5af
      push_camera_request(m, fb, turn_ship(m), 5, std::int32_t(m.r32(turn_ship(m) + 0xc8) | 0x10000));  // 0x8f45c
      return true;
    case 0x7ea1b:  // set a position coordinate
      vector_command(m, fb, a, false);
      return true;
    case 0x7ec6f:  // set the point to go to
      vector_command(m, fb, a, true);
      return true;
    case 0x7efc6:  // set a turn rate
      turn_command(m, fb, a);
      return true;
    case 0x7f2b1:  // set an engineering system's value
      system_command(m, fb, a, esp);
      return true;
    case 0x7f97f:  // menu
      if (debug_on(m)) {
        print({m.g(0xfa9dd)});
        print({m.g(0xfa9eb), a + 0x10});
        print({m.g(0xfaa01), m.r32(a + 4)});
      }
      if (m.r32(a + 0xc) != 0)
        menu_add_group(m, fb, a);  // 0x9705a
      else
        menu_end_group(m, fb, m.r32(a + 4), esp - 0x18);  // 0x970d5
      return true;
    case 0x7e20e:  // warp out (transporter ships)
      if (m.r32(turn_ship(m) + 0x24) == 0 && (m.r8(turn_ship(m) + 0x28) & 0x80) == 0 && m.r32(m.g(0x210d8c)) == 0 &&
          (std::int32_t(m.r32(turn_ship(m) + 0x15)) >> 24) == 2)
        fb.call(m.r32(a) == 2 ? 0x8ef28 : 0x8e8c1, {turn_ship(m)});
      return true;
    case 0x7e85f: {  // set speed (+0x190): a number, the ship's own or its target's, by an operation
      if (debug_on(m)) {
        print({m.g(0xfa3f2)});
        print({m.g(0xfa405), m.g(0x16604c) + m.r32(a + 8) * 0x18, m.r32(a)});
      }
      const std::int32_t what = std::int32_t(m.r32(a + 4));
      const std::uint32_t u = what > 0 ? std::uint32_t(what) : std::uint32_t(-what);
      if (no_target(m, u)) return true;
      std::int32_t s = std::int32_t(m.r32(esp - 0x18));  // as the frame held it after an unknown subject
      auto chop = [](float f) { return std::int32_t(std::trunc(double(f))); };  // 0xb6dca, fistp
      if (u == 0)
        s = std::int32_t(m.r32(a));
      else if (u == 0x18 || u == 0x1a)
        s = chop(m.rf(m.r32(m.g(0x210da0)) + 0x190));
      else if (u == 0x19)
        s = chop(m.rf(turn_ship(m) + 0x190));
      else
        print({m.g(0xfa41a)});  // "unknown subject of speed verb"
      if (what < 0) s = -s;
      const std::uint32_t sp = turn_ship(m) + 0x190;
      switch (m.r32(a + 8)) {
        case 10: m.wf(sp, float(double(s))); break;
        case 11: m.wf(sp, float(double(s) + double(m.rf(sp)))); break;
        case 12: m.wf(sp, float(double(m.rf(sp)) - double(s))); break;
        case 13: m.wf(sp, float(double(s) * double(m.rf(sp)))); break;
        case 14: m.wf(sp, float(double(m.rf(sp)) / double(s))); break;
        default: print({m.g(0xfa449)});  // "unknown operation for speed"
      }
      return true;
    }
    case 0x7f53f:  // target the first ship of a kind
      if (debug_on(m)) print({m.g(0xfa835), m.r32(a)});
      for (std::uint32_t i = 0; i < m.r32(m.r32(m.g(0x211380))); ++i) {
        const std::uint32_t s = m.r32(m.r32(m.g(0x211380)) + 0x10 + 4 * i);
        if ((std::int32_t(m.r32(s + 0x15)) >> 24) != std::int32_t(m.r32(a))) continue;
        if (m.r32(turn_ship(m) + 0x548) == s) continue;  // already its target: look further
        m.w32(turn_ship(m) + 0x548, s);
        break;
      }
      return true;
    case 0x7f653:  // fire phasers (0x10) / torpedoes (0x11)
      if (debug_on(m)) {
        print({m.g(0xfa85c)});
        print({m.g(0xfa86b), m.r32(a)});
      }
      if (no_target(m, 0x18)) return true;
      if ((std::int32_t(m.r32(turn_ship(m) + 0x15)) >> 24) == 2 && (m.r8(m.r32(m.g(0x210da0)) + 0x2b) & 8)) return true;
      if (m.r32(a) == 0x10)
        fire_phasers(m, fb, turn_ship(m), esp - 0x10 - 8 - 4 - 4);  // 0x8743d
      else if (m.r32(a) == 0x11)
        fire_torpedoes(m, fb, turn_ship(m), 0, 0, esp - 0x10 - 8 - 0xc - 4);  // 0x85e1a
      return true;
    case 0x7f9f5: {  // engage at a warp factor
      static const std::uint32_t kText[4] = {0xfaa27, 0xfaa2c, 0xfaa30, 0xfaa36};
      if (debug_on(m)) {
        print({m.g(0xfaa17)});
        if (m.r32(a) <= 3) print({m.g(kText[m.r32(a)])});
      }
      if (m.r32(a) == 2) m.w8(m.g(0x210d94), 1);
      if (m.r32(a) == 3) {
        if (m.r8(m.g(0x210d94)) != 0) m.w8(m.g(0x210d95), 1);
        m.w8(m.g(0x210d94), 0);
      }
      engage(m, fb, m.r32(a));
      return true;
    }
    default: return false;
  }
}

bool tactic_condition(Mem& m, Fallback& fb, std::uint32_t fn, std::uint32_t a, std::uint8_t& out, std::uint32_t esp) {
  auto print = [&](std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); };
  switch (fn) {
    case 0x7fc81:  // unknown WHEN command
      print({m.g(0xfab39)});
      out = 0;
      return true;
    case 0x7fca9:  // when story
      if (debug_on(m)) print({m.g(0xfab71)});
      out = 0;
      return true;
    case 0x809a0:  // when orientation
      if (debug_on(m)) print({m.g(0xfaf01)});
      out = 0;
      return true;
    case 0x80e37:  // one chance in n
      out = random_below(m, m.r32(a)) == 1 ? 1 : 0;  // 0x281dd
      return true;
    case 0x802a0: {  // when the ship has come a way from where it was told to go (+0x1b8)
      if (debug_on(m)) {
        print({m.g(0xfad75)});
        print({m.g(0xfad87), m.g(0x165fa4) + m.r32(a + 0xc) * 0x18});
        print({m.g(0xfad9a), m.r32(a + 4)});
        print({m.g(0xfadad), m.g(0x1661e4) + m.r32(a) * 0x18});
        const double d = m.rf(a + 8);
        std::uint64_t bits;
        std::memcpy(&bits, &d, 8);
        print({m.g(0xfadc0), std::uint32_t(bits), std::uint32_t(bits >> 32)});
      }
      const std::uint32_t s = turn_ship(m);
      if (m.r8(s + 0x1c4) == 0) {
        out = 0;
        return true;
      }
      auto away = [&](std::uint32_t p, std::uint32_t q) {  // |p - q| as the original rounds it
        const double d = double(m.rf(s + p)) - double(m.rf(s + q));
        return (0.0 >= d) ? float(-d) : float(d);
      };
      const float dx = away(0x12c, 0x1b8), dy = away(0x130, 0x1bc), dz = away(0x134, 0x1c0);
      const float dist = float(std::sqrt(double(dx) * dx + double(dy) * dy + double(dz) * dz));  // 0xb6d50
      float v = m.rf(a + 8);
      float c = m.rf(esp - 0x18);  // left as the frame held it when no axis is chosen
      switch (m.r32(a)) {
        case 1: v = dx; break;  // as the original: the value, not the measure
        case 2: c = dy; break;
        case 3: c = dz; break;
        case 4: {
          const float t = !(dx >= dy) ? dx : dy;
          c = (t >= dz) ? dz : (!(dx >= dy) ? dx : dy);
          break;
        }
        case 5: {
          const float t = (dx <= dy || dx != dx || dy != dy) ? dy : dx;
          c = (t <= dz || t != t || dz != dz) ? dz : ((dx <= dy || dx != dx || dy != dy) ? dy : dx);
          break;
        }
        case 6: c = dist; break;
        default: break;
      }
      const double lo = double(v) + m.rd(m.g(0xfadd3)), hi = double(v) + m.rd(m.g(0xfaddb));
      switch (m.r32(a + 0xc)) {
        case 1: out = c > v ? 1 : 0; break;
        case 2: out = c >= v ? 1 : 0; break;
        case 3: out = (double(c) > lo && double(c) < hi) ? 1 : 0; break;
        case 4: out = !(c >= v) ? 1 : 0; break;
        case 5: out = !(c > v) ? 1 : 0; break;
        case 6: {
          const double lo6 = double(v) + m.rd(m.g(0xfade3)), hi6 = double(v) + m.rd(m.g(0xfadeb));
          out = (!(double(c) > lo6) || !(double(c) < hi6)) ? 1 : 0;
          break;
        }
        default:
          print({m.g(0xfadf3)});
          out = 0;
      }
      return true;
    }
    case 0x80dbc:  // when a delay has passed: +4 the due time (set from now + delay on the first try)
      if (debug_on(m)) {
        print({m.g(0xfb022)});
        print({m.g(0xfb036), m.r32(a)});
      }
      if (m.r32(a + 4) == 0) m.w32(a + 4, m.r32(m.g(0x159554)) + m.r32(a));
      if (std::int32_t(m.r32(a + 4)) > std::int32_t(m.r32(m.g(0x159554)))) {
        out = 0;
      } else {
        m.w32(a + 4, 0);
        out = 1;
      }
      return true;
    case 0x7fcda: out = system_condition(m, fb, a, esp); return true;
    case 0x7ff9c: out = position_condition(m, fb, a); return true;
    case 0x80700: out = turn_condition(m, fb, a); return true;
    case 0x809d1: out = speed_condition(m, fb, a, esp); return true;
    case 0x80be4: out = range_condition(m, fb, a); return true;
    case 0x7fc29:  // when fired upon
      if (debug_on(m)) print({m.g(0xfab20)});
      out = (m.r8(turn_ship(m) + 0x28) & 1) != 0 ? 1 : 0;
      return true;
    default: return false;
  }
}

namespace {

struct T {
  Mem& m;
  Fallback& fb;
  std::uint32_t ctx;
  std::uint32_t esp;     // the original routine's entry stack pointer
  std::uint32_t frame;   // its locals and argument: a callee's entry esp is esp - frame
  std::uint32_t r(std::uint32_t o) { return m.r32(ctx + o); }
  void w(std::uint32_t o, std::uint32_t v) { m.w32(ctx + o, v); }
  bool debug() { return m.r32(m.g(0x210d90)) != 0; }
  std::uint32_t name() { return m.r32(m.g(0x210da4)); }
  void print(std::initializer_list<std::uint32_t> args) { fb.call(0x27eac, args); }  // MonoPrint
  std::uint32_t queue_slot() { return ctx + 0x2c + r(0x54) * 4; }
  std::uint32_t queue() { return m.r32(queue_slot()); }
  // The token after `t`: t + 0xc + its length.
  std::uint32_t after(std::uint32_t t) { return t + m.r32(t + 8) + 0xc; }
  // Through the command table: (*[0x166374 + 4·sub])(token + 0xc).
  void command(std::uint32_t t) {
    const std::uint32_t fn = m.r32(m.g(kTacticCommands) + m.r32(t + 4) * 4) - m.shift;
    if (!tactic_command(m, fb, fn, t + 0xc, esp - frame)) fb.call(fn, {t + 0xc});
  }
  bool condition(std::uint32_t t) {
    const std::uint32_t fn = m.r32(m.g(kTacticConditions) + m.r32(t + 4) * 4) - m.shift;
    std::uint8_t v;
    if (!tactic_condition(m, fb, fn, t + 0xc, v, esp - frame)) v = std::uint8_t(fb.call(fn, {t + 0xc}));
    return v != 0;
  }
  void pop_return(std::uint32_t text) {  // the return stack's top becomes the token at hand
    const std::uint32_t v = m.r32(r(0x6c));
    w(0x6c, list_remove(m, fb, r(0x6c), v));  // 0x2b76f
    w(0xc, v);
    if (debug()) print({m.g(text), r(0xc), name()});
  }
};

void push_return(T& t) {  // 0x7e0de: the token after the one at hand onto the return stack
  const std::uint32_t c = t.r(0xc);
  const std::uint32_t next = c + 0xc + t.m.r32(c + 8);
  t.w(0x6c, list_push_front(t.m, t.fb, t.r(0x6c), next));  // 0x2b4c5
  if (t.debug()) t.print({t.m.g(0xfa076), next, t.name()});
}

}  // namespace

void start_tactic(Mem& m, Fallback& fb, std::uint32_t context, std::uint32_t record) {
  T t{m, fb, context, 0, 0};
  if (t.debug()) {
    t.print({m.g(0xfa1b2)});
    t.print({m.g(0xfa1c8), m.r32(record)});
    t.print({m.g(0xfa1de), m.r32(record + 0xc)});
    t.print({m.g(0xfa1f4), m.r32(record + 8)});
    t.print({m.g(0xfa20a), m.r32(record + 4)});
    t.print({m.g(0xfa220), record + 0x10});
  }
  t.print({m.g(0xfa236), record + 0x10});
  if (m.r32(record) == 0x21) push_return(t);  // 0x7e0de
  t.w(0xc, t.r(4) + m.r32(record + 8));
  t.w(0x58, 1);
}

namespace {

void next_page(T& t) {  // 0x7e5d1
  if (t.debug()) t.print({t.m.g(0xfa242), t.name()});
  t.w(0x54, t.r(0x54) + 1);
  if (t.r(0x54) >= 9) {
    t.print({t.m.g(0xfa25e), t.name()});
    t.w(0x54, 9);
  }
  if (t.queue() != 0) list_free_all(t.m, t.fb, t.queue(), 0);
  t.m.w32(t.queue_slot(), 0);
}

void previous_page(T& t) {  // 0x7e719
  if (t.debug()) t.print({t.m.g(0xfa2ef)});
  if (t.r(0x54) > 9) {
    t.print({t.m.g(0xfa314), t.m.g(0xfa306)});
    t.print({t.m.g(0xfa32d), t.m.g(0xfa318), 0x63a});
    const std::uint32_t r = t.fb.call(0x12e60, {});
    t.fb.call(0x1422c, {0, t.m.g(0xfa351), r});
  }
  if (t.queue() != 0) list_free_all(t.m, t.fb, t.queue(), 0);
  t.m.w32(t.queue_slot(), 0);
  if (t.r(0x54) == 0)
    t.print({t.m.g(0xfa35f), t.name()});
  else
    t.w(0x54, t.r(0x54) - 1);
}

void clear_events(T& t) {  // 0x7e28e
  const std::uint32_t a = t.r(0xc) + 0xc;
  const std::uint32_t k = t.m.r32(a);
  if (k == 1) {
    if (t.debug()) t.print({t.m.g(0xfa0c3)});
    if (t.m.r32(t.m.g(0x210dac)) != 0) list_free_all(t.m, t.fb, t.m.r32(t.m.g(0x210dac)), 0);
    t.m.w32(t.m.g(0x210dac), 0);
  } else if (k == 0x15) {
    if (t.debug()) t.print({t.m.g(0xfa0a6), t.name()});
    if (t.queue() != 0) list_free_all(t.m, t.fb, t.queue(), 0);
    t.m.w32(t.queue_slot(), 0);
  } else {
    t.print({t.m.g(0xfa0dd), t.m.g(0x165b54) + t.m.r32(a) * 0x18});
    std::uint32_t list = t.queue();
    for (std::uint32_t n = list; n != 0; n = t.m.r32(n + 8)) {
      const std::uint32_t ev = t.m.r32(n);
      if (t.m.r32(ev + 4) == t.m.r32(a)) {
        n = t.m.r32(n + 8);
        list = list_remove(t.m, t.fb, list, n);  // as the original: by the next node, not the event
      }
    }
    t.m.w32(t.queue_slot(), list);
  }
}

void stand_down(T& t) {  // 0x7e409
  if (t.debug()) t.print({t.m.g(0xfa0fd), t.name()});
  t.m.w8(t.m.r32(t.m.g(0x210d9c)) + 0x1c4, 0);
}

void return_or_restart(T& t) {  // 0x7e66a
  if (t.r(0x6c) != 0) {
    const std::uint32_t v = t.m.r32(t.r(0x6c));
    t.w(0x6c, list_remove(t.m, t.fb, t.r(0x6c), v));
    t.w(0xc, v);
    t.print({t.m.g(0xfa29a), t.r(0xc), t.name()});
  } else if (t.r(0x10) != 0) {
    t.w(0xc, t.r(0x10));
    t.print({t.m.g(0xfa2c2), t.r(0xc), t.name()});
  } else if (t.debug()) {
    t.w(0xc, t.r(4) + 0x6b);
  }
}

void call_label(T& t) {  // 0x7e443
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfa11e), t.name()});
    t.print({t.m.g(0xfa13b), t.m.r32(a)});
    t.print({t.m.g(0xfa155), t.m.r32(a + 4)});
  }
  if (t.m.r32(a + 4) == 0) t.print({t.m.g(0xfa195), t.m.g(0xfa184), t.m.g(0xfa16f), 0x5c7});
  const std::uint32_t target = t.r(4) + t.m.r32(a + 4);
  const std::uint32_t list = list_push_back(t.m, t.fb, t.r(0x6c), target);  // 0x2b4fa
  t.w(0x6c, list);
  t.w(0x10, target);
}

void debug_note(T& t) {  // 0x7e837: only a debug line
  if (t.debug()) t.print({t.m.g(0xfa3e2)});
}

void choose_branch(T& t) {  // 0x7f70c
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfa882)});
    t.print({t.m.g(0xfa893), t.m.r32(a)});
    t.print({t.m.g(0xfa8ad), t.m.r32(a + 4)});
    t.print({t.m.g(0xfa8c7), t.m.r32(a + 0xc)});
    for (std::int32_t i = 0; i < std::int32_t(t.m.r32(a + 0xc)); ++i) {
      t.print({t.m.g(0xfa8e1), std::uint32_t(i), t.m.r32(a + 0x10 + 4 * std::uint32_t(i))});
      t.print({t.m.g(0xfa8fd), std::uint32_t(i), t.m.r32(a + 0x38 + 4 * std::uint32_t(i))});
    }
  }
  std::int32_t i = 0;
  if (t.m.r32(a) == 0x1e) i = std::int32_t(t.m.r32(t.m.g(0x18955c)));
  if (t.m.r32(a) == 0x16) i = std::int32_t(random_below(t.m, t.m.r32(a + 0xc) - 1));  // 0x281dd
  if (i < 0 || i >= std::int32_t(t.m.r32(a + 0xc))) {
    t.print({t.m.g(0xfa933), t.m.g(0xfa918)});
    t.print({t.m.g(0xfa94c), t.m.g(0xfa937), 0x905});
    const std::uint32_t r = t.fb.call(0x12e60, {});
    t.fb.call(0x1422c, {0, t.m.g(0xfa970), r});
  }
  if (t.m.r32(a + 8) == 0x21) push_return(t);
  t.w(0xc, t.r(4) + t.m.r32(a + 0x10 + 4 * std::uint32_t(i)));
}

void system_switch(T& t) {  // 0x7f8a7
  const std::uint32_t c = t.r(0xc);
  if (t.m.r32(t.m.g(0x210d9c)) != t.m.r32(t.m.r32(t.m.g(0x211380)) + 0xc)) {
    t.w(0xc, t.after(c));
    return;
  }
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfa98b)});
    t.print({t.m.g(0xfa99b), a + 0x10});
    t.print({t.m.g(0xfa9b1), t.m.r32(a + 8)});
    t.print({t.m.g(0xfa9c7), t.m.r32(a + 4)});
  }
  if (t.m.r32(a + 0xc) != 0)
    menu_add_entry(t.m, t.fb, a);  // 0x96eea
  else
    menu_remove_entry(t.m, t.fb, a);  // 0x96f8d
  t.w(0xc, t.after(c));
}

void jump(T& t) {  // 0x7facd
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfaa3e)});
    t.print({t.m.g(0xfaa4f), t.m.r32(a)});
    t.print({t.m.g(0xfaa65), t.m.r32(a + 4)});
    t.print({t.m.g(0xfaa7b), t.m.r32(a + 8)});
  }
  if (t.m.r32(a + 8) == 0xfffffffeu) {
    if (t.r(0x10) != 0)
      t.w(0xc, t.r(0x10));
    else
      t.print({t.m.g(0xfaa91), t.name()});
  } else {
    t.w(0xc, t.r(4) + t.m.r32(a + 4));
  }
}

void gosub(T& t) {  // 0x7fb86
  push_return(t);
  const std::uint32_t a = t.r(0xc) + 0xc;
  if (t.debug()) {
    t.print({t.m.g(0xfaab3)});
    t.print({t.m.g(0xfaac8), t.m.r32(a)});
    t.print({t.m.g(0xfaade), t.m.r32(a + 4)});
    t.print({t.m.g(0xfaaf4), t.m.r32(a + 8)});
    t.print({t.m.g(0xfab0a), t.m.r32(a + 0xc)});
  }
  t.w(0xc, t.r(4) + t.m.r32(a + 4));
}

// A command token (type 1) `c`; `advance`: the table's commands move to the next token (the
// buffer and event paths do, the queue path does not).
void run_command(T& t, std::uint32_t c, bool step_in_buffer, bool advance_table) {
  const std::uint32_t sub = t.m.r32(c + 4);
  if (sub == 2) {
    next_page(t);
    if (step_in_buffer) t.w(0xc, c + 0xc);
  } else if (sub == 3) {
    previous_page(t);
    if (step_in_buffer) t.w(0xc, c + 0xc);
  } else if (sub == 10) {
    clear_events(t);
    if (step_in_buffer) t.w(0xc, c + 0xc + t.m.r32(c + 8));
  } else if (sub == 0x24) {
    stand_down(t);
    if (step_in_buffer) t.w(0xc, c + 0xc);
  } else if (sub == 0x2a) {
    return_or_restart(t);
  } else {
    t.command(c);
    if (advance_table) t.w(0xc, t.after(c));
  }
}

enum class BranchSet { Step, Queue, Event };

// A branch token (type 2) `c`; the three callers know slightly different sets.
bool run_branch(T& t, std::uint32_t c, std::uint32_t ev, BranchSet set) {
  const std::uint32_t sub = t.m.r32(c + 4);
  auto remove_event = [&] { t.m.w32(t.queue_slot(), list_remove(t.m, t.fb, t.queue(), ev)); };
  switch (sub) {
    case 1: system_switch(t); return true;
    case 4: jump(t); return true;
    case 5:
      if (set != BranchSet::Step) remove_event();
      jump(t);
      return true;
    case 6: choose_branch(t); return true;
    case 0x16:
      if (set == BranchSet::Event) return false;
      choose_branch(t);
      return true;
    case 0x1e: choose_branch(t); return true;
    case 0x21: gosub(t); return true;
    case 0x22:
      if (set != BranchSet::Step) remove_event();
      gosub(t);
      return true;
    case 0x2b:
      call_label(t);
      if (set == BranchSet::Step) t.w(0xc, t.after(c));
      return true;
    case 0x2d:
      debug_note(t);
      if (set == BranchSet::Step) t.w(0xc, t.after(c));
      return true;
    default: return false;
  }
}

}  // namespace

void tactics_event(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t esp) {
  T t{m, fallback, context, esp, 0x10 + 0x28 + 8};
  const std::uint32_t ev = t.r(0xc);
  const std::uint32_t act = t.r(0xc) + 0xc + m.r32(ev + 8);
  m.w32(t.queue_slot(), list_push_front(m, fallback, t.queue(), ev));  // 0x2b4c5
  if (!t.condition(ev)) {
    t.w(0xc, t.after(act));
    return;
  }
  switch (m.r32(act)) {
    case 1: run_command(t, act, false, true); break;
    case 2:
      t.w(0xc, act);
      if (!run_branch(t, act, ev, BranchSet::Event)) t.print({m.g(0xfa00e), t.name()});
      break;
    default:
      t.print({m.g(0xfa039), m.r32(act)});
      t.w(0xc, t.after(act));
  }
}

void tactics_step(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t esp) {
  T t{m, fallback, context, esp, 0x10 + 0x18 + 8};
  const std::uint32_t c = t.r(0xc);
  if (t.r(0xc) >= t.r(8)) {
    if (t.r(0x6c) != 0) {
      t.pop_return(0xf9e4c);
    } else {
      t.w(0x58, 0);
      if (t.queue() == 0) {
        t.print({m.g(0xf9e74), t.name()});
        t.w(0xc, t.r(4) + 0x6b);
      }
    }
    return;
  }
  switch (m.r32(c)) {
    case 0: tactics_event(m, fallback, context, esp - t.frame); break;
    case 1: run_command(t, c, true, true); break;
    case 2:
      if (!run_branch(t, c, 0, BranchSet::Step)) t.print({m.g(0xf9e8f), t.name()});
      break;
    case 3:
      t.w(0xc, t.after(c));
      t.w(0x58, 0);
      if (t.r(0x6c) != 0) {
        t.pop_return(0xf9eba);
      } else if (t.queue() == 0) {
        t.print({m.g(0xf9ee2), t.name()});
      }
      break;
    default:
      t.print({m.g(0xf9f28), m.r32(c), t.name()});
      t.w(0xc, t.after(c));
  }
}

void tactics_events(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t esp) {
  T t{m, fallback, context, esp, 0x10 + 0x2c + 8};
  if (t.queue() == 0) {
    t.w(0x58, 1);
    return;
  }
  for (std::uint32_t n = t.queue(); n != 0; n = m.r32(n + 8)) {
    const std::uint32_t ev = m.r32(n);
    const std::uint32_t act = ev + m.r32(ev + 8) + 0xc;
    const std::uint32_t k = m.r32(ev + 4);
    if (k > 0x32) {
      t.print({m.g(0xf9f56), t.name()});
      return;
    }
    if (!t.condition(ev)) continue;
    switch (m.r32(act)) {
      case 2:
        t.w(0xc, act);
        if (!run_branch(t, act, ev, BranchSet::Queue)) t.print({m.g(0xf9fb8), t.name()});
        t.w(0x58, 1);
        break;
      case 1: run_command(t, act, false, false); break;
      default: t.print({m.g(0xf9fe3), t.name()});
    }
  }
}

void run_tactics(Mem& m, Fallback& fallback, std::uint32_t context, std::uint32_t esp) {
  T t{m, fallback, context, esp, 0x10 + 8};
  m.w32(m.g(0x210d90), t.r(0x1c));
  m.w32(m.g(0x210d9c), t.r(0x24));
  m.w32(m.g(0x210da0), m.r32(m.r32(m.g(0x210d9c)) + 0x548));
  if ((std::int32_t(m.r32(m.r32(m.g(0x210d9c)) + 0x15)) >> 24) == 2 && m.r8(m.g(0x210d95)) == 0) m.w8(m.g(0x210d94), 1);
  m.w32(m.g(0x210da4), m.r32(m.g(0x210d9c)));
  if (t.r(0x58) == 0 && t.queue() != 0) {
    if (t.debug()) t.print({m.g(0xf9de2)});  // "TACTIC> Source is queue.\n"
    t.w(0x58, 0);
    tactics_events(m, fallback, context, esp - t.frame);
  } else {
    if (t.debug()) t.print({m.g(0xf9dfc)});  // "TACTIC> Source is buffer.\n"
    do {
      t.w(0x58, 1);
      tactics_step(m, fallback, context, esp - t.frame);
    } while (m.r8(m.g(0x210d94)) != 0);
  }
  t.w(0x1c, m.r32(m.g(0x210d90)));
  if (m.r32(m.g(0x210d90)) != 0) t.print({m.g(0xf9e17)});
}

void restart_tactics(Mem& m, Fallback& fallback, std::uint32_t t) {
  if (t == 0 || m.r32(t + 0x6c) == 0) return;
  for (std::uint32_t i = 0; i < 10; ++i) {
    const std::uint32_t q = t + 0x2c + 4 * i;
    if (m.r32(q) != 0) {
      list_free_all(m, fallback, m.r32(q), 0);  // 0x2b5fd
      m.w32(q, 0);
    }
  }
  m.w32(t + 0x54, 0);
  std::uint32_t n = m.r32(t + 0x6c);
  while (m.r32(n + 8) != 0) n = m.r32(n + 8);
  const std::uint32_t v = m.r32(n);
  list_free_all(m, fallback, m.r32(t + 0x6c), 0);
  m.w32(t + 0x6c, 0);
  m.w32(t + 0xc, v);
}

void engage(Mem& m, Fallback& fallback, std::uint32_t cmd) {
  auto player = [&] { return m.r32(m.r32(m.g(0x211380)) + 0xc); };
  const std::uint32_t held = m.g(0x2113c4);
  if (cmd == 0 || cmd == 1) {
    if (m.r32(held) != 0) return;
    const std::uint32_t b = m.r32(m.r32(m.r32(m.g(0x1896a4)) + 0x58) + 0xcec);
    if (m.r32(m.g(0x210e18)) == 4 && m.r32(m.g(0x167744)) == 7) {
      draw_sprite(m, std::uint32_t(std::int32_t(m.r32(b + 0x18)) >> 1) + m.r32(b + 8),
                  std::uint32_t(std::int32_t(m.r32(b + 0x1c)) >> 1) + m.r32(b + 0xc), m.r32(b + (cmd == 0 ? 0x38 : 0x3c)));  // 0x329bc
      mark_dirty_rows(m, std::int32_t(m.r32(b + 8)), std::int32_t(m.r32(b + 0xc)) - 1, std::int32_t(m.r32(b + 0x10)),
                      std::int32_t(m.r32(b + 0x14)));
    }
    m.w8(b + 1, std::uint8_t(cmd));
    m.w8(player() + 0x554, std::uint8_t(cmd));
    if (m.r32(held) == 0 && m.r32(player() + 0x550) != 0) restart_tactics(m, fallback, m.r32(player() + 0x550));  // 0x7e149
    if (cmd == 0) {
      m.w32(player() + 0x160, 0);
      m.w32(player() + 0x164, 0);
      m.w32(player() + 0x168, 0);
    }
  } else if (cmd == 2) {
    m.w32(held, 1);
  } else if (cmd == 3) {
    if (m.r8(m.g(0x210d95)) != 0 && m.r32(m.g(0x210d5c)) == 4) delegate_script(m, fallback, m.r32(player() + 0x550));  // 0x7d55e
    m.w32(held, 0);
  } else {
    fallback.call(0x27eac, {m.g(0xfd39b), cmd});  // "ERROR: Unknown engage command (%d?).\n"
  }
}

}  // namespace afu::space
