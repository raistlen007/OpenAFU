// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/language.h"
#include "afu/engineering/screen.h"

#include <algorithm>
#include <cstring>
#include <cstdio>
#include <string>

#include "afu/away/panel.h"
#include "afu/away/speech.h"

namespace afu::engineering {
namespace {

// 0x1621ac: the pages' labels (rectangle, text in font 2 at its corner + (1, 2))
struct Label { int x0, y0, x1, y1; const char* text; };
constexpr Label kLabels[59] = {
    {260, 37, 309, 51, "Shields"}, {370, 37, 417, 54, "Repair"}, {506, 37, 550, 52, "Power"}, {260, 176, 317, 189, "Nacelles"},
    {260, 59, 343, 72, "Dorsal Fore"}, {260, 86, 347, 99, "Ventral Fore"}, {260, 113, 334, 126, "Dorsal Aft"}, {260, 140, 338, 154, "Ventral Aft"},
    {260, 198, 291, 212, "Port"}, {260, 225, 333, 238, "Starboard"}, {260, 275, 345, 292, "Engineering"}, {260, 302, 352, 319, "Lateral"},
    {260, 37, 317, 54, "Sensors"}, {370, 37, 417, 54, "Repair"}, {506, 37, 550, 54, "Power"}, {260, 60, 363, 76, "Saucer Lateral"},
    {260, 86, 343, 103, "Long Range"}, {260, 114, 362, 130, "E.Hull Lateral"}, {260, 141, 365, 157, "Lwr Platform"}, {260, 168, 337, 184, "Aft Lateral"},
    {260, 37, 317, 51, "Phasers"}, {260, 258, 332, 276, "Torpedoes"}, {370, 37, 417, 54, "Repair"}, {370, 258, 417, 275, "Repair"},
    {506, 37, 550, 52, "Power"}, {506, 258, 557, 272, "Loaded"}, {260, 59, 304, 72, "Dorsal"}, {260, 86, 308, 99, "Ventral"},
    {260, 113, 315, 126, "Forward"}, {260, 140, 282, 154, "Aft"}, {260, 167, 290, 181, "Port"}, {260, 194, 333, 208, "Starboard"},
    {260, 281, 362, 294, "Forward"}, {260, 308, 330, 321, "Aft"}, {260, 336, 349, 349, "Total"}, {254, 38, 355, 51, "Tractor Beams"},
    {258, 182, 370, 198, "Computer Cores"}, {370, 37, 417, 54, "Repair"}, {506, 37, 550, 52, "Power"}, {261, 60, 293, 73, "Main"},
    {261, 87, 316, 100, "Forward"}, {261, 140, 350, 156, "Life Support"}, {261, 206, 365, 223, "Engineering"}, {261, 232, 290, 247, "Port"},
    {261, 259, 333, 272, "Starboard"}, {370, 37, 417, 54, "Repair"}, {506, 37, 550, 52, "Power"}, {260, 59, 331, 76, "Port Warp"},
    {260, 86, 331, 103, "Stb. Warp"}, {260, 114, 352, 130, "Main Impulse"}, {260, 141, 352, 157, "Port Impulse"}, {260, 168, 349, 184, "Stb. Impulse"},
    {260, 194, 363, 211, "EPS Pwr Grid"}, {257, 223, 446, 236, "Matter/Antimatter Reactor"}, {317, 246, 363, 262, "Repair"}, {317, 304, 428, 321, "Reactor Output"},
    {479, 223, 594, 237, "Fusion Reactors"}, {507, 246, 553, 262, "Repair"}, {507, 304, 619, 321, "Reactor Output"}};

// 0x161364: the bars' places and flags
struct BarPlace { int x, y, flags; };
constexpr BarPlace kBars[70] = {
    {372, 60, 0x11}, {511, 60, 0x21}, {372, 114, 0x11}, {511, 114, 0x21}, {372, 87, 0x11}, {511, 87, 0x21}, {372, 141, 0x11}, {511, 141, 0x21},
    {372, 198, 0x11}, {511, 198, 0x21}, {372, 225, 0x11}, {511, 225, 0x21}, {372, 276, 0x11}, {511, 276, 0x21}, {372, 303, 0x11}, {511, 303, 0x21},
    {372, 60, 0x11}, {511, 60, 0x21}, {372, 87, 0x11}, {511, 87, 0x21}, {372, 114, 0x11}, {511, 114, 0x21}, {372, 141, 0x11}, {511, 141, 0x21},
    {372, 168, 0x11}, {511, 168, 0x21}, {372, 60, 0x11}, {511, 60, 0x21}, {372, 87, 0x11}, {511, 87, 0x21}, {372, 114, 0x11}, {511, 114, 0x21},
    {372, 141, 0x11}, {511, 141, 0x21}, {372, 168, 0x11}, {511, 168, 0x21}, {372, 195, 0x11}, {511, 195, 0x21}, {372, 281, 0x11}, {511, 280, 0x1000},
    {372, 308, 0x11}, {511, 307, 0x1000}, {372, 60, 0x11}, {511, 60, 0x21}, {372, 87, 0x11}, {511, 87, 0x21}, {372, 141, 0x11}, {511, 141, 0x21},
    {372, 205, 0x11}, {511, 205, 0x21}, {372, 232, 0x11}, {511, 232, 0x21}, {372, 259, 0x11}, {511, 259, 0x21}, {372, 60, 0x11}, {511, 60, 0x24},
    {372, 87, 0x11}, {511, 87, 0x24}, {372, 114, 0x11}, {511, 114, 0x21}, {372, 141, 0x11}, {511, 141, 0x21}, {372, 168, 0x11}, {511, 168, 0x21},
    {372, 195, 0x11}, {511, 195, 0x821}, {511, 267, 0x11}, {511, 325, 0x222}, {321, 267, 0x11}, {321, 325, 0x228}};

// 0x1628f4: the frames round the rows (colour 0x84)
struct Frame { int x0, y0, x1, y1; };
constexpr Frame kFrames[38] = {
    {257, 56, 632, 78}, {257, 110, 632, 132}, {257, 83, 632, 105}, {257, 137, 632, 159}, {257, 194, 632, 216}, {257, 221, 632, 243},
    {257, 272, 632, 294}, {257, 299, 632, 321}, {257, 56, 632, 78}, {257, 83, 632, 105}, {257, 110, 632, 132}, {257, 137, 632, 159},
    {257, 164, 632, 186}, {257, 56, 632, 78}, {257, 83, 632, 105}, {257, 110, 632, 132}, {257, 137, 632, 159}, {257, 164, 632, 186},
    {257, 191, 632, 213}, {257, 277, 626, 299}, {257, 304, 626, 326}, {257, 332, 626, 354}, {257, 56, 632, 78}, {257, 83, 632, 105},
    {257, 137, 632, 159}, {257, 201, 632, 223}, {257, 228, 632, 250}, {257, 255, 632, 277}, {257, 56, 632, 78}, {257, 83, 632, 105},
    {257, 110, 632, 132}, {257, 164, 632, 186}, {257, 137, 632, 159}, {257, 191, 632, 213}, {257, 240, 442, 354}, {257, 240, 314, 354},
    {447, 240, 632, 354}, {447, 240, 503, 354}};

// 0x6bc86 / 0x6c603: per page the two diagram pictures (0x162648 entries), the labels, bars and frames
struct Page { int pic_a, pic_b, label0, label1, frame0, frame1, bar0, bar1; };
constexpr Page kPages[5] = {{0, 1, 0x2d, 0x3a, 0x1c, 0x25, 0x36, 0x45}, {2, 3, 0x14, 0x22, 0xd, 0x15, 0x1a, 0x29},
                            {4, 5, 0, 0xb, 0, 7, 0, 0xf}, {6, 7, 0xc, 0x13, 8, 0xc, 0x10, 0x19}, {8, 9, 0x23, 0x2c, 0x16, 0x1b, 0x2a, 0x35}};
// 0x162648: picture places and their eng01b.mrg pieces
struct Placed { int x, y, piece; };
constexpr Placed kPictures[13] = {{15, 34, 27}, {15, 195, 28}, {15, 34, 33}, {15, 195, 34}, {15, 34, 31}, {15, 195, 32}, {15, 34, 29},
                                  {15, 195, 30}, {15, 34, 25}, {15, 195, 26}, {448, 241, 35}, {259, 241, 36}, {5, 393, 40}};
// 0x1627b4: the tabs (selected piece, plain piece, place)
struct Tab { int lit, plain, x, y; };
constexpr Tab kTabs[5] = {{17, 22, 139, 20}, {16, 21, 139, 54}, {15, 20, 139, 89}, {14, 19, 139, 124}, {13, 18, 139, 159}};
constexpr int kShieldOrder[8] = {0, 6, 1, 7, 2, 4, 5, 3};  // 0x164bac

std::string shown(const std::string& label) { return language::pack.get(label, "engineering"); }

void put(sprite::Canvas& c, int x, int y, std::uint8_t v) {
  if (x >= 0 && y >= 0 && x < c.width && y < c.height) c.pixels[std::size_t(y) * std::size_t(c.width) + std::size_t(x)] = v;
}
void fill(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t v) {  // ClearRows 0x14a94 (inclusive)
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x) put(c, x, y, v);
}
void vline(sprite::Canvas& c, int x, int y0, int y1, std::uint8_t v) {  // 0x350ce
  if (y0 > y1) std::swap(y0, y1);
  for (int y = y0; y <= y1; ++y) put(c, x, y, v);
}
void hline(sprite::Canvas& c, int y, int x0, int x1, std::uint8_t v) {  // 0x35106
  if (x0 > x1) std::swap(x0, x1);
  for (int x = x0; x <= x1; ++x) put(c, x, y, v);
}
void piece(Screen& s, int k, int x, int y) {  // 0x36113
  if (k >= 0 && std::size_t(k) < s.pieces.size()) away::blit(s.canvas, s.pieces[std::size_t(k)], x, y);
}

// 0x3228c: a bar
void draw_bar(Screen& s, Bar& b, const ShipSystems* ship) {
  sprite::Canvas& c = s.canvas;
  b.level = std::clamp(b.level, 0, 100);
  b.marker = std::clamp(b.marker, 0, 100);
  const int hi = b.flags >> 8;
  const int x = b.x, y = b.y;
  if (hi & 0x10) {  // 0x31e3a: ten slots (the torpedoes)
    b.marker = std::clamp(b.marker, 0, 10);
    b.level = std::clamp(b.level, 0, 10);
    piece(s, b.picture, x, y);
    for (int i = b.level; i < 10; ++i) {
      fill(c, x + 1 + i * 10, y + 1, x + i * 10 + 9, y + 0x11, 0x84);
      fill(c, x + i * 10 + 2, y + 2, x + i * 10 + 8, y + 0x10, 0x87);
      fill(c, x + i * 10 + 3, y + 3, x + i * 10 + 7, y + 0xf, 0x85);
    }
    if (b.marker != b.level && b.marker > 0) {
      const int m = b.marker;
      vline(c, (m - 1) * 10 + x, y + 1, y + 0x11, 0xad);
      vline(c, m * 10 + x, y + 1, y + 0x11, 0xad);
      hline(c, y + 1, x + (m - 1) * 10, x + m * 10, 0xad);
      hline(c, y + 0x12, x + (m - 1) * 10, x + m * 10, 0xad);
    }
    return;
  }
  vline(c, x - 4, y, y + 0xf, 0xad);
  vline(c, x - 3, y, y + 0xf, 0xad);
  piece(s, b.picture, x, y);
  const int q = b.level / 5, r = b.level % 5;
  if (q < 0x14) {
    for (int i = q + 1; i < 0x14; ++i) fill(c, i * 6 + x, y, i * 6 + x + 4, y + 0xf, 0x84);
    for (int j = r; j < 5; ++j) vline(c, q * 6 + x + j, y, y + 0xf, 0x84);
  }
  if (b.level == 0) {
    vline(c, x - 2, y, y + 0xf, 0);
    vline(c, x - 1, y, y + 0xf, 0);
  }
  if (b.marker != 0) {
    const int m = int(float(float(b.marker) / 100.0f * 118.0f)) + x;  // (chopped)
    if (x < m) {
      for (int i = 0; i < 7; ++i) hline(c, y + i, x - 2, m, 0xad);
      if (x + 4 <= m) hline(c, y + 6, x - 2, m - 5, 0xa9);
      if (x + 3 < m) hline(c, y + 6, m - 4, m, 0xad);
      if (x + 2 < m) hline(c, y + 7, m - 3, m, 0xad);
      if (x + 1 < m) hline(c, y + 8, m - 2, m, 0xad);
      if (x < m) hline(c, y + 9, m - 1, m, 0xad);
    }
    vline(c, m, y, y + 10, 0xae);
  }
  if ((hi & 2) && ship && b.unit >= 0 && std::size_t(b.unit) < ship->units.size()) {
    fill(c, x, y + 0x13, x + 4, y + 0x17, 0xd);
    int n = ship->units[std::size_t(b.unit)].i32(0x78) / 5;
    if (n == 0) n = 1;
    for (int i = 1; i <= n; ++i) fill(c, i * 6 + x, y + 0x13, i * 6 + x + 4, y + 0x17, 0x23);
    for (int i = n; i < 0x14; ++i) fill(c, i * 6 + x, y + 0x13, i * 6 + x + 4, y + 0x17, 0x10);
  }
}

void upload(Screen& s, int first, int count);
void load_bars(Screen& s) {
  if (!s.ship) return;
  for (std::size_t k = 0; k < 70; ++k) {
    s.bars[k].marker = s.ship->bars[k].marker;
    s.bars[k].level = s.ship->bars[k].level;
  }
}
}  // namespace

bool open_screen(Screen& s, const std::vector<std::uint8_t>& pic, const std::vector<std::uint8_t>& mrg,
                 const std::vector<std::uint8_t>* font0, const std::vector<std::uint8_t>* font2, ShipSystems& ship) {
  if (pic.size() < 768 + 640 * 480) return false;
  auto pieces = parse_mrg(mrg);
  if (!pieces || pieces->size() < 41) return false;
  s = Screen{};
  s.pieces = std::move(*pieces);
  std::memcpy(s.dac.data(), pic.data(), 768);
  upload(s, 0, 256);
  s.background.assign(pic.begin() + 768, pic.begin() + 768 + 640 * 480);
  s.canvas.width = 640;
  s.canvas.height = 480;
  s.canvas.pixels = s.background;
  if (font0) s.font0 = language::font(*font0);
  if (font2) s.font2 = language::font(*font2);
  s.ship = &ship;
  make_bars(ship);  // 0x70220
  for (int k = 0; k < 70; ++k) {
    Bar& b = s.bars[std::size_t(k)];
    b.unit = (k / 2) < 8 ? std::array{0, 6, 1, 7, 2, 4, 5, 3}[std::size_t(k / 2)] : k / 2;
    b.x = kBars[k].x;
    b.y = kBars[k].y;
    b.flags = kBars[k].flags;
    if (b.flags & 0x20) b.picture = 1;
    if (b.flags & 0x10) b.picture = 0;
    if (b.flags & 0x1000) {  // 0x6bc86
      b.picture = 37;
      ship.bars[std::size_t(k)] = {};
    }
  }
  s.page = 0;
  s.open = true;
  draw_page(s);
  return true;
}

void draw_page(Screen& s) {
  sprite::Canvas& c = s.canvas;
  fill(c, 0xfe, 0x1b, 0x27b, 0x165, 0);  // 0x3287c
  fill(c, 0xf5, 0x14, 0xf8, 0xc4, 0);
  // the buttons (BRIDGE, TACTICAL), DELEGATE with ON / OFF, the tabs
  piece(s, 10, 490, 390);  // (0x315c7: +0x38 when not pressed)
  piece(s, 9, 490, 424);
  piece(s, 3, 358, 389);
  piece(s, s.ship && s.ship->delegate ? 11 : 12, 368, 423);
  for (int k = 0; k < 5; ++k) piece(s, k == s.page ? kTabs[k].lit : kTabs[k].plain, kTabs[k].x, kTabs[k].y);
  const Page& p = kPages[s.page];
  if (s.font2)
    for (int k = p.label0; k <= p.label1; ++k) away::draw_text(c, *s.font2, kLabels[k].x0 + 1, kLabels[k].y0 + 2, shown(kLabels[k].text));
  load_bars(s);
  for (int k = p.bar0; k <= p.bar1; ++k) {
    Bar& b = s.bars[std::size_t(k)];
    draw_bar(s, b, s.ship);
    b.drawn_marker = b.marker;
    b.drawn_level = b.level;
  }
  for (int k = p.frame0; k <= p.frame1; ++k) {  // 0x317c4
    vline(c, kFrames[k].x0, kFrames[k].y0, kFrames[k].y1, 0x84);
    vline(c, kFrames[k].x1, kFrames[k].y0, kFrames[k].y1, 0x84);
    hline(c, kFrames[k].y0, kFrames[k].x0, kFrames[k].x1, 0x84);
    hline(c, kFrames[k].y1, kFrames[k].x0, kFrames[k].x1, 0x84);
  }
  for (int k : {p.pic_a, p.pic_b, 12}) piece(s, kPictures[k].piece, kPictures[k].x, kPictures[k].y);
  if (s.page == 0)
    for (int k : {10, 11}) piece(s, kPictures[k].piece, kPictures[k].x, kPictures[k].y);
}

void draw_changed_bars(Screen& s) {
  const Page& p = kPages[s.page];
  load_bars(s);
  for (int k = p.bar0; k <= p.bar1; ++k) {
    Bar& b = s.bars[std::size_t(k)];
    if (b.marker != b.drawn_marker || b.level != b.drawn_level || ((b.flags >> 8) & 2)) draw_bar(s, b, s.ship);
    b.drawn_marker = b.marker;
    b.drawn_level = b.level;
  }
}

void draw_total_power(Screen& s) {
  if (!s.ship) return;
  ShipSystems& ship = *s.ship;
  const int asked = field(ship, 0xb8), pool = field(ship, 0x90), used = field(ship, 0xbc);
  if (s.total_drawn == std::array{asked, pool, used}) return;
  sprite::Canvas& c = s.canvas;
  fill(c, 0x94, 0xee, 0xee, 0x164, 0);
  auto text = [&](int x, int y, const std::string& t, std::uint8_t ink) {
    if (s.font0) away::draw_text(c, *s.font0, x, y, t, ink);
  };
  auto num = [](int v) { return std::to_string(int((long double)v / 1.334L)); };
  // red: the power the systems ask for
  int v = asked;
  std::string t = v < 0 ? "---" : num(v);
  int n = 0;
  if (v > 0) {
    v = std::min(v, 0x960);
    n = int((long double)v / 2400.0L * 100.0L);
    for (int i = 0; i < n; ++i)
      if ((i & 1) && i < 100) hline(c, 0x163 - i, 0x9d, 0xb1, 0xd);
  }
  text(0xa0, 0x159 - n, t, 0xd);
  // green: the pool left over
  v = pool - asked;
  if (v > 0x960) {
    t = std::to_string(0x707) + "+";
    v = 0x960;
  } else {
    t = v < 0 ? "---" : num(v);
  }
  n = 0;
  if (v > 0) {
    n = int((long double)v / 2400.0L * 100.0L);
    if (0x61 < n) n = 100;
    for (int i = 0; i < n; ++i)
      if ((i & 1) && i < 100) hline(c, 0x163 - i, 0xb4, 0xcf, 0x10);
  }
  text(0xb8, 0x159 - n, t, 0x10);
  // blue: the power in use
  t = used < 0 ? "---" : num(used);
  n = 0;
  if (used > 0) {
    n = int((long double)used / 10380.0L * 100.0L);
    for (int i = 0; i < n && i < 100; ++i)
      if (i & 1) hline(c, 0x163 - i, 0xd2, 0xe6, 0x23);
  }
  text(0xd2, 0x159 - n, t, 0x23);
  s.total_drawn = {asked, pool, used};
}

namespace {

void upload(Screen& s, int first, int count) {  // 0x71a4c
  for (int k = first; k < first + count && k < 256; ++k)
    s.palette[std::size_t(k)] = {std::uint8_t(s.dac[std::size_t(k) * 3] << 2), std::uint8_t(s.dac[std::size_t(k) * 3 + 1] << 2),
                                 std::uint8_t(s.dac[std::size_t(k) * 3 + 2] << 2)};
  s.palette_changed = true;
}

// 0x71b26: palette entries a..b rotated by one
void cycle(Screen& s, int a, int b) {
  std::array<std::uint8_t, 3> keep{s.dac[std::size_t(a) * 3], s.dac[std::size_t(a) * 3 + 1], s.dac[std::size_t(a) * 3 + 2]};
  if (b - a < 1)
    std::memmove(&s.dac[std::size_t(b + 1) * 3], &s.dac[std::size_t(b) * 3], std::size_t(a - b) * 3);
  else
    std::memmove(&s.dac[std::size_t(a) * 3], &s.dac[std::size_t(a + 1) * 3], std::size_t(b - a) * 3);
  for (int c = 0; c < 3; ++c) s.dac[std::size_t(b) * 3 + std::size_t(c)] = keep[std::size_t(c)];
  upload(s, std::min(a, b), std::abs(b - a) + 1);
}

// 0x71c37: the diagram parts of the page's units green, or red while they are damaged
void diagram_colours(Screen& s) {
  const Page& p = kPages[s.page];
  for (int k = p.bar0; k <= p.bar1; ++k) {
    const Bar& b = s.bars[std::size_t(k)];
    if (!(b.flags & 0x10) || !s.ship || b.unit < 0 || std::size_t(b.unit) >= s.ship->units.size()) continue;
    const Unit& u = s.ship->units[std::size_t(b.unit)];
    const int part = u.i32(0x2c);
    if (part < 0 || part > 255) continue;
    const int from = u.i32(0x60) < 1 ? 0x23 : 0x10;
    for (int c = 0; c < 3; ++c) s.dac[std::size_t(part) * 3 + std::size_t(c)] = s.dac[std::size_t(from) * 3 + std::size_t(c)];
  }
  upload(s, 1, 0xc);
}

// 0x71d68: the hovered unit's part blinks grey
void blink(Screen& s) {
  const int e = s.blink_entry;
  if (e <= 0 || e >= 0xd) return;
  const std::size_t i = std::size_t(e) * 3;
  if (int(i) != s.blink_saved) {
    if (s.dac[i] == 0x20 && s.dac[i + 1] == 0x20) {  // (0x210b31: already grey)
      s.blink_saved = -1;
    } else {
      s.blink_colour = {s.dac[i], s.dac[i + 1], s.dac[i + 2]};
      s.blink_saved = int(i);
    }
  }
  if (!s.blink_on) {
    s.dac[i] = s.dac[i + 1] = s.dac[i + 2] = 0x20;
  } else if (s.blink_saved != -1) {
    for (int c = 0; c < 3; ++c) s.dac[i + std::size_t(c)] = s.blink_colour[std::size_t(c)];
  }
  upload(s, e, 1);
}

constexpr int kInfoRows[6][3] = {{0x18d, 0x196, 0xa9}, {0x19d, 0x1a6, 0}, {0x1a9, 0x1b2, 0}, {0x1b5, 0x1be, 0}, {0x1c2, 0x1cb, 0}, {0x1d3, 0x1dc, 0xa1}};
void clear_info(Screen& s, bool first_coloured) {
  if (s.font0 && s.font0->wide && s.background.size() == s.canvas.pixels.size())  // higher letters reach beyond the rows
    for (std::size_t y = 0x188; y < 0x1e0; ++y)
      std::copy_n(s.background.begin() + std::ptrdiff_t(y * 640 + 100), 0xe7 - 100, s.canvas.pixels.begin() + std::ptrdiff_t(y * 640 + 100));
  for (int r = 0; r < 6; ++r) fill(s.canvas, 100, kInfoRows[r][0], 0xe6, kInfoRows[r][1], std::uint8_t(first_coloured ? kInfoRows[r][2] : 0));
}

std::string fmt(const char* f, double v) {
  char b[64];
  std::snprintf(b, sizeof b, f, v);
  return b;
}

// 0x6d22c: the info box for unit k
void info_box(Screen& s, int k, bool first) {
  if (!s.ship || k < 0 || std::size_t(k) >= s.ship->units.size()) return;
  const Unit& u = s.ship->units[std::size_t(k)];
  if (!first && s.info_unit == k && s.info_value == u.i32(0x30) && s.info_repair == u.i32(0x60)) return;
  s.info_unit = k;
  const int type = u.i32(0x20);
  float level = 0, eff = 0;
  if (type == 5 || type == 6) {
    level = float(u.i32(0x30)) / float(u.i32(0x38));
    eff = float(double(u.i32(0x78)) / 100.0);
  }
  if (type == 6) {
    if (0.95 <= double(level)) level = float((double(level) - 0.95) * 8.0 + 1.0);
    s.info_value = int((long double)eff * level * 100.0L);
  } else if (type == 5) {
    if (0.95 <= double(level)) level = float((double(level) - 0.95) * 16.0 + 1.0);
    s.info_value = int((long double)eff * level * 25.0L);
  } else {
    s.info_value = u.i32(0x30);
  }
  s.info_repair = u.i32(0x60);
  clear_info(s, true);
  auto text = [&](int x, int y, std::string t, std::uint8_t ink) {
    if (s.font0 && s.font0->wide)
      while (!t.empty() && x + away::text_width(*s.font0, t) > 0xe7) pop_letter(t);
    if (s.font0) away::draw_text(s.canvas, *s.font0, x, y, t, ink);
  };
  text(100, 0x18d, shown(u.name()), 0xad);
  if (u.i32(0x60) != 0) {
    text(100, 0x1d3, fmt("%3.4f ", double(float(double(s.info_repair) / 60.0))) + shown("minutes to repair"), 0xff);
  } else if (type == 2) {
    text(100, 0x19d, std::to_string(u.i32(0x38)), 0xad);
    text(0x86, 0x19d, shown("torps"), 0xad);
    text(100, 0x1a9, std::to_string(s.info_value), 0xad);
    text(0x86, 0x1a9, shown("loaded"), 0xad);
    const float t = float(u.i32(0x38)) * float(float(u.i32(0x40)) / 291.0f);
    text(100, 0x1b5, fmt("%3.3f", double(t)), 0xad);
    text(0x86, 0x1b5, shown("sec"), 0xad);
    text(100, 0x1c2, "2.35", 0xad);
    text(0x86, 0x1c2, shown("sec"), 0xad);
    text(100, 0x1d3, shown("100% OPERATIONAL"), 0xa3);
  } else {
    text(100, 0x19d, fmt("%3.2f", double((long double)u.i32(0x38) / 1.334L)), 0xad);
    text(0x86, 0x19d, shown("MW"), 0xad);
    text(100, 0x1a9, fmt("%3.2f", double((long double)s.info_value / 1.334L)), 0xad);
    text(0x86, 0x1a9, shown("MW"), 0xad);
    float t = float(u.i32(0x38)) * float(float(u.i32(0x40)) / 291.0f);
    text(100, 0x1b5, fmt("%3.3f", double(t)), 0xad);
    text(0x86, 0x1b5, shown("sec"), 0xad);
    t = float(u.i32(0x38)) * float(float(u.i32(0x44)) / 291.0f);
    text(100, 0x1c2, fmt("%3.3f", double(t)), 0xad);
    text(0x86, 0x1c2, shown("sec"), 0xad);
    text(100, 0x1d3, shown("100% OPERATIONAL"), 0xa3);
  }
}

// the hit test of the room's loop: the page's widgets in their order (buttons, delegate, tabs, labels,
// bars, frames, pictures); kind and index
struct Hit { int kind = 0, index = -1; };
Hit hit(const Screen& s, int x, int y) {
  auto in = [&](int x0, int y0, int x1, int y1) { return x0 < x && y0 < y && x < x1 && y < y1; };
  if (in(490, 390, 610, 423)) return {1, 0};
  if (in(490, 424, 610, 459)) return {1, 1};
  if (in(360, 391, 442, 454)) return {7, 3};
  for (int k = 0; k < 5; ++k)
    if (in(139, kTabs[k].y, 239, kTabs[k].y + (k == 4 ? 28 : 28))) return {5, k};
  const Page& p = kPages[s.page];
  for (int k = p.label0; k <= p.label1; ++k)
    if (in(kLabels[k].x0, kLabels[k].y0, kLabels[k].x1 + 2, kLabels[k].y1)) return {2, k};
  for (int k = p.bar0; k <= p.bar1; ++k)
    if (in(kBars[k].x - 7, kBars[k].y - 3, kBars[k].x + 0x7a, kBars[k].y + 0x15)) return {4, k};
  for (int k = p.frame0; k <= p.frame1; ++k)
    if (in(kFrames[k].x0, kFrames[k].y0, kFrames[k].x1, kFrames[k].y1)) return {3, k};
  for (int k : {p.pic_a, p.pic_b, 12}) {
    const Placed& q = kPictures[k];
    const auto& pc = s.pieces[std::size_t(q.piece)];
    if (in(q.x, q.y, q.x + pc.width, q.y + pc.height)) return {6, k};
  }
  return {};
}

// one pass of 0x72440: the dragged bar follows the mouse
void drag_bar(Screen& s) {
  if (s.drag < 0 || !s.ship) return;
  Bar& b = s.bars[std::size_t(s.drag)];
  if ((b.flags >> 8) & 8) return;
  if (b.unit < 0 || std::size_t(b.unit) >= s.ship->units.size()) return;
  Unit& u = s.ship->units[std::size_t(b.unit)];
  BarValue& v = s.ship->bars[std::size_t(s.drag)];
  const int mx = s.mouse_x, bx = b.x;
  int n = 0;
  float f = 0;
  if (bx < mx) {
    if (b.flags == 0x1000) {
      if (mx < bx + 100) {
        if (mx < bx + 1) {
          n = 0;
        } else if (mx < bx + 9) {
          n = 1;
          f = 0.1f;
        } else {
          f = float(double(float(mx - bx)) / 101.0);
          n = int((long double)f * 10.0L + 0.5L);
        }
      } else {
        n = 10;
        f = 1.0f;
      }
    } else if (mx < bx + 0x77) {
      n = int((long double)float(double(float(mx - bx)) / 119.0 * 100.0));
      f = float(double(float(n)) / 98.0);
    } else {
      n = 100;
      f = 1.0f;
    }
  }
  if (b.flags & 0xf) {
    if ((b.flags & 0xf0) == 0x10) {
      const int want = int((long double)u.i32(0x70) * f);
      v.marker = std::min(n, v.level);
      u.set(0x64, want);
    } else if ((b.flags & 0xf0) == 0x20) {
      if (!((b.flags >> 8) & 2) || u.i32(0x60) == 0) {
        v.marker = n;
        u.set(0x34, int((long double)u.i32(0x38) * f));
      }
    }
  }
  if (b.flags == 0x1000) {
    v.marker = std::clamp(n, 0, 10);
    u.set(0x34, n);
  }
}

void weapons_count(Screen& s) {  // the torpedoes left (WEAPONS page)
  if (s.page != 1 || !s.ship) return;
  fill(s.canvas, 0x15e, 0x150, 0x1a4, 0x15e, 0);
  if (s.font2) away::draw_text(s.canvas, *s.font2, 0x15e, 0x150, std::to_string(field(*s.ship, 0xa0)));
}

}  // namespace

void step(Screen& s, std::int32_t clock) {
  if (!s.ship) return;
  s.clock = clock;
  if (s.blink_entry != 0 && s.blink_at < clock) {
    s.blink_on = !s.blink_on;
    s.blink_at = clock + 0x24;
  }
  if (s.cycle_at < clock) {
    cycle(s, 0x77, 0x7f);
    cycle(s, 0x72, 0x68);
    cycle(s, 0x48, 0x52);
    diagram_colours(s);
    if (s.blink_entry != 0) blink(s);
    s.cycle_at = clock + 0x12;
  }
  drag_bar(s);
  draw_total_power(s);
  simulate(*s.ship, clock, 9);
  draw_changed_bars(s);
  weapons_count(s);
  // the hover (or, while dragging, the dragged bar's unit)
  const Hit h = s.drag >= 0 ? Hit{4, s.drag} : hit(s, s.mouse_x, s.mouse_y);
  if (h.kind == 4) {
    const int unit = s.bars[std::size_t(h.index)].unit;
    info_box(s, unit, s.drag < 0 && !s.info_shown);
    s.info_shown = true;
    if (s.drag < 0) s.blink_entry = s.ship->units[std::size_t(unit)].i32(0x2c);
  } else if (h.kind != 0) {
    s.blink_entry = 0;
    if (s.info_shown) {
      clear_info(s, true);
      s.info_shown = false;
    }
  } else {
    clear_info(s, true);
  }
}

void mouse_move(Screen& s, int x, int y) {
  s.mouse_x = x;
  s.mouse_y = y;
}

void mouse_down(Screen& s, int x, int y) {
  mouse_move(s, x, y);
  const Hit h = hit(s, x, y);
  if (h.kind == 4) {
    s.drag = h.index;
  } else if (h.kind == 5 && h.index != s.page) {  // 0x288ff: the page changes
    s.page = h.index;
    s.blink_entry = 0;
    draw_page(s);
  }
}

int mouse_up(Screen& s, int x, int y) {
  mouse_move(s, x, y);
  if (s.drag >= 0) {
    Bar& b = s.bars[std::size_t(s.drag)];
    b.drawn_marker = b.marker;
    b.drawn_level = b.level;
    s.drag = -1;
    return 0;
  }
  const Hit h = hit(s, x, y);
  if (h.kind == 1) return h.index == 0 ? 1 : 2;
  if (h.kind == 7 && s.ship) {  // 0x6bbe0
    ShipSystems& ship = *s.ship;
    ship.delegate = ship.delegate ? 0 : 1;
    if (ship.delegate) {
      ship.voices.push_back({6, false, false});
      ship.voices.push_back({9, false, true});
    }
    piece(s, ship.delegate ? 11 : 12, 368, 423);
    return 3;
  }
  return 0;
}

int press(Screen& s, int x, int y) {
  mouse_down(s, x, y);
  return mouse_up(s, x, y);
}

}  // namespace afu::engineering
