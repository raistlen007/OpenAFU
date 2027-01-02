// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/astro/astro.h"
#include "afu/chart_text.h"
#include "afu/language.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>

#include "afu/away/panel.h"
#include "afu/away/speech.h"
#include "afu/sprite/render.h"

namespace afu::astro {
namespace {

std::int32_t r32(const std::vector<std::uint8_t>& v, std::size_t at) {
  std::int32_t x = 0;
  if (at + 4 <= v.size()) std::memcpy(&x, &v[at], 4);
  return x;
}
std::int16_t r16(const std::vector<std::uint8_t>& v, std::size_t at) {
  std::int16_t x = 0;
  if (at + 2 <= v.size()) std::memcpy(&x, &v[at], 2);
  return x;
}
void w32(std::vector<std::uint8_t>& v, std::size_t at, std::int32_t x) { if (at + 4 <= v.size()) std::memcpy(&v[at], &x, 4); }
void w16(std::vector<std::uint8_t>& v, std::size_t at, std::int16_t x) { if (at + 2 <= v.size()) std::memcpy(&v[at], &x, 2); }

// ast_stat.dat / save block 1: the ship (+0..0x25c), then a copy of the view's state (0x84 bytes,
// 0x210258..0x2102dc in the original), then the charted flags of every system (+0x6e2, two bytes each)
constexpr std::size_t kView = 0x25c;
std::size_t at(std::uint32_t original) { return kView + (original - 0x210258u); }
constexpr std::size_t kKnown = 0x25c + 0x486;

std::uint16_t known(const Astro& a, int system_id) {
  return a.state ? std::uint16_t(r16(*a.state, kKnown + std::size_t(system_id) * 2)) : 0;
}

// the cosine table 0x15c4f4 (0x1001 floats, a quarter turn in 0x1000 steps)
float cos_table(int k) { return float(std::cos(double(k) * 3.14159265358979323846 / 8192.0)); }
// 0x5b2fa: sine and cosine of an angle in 1/0x4000 of a turn
void sin_cos(int a, float& s, float& c) {
  a &= 0x3fff;
  if (a & 0x1000) {
    if (a & 0x2000) { s = -cos_table(a - 0x3000); c = cos_table(0x4000 - a); }
    else { s = cos_table(a - 0x1000); c = -cos_table(0x2000 - a); }
  } else if (a & 0x2000) { s = -cos_table(0x3000 - a); c = -cos_table(a - 0x2000); }
  else { s = cos_table(0x1000 - a); c = cos_table(a); }
}

void put(sprite::Canvas& c, int x, int y, std::uint8_t v) {  // 0x3508c (the charts' clip 0x159ec0: the whole screen)
  if (x >= 0 && x <= 639 && y >= 0 && y <= 479) c.pixels[std::size_t(y) * 640 + std::size_t(x)] = v;
}
void fill(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t v) {  // ClearRows
  for (int y = std::max(0, y0); y <= std::min(479, y1); ++y)
    for (int x = std::max(0, x0); x <= std::min(639, x1); ++x) c.pixels[std::size_t(y) * 640 + std::size_t(x)] = v;
}
// The chart being drawn, when it is kept for the graphics card (draw_panel sets it for the galaxy and
// sector views).
ChartScene* g_chart = nullptr;

void text(sprite::Canvas& c, const Font* f, int x, int y, const std::string& s, std::uint8_t ink = 0) {
  if (!f) return;
  if (!g_chart) {
    away::draw_text(c, *f, x, y, s, ink);
    return;
  }
  // kept: the pixels the text changed (around where it goes), in their place among the chart's items
  const int bx0 = std::max(0, x - 4), by0 = std::max(0, y - 4);
  const int bx1 = std::min(639, x + away::text_width(*f, s) + 8), by1 = std::min(479, y + 40);
  std::vector<std::uint8_t> before;
  for (int yy = by0; yy <= by1; ++yy)
    for (int xx = bx0; xx <= bx1; ++xx) before.push_back(c.pixels[std::size_t(yy) * 640 + std::size_t(xx)]);
  away::draw_text(c, *f, x, y, s, ink);
  ChartItem it;
  it.kind = ChartItem::Pixels;
  it.ix0 = int(g_chart->pixels.size());
  std::size_t k = 0;
  for (int yy = by0; yy <= by1; ++yy)
    for (int xx = bx0; xx <= bx1; ++xx, ++k) {
      const std::size_t i = std::size_t(yy) * 640 + std::size_t(xx);
      if (c.pixels[i] != before[k]) g_chart->pixels.emplace_back(std::uint32_t(i), c.pixels[i]);
    }
  it.ix1 = int(g_chart->pixels.size()) - it.ix0;
  if (it.ix1) g_chart->items.push_back(it);
}
int width(const Font* f, const std::string& s) { return f ? away::text_width(*f, s) : 0; }

const StarSystem* system_of(const Astro& a, const Selection& s) {
  if (s.sector < 0 || s.sector >= 0x200 || s.system < 0) return nullptr;
  const auto& v = a.u->sectors[std::size_t(s.sector)].systems;
  return std::size_t(s.system) < v.size() ? &v[std::size_t(s.system)] : nullptr;
}
const SpecialPlace* special_of(const Astro& a, const Selection& s) {
  if (s.sector < 0 || s.sector >= 0x200 || s.special < 0) return nullptr;
  const auto& v = a.u->sectors[std::size_t(s.sector)].specials;
  return std::size_t(s.special) < v.size() ? &a.u->places_a[std::size_t(v[std::size_t(s.special)])] : nullptr;
}
const SpaceThing* thing_of(const Astro& a, const Selection& s) {
  if (s.sector < 0 || s.sector >= 0x200 || s.thing < 0) return nullptr;
  const auto& v = a.u->sectors[std::size_t(s.sector)].things;
  return std::size_t(s.thing) < v.size() ? &v[std::size_t(s.thing)] : nullptr;
}

const Traveller* traveller_of(const Astro& a, const Selection& s) {
  if (s.object == -1) return nullptr;
  for (const Traveller& t : a.travellers)
    if (t.id == s.object) return &t;
  return nullptr;
}

// 0x49d90: the kind of what is picked (-1 nothing, 0x90 a game object)
int kind_of(const Astro& a, const Selection& s) {
  if (s.system != -1) { const StarSystem* st = system_of(a, s); return st ? st->kind : -1; }
  if (s.special != -1) { const SpecialPlace* p = special_of(a, s); return p ? p->kind : -1; }
  if (s.thing != -1) { const SpaceThing* t = thing_of(a, s); return t ? t->kind : -1; }
  return s.object == -1 ? -1 : 0x90;
}

// 0x48f70: the selected sector and the selection's place inside it
void place_selection(Astro& a) {
  a.lx = a.ly = a.lz = 0;
  if (const StarSystem* st = system_of(a, a.sel); st && a.sel.system != -1) {
    a.lx = st->x % 20; a.ly = st->y % 20; a.lz = st->z % 20;
  } else if (const SpecialPlace* p = special_of(a, a.sel); p && a.sel.special != -1) {
    a.lx = p->x % 20; a.ly = p->y % 20; a.lz = p->z % 20;
  } else if (const SpaceThing* t = thing_of(a, a.sel); t && a.sel.thing != -1) {
    a.lx = t->x % 20; a.ly = t->y % 20; a.lz = t->z % 20;
  } else if (const Traveller* o = traveller_of(a, a.sel)) {
    a.lx = o->x % 20; a.ly = o->y % 20; a.lz = o->z % 20;
  }
  if (a.sel.system == -1 && a.sel.special == -1 && a.sel.thing != -1) {
    if (const SpaceThing* t = thing_of(a, a.sel); t && (known(a, t->id) & 1)) {
      switch (t->kind) {  // Data names the hazard
        case 0x41: a.sounds.push_back("fe090070.vac"); break;
        case 0x42: a.sounds.push_back("fe09006e.vac"); break;
        case 0x44: a.sounds.push_back("fe090071.vac"); break;
        case 0x45: a.sounds.push_back("fe09006f.vac"); break;
        default: break;
      }
    }
  }
  const int s = a.sel.sector;
  a.sx = s & 7;
  a.sy = s >> 3 & 7;
  a.sz = s >> 6 & 7;
  a.sector_now = s;
}

// 0x4a1b3: hours, minutes and seconds inside a system as travel units
double system_units(int h, int m, int s) {
  if (h == 0 && m == 0 && s == 0) return 0;
  return (double(h * 0xe10) + double(m * 0x3c) + double(s)) * 10000.0 / 3600.0;
}

int speed_now(const Astro& a) { return a.mode == 0 ? a.speed : a.speed_alt; }

// 0x4920b: the selection's place inside its system (hours, minutes, seconds from the star)
void update_target(Astro& a) {
  if (a.sel.object != -1) return;
  int s = 0, m = 0, h = 0;
  if (const StarSystem* st = system_of(a, a.sel); st && a.sel.system != -1 && a.sel.planet != -1) {
    const std::vector<Planet> planets = make_planets(*st, known(a, st->id));
    if (std::size_t(a.sel.planet) < planets.size()) {
      const Planet& p = planets[std::size_t(a.sel.planet)];
      s = p.orbit.s; m = p.orbit.m; h = p.orbit.h;
      if (a.sel.moon == -1) {
        if (a.sel.special != -1 && st->place >= 0) {
          const SpecialPlace& q = a.u->places_b[std::size_t(st->place)];
          s = q.x; m = q.y; h = q.z;
        }
      } else if (std::size_t(a.sel.moon) < p.moons.size()) {
        const Moon& mo = p.moons[std::size_t(a.sel.moon)];
        s = mo.orbit.s; m = mo.orbit.m; h = mo.orbit.h;
      }
    }
  }
  a.tx = h;
  a.ty = m;
  a.tz = s;
}

// 0x49e6a: how far the ship is from the selection (with 0x4920b before and 0x4a040 after it)
void measure(Astro& a) {
  if (!a.state) return;
  update_target(a);
  const std::int32_t dx = r32(*a.state, 0x14) - (a.sx * 20 + a.lx);
  const std::int32_t dy = r32(*a.state, 0x18) - (a.sy * 20 + a.ly);
  const std::int32_t dz = r32(*a.state, 0x1c) - (a.lz + a.sz * 20);
  a.distance = std::sqrt(double(dx * dx + dy * dy + dz * dz));
  double units = a.distance * 87600000.0;
  const double here = system_units(r32(*a.state, 0x40), r32(*a.state, 0x3c), r32(*a.state, 0x38));
  const double there = system_units(a.tx, a.ty, a.tz);
  units += units == 0 ? std::abs(here - there) : here + there;
  a.travel = units;
  a.times = travel_time(speed_now(a), a.travel);  // 0x4a040
}

// 0x4e51f: the galaxy's list: every charted system of the sectors whose alignment is shown, and the
// special places (list A)
void build_galaxy_list(Astro& a) {
  static constexpr std::int16_t kColours[5] = {174, 198, 200, 166, 204};  // 0x159ed0 by alignment
  a.list.clear();
  for (const Sector& sec : a.u->sectors) {
    const int align = sec.alignment;
    const std::int16_t colour = align >= 0 && align < 5 ? kColours[align] : 0;
    const bool shown = (a.kinds >> (align & 0x1f)) & 1;
    for (std::size_t k = 0; k < sec.systems.size(); ++k) {
      const StarSystem& st = sec.systems[k];
      const std::uint16_t kn = known(a, st.id);
      if (!(kn & 1)) continue;
      std::int16_t f = 0;
      if ((st.flags & 0x10) && (kn & 4)) f = 1;
      if (kn & 2) f |= 2;
      if (st.flags & 8) f |= 4;
      if (!shown) continue;
      const bool small = !(st.flags & 1) && st.star_class < 0x3c;  // 0x5bf6d
      ViewEntry e;
      e.s.sector = std::int16_t(sec.index);
      e.s.system = std::int16_t(k);
      e.colour = colour;
      e.flags = f;
      if (!small && !(st.flags & 0x10)) {
        if (!(st.flags & 4)) continue;
        e.s.planet = std::int16_t(std::int8_t(st.place_byte));
        e.s.special = 0;
        e.w = e.h = 4;
      } else {
        e.w = e.h = 2;
      }
      a.list.push_back(e);
    }
    for (std::size_t k = 0; k < sec.specials.size(); ++k) {
      const SpecialPlace& p = a.u->places_a[std::size_t(sec.specials[k])];
      std::int16_t f = 0;
      if (known(a, r16(p.raw, 4)) & 2) f = 2;
      if (!shown) continue;
      ViewEntry e;
      e.s.sector = std::int16_t(sec.index);
      e.s.special = std::int16_t(k);
      e.w = e.h = 4;
      e.colour = colour;
      (void)f;
      a.list.push_back(e);
    }
  }
  for (const Traveller& o : a.travellers) {  // the travelling ships (0x2115cc)
    if (!o.moving) continue;
    ViewEntry e;
    e.s.sector = std::int16_t((o.y / 20 << 3) + o.x / 20 + (o.z / 20 << 6));
    e.s.object = o.id;
    e.w = 9;
    e.h = 5;
    a.list.push_back(e);
  }
  place_selection(a);
  measure(a);
}

// 0x520c9: forget all but the sector
void clear_but_sector(Selection& s) {
  const std::int16_t sector = s.sector;
  s = Selection{};
  s.sector = sector;
}

// 0x4dba6: the list entry for a selection (-1 none). Systems match by number (in the system view
// also the planet, moon and place); otherwise the place or the thing.
int find_entry(const Astro& a, const Selection& s) {
  for (std::size_t k = 0; k < a.list.size(); ++k) {
    const Selection& e = a.list[k].s;
    if (s.system == -1) {
      if (s.special == -1) {
        if (s.thing != -1 && s.thing == e.thing) return int(k);
      } else if (s.special == e.special) {
        return int(k);
      }
    } else if (s.system == e.system) {
      if (a.view != 2 || (s.planet == e.planet && s.moon == e.moon && s.special == e.special)) return int(k);
    }
  }
  return -1;
}

// 0x49b40: what is charted at a place of the galaxy (in the selection's sector)
void find_at(const Astro& a, int x, int y, int z, Selection& s) {
  if (s.sector < 0 || s.sector >= 0x200) return;
  const Sector& sec = a.u->sectors[std::size_t(s.sector)];
  for (std::size_t k = 0; k < sec.systems.size(); ++k) {
    const StarSystem& st = sec.systems[k];
    if (st.x == x && st.y == y && st.z == z && (known(a, st.id) & 1)) { s.system = std::int16_t(k); return; }
  }
  for (std::size_t k = 0; k < sec.things.size(); ++k) {
    const SpaceThing& t = sec.things[k];
    if (t.x == x && t.y == y && t.z == z && (known(a, t.id) & 1)) { s.thing = std::int16_t(k); return; }
  }
  for (std::size_t k = 0; k < sec.specials.size(); ++k) {
    const SpecialPlace& p = a.u->places_a[std::size_t(sec.specials[k])];
    if (p.x == x && p.y == y && p.z == z && (known(a, r16(p.raw, 4)) & 1)) { s.special = std::int16_t(k); return; }
  }
}

// 0x4ebee: the sector's list: its charted systems (boxes sized by star class), charted things and
// all its special places
void build_sector_list(Astro& a) {
  static constexpr std::int16_t kBox[7] = {0x16, 0x12, 8, 0x10, 0xe, 0x18, 0x1c};
  a.list.clear();
  if (a.sector_now < 0 || a.sector_now >= 0x200) return;
  const Sector& sec = a.u->sectors[std::size_t(a.sector_now)];
  for (std::size_t k = 0; k < sec.systems.size(); ++k) {
    const StarSystem& st = sec.systems[k];
    if (!(known(a, st.id) & 1)) continue;
    ViewEntry e;
    e.s.sector = std::int16_t(sec.index);
    e.s.system = std::int16_t(k);
    const int c = st.star_class / 10;
    if (c >= 0 && c < 7) e.w = e.h = kBox[c];
    a.list.push_back(e);
  }
  for (std::size_t k = 0; k < sec.things.size(); ++k) {
    if (!(known(a, sec.things[k].id) & 1)) continue;
    ViewEntry e;
    e.s.sector = std::int16_t(sec.index);
    e.s.thing = std::int16_t(k);
    e.w = e.h = 0x12;
    a.list.push_back(e);
  }
  for (std::size_t k = 0; k < sec.specials.size(); ++k) {
    ViewEntry e;
    e.s.sector = std::int16_t(sec.index);
    e.s.special = std::int16_t(k);
    e.w = e.h = 0x12;
    a.list.push_back(e);
  }
  // a selection the list does not hold is cleared, except the place of a script's autowarp to a thing
  // in space (0x21034a kind 0x48, e.g. the Unity Device): it stays picked though it is not charted
  const int wk = a.autowarp_kind;
  if (a.list.empty()) {
    if (wk != 0x48 && (std::int8_t(wk) == -1 || !(wk & 0x40))) clear_but_sector(a.sel);
    place_selection(a);
    measure(a);
    return;
  }
  int k = 0;
  if (a.sel.sector == sec.index) {
    k = find_entry(a, a.sel);
  } else {
    a.sel = a.list[0].s;
    place_selection(a);
    measure(a);
  }
  if (k == -1) {
    if (wk != 0x48) clear_but_sector(a.sel);
    place_selection(a);
    measure(a);
  }
}

// 0x43fdc: the coordinates were changed with their arrows
void coordinates_changed(Astro& a) {
  a.sector_now = sector_index(a.sx, a.sy, a.sz);
  if (a.view == 0) {
    a.sel = Selection{};
    a.sel.sector = std::int16_t(a.sector_now);
    place_selection(a);
  } else {
    clear_but_sector(a.sel);
    find_at(a, a.lx + a.sx * 20, a.ly + a.sy * 20, a.lz + a.sz * 20, a.sel);
  }
  if (a.view == 2) a.sel.system = -1;
  measure(a);
}

void build_system_list(Astro& a);

// 0x43a75: a view button
void set_view(Astro& a, int v) {
  a.view = v;
  if (v == 0) build_galaxy_list(a);
  else if (v == 1) build_sector_list(a);
  else build_system_list(a);
}

// 0x4f6f4: the list entry whose box holds a point
int entry_at(const Astro& a, int x, int y) {
  for (std::size_t k = 0; k < a.list.size(); ++k) {
    const ViewEntry& e = a.list[k];
    const int x0 = e.x - e.w / 2, y0 = e.y - e.h / 2;
    if (x >= x0 && x <= x0 + e.w && y >= y0 && y <= y0 + e.h) return int(k);
  }
  return -1;
}

// 0x443fd: a click on the chart
void chart_click(Astro& a, int x, int y) {
  if (a.list.empty()) return;
  if (a.view == 0) {
    const int cx = std::clamp(x - 100, 0, 199), cy = std::clamp(y - 0x5a, 0, 0xb3);
    a.sy = std::int16_t(7 - (cy << 3) / 0xb4);
    a.sx = std::int16_t((cx << 3) / 200);
    a.sel = Selection{};
    a.sel.sector = std::int16_t(sector_index(a.sx, a.sy, a.sz));
    if (const int k = entry_at(a, x, y); k != -1) a.sel = a.list[std::size_t(k)].s;
    place_selection(a);
    measure(a);
    return;
  }
  const int k = entry_at(a, x, y);
  if (k == -1) return;
  if (a.view == 2) {
    if (a.list[std::size_t(k)].s.thing == -1) a.sel = a.list[std::size_t(k)].s;
  } else {
    a.sel = a.list[std::size_t(k)].s;
    place_selection(a);
  }
  measure(a);
}

// sizes by planet type: 0x159ef8 (room) and 0x159ef6 (radius on the system view)
constexpr int kPlanetRoom[16] = {4, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2, 2, 4, 4, 6, 6};
constexpr int kPlanetRadius[16] = {14, 14, 11, 11, 11, 11, 11, 6, 4, 6, 6, 6, 11, 11, 21, 21};

// 0x4f116: the system's list: each planet on the line y = 0x4c spaced by its orbit, its moons above
// it, the system's special place by its planet and the asteroid belt
void build_system_list(Astro& a) {
  a.list.clear();
  const StarSystem* st = system_of(a, a.sel);
  if (!st || !(known(a, st->id) & 8)) return;
  const std::vector<Planet> planets = make_planets(*st, known(a, st->id));
  int along = 0, half = 0, previous = -1;
  for (const Planet& p : planets) {
    const int t = p.type & 15;
    const int room = kPlanetRoom[t];
    along = room / 2 + along + half + (p.ordinal - previous - 1) * room;
    half = room / 2;
    previous = p.ordinal;
    const int x10 = along * 10;
    std::int16_t f = 0;
    if (p.state & 2) f = 2;
    if (p.flags & 0x10) f |= 1;
    if (st->flags & 8) f |= 4;
    if ((f & a.known_filter) != a.known_filter) continue;
    ViewEntry e;
    e.s.sector = a.sel.sector;
    e.s.system = a.sel.system;
    e.s.planet = std::int16_t(p.index);
    e.x = std::int16_t(x10 + 0x2f);
    e.y = 0x4c;
    e.w = e.h = std::int16_t(kPlanetRadius[t] * 2);
    a.list.push_back(e);
    int mx = x10 + 0x2c, my = 0x4c - kPlanetRadius[t];
    for (std::size_t j = 0; j < p.moons.size(); ++j) {
      my -= 9;
      ViewEntry m;
      m.s = e.s;
      m.s.moon = std::int16_t(j);
      m.x = std::int16_t(mx);
      m.y = std::int16_t(my);
      m.w = m.h = 6;
      a.list.push_back(m);
      mx -= 3;
    }
    my -= 9;
    if ((st->flags & 4) && std::int8_t(st->place_byte) == std::int8_t(p.index)) {
      ViewEntry q;
      q.s = e.s;
      q.s.special = 0;
      q.x = std::int16_t(mx);
      q.y = std::int16_t(my);
      q.w = q.h = 0x12;
      if (st->place_kind > 0x82 && st->place_kind < 0x85) {
        q.x = std::int16_t(x10 + 0x3c);
        q.y = std::int16_t(0x3a - kPlanetRadius[t]);
        q.w = 0xd;
        q.h = 0x12;
      }
      a.list.push_back(q);
    }
    if (p.flags & 1) {
      ViewEntry b;
      b.s = e.s;
      b.s.thing = 0;
      b.x = std::int16_t(x10 + 0x2f + kPlanetRadius[t] + 4);
      b.y = 0x4c;
      b.w = 4;
      b.h = 100;
      a.list.push_back(b);
    }
  }
  if (a.list.empty() || find_entry(a, a.sel) == -1) {  // 0x5213e: keep the sector and the system
    const std::int16_t sector = a.sel.sector, system = a.sel.system;
    a.sel = Selection{};
    a.sel.sector = sector;
    a.sel.system = system;
  }
}

// 0x4dd14: what is picked in the system view: 0x21 a planet, 0x22 a moon, 0x47 the belt, else the
// kind of the system's place (-1 no planet)
int system_pick_kind(const Astro& a, const Selection& s) {
  if (s.planet == -1) return -1;
  if (s.moon != -1) return 0x22;
  if (s.special == -1) return s.thing == -1 ? 0x21 : 0x47;
  const StarSystem* st = system_of(a, s);
  return st ? st->place_kind : -1;
}

// the position of a list entry (0x4d05f)
bool entry_place(const Astro& a, const ViewEntry& e, std::int32_t& x, std::int32_t& y, std::int32_t& z) {
  if (e.s.system != -1) {
    if (const StarSystem* st = system_of(a, e.s)) { x = st->x; y = st->y; z = st->z; return true; }
  } else if (e.s.special != -1) {
    if (const SpecialPlace* p = special_of(a, e.s)) { x = p->x; y = p->y; z = p->z; return true; }
  } else if (e.s.thing != -1) {
    if (const SpaceThing* t = thing_of(a, e.s)) { x = t->x; y = t->y; z = t->z; return true; }
  } else if (const Traveller* o = traveller_of(a, e.s)) {
    x = o->x; y = o->y; z = o->z;
    return true;
  }
  return false;
}

// 0x52454: grids in three planes of an nx x ny x nz box of `step` from (x0, y0, z0)
// A point as the original projects it (whole pixels) and exactly, with its depth.
struct SP {
  int x = 0, y = 0;
  float fx = 0, fy = 0, d = 0;
};
SP pp(const Projection& p, std::int32_t x, std::int32_t y, std::int32_t z) {
  SP r;
  const auto s = p.point(x, y, z, r.d);
  float d = 0;
  const auto e = p.exact(x, y, z, d);
  r.x = s[0], r.y = s[1], r.fx = e[0], r.fy = e[1];
  return r;
}
// A line drawn (0x34e62) and kept.
void line(sprite::Canvas& c, const SP& a, const SP& b, std::uint8_t colour) {
  draw_line(c, a.x, a.y, b.x, b.y, colour);
  if (!g_chart) return;
  ChartItem it;
  it.kind = ChartItem::Line;
  it.colour = colour;
  it.ix0 = a.x, it.iy0 = a.y, it.ix1 = b.x, it.iy1 = b.y;
  it.x0 = a.fx, it.y0 = a.fy, it.x1 = b.fx, it.y1 = b.fy;
  it.d0 = a.d, it.d1 = b.d;
  g_chart->items.push_back(it);
}
void keep_dot(const SP& at, std::uint8_t colour, std::uint8_t shape) {
  if (!g_chart) return;
  ChartItem it;
  it.kind = ChartItem::Dot;
  it.colour = colour;
  it.shape = shape;
  it.ix0 = at.x, it.iy0 = at.y, it.x0 = at.fx, it.y0 = at.fy, it.d0 = at.d;
  g_chart->items.push_back(it);
}
// a picture kept: its top left as drawn (whole pixels), its size there, and both exactly
void keep_picture(int pic, int ix, int iy, int iw, int ih, float x, float y, float w, float h, float depth, int scale) {
  if (!g_chart) return;
  ChartItem it;
  it.kind = ChartItem::Picture;
  it.pic = pic;
  it.scale = scale;
  it.ix0 = ix, it.iy0 = iy, it.ix1 = iw, it.iy1 = ih;
  it.x0 = x, it.y0 = y, it.x1 = w, it.y1 = h;
  it.d0 = depth;
  g_chart->items.push_back(it);
}

void draw_grid(sprite::Canvas& c, const Projection& p, int planes, int nx, int ny, int nz, int step, int x0, int y0, int z0) {
  struct P { std::int32_t x, y, z; };
  std::vector<P> pts;
  const std::int32_t zfar = std::uint16_t(nz * step + z0);
  auto group = [&](int n, auto first, auto second) {
    const std::size_t at = pts.size();
    pts.resize(at + std::size_t(2 * (n + 1)));
    for (int j = 0; j <= n; ++j) {
      pts[at + std::size_t(j)] = first(j);
      pts[at + std::size_t(n + 1 + j)] = second(j);
    }
    return at;
  };
  const std::size_t g1 = group(ny, [&](int j) { return P{x0, y0 + j * step, zfar}; },
                               [&](int j) { return P{std::uint16_t(x0 + nx * step), y0 + j * step, zfar}; });
  const std::size_t g2 = group(nx, [&](int j) { return P{x0 + j * step, y0, zfar}; },
                               [&](int j) { return P{x0 + j * step, std::uint16_t(y0 + ny * step), zfar}; });
  const std::size_t g3 = group(ny, [&](int j) { return P{x0, y0 + j * step, z0}; },
                               [&](int j) { return P{x0, y0 + j * step, std::uint16_t(z0 + nz * step)}; });
  const std::size_t g4 = group(nz, [&](int j) { return P{x0, y0, z0 + j * step}; },
                               [&](int j) { return P{x0, std::uint16_t(y0 + ny * step), z0 + j * step}; });
  const std::size_t g5 = group(nz, [&](int j) { return P{x0, y0, z0 + j * step}; },
                               [&](int j) { return P{std::uint16_t(x0 + nx * step), y0, z0 + j * step}; });
  const std::size_t g6 = group(nx, [&](int j) { return P{x0 + j * step, y0, z0}; },
                               [&](int j) { return P{x0 + j * step, y0, std::uint16_t(z0 + nz * step)}; });
  std::vector<SP> s(pts.size());
  for (std::size_t k = 0; k < pts.size(); ++k) s[k] = pp(p, pts[k].x, pts[k].y, pts[k].z);
  auto lines = [&](std::size_t start, int n) {
    const std::size_t half = std::size_t(n + 1);
    for (std::size_t j = 0; j < half; ++j) line(c, s[start + j], s[start + j + half], 0x86);
  };
  if (planes & 1) { lines(g3, ny); lines(g4, nz); }
  if (planes & 2) { lines(g1, ny); lines(g2, nx); }
  if (planes & 4) { lines(g5, nz); lines(g6, nx); }
}

void blit_centred(sprite::Canvas& c, const Astro& a, int pic, int x, int y) {  // 0x329bc
  if (pic < 0 || std::size_t(pic) >= a.pics.size()) return;
  const IndexedBitmap& b = a.pics[std::size_t(pic)];
  away::blit(c, b, x - b.width / 2, y - b.height / 2);
}
void blit(sprite::Canvas& c, const Astro& a, int pic, int x, int y) {  // 0x32b99
  if (pic >= 0 && std::size_t(pic) < a.pics.size()) away::blit(c, a.pics[std::size_t(pic)], x, y);
}
// kept: a picture drawn round its middle (as blit_centred)
void keep_centred(const Astro& a, int pic, const SP& at) {
  if (!g_chart || pic < 0 || std::size_t(pic) >= a.pics.size()) return;
  const IndexedBitmap& b = a.pics[std::size_t(pic)];
  const int w = int(b.width), h = int(b.height);
  keep_picture(pic, at.x - w / 2, at.y - h / 2, w, h, at.fx - 0.5f - float(w / 2), at.fy - 0.5f - float(h / 2), float(w), float(h), at.d, 0x100);
}

// 0x5432e: the outer box's faces that face away (front = false) or towards the viewer, colour 0xad / 0x84
void draw_box_faces(sprite::Canvas& c, const Projection& p, bool front) {
  const std::uint8_t col = front ? 0x84 : 0xad;
  std::array<std::array<int, 2>, 8> v = {p.point(0, 0, 0), p.point(0, 0xa0, 0), p.point(0xa0, 0xa0, 0), p.point(0xa0, 0, 0),
                                         p.point(0, 0, 0xa0), p.point(0, 0xa0, 0xa0), p.point(0xa0, 0xa0, 0xa0), p.point(0xa0, 0, 0xa0)};
  const std::array<SP, 8> e = {pp(p, 0, 0, 0), pp(p, 0, 0xa0, 0), pp(p, 0xa0, 0xa0, 0), pp(p, 0xa0, 0, 0),
                               pp(p, 0, 0, 0xa0), pp(p, 0, 0xa0, 0xa0), pp(p, 0xa0, 0xa0, 0xa0), pp(p, 0xa0, 0, 0xa0)};
  static constexpr int kFaces[6][4] = {{0, 1, 2, 3}, {7, 6, 5, 4}, {1, 5, 6, 2}, {0, 3, 7, 4}, {4, 5, 1, 0}, {3, 2, 6, 7}};
  for (const auto& f : kFaces) {
    for (auto& q : v) { q[0] = std::int16_t(q[0]); q[1] = std::int16_t(q[1]); }
    const long double x0 = float(v[std::size_t(f[0])][0]), y0 = float(v[std::size_t(f[0])][1]);
    const long double x1 = float(v[std::size_t(f[1])][0]), y1 = float(v[std::size_t(f[1])][1]);
    const long double x2 = float(v[std::size_t(f[2])][0]), y2 = float(v[std::size_t(f[2])][1]);
    bool side;
    if (x1 < x2) side = y0 < (y2 - y1) * ((x0 - x1) / (x2 - x1)) + y1;
    else if (x2 < x1) side = (y1 - y2) * ((x0 - x2) / (x1 - x2)) + y2 < y0;
    else side = x0 > x1;
    if (side != front) continue;
    for (int k = 0; k < 4; ++k) {
      SP a0 = e[std::size_t(f[k])], a1 = e[std::size_t(f[(k + 1) % 4])];
      a0.x = v[std::size_t(f[k])][0], a0.y = v[std::size_t(f[k])][1];
      a1.x = v[std::size_t(f[(k + 1) % 4])][0], a1.y = v[std::size_t(f[(k + 1) % 4])][1];
      line(c, a0, a1, col);
    }
  }
}

// 0x52fcc DRAWSELGRIDS (8 x 8 x 8 sectors of 20): grid lines 0x82 through the middle of the selected
// sector in its three planes, the back of the outer box, then each plane's edge ticks (0x52dfd: the
// first and last lines whole, the others 6 long at both ends) in 0xc4 (z), 0xa4 (y) and 0xd5 (x)
void draw_sel_grids(sprite::Canvas& c, const Projection& p, int sx, int sy, int sz) {
  const int X = sx * 20 + 10, Y = sy * 20 + 10, Z = sz * 20 + 10;
  auto L = [&](int x0, int y0, int z0, int x1, int y1, int z1, std::uint8_t col) {
    line(c, pp(p, x0, y0, z0), pp(p, x1, y1, z1), col);
  };
  for (int j = 0; j <= 8; ++j) L(X, j * 20, 0, X, j * 20, 0xa0, 0x82);
  for (int j = 0; j <= 8; ++j) L(X, 0, j * 20, X, 0xa0, j * 20, 0x82);
  for (int j = 0; j <= 8; ++j) L(0, j * 20, Z, 0xa0, j * 20, Z, 0x82);
  for (int j = 0; j <= 8; ++j) L(j * 20, 0, Z, j * 20, 0xa0, Z, 0x82);
  for (int j = 0; j <= 8; ++j) L(0, Y, j * 20, 0xa0, Y, j * 20, 0x82);
  for (int j = 0; j <= 8; ++j) L(j * 20, Y, 0, j * 20, Y, 0xa0, 0x82);
  draw_box_faces(c, p, false);
  // a tick set: point(k, t) is the k-th line's point at t (0, 6, 0x9a, 0xa0 along it)
  auto ticks = [&](auto pt, std::uint8_t col) {
    std::array<std::array<SP, 4>, 9> s;
    static constexpr int kT[4] = {0, 6, 0x9a, 0xa0};
    for (int k = 0; k < 9; ++k)
      for (int t = 0; t < 4; ++t) {
        const auto q = pt(k * 20, kT[t]);
        s[std::size_t(k)][std::size_t(t)] = pp(p, q[0], q[1], q[2]);
      }
    for (std::size_t k = 1; k < 8; ++k) {
      line(c, s[k][0], s[k][1], col);
      line(c, s[k][2], s[k][3], col);
    }
    line(c, s[0][0], s[0][3], col);
    line(c, s[8][0], s[8][3], col);
  };
  using V = std::array<int, 3>;
  ticks([&](int k, int t) { return V{t, k, Z}; }, 0xc4);
  ticks([&](int k, int t) { return V{k, t, Z}; }, 0xc4);
  ticks([&](int k, int t) { return V{t, Y, k}; }, 0xa4);
  ticks([&](int k, int t) { return V{k, Y, t}; }, 0xa4);
  ticks([&](int k, int t) { return V{X, t, k}; }, 0xd5);
  ticks([&](int k, int t) { return V{X, k, t}; }, 0xd5);
}

// 0x4a388: the selected sector's cube and its coordinates
void draw_selected_cube(sprite::Canvas& c, const Astro& a, const Projection& p, const AstroFonts& f) {
  const int X = std::int16_t(a.sx * 20), Y = std::int16_t(a.sy * 20), Z = std::int16_t(a.sz * 20);
  const std::array<SP, 8> q = {pp(p, X, Y, Z), pp(p, X + 20, Y, Z), pp(p, X + 20, Y + 20, Z),
                               pp(p, X, Y + 20, Z), pp(p, X, Y, Z + 20), pp(p, X + 20, Y, Z + 20),
                               pp(p, X + 20, Y + 20, Z + 20), pp(p, X, Y + 20, Z + 20)};
  int maxx = 0, maxy = 0;
  for (const auto& v : q) { maxx = std::max(maxx, v.x); maxy = std::max(maxy, v.y); }
  maxx += 2;
  maxy += 2;
  static constexpr int kEdges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
  for (const auto& e : kEdges) line(c, q[std::size_t(e[0])], q[std::size_t(e[1])], 0x8a);
  if (maxx > 0x16b) maxx = 0x16b;
  text(c, f.f0, maxx, maxy, std::string(1, char('0' + a.sx)), 0xd3);
  text(c, f.f0, maxx + 8, maxy, std::string(1, char('0' + a.sy)), 0xcf);
  text(c, f.f0, maxx + 16, maxy, std::string(1, char('0' + a.sz)), 0xc7);
}

// 0x4aa60: the ship, a line to the selection and how far it is
void draw_ship_line(sprite::Canvas& c, const Astro& a, const Projection& p, const AstroFonts& f) {
  if (!a.state) return;
  const SP ship_at = pp(p, r32(*a.state, 0x14), r32(*a.state, 0x18), r32(*a.state, 0x1c));
  const SP to_at = pp(p, a.lx + a.sx * 20, a.ly + a.sy * 20, a.lz + a.sz * 20);
  const std::array<int, 2> ship = {ship_at.x, ship_at.y}, to = {to_at.x, to_at.y};
  line(c, ship_at, to_at, 0x90);
  const double ly = std::trunc(a.distance * 1000.0) / 1000.0;  // 0xb6dca: the original chops
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.3f LY", ly);
  const int dx = ship[0] - to[0], dy = ship[1] - to[1];
  const int mx = (to[0] + ship[0]) / 2, my = (to[1] + ship[1]) / 2;
  if (dx * dy > 0) text(c, f.f0, mx - width(f.f0, buf) - 4, my, buf, 0x90);
  else text(c, f.f0, mx + 4, my + 8, buf, 0x90);
  if (r32(*a.state, 0xc) == 0) {
    blit_centred(c, a, 91, ship[0], ship[1]);
    keep_centred(a, 91, ship_at);
  }
}

// The angles the charts are drawn at: the whole ones and the drag's parts of a degree; with smooth
// turning also the part of a degree the turning has gone since its last whole step, and the arrows'
// last step gliding in over 12 ticks.
std::array<double, 2> shown_angles(const Astro& a) {
  double sa = a.angle_a + a.frac_a, sb = a.angle_b + a.frac_b;
  if (a.enhance.smooth_turning) {
    if (a.turning) {
      const double f = std::max(0.0, std::fmod(double(a.clock - a.turn_clock) / double(0x13), 1.0));
      if (a.turn_dir_a != 0) sa += a.turn_dir_a < 1 ? -f : f;
      if (a.turn_dir_b != 0) sb += a.turn_dir_b < 1 ? -f : f;
    }
    const double t = double(a.clock - a.step_clock) / 12.0;
    if (t >= 0 && t < 1) {
      sa -= a.step_da * (1 - t);
      sb -= a.step_db * (1 - t);
    }
  }
  return {sa, sb};
}
std::int32_t zoomed(const Astro& a, std::int32_t distance) {
  const double z = a.enhance.zoom[a.view == 0 ? 0 : 1];
  return z == 1.0 ? distance : std::int32_t(std::lround(distance * z));
}

// 0x4d05f: the galaxy
void draw_galaxy(sprite::Canvas& c, Astro& a, const AstroFonts& f) {
  Projection p;
  const auto ang = shown_angles(a);
  p.set(ang[0], ang[1], 80, 80, 80, 0xc2, 0xb8, zoomed(a, 0x780));
  if (!(a.display & 2)) {
    // 0x4cecc: no stars: the grids through the selected sector (0x52fcc, DRAWSELGRIDS), its cube and
    // the line from the ship
    draw_sel_grids(c, p, a.sx, a.sy, a.sz);
    draw_selected_cube(c, a, p, f);
    if (a.state)
      line(c, pp(p, r32(*a.state, 0x14), r32(*a.state, 0x18), r32(*a.state, 0x1c)),
           pp(p, a.lx + a.sx * 20, a.ly + a.sy * 20, a.lz + a.sz * 20), 0x90);
  } else {
    if (a.display & 1) draw_grid(c, p, 7, 8, 8, 8, 0x14, 0, 0, 0);
    for (ViewEntry& e : a.list) {
      std::int32_t x = 0, y = 0, z = 0;
      if (!entry_place(a, e, x, y, z)) continue;
      SP at = pp(p, x, y, z);
      e.x = std::int16_t(at.x);
      e.y = std::int16_t(at.y);
      at.x = e.x, at.y = e.y;
      const int kind = kind_of(a, e.s);
      if (kind != -1 && (kind & 0x90) == 0x90) {  // a travelling ship: pic 90 and its name in font 0
        blit_centred(c, a, 90, e.x, e.y);
        keep_centred(a, 90, at);
        const Traveller* o = traveller_of(a, e.s);
        if (!o) continue;
        const int w = width(f.f0, o->name);
        if (e.x + 9 + w < 0x180) text(c, f.f0, e.x + 9, e.y - 4, o->name, 0x8e);
        else text(c, f.f0, 0x180 - w, e.y - 0xc, o->name, 0x8e);
        continue;
      }
      const std::uint8_t col = std::uint8_t(e.colour);
      if (!(e.flags & 4)) {
        keep_dot(at, col, (e.flags & 1) && (a.display & 4) ? 1 : 0);
        if ((e.flags & 1) && (a.display & 4)) {
          put(c, e.x, e.y - 1, col);
          put(c, e.x - 1, e.y, col);
          put(c, e.x, e.y, col);
          put(c, e.x + 1, e.y, col);
          put(c, e.x, e.y + 1, col);
        } else {
          put(c, e.x, e.y, col);
        }
      } else if (!(a.display & 8)) {
        keep_dot(at, col, 0);
        put(c, e.x, e.y, col);
      } else {
        keep_dot(at, 0x8d, 2);
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) put(c, e.x + dx, e.y + dy, 0x8d);
      }
    }
    if (a.display & 1) draw_selected_cube(c, a, p, f);
    draw_ship_line(c, a, p, f);
  }
}

void blit_scaled(sprite::Canvas& c, const Astro& a, int pic, int x, int y, int scale) {  // 0x32c44
  if (pic < 0 || std::size_t(pic) >= a.pics.size()) return;
  const IndexedBitmap& b = a.pics[std::size_t(pic)];
  sprite::Picture p;
  p.width = int(b.width);
  p.height = int(b.height);
  p.pixels = b.pixels;
  sprite::draw_scaled(c, p, x, y, scale);
}
void hline(sprite::Canvas& c, int y, int x0, int x1, std::uint8_t v) {  // 0x35106
  if (x0 > x1) std::swap(x0, x1);
  for (int x = x0; x <= x1; ++x) put(c, x, y, v);
}
void vline(sprite::Canvas& c, int x, int y0, int y1, std::uint8_t v) {  // 0x350ce
  if (y0 > y1) std::swap(y0, y1);
  for (int y = y0; y <= y1; ++y) put(c, x, y, v);
}

// 0x4af4e: nothing picked in the sector: three small crossed squares at the coordinates
void draw_place_marker(sprite::Canvas& c, const Astro& a, const Projection& p) {
  const int X = a.sx * 20 + a.lx, Y = a.sy * 20 + a.ly, Z = a.sz * 20 + a.lz;
  auto square = [&](std::array<std::array<int, 3>, 4> q, std::uint8_t colour, bool cross) {
    std::array<SP, 4> s;
    for (int k = 0; k < 4; ++k) s[std::size_t(k)] = pp(p, q[std::size_t(k)][0], q[std::size_t(k)][1], q[std::size_t(k)][2]);
    for (int k = 0; k < 4; ++k) line(c, s[std::size_t(k)], s[std::size_t((k + 1) & 3)], colour);
    if (!cross) return;
    auto mid = [](const SP& u, const SP& v) {
      SP m;
      m.x = (v.x + u.x) >> 1, m.y = (v.y + u.y) >> 1;
      m.fx = (u.fx + v.fx) * 0.5f, m.fy = (u.fy + v.fy) * 0.5f, m.d = (u.d + v.d) * 0.5f;
      return m;
    };
    line(c, mid(s[0], s[1]), mid(s[2], s[3]), colour);
    line(c, mid(s[0], s[3]), mid(s[1], s[2]), colour);
  };
  square({{{X - 1, Y + 1, Z}, {X + 1, Y + 1, Z}, {X + 1, Y - 1, Z}, {X - 1, Y - 1, Z}}}, 0xae, false);
  square({{{X, Y + 1, Z - 1}, {X, Y + 1, Z + 1}, {X, Y - 1, Z + 1}, {X, Y - 1, Z - 1}}}, 0xa6, true);
  square({{{X - 1, Y, Z + 1}, {X + 1, Y, Z + 1}, {X + 1, Y, Z - 1}, {X - 1, Y, Z - 1}}}, 0xc6, true);
}

// 0x4b746: the sector: its floor grid, its systems, things and places as pictures (stars scaled by
// their magnitude) on stalks down to the floor, drawn far to near, and a box round the selection
void draw_sector(sprite::Canvas& c, Astro& a) {
  Projection p;
  const int X = a.sx * 20, Y = a.sy * 20, Z = a.sz * 20;
  const auto ang = shown_angles(a);
  p.set(ang[0], ang[1], X + 10, Y + 10, Z + 10, 0xc2, 0xb8, zoomed(a, 0xd2));
  // is the floor seen from above? (then its grid goes under the pictures)
  const auto pa = p.point(X, Y, Z), pb = p.point(X + 20, Y, Z), pc = p.point(X + 20, Y, Z + 20);
  bool above;
  {
    const float ax = float(pa[0]), ay = float(pa[1]), bx = float(pb[0]), by = float(pb[1]), cx = float(pc[0]), cy = float(pc[1]);
    if (pb[0] < pc[0]) above = ay < (cy - by) * ((ax - bx) / (cx - bx)) + by;
    else if (pc[0] < pb[0]) above = (by - cy) * ((ax - cx) / (bx - cx)) + cy < ay;
    else above = ax > bx;
  }
  const int planes = (a.display & 1) ? 4 : 0;
  if (planes && above) draw_grid(c, p, planes, 5, 5, 5, 4, X, Y, Z);
  struct Item { int pic, x, y, fx, fy, scale, depth; SP at, foot; };
  std::vector<Item> items;
  std::vector<SP> exact(a.list.size());  // (each entry's place exactly, for the selection's box)
  const Sector& sec = a.u->sectors[std::size_t(a.sector_now)];
  for (ViewEntry& e : a.list) {
    int scale = 0x100, pic = -1;
    std::int32_t x = 0, y = 0, z = 0;
    if (const StarSystem* st = system_of(a, e.s); st && e.s.system != -1) {
      x = st->x; y = st->y; z = st->z;
      pic = 32 + st->star_class / 10;
      scale = std::clamp(0xe0 - st->size, 0x40, 0x100);
    } else if (const SpecialPlace* q = special_of(a, e.s); q && e.s.special != -1) {
      x = q->x; y = q->y; z = q->z;
      pic = int(q->kind) - 0x51;
    } else if (const SpaceThing* t = thing_of(a, e.s); t && e.s.thing != -1) {
      x = t->x; y = t->y; z = t->z;
      pic = int(t->kind) - 25;
    }
    SP at = pp(p, x, y, z);
    e.x = std::int16_t(at.x);
    e.y = std::int16_t(at.y);
    at.x = e.x, at.y = e.y;
    exact[std::size_t(&e - a.list.data())] = at;
    Item it{pic, e.x, e.y, 0, 0, scale, int(at.d), at, SP{}};
    if (a.display & 1) {
      SP f = pp(p, x, Y, z);
      e.bx = std::int16_t(f.x);
      e.by = std::int16_t(f.y);
      it.fx = e.bx;
      it.fy = e.by;
      f.x = e.bx, f.y = e.by;
      it.foot = f;
    }
    if (kind_of(a, e.s) != 0x49) items.push_back(it);
  }
  (void)sec;
  if (a.state) {
    const std::int32_t x = r32(*a.state, 0x14), y = r32(*a.state, 0x18), z = r32(*a.state, 0x1c);
    if (x / 20 == a.sx && y / 20 == a.sy && z / 20 == a.sz) {
      const SP at = pp(p, x, y, z);
      Item it{46, at.x, at.y, 0, 0, 0x100, int(at.d), at, SP{}};
      if (a.display & 1) {
        const SP f = pp(p, x, Y, z);
        it.fx = f.x;
        it.fy = f.y;
        it.foot = f;
      }
      items.push_back(it);
    }
  }
  std::stable_sort(items.begin(), items.end(), [](const Item& l, const Item& r) { return l.depth > r.depth; });
  for (const Item& it : items) {
    if (a.display & 1) line(c, it.foot, it.at, 0x86);
    if (it.scale == 0x100) {
      blit_centred(c, a, it.pic, it.x, it.y);
      keep_centred(a, it.pic, it.at);
    } else {
      const int half = (it.scale * 0xe) >> 8;
      blit_scaled(c, a, it.pic, it.x - half, it.y - half, it.scale);
      if (g_chart && it.pic >= 0 && std::size_t(it.pic) < a.pics.size()) {  // (0x32c44's size: w x scale / 256)
        const IndexedBitmap& b = a.pics[std::size_t(it.pic)];
        const int w = int(b.width), h = int(b.height);
        keep_picture(it.pic, it.x - half, it.y - half, int(std::int16_t(std::uint32_t(w) * std::uint32_t(it.scale) / 256u)),
                     int(std::int16_t(std::uint32_t(h) * std::uint32_t(it.scale) / 256u)), it.at.fx - 0.5f - float(half),
                     it.at.fy - 0.5f - float(half), float(w) * float(it.scale) / 256.0f, float(h) * float(it.scale) / 256.0f,
                     it.at.d, it.scale);
      }
    }
  }
  const int k = a.list.empty() ? -1 : find_entry(a, a.sel);
  if (k == -1 || kind_of(a, a.list[std::size_t(k)].s) == 0x49) {
    draw_place_marker(c, a, p);
  } else {
    const int x = a.list[std::size_t(k)].x, y = a.list[std::size_t(k)].y;
    hline(c, y - 0x10, x - 0x10, x + 0x10, 0xac);
    hline(c, y + 0x10, x - 0x10, x + 0x10, 0xac);
    vline(c, x - 0x10, y - 0x10, y + 0x10, 0xac);
    vline(c, x + 0x10, y - 0x10, y + 0x10, 0xac);
    if (g_chart) {  // kept as four lines round the exact place
      const SP& e = exact[std::size_t(k)];
      auto corner = [&](int dx, int dy) {
        SP q = e;
        q.x = x + dx, q.y = y + dy, q.fx = e.fx + float(dx), q.fy = e.fy + float(dy);
        return q;
      };
      ChartScene* keep = g_chart;
      auto keep_line = [&](const SP& p0, const SP& p1) {
        ChartItem it;
        it.kind = ChartItem::Line;
        it.colour = 0xac;
        it.ix0 = p0.x, it.iy0 = p0.y, it.ix1 = p1.x, it.iy1 = p1.y;
        it.x0 = p0.fx, it.y0 = p0.fy, it.x1 = p1.fx, it.y1 = p1.fy;
        it.d0 = it.d1 = e.d;
        it.shape = 1;  // (whole: both ends drawn, as hline / vline)
        keep->items.push_back(it);
      };
      keep_line(corner(-0x10, -0x10), corner(0x10, -0x10));
      keep_line(corner(-0x10, 0x10), corner(0x10, 0x10));
      keep_line(corner(-0x10, -0x10), corner(-0x10, 0x10));
      keep_line(corner(0x10, -0x10), corner(0x10, 0x10));
    }
  }
  if (planes && !above) draw_grid(c, p, planes, 5, 5, 5, 4, X, Y, Z);
}

// 0x4c29a: the star system: the star (and its sister) with class and magnitude, the planets on a
// line with their class letters and moons, the selection's mark and its picture
void draw_system(sprite::Canvas& c, Astro& a, const AstroFonts& f) {
  const StarSystem* st = system_of(a, a.sel);
  if (!st) {  // (the original reads the record before the sector's first system; it says NO PLANETS)
    const std::string none = language::pack.get("NO PLANETS", "chart");
    text(c, f.f4, 0xc3 - width(f.f4, none) / 2, 0xb9, none);
    return;
  }
  fill(c, 10, 0x158, 0x183, 0x16c, 0x80);
  static const char* kLetters = "OBAFGKM";
  int cls = st->star_class, mag = st->size, x = 10, pic = 30;
  for (int n = 0;; ++n) {
    const int t = std::int16_t(cls) / 10;
    blit(c, a, pic, x, 0x4c - 51);
    std::string s(1, kLetters[std::clamp(t, 0, 6)]);
    s += std::to_string(std::int16_t(cls) % 10);
    text(c, f.f2, x + 3, 0x83, s);
    text(c, f.f2, x + 3, 0x93, magnitude_text(mag));
    if (n != 0 || !(st->flags & 2)) break;
    Random r;  // 0x5cc31: the sister star
    r.seed(std::uint32_t(st->seed));
    if (r.upto(99) >= 0x23) cls = r.upto(9) + 0x3c;
    else if (r.upto(99) >= 0x55) cls = r.upto(9) + 0x32;
    else if (r.upto(99) >= 0x5c) cls = r.upto(9) + 0x28;
    else if (r.upto(99) >= 0x62) cls = r.upto(9) + 0x1e;
    else cls = r.upto(0x1d);
    static constexpr std::int16_t kMag[70] = {
        -70, -67, -64, -61, -58, -55, -53, -50, -47, -44, -40, -33, -27, -20, -13, -10, 0,  3,  7,  10, 11, 14, 17, 20,
        21,  22,  23,  25,  27,  29,  30,  31,  32,  33,  35,  37,  39,  40,  41,  43,  44, 46, 48, 50, 52, 53, 54, 55,
        57,  59,  60,  62,  65,  67,  70,  74,  77,  80,  84,  87,  90,  96,  100, 106, 110, 117, 120, 140, 160, 180};
    mag = cls >= 0 && cls < 70 ? kMag[cls] : 0;
    pic = 31;
    x = 0x15e;
  }
  if (!(known(a, st->id) & 1)) text(c, f.f4, 0x92, 0x83, language::pack.get("UNCHARTED", "chart"));
  if (a.list.empty()) {
    const std::string s = language::pack.get((known(a, st->id) & 4) ? "NO PLANETS" : "UNSCANNED STAR SYSTEM", "chart");
    text(c, f.f4, 0xc3 - width(f.f4, s) / 2, 0xb9, s);  // 0x54b5c: centred
    return;
  }
  const std::vector<Planet> planets = make_planets(*st, known(a, st->id));
  int left = 0;
  for (const ViewEntry& e : a.list)
    if (e.s.moon == -1 && e.s.special == -1 && e.s.thing == -1) ++left;
  int from = 0x26;
  for (const ViewEntry& e : a.list) {
    if (e.s.planet < 0 || std::size_t(e.s.planet) >= planets.size()) continue;
    const Planet& pl = planets[std::size_t(e.s.planet)];
    if (e.s.moon != -1) { blit_centred(c, a, 29, e.x, e.y); continue; }
    if (e.s.special != -1) {
      if (st->place_kind == 0x83) blit_centred(c, a, 27, e.x, e.y);
      else if (st->place_kind == 0x84) blit_centred(c, a, 51, e.x, e.y);
      continue;
    }
    if (e.s.thing != -1) { blit_centred(c, a, 26, e.x, e.y); continue; }
    const int t = pl.type & 15;
    if (--left != 0) {
      hline(c, 0x4c, from, e.x + kPlanetRadius[t], 0x86);
      from = e.x + kPlanetRadius[t];
    } else {
      hline(c, 0x4c, from, e.x, 0x86);
    }
    blit_centred(c, a, 53 + t, e.x, e.y);
    static const char* kTypeLetters = "ABCDEFGHIJKLMNST";
    text(c, f.f2, e.x, 0x66, std::string(1, kTypeLetters[t]));
    const int n = int(pl.moons.size());
    if (n != 0) draw_line(c, e.x, e.y - kPlanetRadius[t], e.x - n * 3, 0x4c - kPlanetRadius[t] - n * 9, 0x86);
  }
  const int k = find_entry(a, a.sel);
  if (k == -1) return;
  const int kind = system_pick_kind(a, a.sel);
  blit_centred(c, a, 28, a.list[std::size_t(k)].x, 0x92);
  if (kind == 0x83 || kind == 0x84) {
    blit(c, a, kind == 0x83 ? 52 : 81, 0x62, 0x7f);
    a.planet.type = a.planet.seed = -1;  // 0x210748 = -1: made again when picked again
    return;
  }
  // 0x4a23f: the planet's or moon's picture, made when another is picked (0x58a35, palette entries
  // 1..0x7f) and drawn with the outside 0x80; then turned every tick (0x437d3: 0x5af40, 0x5abf4(0))
  if (a.sel.planet < 0 || std::size_t(a.sel.planet) >= planets.size()) return;
  const Planet& pl = planets[std::size_t(a.sel.planet)];
  int type = pl.type, seed = pl.seed;
  if (a.sel.moon != -1 && std::size_t(a.sel.moon) < pl.moons.size()) {
    type = pl.moons[std::size_t(a.sel.moon)].type;
    seed = pl.moons[std::size_t(a.sel.moon)].seed;
  }
  if (type != a.planet.type || seed != a.planet.seed) {
    make_planet_picture(a.planet, type, seed);
    draw_planet_picture(a.planet, 0x80);
    a.planet_palette = true;
  }
  a.planet.turn = std::int16_t(a.turn_override >= 0 ? a.turn_override : a.clock >> 4);
  draw_planet_picture(a.planet, 0);
  // 0x32b99 skips colour 13: the original leaves the screen as it was there (the chart is only
  // cleared when it is drawn again after an action), so turning leaves trails in those pixels
  if (a.chart_redrawn || a.planet_screen.size() != 120 * 120) a.planet_screen.assign(120 * 120, 0x80);
  a.chart_redrawn = false;
  for (std::size_t k = 0; k < a.planet_screen.size(); ++k)
    if (a.planet.image[k] != 13) a.planet_screen[k] = a.planet.image[k];
  for (int y = 0; y < 120; ++y)
    for (int x = 0; x < 120; ++x) put(c, 0x8c + x, 0xb0 + y, a.planet_screen[std::size_t(y * 120 + x)]);
  if (a.enhance.planet) {  // kept for the graphics card
    PlanetScene& ps = a.planet_scene;
    ps.valid = true;
    ps.picture = &a.planet;
    ps.turn = a.planet.turn;
    ps.air = (0xFE80u >> (type & 15)) & 1;  // the letters "ABCDEFGHIJKLMNST": H, J..N, S, T
    ps.turn_exact = a.turn_override >= 0 || !a.enhance.smooth_spin ? double(a.planet.turn) : std::fmod(double(a.clock) / 16.0, 256.0);
    ps.drawn = c.pixels;
  }
}

// 0x5c901: a Federation unit (a special place)
std::string unit_text(const Astro& a, const SpecialPlace& q, const StarSystem* st) {
  const std::uint16_t kn = known(a, r16(q.raw, 4));
  if (st && !st->text[2].empty() && st->text[2][0] == 'm' && (known(a, st->id) & 0x10)) return st->text[2].size() > 2 ? st->text[2].substr(2) : "";
  static const char* kUnits[5] = {"Deepspace Station", "subspace communications relay", "navigational & scanning buoy", "Starbase", "Outpost"};
  const int u = int(q.kind) - 0x80;
  std::string t = "This is a Federation ";
  t += u >= 0 && u < 5 ? kUnits[u] : "";
  t += ".  ";
  if (!(kn & 0x10)) {
    if (q.kind == 0x83 || q.kind == 0x84 || q.kind == 0x80) {
      t += "Current status of this unit is: Fully Operational.  ";
    } else {
      t += "Current status of this unit is: ";
      Random r;
      r.seed(std::uint32_t(r32(q.raw, 8)));
      static const char* kStatus[5] = {"Fully Operational.  ", "Operational -- Awaiting Resupply.  ", "Partially Operational.  ", "Non-operational.  ",
                                       "Unknown -- contact lost.  stardate 46254.5.  "};
      t += kStatus[std::min(r.upto(4), 4)];
    }
  } else if (q.kind == 0x84) {
    t += r16(q.raw, 4) == 0xf4a ? "Federation Outpost destroyed by alien invasion force." : "Outpost destroyed by Romulan fleet.";
  } else if (q.kind == 0x81) {
    t += "Relay destroyed by Romulan fleet.";
  }
  return t;
}

// 0x5bfaa: a hazard (a thing in space)
std::string thing_text(const SpaceThing& t) {
  std::string s = t.name;
  switch (t.kind) {
    case 'C': {
      Random r;
      r.seed(std::uint32_t(r32(t.raw, 8)));
      s += r.upto(99) < 0xf ? "I " : "L ";
      break;
    }
    case 'D': s += ": Gravity, Radiation, & Subspace Distortion danger -- avoid!  "; break;
    case 'A': s += ": Reduced sensor range, Hull Erosion danger -- use caution -- possible systems damage in high-gradient areas.  "; break;
    case 'E': s += ": Subspace Distortion danger -- use warp drive with care -- strong warp drive stress, possible coil failure.  "; break;
    case 'B': s += ": Extreme Radiation & Subspace Distortion danger -- avoid !  "; break;
    default: break;
  }
  const int zone = r16(t.raw, 0x20);
  s += "Known zone of influence: " + std::to_string(zone) + (zone == 1 ? " light-year" : " light-years");
  return s;
}

// 0x4f88f: a travelling ship: where it is and where it is going (a system, a hazard or a place found
// at exactly that point, else the point)
std::string ship_text(const Astro& a, const Traveller& o) {
  auto sector_of = [](std::int32_t x, std::int32_t y, std::int32_t z) { return x / 20 + (y / 20) * 8 + (z / 20) * 0x40; };  // 0x5e609
  char buf[160];
  std::string s = "This is the ship " + o.name + ".  ";
  std::snprintf(buf, sizeof buf, "Its current position is %d-%d-%d in Sector %s.  ", o.x % 20, o.y % 20, o.z % 20,
                a.u->sector_name(sector_of(o.x, o.y, o.z)).c_str());
  s += buf;
  const int ds = sector_of(o.tx, o.ty, o.tz);
  if (ds < 0 || ds >= int(a.u->sectors.size())) return s;
  const Sector& sec = a.u->sectors[std::size_t(ds)];
  for (const StarSystem& st : sec.systems)
    if (st.x == o.tx && st.y == o.ty && st.z == o.tz) return s + "Its current destination is the " + st.name + " star system.";
  for (const SpaceThing& t : sec.things)
    if (t.x == o.tx && t.y == o.ty && t.z == o.tz) return s + "Its current destination is " + t.name + ".";
  for (int k : sec.specials) {
    const SpecialPlace& q = a.u->places_a[std::size_t(k)];
    // (the original then reads the name through a null pointer; nothing is shown here)
    if (q.x == o.tx && q.y == o.ty && q.z == o.tz) return s + "Its current destination is .";
  }
  std::snprintf(buf, sizeof buf, "Its current destination is position is %d-%d-%d in Sector %s.  ", o.tx % 20, o.ty % 20, o.tz % 20,
                a.u->sector_name(ds).c_str());
  return s + buf;
}

// 0x49335: the info panel (SEE INFO): a title and the selection's text
void draw_info(sprite::Canvas& c, const Astro& a, const AstroFonts& f) {
  fill(c, 399, 0x62, 0x275, 0x161, 0x80);
  std::string title, sub, body;
  int wrap_width = 0xdf;
  bool any = false;
  const int kind = kind_of(a, a.sel);
  if (kind == -1) {
    if (a.view == 0 && a.sel.sector >= 0) {
      const Sector& s = a.u->sectors[std::size_t(a.sel.sector)];
      title = "Sector " + a.u->sector_name(a.sel.sector);
      static const char* kText[5] = {"This sector is aligned with the Federation.", "This sector is aligned with the Romulans.",
                                     "This sector is in the neutral zone.", "This sector is in the Z'Tarnis Nebula.",
                                     "This sector is nonaligned."};
      body = s.alignment >= 0 && s.alignment < 5 ? kText[s.alignment] : "";
      if (!s.text.empty()) body += "  " + s.text;
      wrap_width = 0xe7;
      any = true;
    }
  } else if (kind & 0x20) {
    const StarSystem* st = system_of(a, a.sel);
    if (st && a.view == 2) {
      const int k2 = system_pick_kind(a, a.sel);
      if (k2 != -1) {
        const std::vector<Planet> planets = make_planets(*st, known(a, st->id));
        const Planet* pl = a.sel.planet >= 0 && std::size_t(a.sel.planet) < planets.size() ? &planets[std::size_t(a.sel.planet)] : nullptr;
        if (k2 == 0x21 && pl) {
          title = pl->name;
          body = planet_text(*st, *pl, known(a, st->id));
          any = !body.empty();
        } else if (k2 == 0x22 && pl && a.sel.moon >= 0 && std::size_t(a.sel.moon) < pl->moons.size()) {
          const Moon& m = pl->moons[std::size_t(a.sel.moon)];
          title = m.name;
          body = moon_text(m);
          any = true;
        } else if ((k2 & 0x90) == 0x80 && st->place >= 0) {
          const SpecialPlace& q = a.u->places_b[std::size_t(st->place)];
          title = q.name;
          body = unit_text(a, q, st);
          any = true;
        }
      }
    } else if (st) {
      title = st->name;
      sub = st->text[0];
      body = star_text(*st, known(a, st->id), st->place >= 0 ? a.u->places_b[std::size_t(st->place)].name : "");
      any = true;
    }
  } else if ((kind & 0x90) == 0x80) {
    if (const SpecialPlace* q = special_of(a, a.sel)) {
      title = q->name;
      body = unit_text(a, *q, nullptr);
      any = true;
    }
  } else if (kind & 0x40) {
    if (const SpaceThing* t = thing_of(a, a.sel); t && kind != 0x49 && (known(a, t->id) & 1)) {
      title = t->name;
      body = thing_text(*t);
      any = true;
    }
  } else if ((kind & 0x90) == 0x90) {
    if (const Traveller* o = traveller_of(a, a.sel)) {
      title = o->name;
      body = ship_text(a, *o);
      any = true;
    }
  }
  if (!any) return;
  title = language::chart(title);
  body = language::chart(body);
  if (!sub.empty()) title += " ( " + sub + " )";
  text(c, f.f2, 399, 0x62, title);
  if (!f.f2) return;
  int y = 0x62 + 0x24;
  int n = 0;
  for (const std::string& l : away::wrap(*f.f2, body, wrap_width)) {
    if (l == "\x02" || ++n > 0x14) break;
    text(c, f.f2, 399, y, l);
    y += 0x12;
  }
}

// 0x44880: the course to the selection: the ship's journey starts from where it is (+0x20), to the
// selection's place in the galaxy (+0x2c) and in its system (+0x50); the time it takes at the speed
// set (+4, at least 25 days at warp, 8.5 at impulse); the destination (+0x68..+0x7c); a sensor record.
struct Target {
  std::int32_t gx = 0, gy = 0, gz = 0;
  int os = 0, om = 0, oh = 0;
  std::string name, text;
  int kind = -1;
};
// the selection as a destination: where it is, its orbit in its system, its name and text
Target target_of(const Astro& a) {
  Target t;
  std::int32_t& gx = t.gx; std::int32_t& gy = t.gy; std::int32_t& gz = t.gz;
  int& os = t.os; int& om = t.om; int& oh = t.oh;
  std::string& name = t.name; std::string& text = t.text;
  gx = a.sx * 20 + a.lx; gy = a.sy * 20 + a.ly; gz = a.sz * 20 + a.lz;
  const int kind = kind_of(a, a.sel);
  t.kind = kind;
  if (kind == -1) {
    name = a.u->sector_name(a.sel.sector);
  } else if (kind & 0x20) {
    const StarSystem* st = system_of(a, a.sel);
    if (st) {
      gx = st->x; gy = st->y; gz = st->z;
      const std::uint16_t kn = known(a, st->id);
      const std::string place = st->place >= 0 ? a.u->places_b[std::size_t(st->place)].name : "";
      if (a.sel.planet == -1) {
        name = !st->text[0].empty() ? st->text[0] : st->name;
        text = star_text(*st, kn, place);
      } else {
        const std::vector<Planet> planets = make_planets(*st, kn);
        const int k2 = system_pick_kind(a, a.sel);
        if (std::size_t(a.sel.planet) < planets.size()) {
          const Planet& p = planets[std::size_t(a.sel.planet)];
          if (k2 == 0x21) {
            os = p.orbit.s; om = p.orbit.m; oh = p.orbit.h;
            name = p.name;
            text = planet_text(*st, p, kn);
          } else if (k2 == 0x22 && std::size_t(a.sel.moon) < p.moons.size()) {
            const Moon& m = p.moons[std::size_t(a.sel.moon)];
            os = m.orbit.s; om = m.orbit.m; oh = m.orbit.h;
            name = m.name;
            text = moon_text(m);
          } else if ((k2 == 0x83 || k2 == 0x84) && st->place >= 0) {
            const SpecialPlace& q = a.u->places_b[std::size_t(st->place)];
            os = q.x; om = q.y; oh = q.z;
            name = q.name;
            text = unit_text(a, q, st);
          }
        }
      }
    }
  } else if ((kind & 0x90) == 0x80) {
    if (const SpecialPlace* q = special_of(a, a.sel)) {
      gx = q->x; gy = q->y; gz = q->z;
      name = q->name;
      text = unit_text(a, *q, nullptr);
    }
  } else if (kind & 0x40) {
    if (const SpaceThing* t = thing_of(a, a.sel)) {
      gx = t->x; gy = t->y; gz = t->z;
      name = (known(a, t->id) & 1) ? t->name : a.u->sector_name(a.sel.sector);
      text = thing_text(*t);
    }
  }
  return t;
}

// 0x44776: a destination into the sensor records
Astro::Record record_of(const Astro& a, const Target& t);

namespace {
// 0x44776: the destination into the sensor records, unless it is the one 0x210310 remembers (then
// that is forgotten instead)
void record_destination(Astro& a, const Target& t) {
  Selection& k = a.record_skip;
  const Selection& s = a.sel;
  if (k.sector == s.sector && k.system == s.system && k.planet == s.planet && k.moon == s.moon &&
      k.special == s.special && k.thing == s.thing) {
    k = Selection{};
    return;
  }
  a.records.push_back(record_of(a, t));
}
}  // namespace

Astro::Record record_of(const Astro& a, const Target& t) {
  Astro::Record rec;
  rec.title = t.name;
  rec.text = t.text;
  rec.kind = 0x10;
  rec.place = {a.sel.sector, a.sel.system, a.sel.planet, std::int16_t(t.kind), (t.kind & 0xf0) == 0x40 ? a.sel.thing : a.sel.special};
  return rec;
}

void set_course(Astro& a, int clock) {
  std::vector<std::uint8_t>& st8 = *a.state;
  const Target dest = target_of(a);
  const std::int32_t gx = dest.gx, gy = dest.gy, gz = dest.gz;
  const int os = dest.os, om = dest.om, oh = dest.oh;
  const std::string& name = dest.name;
  // 0x44880: for a system the kind is what was picked in it (0x4dd14): a planet 0x21, a moon 0x22, a
  // starbase 0x83 or an outpost 0x84, and -1 for the star itself. Arriving looks for 0x83 (0x4fe29).
  const int kind = a.sel.system != -1 ? system_pick_kind(a, a.sel) : dest.kind;
  w32(st8, 0x20, r32(st8, 0x14));
  w32(st8, 0x24, r32(st8, 0x18));
  w32(st8, 0x28, r32(st8, 0x1c));
  w32(st8, 0x2c, std::uint16_t(gx));
  w32(st8, 0x30, std::uint16_t(gy));
  w32(st8, 0x34, std::uint16_t(gz));
  w32(st8, 0x58, std::uint16_t(oh));
  w32(st8, 0x54, std::uint16_t(om));
  w32(st8, 0x50, std::uint16_t(os));
  w32(st8, 0, clock);
  const auto& t = a.times;
  const float years = float(t[0]) * 360.0f;
  const float months = float(double(t[1]) * 30.0 + double(years));
  const float days = float(t[2]) + months;
  const float hours = float(double(t[3]) / 24.0 + double(days));
  const float minutes = float(double(t[4]) / 1440.0 + double(hours));
  float eta = float(double(t[5]) / 86400.0 + double(minutes));
  if (a.mode == 0) { if (eta < 25.0f) eta = 25.0f; }
  else if (eta < 8.5f) eta = 8.5f;
  std::memcpy(&st8[4], &eta, 4);
  w32(st8, 0x10, speed_now(a));
  const int ddx = r32(st8, 0x34) - r32(st8, 0x28), ddy = r32(st8, 0x30) - r32(st8, 0x24), ddz = r32(st8, 0x2c) - r32(st8, 0x20);
  w32(st8, 0x240, int(std::sqrt(double(ddx * ddx) + double(ddy * ddy) + double(ddz * ddz))));
  // 0x5013f(1): under way
  st8[0xc] = 1;
  w32(st8, 8, 0);
  for (std::size_t o : {0x5e, 0x60, 0x62, 0x64, 0x66, 0x6a}) w16(st8, o, -1);
  st8[0x23e] = std::uint8_t(a.mode);
  record_destination(a, dest);  // 0x44776: the destination goes into the sensor records
  std::int16_t id = -1;
  if (const StarSystem* st = system_of(a, a.sel); st && a.sel.system != -1) id = st->id;
  w16(st8, 0x68, id);
  w16(st8, 0x6c, a.sel.sector);
  w16(st8, 0x6e, a.sel.system);
  w16(st8, 0x70, a.sel.planet);
  w16(st8, 0x72, a.sel.moon);
  w16(st8, 0x74, a.sel.special);
  w16(st8, 0x76, a.sel.thing);
  w16(st8, 0x7a, std::int16_t(kind));
  for (std::size_t k = 0; k <= name.size() && k < 0x40; ++k) st8[0x7c + k] = k < name.size() ? std::uint8_t(name[k]) : 0;  // strcpy
}

// 0x4618c: may the ship go? (a destination; at warp no faster than the engines allow; impulse only
// inside a system)
bool may_go(Astro& a) {
  if (a.travel == 0) {
    a.sounds.push_back("beep1.mac");
    return false;
  }
  const int limit = 0x3ac;  // 0x43235 with the engines whole (0x6f223 = 100): warp 9.4
  const bool dead = limit == 100;
  if (a.mode == 0) {
    if (limit < a.speed || dead) {
      a.speed = limit;
      a.sounds.push_back(dead ? "cm_258.vac" : "fe090090.vac");
      return false;
    }
    return true;
  }
  if (a.travel <= 512000.0) return true;
  a.sounds.push_back(dead ? "fe0900c2.vac" : "fe090092.vac");
  return false;
}

// 0x46566: ENGAGE. Returns true when the ship set off (back to the bridge).
bool engage(Astro& a, int clock) {
  a.sounds.push_back(a.travel == 0 ? "beep1.mac" : "softbop.mac");
  if (a.info_tab == 1) a.engage_lit = true;  // 0x4661d: picture 70 at the button (0x210259: the COURSE tab)
  // 0x46566: the planet picture's colours (0x21035c + 0x184) go into the ship's block (+0xbc), pressed or not
  std::copy(a.planet.palette.begin(), a.planet.palette.end(), a.state->begin() + 0xbc);
  if (!may_go(a)) return false;
  const bool was_travelling = (*a.state)[0xc] != 0;
  set_course(a, clock);
  a.sounds.push_back("fe000287.vac");
  if (!was_travelling && a.mode == 0) a.film = "warpout1.fvf";  // (the caller picks among those shown so far)
  return true;
}

// 0x45f25 / 0x4605a: one step of a speed button (they repeat while held, faster and faster)
void speed_step(Astro& a, bool up, int clock) {
  if (a.speed_clock + 0x78 < clock) a.speed_interval = 100;
  if (a.speed_clock + a.speed_interval > clock) return;
  a.speed_interval -= a.speed_interval / 5;
  if (a.speed_interval < 0x18) a.speed_interval = 0x18;
  a.speed_clock = clock;
  a.sounds.push_back("beep14.mac");
  const bool fast = a.speed_interval == 0x18;
  if (a.mode == 0) {
    a.speed += (up ? 1 : -1) * (fast ? 0x1e : 10);
    if (a.speed > 0x3dd) a.speed = 0x3de;
    if (a.speed < 0x65) a.speed = 100;
  } else {
    a.speed_alt += (up ? 1 : -1) * (fast ? 3 : 1);
    if (a.speed_alt > 9) a.speed_alt = 10;
    if (a.speed_alt < 2) a.speed_alt = 1;
  }
  a.times = travel_time(speed_now(a), a.travel);
}

// the COURSE tab (0x4688e): the speed and the warp / impulse choice, ENGAGE and DISENGAGE
void draw_course(sprite::Canvas& c, Astro& a, const AstroFonts& f) {
  if (a.draw_engine) a.draw_engine(c);
  blit(c, a, a.mode == 0 ? 71 : 73, 0x1de, 0x5d);
  blit(c, a, 75, 0x1de, 0x79);
  blit(c, a, a.engage_lit ? 70 : 84, 0x188, 0xa1);
  blit(c, a, 85, 0x188, 0xbd);
  char buf[32];
  int x;
  if (a.mode == 0) {  // 0x45e3d: the speed (only the chosen kind is written)
    x = 0x1a9;
    std::snprintf(buf, sizeof buf, "%.1f", double(a.speed) / 100.0);
  } else {
    x = 0x242;
    std::snprintf(buf, sizeof buf, "%d%%", a.speed_alt * 10);
  }
  fill(c, x, 0x61, x + 0x23, 0x73, 0x80);
  text(c, f.f4, x, 0x61, buf);
}

// the DISPLAY tab (0x46d4d): what the charts show; a bar lit (0x90) when on, dark (0xac) when off
void draw_display(sprite::Canvas& c, Astro& a, const AstroFonts& f) {
  blit(c, a, 77, 0x185, 0x1c);
  blit(c, a, 78, 0x185, 0xa4);
  static const char* kNames[9] = {"STARS", "GRID", "FEDERATION", "ROMULAN", "NEUTRAL", "NEBULA", "NONALIGNED", "INHABITED", "STARBASES"};
  static constexpr int kRows[9] = {0x66, 0x7e, 0xa9, 0xc1, 0xd9, 0xf1, 0x109, 0x134, 0x14c};
  for (int k = 0; k < 9; ++k) text(c, f.f4, 0x210, kRows[k], language::pack.get(kNames[k], "chart"));
  fill(c, 0x18e, 0x66, 0x208, 0x78, (a.display & 2) ? 0x90 : 0xac);
  fill(c, 0x18e, 0x7e, 0x208, 0x90, (a.display & 1) ? 0x90 : 0xac);
  for (int k = 0; k < 5; ++k) fill(c, 0x1a7, k * 0x18 + 0xa9, 0x208, k * 0x18 + 0xbb, ((a.kinds >> k) & 1) ? 0x90 : 0xac);
  fill(c, 0x1a7, 0x134, 0x208, 0x146, (a.display & 4) ? 0x90 : 0xac);
  fill(c, 0x1a7, 0x14c, 0x208, 0x15e, (a.display & 8) ? 0x90 : 0xac);
}

// 0x45a23: a DISPLAY switch; Data says what it did
void display_press(Astro& a, int item) {
  auto rebuild = [&] { set_view(a, a.view); };
  switch (item) {
    case 0: a.display ^= 2; a.sounds.push_back((a.display & 2) ? "fe090055.vac" : "fe090057.vac"); break;
    case 1: a.display ^= 1; a.sounds.push_back((a.display & 1) ? "fe090058.vac" : "fe090059.vac"); break;
    case 7: a.display ^= 4; rebuild(); a.sounds.push_back((a.display & 4) ? "fe090064.vac" : "fe090065.vac"); break;
    case 8: a.display ^= 8; rebuild(); a.sounds.push_back((a.display & 8) ? "fe090068.vac" : "fe090069.vac"); break;
    default: {
      const int k = item - 2;
      a.kinds ^= std::uint16_t(1 << k);
      rebuild();
      static const char* kOn[5] = {"fe09005a.vac", "fe09005c.vac", "fe09005e.vac", "fe090060.vac", "fe090062.vac"};
      static const char* kOff[5] = {"fe09005b.vac", "fe09005d.vac", "fe09005f.vac", "fe090061.vac", "fe090063.vac"};
      a.sounds.push_back(((a.kinds >> k) & 1) ? kOn[k] : kOff[k]);
      break;
    }
  }
}

// The kept chart drawn again from its items with the original's drawing (the chart's check).
void replay_chart(sprite::Canvas& c, const Astro& a) {
  const ChartScene& ch = a.chart;
  fill(c, 10, 0x13, 0x183, 0x155, 0x80);
  for (const ChartItem& it : ch.items) {
    switch (it.kind) {
      case ChartItem::Line:
        if (it.shape == 1) {
          if (it.iy0 == it.iy1) hline(c, it.iy0, std::min(it.ix0, it.ix1), std::max(it.ix0, it.ix1), it.colour);
          else vline(c, it.ix0, std::min(it.iy0, it.iy1), std::max(it.iy0, it.iy1), it.colour);
        } else {
          draw_line(c, it.ix0, it.iy0, it.ix1, it.iy1, it.colour);
        }
        break;
      case ChartItem::Dot:
        if (it.shape == 0) put(c, it.ix0, it.iy0, it.colour);
        else if (it.shape == 1) {
          put(c, it.ix0, it.iy0 - 1, it.colour);
          put(c, it.ix0 - 1, it.iy0, it.colour);
          put(c, it.ix0, it.iy0, it.colour);
          put(c, it.ix0 + 1, it.iy0, it.colour);
          put(c, it.ix0, it.iy0 + 1, it.colour);
        } else {
          for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
              if (dx || dy) put(c, it.ix0 + dx, it.iy0 + dy, it.colour);
        }
        break;
      case ChartItem::Picture:
        if (it.scale == 0x100) blit(c, a, it.pic, it.ix0, it.iy0);
        else blit_scaled(c, a, it.pic, it.ix0, it.iy0, it.scale);
        break;
      case ChartItem::Pixels:
        for (int k = 0; k < it.ix1; ++k) {
          const auto& [i, v] = ch.pixels[std::size_t(it.ix0 + k)];
          c.pixels[i] = v;
        }
        break;
    }
  }
}

void draw_panel(sprite::Canvas& c, Astro& a, const AstroFonts& f) {
  // the galaxy and sector charts kept for the graphics card
  a.chart.valid = false;
  a.planet_scene.valid = false;
  a.chart.items.clear();
  std::vector<std::uint8_t> before;
  a.chart.pixels.clear();
  a.chart.leftover.clear();
  if (a.enhance.record && a.view != 2) {
    before = c.pixels;
    a.chart.pics = &a.pics;
    a.chart.depth_range = (a.view == 0 ? 80.0f : 10.0f) * 32.0f * 1.7320508f;
    g_chart = &a.chart;
  }
  // 0x4d80b: the title, the view, the angles
  fill(c, 10, 0x13, 0x183, 0x155, 0x80);
  fill(c, 0x61, 0, 0x183, 0x12, 0x80);
  char buf[96];
  std::string name = a.u->sector_name(a.sel.sector);
  for (char& ch : name) ch = char(std::toupper(static_cast<unsigned char>(ch)));  // 0x167ea
  std::snprintf(buf, sizeof buf, "%s %d-%d-%d", name.c_str(), a.sx, a.sy, a.sz);
  text(c, f.f4, 0x65, 1, buf);
  if (a.sel.sector != -1 && a.view != 2) {  // 0x4e329: the selection's name, roughly centred
    std::string sel_name;
    if (const StarSystem* st = system_of(a, a.sel); st && a.sel.system != -1) sel_name = !st->text[0].empty() ? st->text[0] : st->name;
    else if (const SpecialPlace* q = special_of(a, a.sel); q && a.sel.special != -1) sel_name = q->name;
    sel_name = language::chart(sel_name);
    text(c, f.f2, 0xc7 - (has_wide(sel_name) ? width(f.f2, sel_name) / 2 : int(sel_name.size() >> 1) * 4), 0x1e, sel_name);
  }
  fill(c, 0x29, 0x158, 0x43, 0x16b, 0x80);
  std::snprintf(buf, sizeof buf, "@E: %03d", a.angle_b);
  text(c, f.f4, 0x10, 0x158, buf);
  fill(c, 0x165, 0x158, 0x17f, 0x16b, 0x80);
  std::snprintf(buf, sizeof buf, "@A: %03d", a.angle_a);
  text(c, f.f4, 0x145, 0x158, buf);
  // The charts draw with the clip box 0x159ec0, which is the whole screen (0, 0, 639, 479): at the
  // original's fixed viewing distances everything lands inside the chart's window. Zoomed in with the
  // mouse wheel (an OpenAFU enhancement) stars, lines' ends, pictures and labels land outside it too,
  // onto the panel around it, which is never drawn again, so they stay there and smear as the view
  // turns. Zoomed, what the chart puts outside its window is taken back off.
  const bool zoomed_in = a.view != 2 && a.enhance.zoom[a.view == 0 ? 0 : 1] != 1.0;
  std::vector<std::uint8_t> around;
  if (zoomed_in) around = c.pixels;
  if (a.view == 0) draw_galaxy(c, a, f);
  else if (a.view == 1) draw_sector(c, a);
  else draw_system(c, a, f);
  if (zoomed_in)
    for (int y = 0; y < 480; ++y)
      for (int x = 0; x < 640; ++x)
        if (x < a.chart.x0 || x > a.chart.x1 || y < a.chart.y0 || y > a.chart.y1) {
          const std::size_t i = std::size_t(y) * 640 + std::size_t(x);
          c.pixels[i] = around[i];
        }
  a.chart.valid = g_chart != nullptr;
  g_chart = nullptr;
  if (a.chart.valid) {  // the kept items drawn again as the original draws them: what they do not give
    sprite::Canvas r;
    r.pixels = std::move(before);
    replay_chart(r, a);
    for (int y = a.chart.y0; y <= a.chart.y1; ++y)
      for (int x = a.chart.x0; x <= a.chart.x1; ++x) {
        const std::size_t i = std::size_t(y) * 640 + std::size_t(x);
        if (r.pixels[i] != c.pixels[i]) a.chart.leftover.push_back(std::uint32_t(i));
      }
    a.chart.drawn = c.pixels;
  }
  // 0x4df8b: the selection's coordinates; 0x4e115: the ship's
  fill(c, 0xc1, 0x19d, 0x119, 0x1b2, 0x80);
  const std::array<int, 3> sel = a.view == 0 ? std::array<int, 3>{a.sx, a.sy, a.sz} : std::array<int, 3>{a.lx, a.ly, a.lz};
  for (int k = 0; k < 3; ++k) {
    std::snprintf(buf, sizeof buf, "%02d", sel[std::size_t(k)]);
    text(c, f.f2, 0xc5 + 0x20 * k, 0x1a1, buf);
  }
  fill(c, 0x13b, 0x19d, 0x193, 0x1b2, 0x80);
  if (a.state) {
    const std::int32_t px = r32(*a.state, 0x14), py = r32(*a.state, 0x18), pz = r32(*a.state, 0x1c);
    const std::array<int, 3> ship = a.view == 0 ? std::array<int, 3>{px / 20, py / 20, pz / 20} : std::array<int, 3>{px % 20, py % 20, pz % 20};
    for (int k = 0; k < 3; ++k) {
      std::snprintf(buf, sizeof buf, "%02d", ship[std::size_t(k)]);
      text(c, f.f2, 0x13e + 0x20 * k, 0x1a1, buf);
    }
  }
  // the buttons (0x47639): the five arrows, the three views, the coordinates' arrows, the rooms
  static constexpr int kArrows[5][3] = {{9, 374, 10}, {9, 445, 12}, {9, 374, 16}, {80, 374, 14}, {37, 402, 18}};
  for (const auto& k : kArrows) blit(c, a, k[2], k[0], k[1]);
  for (int k = 0; k < 3; ++k) blit(c, a, a.view == k ? 2 * k + 1 : 2 * k, 0x7c, 0x178 + 0x20 * k);
  for (int k = 0; k < 3; ++k) {
    blit(c, a, 6, 0xbf + 0x20 * k, 0x174);
    blit(c, a, 8, 0xbf + 0x20 * k, 0x1bd);
  }
  blit(c, a, 0x14, 0x1ea, 0x171);
  blit(c, a, 0x16, 0x1ea, 0x191);
  blit(c, a, 0x18, 0x1ea, 0x1b0);
  if (a.info_tab == 0) {  // 0x4465e
    blit(c, a, 69, 0x180, 0x18);
    fill(c, 0x187, 0x5b, 0x27d, 0x168, 0x80);
    draw_info(c, a, f);
  } else if (a.info_tab == 1) {
    draw_course(c, a, f);
  } else {
    draw_display(c, a, f);
  }
}

}  // namespace

void Projection::set(double a, double b, std::int32_t x, std::int32_t y, std::int32_t z, int screen_x, int screen_y,
                     std::int32_t dist) {
  // 0x53df1 / 0x5b20c: angles to 1/0x4000 of a turn, (deg << 14) / 360; the third angle is 0
  const int ua = int(std::uint16_t(std::int32_t(std::trunc(a * 16384.0 / 360.0))));
  const int ub = int(std::uint16_t(std::int32_t(std::trunc(b * 16384.0 / 360.0))));
  float sa, ca, sb, cb, sc, cc;
  sin_cos(ua, sa, ca);
  sin_cos(ub, sb, cb);
  sin_cos(0, sc, cc);
  const float l1c = sb * sa, l20 = sb * ca;
  m[0] = float(double(l1c) * sc + double(ca) * cc);
  m[1] = cb * sc;
  m[2] = float(double(l20) * sc - double(sa) * cc);
  m[3] = float(double(l1c) * cc - double(ca) * sc);
  m[4] = cb * cc;
  m[5] = float(double(sa) * sc + double(l20) * cc);
  m[6] = cb * sa;
  m[7] = -sb;
  m[8] = cb * ca;
  cx = x;
  cy = y;
  cz = z;
  sx = screen_x;
  sy = screen_y;
  distance = dist;
}

std::array<int, 2> Projection::point(std::int32_t x, std::int32_t y, std::int32_t z, float& depth) const {
  // 0x53f9c / 0x5b3ec / 0x540be
  const float vx = float((std::int16_t(x) - cx) * 0x20), vy = float((cy - std::int16_t(y)) * 0x20), vz = float((std::int16_t(z) - cz) * 0x20);
  const float ox = float(double(vz) * m[6] + double(vx) * m[0] + double(vy) * m[3]);
  const float oy = float(double(vz) * m[7] + double(vx) * m[1] + double(vy) * m[4]);
  const float oz = float(double(vz) * m[8] + double(vx) * m[2] + double(vy) * m[5]);
  depth = oz;
  const float focal = 80.0f * 32.0f;
  const float d = float(double(float(distance)) * 32.0 + focal + oz);
  const long double px = (long double)focal * ox / d, py = (long double)focal * oy / d;
  return {sx + int(std::int16_t(std::int32_t(px))), sy + int(std::int16_t(std::int32_t(py)))};  // chopped (0xb6dca)
}

std::array<float, 2> Projection::exact(std::int32_t x, std::int32_t y, std::int32_t z, float& depth) const {
  const float vx = float((std::int16_t(x) - cx) * 0x20), vy = float((cy - std::int16_t(y)) * 0x20), vz = float((std::int16_t(z) - cz) * 0x20);
  const float ox = float(double(vz) * m[6] + double(vx) * m[0] + double(vy) * m[3]);
  const float oy = float(double(vz) * m[7] + double(vx) * m[1] + double(vy) * m[4]);
  const float oz = float(double(vz) * m[8] + double(vx) * m[2] + double(vy) * m[5]);
  depth = oz;
  const double focal = 80.0 * 32.0;
  const double d = double(float(distance)) * 32.0 + focal + double(oz);
  return {float(sx + 0.5 + focal * ox / d), float(sy + 0.5 + focal * oy / d)};
}

std::array<int, 2> Projection::point(std::int32_t x, std::int32_t y, std::int32_t z) const {
  float d;
  return point(x, y, z, d);
}

void draw_line(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t colour) {
  // 0x34e62 / 0x34ef4
  auto in = [](int x, int y) { return std::int16_t(x) >= 0 && std::int16_t(x) <= 639 && std::int16_t(y) >= 0 && std::int16_t(y) <= 479; };
  if (!in(x0, y0) || !in(x1, y1)) return;
  if (y1 < y0) { std::swap(x0, x1); std::swap(y0, y1); }
  auto plot = [&](int x, int y) { c.pixels[std::size_t(y) * 640 + std::size_t(x)] = colour; };
  if (y1 == y0) {
    // 0x35007: a run of more than four pixels stops one short of its right end (the original's
    // byte / dword / byte fill counts its tail as x1 & 3)
    const int l = std::min(x0, x1), r = std::max(x0, x1);
    for (int x = l; x <= (l + 3 < r ? r - 1 : r); ++x) plot(x, y0);
    return;
  }
  if (x0 == x1) {
    for (int y = y0; y <= y1; ++y) plot(x0, y);
    return;
  }
  int step = 1, dx = x1 - x0;
  if (dx <= 0) { dx = -dx; step = -1; }
  const int dy = y1 - y0;
  int x = x0, y = y0;
  if (dx >= dy) {
    int e = 2 * dy - dx;
    for (int n = dx; n >= 0; --n) {
      plot(x, y);
      if (e >= 0) { ++y; e -= 2 * dx; }
      x += step;
      e += 2 * dy;
    }
  } else {
    int e = 2 * dx - dy;
    for (int n = dy; n >= 0; --n) {
      plot(x, y);
      if (e >= 0) { x += step; e -= 2 * dy; }
      ++y;
      e += 2 * dx;
    }
  }
}

bool open_astro(Astro& a, const Universe& u, std::vector<std::uint8_t>& state, const std::vector<std::uint8_t>& background,
                const std::vector<IndexedBitmap>& pics, int clock, const Selection* target) {
  const Selection previous = a.sel;
  const bool had_previous = a.u != nullptr;
  const std::int16_t autowarp_kind = a.autowarp_kind;
  a = Astro{};
  a.autowarp_kind = autowarp_kind;
  if (state.size() < 0x1d00 || pics.size() < 0x60) return false;
  a.u = &u;
  a.state = &state;
  a.pics = pics;
  a.screen.width = 640;
  a.screen.height = 480;
  a.screen.pixels = background;
  // 0x4828f: the view's state; a fresh one (+0x2102d4 set) starts turning, galaxy view, grid and stars
  if (state[at(0x2102d4)]) {
    a.turning = true;
    a.view = 0;
    a.speed = 500;
    a.speed_alt = 10;
    a.angle_a = 6;
    a.angle_b = 3;
    a.known_filter = 0;
    a.kinds = 0x1f;
    a.display = 3;
  } else {
    a.turning = state[at(0x2102d2)] != 0;
    a.view = state[at(0x21025b)];
    a.speed = r32(state, at(0x21025c));
    a.speed_alt = r32(state, at(0x210260));
    a.mode = state[at(0x21025a)];
    a.angle_a = r16(state, at(0x2102bc));
    a.angle_b = r16(state, at(0x2102be));
    a.known_filter = std::uint16_t(r16(state, at(0x2102cc)));
    a.kinds = std::uint16_t(r16(state, at(0x2102ce)));
    a.display = std::uint16_t(r16(state, at(0x2102d0)));
  }
  a.turn_clock = clock;
  a.turn_start_b = a.angle_b;
  a.turn_start_a = a.angle_a;
  a.turn_dir_a = -3;
  a.turn_dir_b = 0;
  // the selection: a target given (a sensor record), else the last one, else (fresh) where the ship
  // arrived last (+0x5c..+0x66); the view: the sector's, or the system's when a planet is picked
  const bool fresh = state[at(0x2102d4)] != 0 || !had_previous;
  const bool has_target = target && target->sector != -1;  // 0x4828f: param_1 != -1
  if (has_target) {
    a.sel = *target;
    a.view = 1;
  } else if (fresh) {
    a.sel = Selection{};
    a.sel.sector = r16(state, 0x5c);
    a.sel.system = r16(state, 0x5e);
    a.sel.planet = r16(state, 0x60);
    a.sel.moon = r16(state, 0x62);
    a.sel.special = r16(state, 0x64);
    a.sel.thing = r16(state, 0x66);
  } else {
    a.sel = previous;
  }
  if (a.sel.sector < 0 || a.sel.sector >= 0x200) a.sel.sector = std::int16_t(sector_index(r32(state, 0x14) / 20, r32(state, 0x18) / 20, r32(state, 0x1c) / 20));
  if (!has_target && (a.sel.system != -1 || a.sel.special != -1 || a.sel.thing != -1)) a.view = a.sel.planet == -1 ? 1 : 2;
  if (const int k = kind_of(a, a.sel); k != -1 && (k & 0x20) && system_pick_kind(a, a.sel) != -1) a.view = 2;
  state[at(0x2102d4)] = 0;
  place_selection(a);  // 0x48f70
  measure(a);          // 0x4920b, 0x49e6a, 0x4a040: the distance and the time to the selection (the system
                       // view's list does not measure, so without this a planet picked before reads 0 and
                       // ENGAGE only beeps)
  set_view(a, a.view);
  a.open = true;
  return true;
}

void start_autowarp(Astro& a, int speed) {
  a.autowarp = true;  // 0x43772(1): BRIDGE, COMPUTER and ENGINEERING off; warp
  a.mode = 0;
  if (speed != 0) a.speed = speed == 0x3de ? 0x3ac : speed;  // 0x43235: the engines' limit
  a.info_tab = 1;
  ++a.engine_start;
  measure(a);
  record_destination(a, target_of(a));  // 0x44776, then 0x51f8c(0x210310, 0x2102f0): remembered
  a.record_skip = a.sel;
  a.record_skip.object = -1;
}

void aim_astro(Astro& a, const Selection& place, int speed) {
  if (place.sector != -1) {
    a.sel = place;
    a.sel.moon = -1;
    a.view = 1;
    if (const int k = kind_of(a, a.sel); k != -1 && (k & 0x20) && system_pick_kind(a, a.sel) != -1) a.view = 2;
  } else if (a.sel.system != -1 || a.sel.special != -1 || a.sel.thing != -1) {
    a.view = a.sel.planet == -1 ? 1 : 2;
    if (const int k = kind_of(a, a.sel); k != -1 && (k & 0x20) && system_pick_kind(a, a.sel) != -1) a.view = 2;
  }
  place_selection(a);
  set_view(a, a.view);
  start_autowarp(a, speed);
}

bool astro_engage(Astro& a, int clock) { return engage(a, clock); }

void astro_tick(Astro& a, int clock) {
  a.clock = clock;
  if (!a.open || !a.turning) return;
  // 0x437d3: the view turns 1 degree every 0x13 ticks
  const int n = ((clock - a.turn_clock) / 0x13) % 0x168;
  if (a.turn_dir_a != 0) a.frac_a = 0;
  if (a.turn_dir_b != 0) a.frac_b = 0;
  if (a.turn_dir_b != 0) {
    int v = a.turn_start_b + (a.turn_dir_b < 1 ? -n : n);
    if (v < 0) v += 0x168; else if (v > 0x167) v -= 0x168;
    a.angle_b = v;
  }
  if (a.turn_dir_a != 0) {
    int v = a.turn_start_a + (a.turn_dir_a < 1 ? -n : n);
    if (v < 0) v += 0x168; else if (v > 0x167) v -= 0x168;
    a.angle_a = v;
  }
}

void draw_astro(sprite::Canvas& out, Astro& a, const AstroFonts& fonts) {
  if (!a.open) return;
  draw_panel(a.screen, a, fonts);
  out.pixels = a.screen.pixels;
}

int astro_press(Astro& a, int x, int y, int clock) {
  if (!a.open) return 0;
  a.chart_redrawn = true;
  a.engage_lit = false;
  auto in = [&](int x0, int y0, int x1, int y1) { return x >= x0 && x <= x1 && y >= y0 && y <= y1; };
  // the view buttons (0x43a75)
  for (int k = 0; k < 3; ++k)
    if (in(0x7c, 0x178 + 0x20 * k, 0xab, 0x197 + 0x20 * k)) { set_view(a, k); return 0; }
  // the five arrows (0x43cf0): a second press soon after the last starts the view turning
  static constexpr int kArrows[5][4] = {{9, 374, 99, 28}, {9, 445, 99, 28}, {9, 374, 28, 99}, {80, 374, 28, 99}, {37, 402, 43, 43}};
  for (int k = 0; k < 5; ++k) {
    if (!in(kArrows[k][0], kArrows[k][1], kArrows[k][0] + kArrows[k][2] - 1, kArrows[k][1] + kArrows[k][3] - 1)) continue;
    const bool twice = clock < a.last_arrow + 0x3c;
    a.sounds.push_back("softbop.mac");
    a.frac_a = a.frac_b = 0;  // (the arrows step from whole degrees, as the original)
    a.step_da = a.step_db = 0;  // (smooth turning: a single step glides in; see shown_angles)
    a.step_clock = clock;
    auto step = [](int& v, int d) {
      v += d;
      if (v > 0x167) v -= 0x168;
      if (v < 0) v += 0x168;
    };
    switch (k) {
      case 0: if (twice) { a.turning = true; a.turn_dir_b = 3; } else { a.turning = false; step(a.angle_b, 3); a.turn_dir_b = 0; a.step_db = 3; } break;
      case 1: if (twice) { a.turning = true; a.turn_dir_b = -3; } else { a.turning = false; step(a.angle_b, -3); a.turn_dir_b = 0; a.step_db = -3; } break;
      case 2: if (twice) { a.turning = true; a.turn_dir_a = 3; } else { a.turning = false; step(a.angle_a, 3); a.turn_dir_a = 0; a.step_da = 3; } break;
      case 3: if (twice) { a.turning = true; a.turn_dir_a = -3; } else { a.turning = false; step(a.angle_a, -3); a.turn_dir_a = 0; a.step_da = -3; } break;
      default:
        if (!a.turning) { a.angle_b = 6; a.angle_a = 3; }
        else { a.turning = false; a.turn_dir_a = 0; a.turn_dir_b = 0; }
        break;
    }
    a.turn_clock = clock;
    a.turn_start_a = a.angle_a;
    a.turn_start_b = a.angle_b;
    a.last_arrow = clock;
    return 0;
  }
  // the coordinates' arrows (0x440d7 ...): the sector in the galaxy, else the place in the sector
  for (int k = 0; k < 3; ++k) {
    const int x0 = 0xbf + 0x20 * k;
    const bool up = in(x0, 0x174, x0 + 0x1c, 0x191), down = in(x0, 0x1bd, x0 + 0x1c, 0x1da);
    if (!up && !down) continue;
    if (a.view == 2) return 0;
    a.sounds.push_back("beep14.mac");
    std::int32_t& v = a.view == 0 ? (k == 0 ? a.sx : k == 1 ? a.sy : a.sz) : (k == 0 ? a.lx : k == 1 ? a.ly : a.lz);
    const int top = a.view == 0 ? 7 : 0x13;
    v += up ? 1 : -1;
    if (v > top) v -= top + 1;
    if (v < 0) v += top + 1;
    coordinates_changed(a);
    return 0;
  }
  // the chart: the original's click (0x443fd) when the button comes up without dragging
  if (in(10, 0x13, 0x17f, 0x16e)) {
    a.drag = Astro::ChartDrag{true, false, x, y, a.angle_a + a.frac_a, a.angle_b + a.frac_b};
    return 0;
  }
  // the tabs (0x4465e SEE INFO, 0x4688e COURSE, 0x46d4d DISPLAY)
  if (in(0x185, 0x31, 0x1cc, 0x49)) { a.info_tab = 0; return 0; }
  if (in(0x1df, 0x31, 0x227, 0x49)) { a.info_tab = 1; ++a.engine_start; return 0; }
  if (in(0x237, 0x31, 0x27f, 0x49)) { a.info_tab = 2; return 0; }
  if (a.info_tab == 2) {
    static constexpr int kBoxes[9][4] = {{0x18e, 0x66, 0x209, 0x79},   {0x18e, 0x7e, 0x209, 0x91},   {0x1a7, 0xa9, 0x209, 0xbc},
                                         {0x1a7, 0xc1, 0x209, 0xd4},   {0x1a7, 0xd9, 0x209, 0xec},   {0x1a7, 0xf1, 0x209, 0x104},
                                         {0x1a7, 0x109, 0x209, 0x12f}, {0x18e, 0x134, 0x209, 0x147}, {0x18e, 0x14c, 0x209, 0x15f}};
    for (int k = 0; k < 9; ++k)
      if (in(kBoxes[k][0], kBoxes[k][1], kBoxes[k][2], kBoxes[k][3])) { display_press(a, k); return 0; }
  }
  if (a.info_tab == 1) {
    if (in(0x18b, 0x5d, 0x1dd, 0x99)) { a.mode = 0; ++a.engine_start; a.times = travel_time(speed_now(a), a.travel); return 0; }  // 0x45952
    if (in(0x228, 0x5d, 0x27d, 0x99)) { a.mode = 1; ++a.engine_start; a.times = travel_time(speed_now(a), a.travel); return 0; }
    if (in(0x1de, 0x5d, 0x21d, 0x78)) { speed_step(a, true, clock); return 0; }
    if (in(0x1de, 0x79, 0x21d, 0x96)) { speed_step(a, false, clock); return 0; }
    if (in(0x188, 0xa1, 0x27c, 0xbc)) return engage(a, clock) ? 4 : 0;
    if (in(0x188, 0xbd, 0x27c, 0xd8)) {  // 0x46847: DISENGAGE
      a.sounds.push_back("softbop.mac");
      if ((*a.state)[0xc]) {
        std::vector<std::uint8_t>& st8 = *a.state;
        st8[0xc] = 0;
        w32(st8, 8, 0);
        w32(st8, 0x10, 0);
        st8[0x7c] = 0;
      }
      return 0;
    }
  }
  if (!a.autowarp) {  // (off during an autowarp: window flag 0x10)
    if (in(0x1ea, 0x171, 0x260, 0x191)) return 1;
    if (in(0x1ea, 0x191, 0x260, 0x1b0)) return 2;
    if (in(0x1ea, 0x1b0, 0x260, 0x1d4)) return 3;
  }
  return 0;
}

namespace {
constexpr std::uint32_t kWarpRates[90] = {  // 0x160d3c: travel units a "1/10000 year" at warp 1.0 .. 9.9
    8760,     16644,    24528,    32412,    40296,    48180,    56064,    63948,    71832,    79716,    87600,    113004,
    138408,   163812,   189216,   214620,   240024,   265428,   290832,   316236,   341640,   396828,   452016,   507204,
    562392,   617580,   672768,   727956,   783144,   838332,   893520,   991632,   1089744,  1187856,  1285968,  1384080,
    1482192,  1580304,  1678416,  1776528,  1874640,  2030568,  2186496,  2342424,  2498352,  2654280,  2810208,  2966136,
    3122064,  3277992,  3433920,  3665184,  3896448,  4127712,  4358976,  4590240,  4821504,  5052768,  5284032,  5515296,
    5746560,  6068928,  6391296,  6713664,  7036032,  7358400,  7680768,  8003136,  8325504,  8647872,  8970240,  9401232,
    9832224,  10263216, 10694208, 11125200, 11556192, 11987184, 12418176, 12849168, 13280160, 13849560, 14445240, 15014640,
    15584040, 16153440, 16722840, 18834000, 21900000, 26744280};
constexpr std::uint32_t kImpulseRates[10] = {219, 438, 657, 876, 1095, 1314, 1533, 1752, 1971, 2190};  // 0x160ea4

// 0x63929: splits a number of units into three counts of a, b and c units; returns the rest (chopped)
int split3(double x, int a, int b, int c, int& p, int& q, int& r) {
  p = q = r = 0;
  if (x < double(a)) {
    if (x < double(b)) {
      r = int(x / c);
      x -= double(r * c);
    } else {
      q = int(x / b);
      x -= double(q * b);
      r = int(x / c);
      x -= double(r * c);
    }
  } else {
    p = int(x / a);
    x -= double(p * a);
    q = int(x / b);
    x -= double(q * b);
    r = int(x / c);
    x -= double(r * c);
  }
  return int(x);
}
}  // namespace

std::array<int, 6> travel_time(int speed, double units) {
  std::array<int, 6> t{};
  if (speed == 0) {
    t[0] = 999;
    return t;
  }
  std::uint32_t rate;
  if (speed > 10) {
    const int k = (speed / 100 - 1) * 10 + (speed % 100) / 10;
    rate = k >= 0 && k < 90 ? kWarpRates[k] : kWarpRates[89];
  } else {
    rate = kImpulseRates[std::clamp(speed - 1, 0, 9)];
  }
  if (units < double(rate)) {
    split3(units * 10000.0 / double(rate), 0x2c97, 0xbe, 3, t[3], t[4], t[5]);
  } else {
    split3(units / double(rate), 10000, 0x341, 0x1b, t[0], t[1], t[2]);
    const double done = double(rate) * double(t[0] * 10000 + t[1] * 0x341 + t[2] * 0x1b);
    if (done < units) split3((units - done) * 10000.0 / double(rate), 0x2c97, 0xbe, 3, t[3], t[4], t[5]);
  }
  if (t[5] > 0x3b) { t[5] -= 0x3c; ++t[4]; }
  if (t[4] > 0x3b) { t[4] -= 0x3c; ++t[3]; }
  if (t[3] > 0x17) { t[3] -= 0x18; ++t[2]; }
  if (t[2] > 0x1d) { t[2] -= 0x1e; ++t[1]; }
  if (t[1] > 0xb) { t[1] -= 0xc; ++t[0]; }
  return t;
}

int travel_tick(std::vector<std::uint8_t>& s, int clock) {
  if (s.size() < 0x25c || !s[0xc]) return 0;
  float eta = 0;
  std::memcpy(&eta, &s[4], 4);
  float done = eta > 0 ? float(double(clock - r32(s, 0)) * 0.005219887772412894 * 0.6583333333333333) / eta : 1.0f;
  if (done < 1.0f) {
    std::memcpy(&s[8], &done, 4);
    for (int k = 0; k < 3; ++k) {
      const std::int32_t from = r32(s, 0x20 + std::size_t(k) * 4), to = r32(s, 0x2c + std::size_t(k) * 4);
      w32(s, 0x14 + std::size_t(k) * 4, std::int32_t(double(from) + double(to - from) * double(done)));
    }
    return 0;
  }
  done = 1.0f;
  std::memcpy(&s[8], &done, 4);
  for (int k = 0; k < 3; ++k) {
    w32(s, 0x14 + std::size_t(k) * 4, r32(s, 0x2c + std::size_t(k) * 4));
    w32(s, 0x38 + std::size_t(k) * 4, r32(s, 0x50 + std::size_t(k) * 4));
  }
  w32(s, 0x10, 0);
  for (std::size_t k = 0; k < 6; ++k) w16(s, 0x5c + 2 * k, r16(s, 0x6c + 2 * k));
  w16(s, 0x6a, r16(s, 0x7a));
  s[0xc] = 0;
  // 0x5e10b: with the sensors working, the system counts as scanned
  const int id = r16(s, 0x68);
  if (id != -1) {
    const std::size_t at_known = kKnown + std::size_t(id) * 2;
    if (at_known < s.size()) s[at_known] |= 0xc;
  }
  if (r16(s, 0x6a) == 0x83) return 8;
  if (r16(s, 0x5e) != -1) return 10;
  return 0;
}

void astro_hold(Astro& a, int x, int y, int clock) {
  if (!a.open) return;
  if (a.drag.down) {  // dragging the chart: half a degree a pixel, the side nearest following the pointer
    const int dx = x - a.drag.x0, dy = y - a.drag.y0;
    if (!a.drag.turning && (std::abs(dx) > 4 || std::abs(dy) > 4)) {
      a.drag.turning = true;
      a.turning = false;  // (as the centre button: the turning stops)
      a.turn_dir_a = a.turn_dir_b = 0;
    }
    if (a.drag.turning) {
      auto set = [](double v, int& whole, double& part) {
        v = std::fmod(v, 360.0);
        if (v < 0) v += 360.0;
        whole = int(std::floor(v));
        part = v - whole;
        if (whole > 359) whole = 0, part = 0;
      };
      set(a.drag.a0 - 0.5 * dx, a.angle_a, a.frac_a);
      set(a.drag.b0 + 0.5 * dy, a.angle_b, a.frac_b);
    }
    return;
  }
  if (a.info_tab != 1) return;
  if (x >= 0x1de && x <= 0x21d && y >= 0x5d && y <= 0x78) speed_step(a, true, clock);
  else if (x >= 0x1de && x <= 0x21d && y >= 0x79 && y <= 0x96) speed_step(a, false, clock);
}

void astro_release(Astro& a, int x, int y) {
  if (!a.open || !a.drag.down) return;
  astro_hold(a, x, y, a.clock);  // (the view as far as the pointer got)
  const Astro::ChartDrag d = a.drag;
  a.drag = {};
  if (!d.turning) chart_click(a, d.x0, d.y0);
}

void close_astro(Astro& a) {
  a.engage_lit = false;
  if (!a.open || !a.state) return;
  std::vector<std::uint8_t>& s = *a.state;
  s[at(0x2102d4)] = 0;
  s[at(0x2102d2)] = a.turning ? 1 : 0;
  s[at(0x21025b)] = std::uint8_t(a.view);
  s[at(0x21025a)] = std::uint8_t(a.mode);
  s[at(0x210259)] = std::uint8_t(a.info_tab);
  w32(s, at(0x21025c), a.speed);
  w32(s, at(0x210260), a.speed_alt);
  w16(s, at(0x2102bc), std::int16_t(a.angle_a));
  w16(s, at(0x2102be), std::int16_t(a.angle_b));
  w16(s, at(0x2102cc), std::int16_t(a.known_filter));
  w16(s, at(0x2102ce), std::int16_t(a.kinds));
  w16(s, at(0x2102d0), std::int16_t(a.display));
  a.open = false;
}

}  // namespace afu::astro
