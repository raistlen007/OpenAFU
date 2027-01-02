// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/bridge/computer.h"
#include "afu/language.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "afu/away/load.h"
#include "afu/away/panel.h"
#include "afu/away/speech.h"
#include "afu/away/tricorder.h"
#include "afu/palette.h"

namespace afu::bridge {
namespace {

std::uint32_t u32(const std::vector<std::uint8_t>& f, std::size_t at) {
  std::uint32_t v = 0;
  if (at + 4 <= f.size()) std::memcpy(&v, &f[at], 4);
  return v;
}

struct Box { int x0, y0, x1, y1; };
// 0x5524d: the list's arrows, the text's arrows, the three buttons
constexpr Box kListUp{0x3d, 0x19c, 0x76, 0x1b8}, kListDown{0x3d, 0x1b8, 0x76, 0x1d4};
constexpr Box kTextUp{0xd9, 0x19c, 0x112, 0x1b8}, kTextDown{0xd9, 0x1b8, 0x112, 0x1d4};
constexpr Box kBridge{0x1ea, 0x172, 0x25a, 400}, kAstro{0x1ea, 0x192, 0x25a, 0x1b0}, kTactical{0x1ea, 0x1b2, 0x25a, 0x1d0};
bool inside(const Box& b, int x, int y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

int visible_children(const Library& lib, int entry) {  // 0x57915
  int n = 0;
  for (int c : lib.nodes[std::size_t(entry)].children)
    if (!(lib.nodes[std::size_t(c)].flags & 1)) ++n;
  return n;
}

void clear_rows_after(Computer& c, int row) {
  for (int k = row + 1; k < 15; ++k) c.rows[std::size_t(k)] = ComputerRow{};
}

// the children of `entry` that are not hidden into the rows from `next`, from child `from` on
void fill_children(Computer& c, int entry, int next, int from = 0) {
  const auto& kids = c.lib.nodes[std::size_t(entry)].children;
  for (std::size_t k = std::size_t(from); k < kids.size(); ++k) {
    const LibraryNode& n = c.lib.nodes[std::size_t(kids[k])];
    if (next < 15 && !(n.flags & 1)) {
      c.rows[std::size_t(next)] = ComputerRow{kids[k], n.children_count != 0, true, true};
      ++next;
    }
  }
}

void set_top_max(Computer& c, int entry, int next) {
  const int n = visible_children(c.lib, entry);
  c.top_max = n + next - 1 < 15 ? 0 : next + n - 15;
}

// 0x56aa6: the heading cut at 53 letters (back to a space), then the text (a line break, or two,
// makes a line of its own)
void break_lines(Computer& c, const LibraryNode& n) {
  c.heading.clear();
  c.text.clear();
  c.text_offset = 0;
  const std::string& h = n.heading;
  if (c.font) {
    auto lines = [&](const std::string& s, int width, std::vector<std::string>& out) {
      for (std::size_t at = 0; at < s.size() && c.heading.size() + c.text.size() < 0x400;) {
        if (s[at] == '\r' || s[at] == '\n') {  // one that ends a line, and one or two that make an empty one
          const std::size_t to = s.find_first_not_of(s[at], at);
          const std::size_t breaks = std::min(to, s.size()) - at;
          if (&out == &c.text) out.insert(out.end(), (breaks + 1) / 2, std::string());
          at += breaks;
          continue;
        }
        if (s[at] == ' ') { ++at; continue; }
        const std::size_t to = line_end(s, at, [&](std::size_t a, std::size_t b) { return away::text_width(*c.font, s.substr(a, b - a)) <= width; });
        out.push_back(s.substr(at, to - at));
        at = to;
      }
    };
    lines(h, 0x1b0, c.heading);
    lines(n.text, 0x1b0, c.text);
    return;
  }
  std::size_t p = 0, left = h.size();
  while (left != 0 && c.heading.size() < 0x400) {
    while (p < h.size() && (h[p] == ' ' || h[p] == '\r')) { ++p; --left; }
    int len = 0;
    std::size_t q = p;
    while (q < h.size() && h[q]) {
      ++len;
      ++q;
      if ((q < h.size() && h[q] == '\r') || len > 0x34) break;
    }
    if (len == 0x35)
      while (q > p && q < h.size() && h[q] != ' ' && h[q]) { --q; --len; }
    c.heading.push_back(h.substr(p, std::size_t(len)));
    p += std::size_t(len);
    left = left > std::size_t(len) ? left - std::size_t(len) : 0;
    if (len == 0 && p >= h.size()) break;
  }
  const std::string& t = n.text;
  p = 0;
  left = t.size();
  while (left != 0 && c.heading.size() + c.text.size() < 0x400) {
    int len;
    if (t[p] == '\r') {
      len = (p + 1 < t.size() && t[p + 1] == '\r') ? 2 : 1;
    } else {
      while (p < t.size() && t[p] == ' ') { ++p; --left; }
      std::size_t q = p;
      len = 0;
      do {
        ++len;
        ++q;
        if ((q < t.size() && t[q] == '\r') || len > 0x34) break;
      } while (q < t.size() && t[q]);
      if (len == 0x35)
        while (q > p && q < t.size() && t[q] != ' ' && t[q]) { --q; --len; }
    }
    c.text.push_back(t.substr(p, std::size_t(len)));
    p += std::size_t(len);
    left = left > std::size_t(len) ? left - std::size_t(len) : 0;
    if (p >= t.size()) break;
  }
}

void show_entry(Computer& c, int entry) {  // 0x567b9 (the drawing is in draw_computer)
  if (entry < 0 || entry >= int(c.lib.nodes.size())) return;
  if (entry != c.shown) {
    c.shown = entry;
    break_lines(c, c.lib.nodes[std::size_t(entry)]);
  }
  const LibraryNode& n = c.lib.nodes[std::size_t(entry)];
  c.visible = (n.flags & 2) && n.picture ? 0x10 - (int(n.picture->height) + 8) / 0x11 : 0x10;
}

void stamp_row(Computer& c, int row, int pic) {  // 0x5707d / 0x5515f: a row's tab, centred on (0x58, 0x42 + 23 row)
  if (row < 0 || c.pictures.size() < 2 || c.screen.pixels.empty()) return;
  const IndexedBitmap& p = c.pictures[std::size_t(pic)];
  away::blit(c.screen, p, 0x58 - int(p.width) / 2, row * 0x17 + 0x42 - int(p.height) / 2);
}

void click_row(Computer& c, int row) {  // 0x563b9
  if (row < 0 || row >= 15 || !c.rows[std::size_t(row)].shown) return;
  if (c.selected != -1) {
    stamp_row(c, c.selected, 0);
    c.selected = -1;
  }
  ComputerRow r = c.rows[std::size_t(row)];
  if (!r.child) {  // a row of the path: its children below it
    c.selected = row;
    c.top = 0;
    clear_rows_after(c, row);
    set_top_max(c, r.entry, row + 1);
    fill_children(c, r.entry, row + 1);
  } else if (!r.expandable) {
    c.selected = row;
  } else {  // a child with children: it joins the path, its children below
    c.top = 0;
    int last = row;
    while (last > 0 && c.rows[std::size_t(last)].child) --last;
    clear_rows_after(c, last);
    const int at = last + 1;
    c.selected = at;
    c.rows[std::size_t(at)] = ComputerRow{r.entry, true, true, false};
    set_top_max(c, r.entry, at + 1);
    fill_children(c, r.entry, at + 1);
  }
  const int e = c.rows[std::size_t(c.selected)].entry;
  if (e >= 0 && c.lib.nodes[std::size_t(e)].has_heading) show_entry(c, e);  // (+8 set, even to "")
}

void scroll_list(Computer& c) {  // 0x570df
  if (c.selected != -1 && c.rows[std::size_t(c.selected)].child) {
    stamp_row(c, c.selected, 0);
    c.selected = -1;
  }
  int last = 14;
  while (last > 0 && c.rows[std::size_t(last)].child) --last;
  clear_rows_after(c, last);
  fill_children(c, c.rows[std::size_t(last)].entry, last + 1, c.top);
}

// 0x55c3e: names in capitals; the accented letters become plain ones
std::string row_text(const std::string& s) {
  std::string out = s;
  if (has_wide(s)) {
    out.clear();
    each_letter(s, [&](const Letter& l) {
      const char32_t up = to_capital(l.code);
      if (up >= 0x100) append_wide(out, up);
      else out += char(up);
    });
    return out;
  }
  for (char& ch : out) {
    const unsigned char b = static_cast<unsigned char>(ch);
    if (!(b & 0x80)) { ch = char(std::toupper(b)); continue; }
    if (!language::pack.messages.empty()) {  // a language pack's texts are Latin-1
      if (b >= 0xe0 && b != 0xf7 && b != 0xff) ch = char(b - 0x20);
      continue;
    }
    if (b == 0x81) ch = char(0x9a);
    else if (b == 0x82 || b == 0x88 || b == 0x89 || b == 0x8a) ch = 'E';
    else if (b == 0x83 || b == 0x85) ch = 'A';
    else if (b == 0x84) ch = char(0x8e);
    else if (b == 0x87) ch = char(0x80);
    else if (b == 0x8b || b == 0x8c) ch = 'I';
    else if (b == 0x93) ch = 'O';
    else if (b == 0x94) ch = char(0x99);
    else if (b == 0x96 || b == 0x97) ch = 'U';
  }
  return out;
}

void fill(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t v) {  // 0x14a94, inclusive
  for (int y = std::max(0, y0); y <= std::min(c.height - 1, y1); ++y)
    for (int x = std::max(0, x0); x <= std::min(c.width - 1, x1); ++x) c.pixels[std::size_t(y * c.width + x)] = v;
}

void line(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t v) {  // 0x34e62
  const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
  for (int k = 0; k <= n; ++k) {
    const int x = n ? x0 + (x1 - x0) * k / n : x0, y = n ? y0 + (y1 - y0) * k / n : y0;
    if (x >= 0 && x < c.width && y >= 0 && y < c.height) c.pixels[std::size_t(y * c.width + x)] = v;
  }
}

}  // namespace

Library load_library(const std::vector<std::uint8_t>& db) {
  Library lib;
  const std::uint32_t count = u32(db, 0);
  if (count == 0 || db.size() < 4 + 4 * (std::size_t(count) + 1)) return lib;
  const std::size_t base = (std::size_t(count) + 1) * 4 + 4;
  std::vector<std::uint32_t> starts(count + 1);
  for (std::uint32_t k = 0; k <= count; ++k) starts[k] = u32(db, 4 + 4 * std::size_t(k));
  auto index_of = [&](std::uint32_t p) {
    auto it = std::lower_bound(starts.begin(), starts.end() - 1, p);
    return it != starts.end() - 1 && *it == p ? int(it - starts.begin()) : -1;
  };
  auto text_at = [&](std::uint32_t p, std::uint32_t end) {
    std::string s;
    if (p == 0) return s;
    for (std::size_t k = base + p; k < base + end && k < db.size() && db[k]; ++k) s += char(db[k]);
    return s;
  };
  lib.nodes.resize(count);
  for (std::uint32_t k = 0; k < count; ++k) {
    const std::uint32_t start = starts[k], end = starts[k + 1];
    const std::size_t rec = base + start;
    if (rec + 0x14 > db.size()) continue;
    LibraryNode& n = lib.nodes[k];
    std::int16_t kids;
    std::memcpy(&kids, &db[rec], 2);
    n.children_count = kids;
    n.flags = db[rec + 2];
    n.name = text_at(u32(db, rec + 4), end);
    n.heading = text_at(u32(db, rec + 8), end);
    n.has_heading = u32(db, rec + 8) != 0;
    n.text = text_at(u32(db, rec + 0xc), end);
    if (const std::uint32_t p = u32(db, rec + 0x10); p) {
      if (n.flags & 4) n.place = text_at(p, end);
      else if (base + p + 4 <= db.size()) {
        IndexedBitmap b;
        b.width = db[base + p] | db[base + p + 1] << 8;
        b.height = db[base + p + 2] | db[base + p + 3] << 8;
        const std::size_t sz = std::size_t(b.width) * b.height;
        if (b.width && b.height && base + p + 4 + sz <= db.size()) {
          b.pixels.assign(db.begin() + std::ptrdiff_t(base + p + 4), db.begin() + std::ptrdiff_t(base + p + 4 + sz));
          n.picture = std::move(b);
        }
      }
    }
    for (int j = 0; j < kids; ++j) n.children.push_back(index_of(u32(db, rec + 0x14 + 4 * std::size_t(j))));
    std::erase(n.children, -1);
  }
  return lib;
}

bool open_computer(Computer& c, away::LoadedRoom& r, const std::vector<std::uint8_t>& db, const away::ComputerState& state) {
  c = Computer{};
  c.lib = load_library(db);
  // Localize only the open display copy. Place coordinates, state and
  // topic IDs remain those of the player's computer.db.
  if (!language::pack.messages.empty()) {
    for (auto& node : c.lib.nodes) {
      node.name = language::pack.get(node.name, "computer");
      node.heading = language::pack.get(node.heading, "computer");
      node.text = language::pack.get(node.text, "computer");
      std::replace(node.text.begin(), node.text.end(), '\n', '\r');
      std::replace(node.heading.begin(), node.heading.end(), '\n', '\r');
    }
  }
  if (c.lib.nodes.empty()) return false;
  if (auto f = away::find_game_file(r.folders, "compute1.pic"))
    if (auto p = parse_mrg(*f)) c.pictures = std::move(*p);
  if (c.pictures.size() < 14) return false;
  // 0x57381: an entry whose bit is set in the computer's state is hidden (the others too, at random,
  // when the ship's systems are below 100: not native, the ship is undamaged)
  for (std::size_t k = 0; k < c.lib.nodes.size(); ++k) {
    const bool bit = k / 8 < state.bits.size() && (state.bits[k / 8] >> (k % 8) & 1);
    if (bit) c.lib.nodes[k].flags |= 1;
    else c.lib.nodes[k].flags &= std::uint8_t(~1);
  }
  // 0x56011: the root on the first row, its children below
  c.rows[0] = ComputerRow{0, true, true, false};
  fill_children(c, 0, 1);
  c.selected = 0;
  c.font.reset();
  if (language::pack.letters)
    if (auto f = away::find_game_file(r.folders, "font2.fon")) c.font = language::font(*f);
  show_entry(c, 0);
  c.screen.width = 640;
  c.screen.height = 480;
  c.screen.pixels = r.room.background;
  c.open = true;
  return true;
}

void draw_computer(sprite::Canvas& out, Computer& c, const Font& blue, const Font& white, int clock) {
  if (c.screen.pixels.size() != std::size_t(640 * 480)) return;
  sprite::Canvas& canvas = c.screen;
  // 0x56172: the list
  fill(canvas, 0xe, 0x2e, 0xa7, 0x34, 0x80);
  int header_x = 0x19;
  for (int k = 0; k < 15; ++k) {
    const int y = k * 0x17;
    fill(canvas, 0xf, y + 0x37, 0xa7, y + 0x4c, 0x80);
    const ComputerRow& row = c.rows[std::size_t(k)];
    if (!row.shown || row.entry < 0) continue;
    std::string t = row_text(c.lib.nodes[std::size_t(row.entry)].name);
    int x;
    const Font* f;
    if (!row.child) {
      header_x = k * 5 + 0x19;
      x = header_x;
      f = &blue;
    } else {
      x = header_x + 5;
      f = &white;
    }
    if (row.expandable && row.child) {  // the ">" of a topic with more under it
      line(canvas, 0xa1, y + 0x44, 0xa4, y + 0x41, 0xff);
      line(canvas, 0xa1, y + 0x3e, 0xa4, y + 0x41, 0xff);
    }
    while (!t.empty() && away::text_width(*f, t) > 0xa1 - x - 2) pop_letter(t);  // 0x16824
    away::draw_text(canvas, *f, x, y + 0x3d, t);
  }
  if (c.selected != -1) {  // 0x5707d: the selected row's tab (compute1.pic 1)
    const IndexedBitmap& p = c.pictures[1];
    away::blit(canvas, p, 0x58 - int(p.width) / 2, c.selected * 0x17 + 0x42 - int(p.height) / 2);
  }
  // 0x567b9: the entry: the heading centred on 0x19f, the picture, the text from x 0xc8, 17 apart
  fill(canvas, 0xc4, 0x37, 0x27f, 0x164, 0x80);
  int y = 0x3e;
  for (std::size_t k = 0; k < c.heading.size() && y < 0x156; ++k, y += 0x11)
    away::draw_text(canvas, blue, 0x19f - away::text_width(blue, c.heading[k]) / 2, y, c.heading[k]);
  if (c.shown >= 0) {
    const LibraryNode& n = c.lib.nodes[std::size_t(c.shown)];
    if ((n.flags & 2) && n.picture) {
      y += 10;
      away::blit(canvas, *n.picture, 0x19f - int(n.picture->width) / 2, y);
      y += int(n.picture->height) + 10;
    } else {
      y += 0x11;
    }
  }
  for (int k = c.text_offset; k < int(c.text.size()) && y < 0x156; ++k, y += 0x11)
    away::draw_text(canvas, blue, 0xc8, y, c.text[std::size_t(k)]);
  // the buttons (0x1c959): their picture, the pressed one for a moment, the dimmed one when off
  const bool held = clock < c.pressed_until;
  auto button = [&](const Box& b, int id, int normal, int down, int off, bool enabled) {
    const int pic = !enabled && off >= 0 ? off : (held && c.pressed == id ? down : normal);
    away::blit(canvas, c.pictures[std::size_t(pic)], b.x0, b.y0);
  };
  const bool list_up = c.top != 0, list_down = c.top < c.top_max;
  const bool text_up = c.selected != -1 && c.text_offset != 0;
  const bool text_down = c.selected != -1 && !(int(c.text.size()) - c.visible < c.text_offset);
  button(kListUp, 0, 2, 3, 12, list_up);
  button(kListDown, 1, 4, 5, 13, list_down);
  button(kTextUp, 2, 2, 3, 12, text_up);
  button(kTextDown, 3, 4, 5, 13, text_down);
  button(kBridge, 4, 6, 7, -1, true);
  button(kAstro, 5, 8, 9, -1, true);
  button(kTactical, 6, 10, 11, -1, true);
  if (out.pixels.size() == canvas.pixels.size()) out.pixels = canvas.pixels;
}

int computer_press(Computer& c, int x, int y, int clock, std::string& sound) {
  auto press = [&](int id) {
    c.pressed = id;
    c.pressed_until = clock + 0x123 / 10;
  };
  // the rows (0x5524d: 15 windows (0x12, 0x38 + 23k)-(0x9e, 0x4d + 23k), 0x5515f)
  for (int k = 0; k < 15; ++k)
    if (x >= 0x12 && x <= 0x9e && y >= k * 0x17 + 0x38 && y <= k * 0x17 + 0x4d) {
      sound = "level2.mac";
      stamp_row(c, k, 0);
      click_row(c, k);
      return 0;
    }
  if (inside(kListUp, x, y)) {  // 0x54f1d
    if (c.top == 0) return 0;
    press(0);
    --c.top;
    scroll_list(c);
    sound = "softbop.mac";
    return 0;
  }
  if (inside(kListDown, x, y)) {  // 0x54f7d
    if (!(c.top < c.top_max)) return 0;
    press(1);
    ++c.top;
    scroll_list(c);
    sound = "softbop.mac";
    return 0;
  }
  if (inside(kTextUp, x, y)) {  // 0x54fe3
    if (c.selected == -1 || c.text_offset < 1) return 0;
    press(2);
    sound = "softbop.mac";
    --c.text_offset;
    return 0;
  }
  if (inside(kTextDown, x, y)) {  // 0x5508e
    if (c.selected == -1 || int(c.text.size()) - c.visible < c.text_offset) return 0;
    press(3);
    sound = "softbop.mac";
    ++c.text_offset;
    return 0;
  }
  if (inside(kBridge, x, y)) { press(4); sound = "beep7.mac"; return 1; }  // 0x54d8c
  if (inside(kAstro, x, y)) {  // 0x54dbf: an entry with a place gives astrogation its target
    press(5);
    sound = "beep7.mac";
    c.target.clear();
    if (c.shown >= 0 && (c.lib.nodes[std::size_t(c.shown)].flags & 4)) c.target = c.lib.nodes[std::size_t(c.shown)].place;
    return 2;
  }
  if (inside(kTactical, x, y)) { press(6); sound = "beep7.mac"; return 3; }  // 0x54eea
  return 0;
}

}  // namespace afu::bridge
