// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/away/tricorder.h"
#include "afu/language.h"

#include <algorithm>
#include <cstring>

#include "afu/away/speech.h"

namespace afu::away {
namespace {

std::uint32_t u32(const std::vector<std::uint8_t>& f, std::size_t at) {
  std::uint32_t v = 0;
  if (at + 4 <= f.size()) std::memcpy(&v, &f[at], 4);
  return v;
}

// the windows (0x40d2c), relative to the device
struct Box { int x0, y0, x1, y1; };
constexpr Box kPageUp{0x30, 0x76, 0x4a, 0x9c}, kPageDown{0x30, 0xc0, 0x4a, 0xe6};
constexpr Box kPrev{0xb3, 0x145, 0xd8, 0x160}, kNext{0x103, 0x145, 0x128, 0x160};
constexpr Box kResume{0x100, 0x1b3, 0x178, 0x1dc}, kSwitch{0x31, 0x12a, 0x48, 0x169};
constexpr Box kPageNo{0x32, 0xa5, 0x46, 0xb6}, kPages{0x32, 0x104, 0x46, 0x115};
constexpr Box kReadingNo{0xe2, 0x149, 0xf6, 0x15a}, kReadings{0x14e, 0x149, 0x162, 0x15a};
constexpr Box kText{0x79, 0x61, 0x157, 0x11f};
constexpr int kLinesPerPage = ((kText.y1 - kText.y0) - 0x10) / 0x14 + 1;  // 9
constexpr int kChars = ((kText.x1 - kText.x0) - 8) / 8;                   // 26

bool inside(const Box& b, int x, int y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

void blit(sprite::Canvas& c, const IndexedBitmap& p, int x, int y) {
  for (std::uint32_t r = 0; r < p.height; ++r)
    for (std::uint32_t k = 0; k < p.width; ++k) {
      const std::uint8_t v = p.pixels[r * p.width + k];
      const int tx = x + int(k), ty = y + int(r);
      if (v != kBitmapTransparent && tx >= 0 && tx < c.width && ty >= 0 && ty < c.height)
        c.put(tx, ty, v);
    }
}

// 0x5efac on a conversation record: each line cut to the window's width in the text font
void show_conversation(Tricorder& t) {
  t.lines.clear();
  t.picture.reset();
  t.first_lines = kLinesPerPage;
  const std::string all = t.conversation_text ? t.conversation_text(t.index) : std::string();
  if (all.empty()) {
    t.lines = {language::pack.get("No available conversations.")};
  } else {
    std::size_t p = 0;
    while (p < all.size()) {
      std::size_t q = all.find('\n', p);
      if (q == std::string::npos) q = all.size();
      const std::string line = all.substr(p, q - p);
      if (t.font) for (auto& l : wrap_words(*t.font, line, (kText.x1 - kText.x0) - 16)) t.lines.push_back(l);
      else t.lines.push_back(line);
      if (q < all.size()) t.lines.push_back(std::string());  // a line end leaves an empty line (0x5efac)
      p = q + 1;
    }
  }
}

// 0x40180: the last page index for these lines
int last_page(const Tricorder& t) {
  int on_page = 0, limit = t.first_lines, pages = 0;
  for (std::size_t k = 0; k < t.lines.size(); ++k) {
    ++on_page;
    if (limit < on_page) {
      ++pages;
      on_page = 1;
      limit = kLinesPerPage;
    }
  }
  return pages;
}

// 0x4132a: show reading `id` (or, with id -1, the list's current one)
void show(Tricorder& t, ComputerState& c, const std::vector<std::uint8_t>& db, std::int32_t id) {
  t.lines.clear();
  t.picture.reset();
  t.first_lines = kLinesPerPage;
  std::int32_t want = id;
  if (id == -1) want = t.index >= 0 && t.index < int(t.list.size()) ? t.list[std::size_t(t.index)] : -1;
  const TricorderReading* r = want == -1 ? nullptr : find_reading(want);
  if (id != -1 && r) {  // 0x5760f: the computer learns it (newest first)
    computer_learn(c, id);
    t.list.clear();
    for (std::int32_t v : c.readings)
      if (v / 10000 == t.sector) t.list.push_back(v);
    t.index = -1;
    for (std::size_t k = 0; k < t.list.size(); ++k)
      if (t.list[k] == id) { t.index = int(k); break; }
  }
  if (r)
    if (auto e = library_entry(db, r->entry)) {
      if (!language::pack.messages.empty())  // as in the library computer
        for (std::string* s : {&e->heading, &e->text}) {
          *s = language::pack.get(*s, "computer");
          std::replace(s->begin(), s->end(), '\n', '\r');
        }
      t.lines = library_lines(*e, kChars, language::pack.letters ? t.font : nullptr, (kText.x1 - kText.x0) - 8);
      t.picture = e->picture;
    }
  if (t.picture) t.first_lines -= (int(t.picture->height) + 0x16) / 0x14;
  t.page = 0;
  t.offset = 0;
  t.pages = last_page(t);
}

}  // namespace

std::optional<LibraryEntry> library_entry(const std::vector<std::uint8_t>& db, int index) {
  const std::uint32_t count = u32(db, 0);
  if (index < 0 || std::uint32_t(index) >= count) return std::nullopt;
  const std::uint32_t start = u32(db, 4 + 4 * std::size_t(index)), end = u32(db, 8 + 4 * std::size_t(index));
  const std::size_t base = (std::size_t(count) + 1) * 4 + 4;
  if (end < start || base + end > db.size()) return std::nullopt;
  auto text_at = [&](std::uint32_t p) {
    std::string s;
    if (p < start || p >= end) return s;
    for (std::size_t k = base + p; k < base + end && db[k]; ++k) s += char(db[k]);
    return s;
  };
  LibraryEntry e;
  const std::size_t rec = base + start;
  e.name = text_at(u32(db, rec + 4));
  e.heading = text_at(u32(db, rec + 8));
  e.text = text_at(u32(db, rec + 0xc));
  if (const std::uint32_t p = u32(db, rec + 0x10); p >= start && p + 4 <= end) {
    IndexedBitmap b;
    b.width = db[base + p] | db[base + p + 1] << 8;
    b.height = db[base + p + 2] | db[base + p + 3] << 8;
    const std::size_t n = std::size_t(b.width) * b.height;
    if (b.width && b.height && base + p + 4 + n <= db.size()) {
      b.pixels.assign(db.begin() + std::ptrdiff_t(base + p + 4), db.begin() + std::ptrdiff_t(base + p + 4 + n));
      e.picture = std::move(b);
    }
  }
  return e;
}

const std::vector<TricorderReading>& tricorder_readings() {
  static const std::vector<TricorderReading> k = {
      {20010, 215, 216}, {20020, 215, 217}, {20030, 215, 218}, {20040, 215, 219}, {20050, 215, 220}, {20060, 215, 221},
      {20070, 215, 222}, {20080, 215, 223}, {20090, 215, 224}, {20100, 215, 225}, {20110, 215, 226}, {20120, 215, 227},
      {20130, 215, 228}, {20000, 215, 229}, {30000, 230, 231}, {30001, 230, 232}, {30010, 230, 233}, {30030, 230, 234},
      {30031, 230, 235}, {30032, 230, 236}, {30033, 230, 237}, {30034, 230, 238}, {30090, 230, 239}, {30100, 230, 240},
      {30110, 230, 241}, {40010, 245, 246}, {40020, 245, 247}, {40030, 245, 248}, {40040, 245, 249}, {40050, 245, 250},
      {40000, 245, 251}, {50010, 242, 243}, {50000, 242, 244}, {60000, 254, 255}, {70000, 252, 253}};
  return k;
}

const TricorderReading* find_reading(std::int32_t id) {
  for (const auto& r : tricorder_readings())
    if (r.id == id) return &r;
  return nullptr;
}

void computer_set_bit(ComputerState& c, int n, bool on) {
  if (n < 0 || n >= 0x800) return;
  const std::uint8_t bit = std::uint8_t(1u << (n & 7));
  if (on) c.bits[std::size_t(n) >> 3] |= bit;
  else c.bits[std::size_t(n) >> 3] &= std::uint8_t(~bit);
}

void computer_learn(ComputerState& c, std::int32_t id) {
  const TricorderReading* r = find_reading(id);
  if (!r || std::find(c.readings.begin(), c.readings.end(), id) != c.readings.end()) return;
  computer_set_bit(c, r->entry, false);
  computer_set_bit(c, r->seen, false);
  c.readings.insert(c.readings.begin(), id);
  if (c.raw.size() < 0x21c) c.raw.resize(0x21c, 0);
  // the pairs move down one (the first word of the new first pair stays as it was), the id goes in
  const int n = int(u32(c.raw, 0x100)) + 1;
  auto put = [&](std::size_t at, std::uint32_t v) { if (at + 4 <= c.raw.size()) std::memcpy(&c.raw[at], &v, 4); };
  put(0x100, std::uint32_t(n));
  for (int k = n - 2; k >= 0; --k) {
    put(0x104 + 8 * std::size_t(k + 1), u32(c.raw, 0x104 + 8 * std::size_t(k)));
    put(0x108 + 8 * std::size_t(k + 1), u32(c.raw, 0x108 + 8 * std::size_t(k)));
  }
  put(0x108, std::uint32_t(id));
}

std::vector<std::uint8_t> computer_block(const ComputerState& c) {
  std::vector<std::uint8_t> b = c.raw;
  b.resize(0x21c, 0);
  std::copy(c.bits.begin(), c.bits.end(), b.begin());
  return b;
}

ComputerState parse_computer_block(const std::vector<std::uint8_t>& b) {
  ComputerState c;
  c.raw = b;
  if (b.size() < 0x104) return c;
  std::copy(b.begin(), b.begin() + 0x100, c.bits.begin());
  const std::uint32_t n = u32(b, 0x100);
  for (std::uint32_t k = 0; k < n && 0x104 + 8 * std::size_t(k) + 8 <= b.size(); ++k)
    c.readings.push_back(std::int32_t(u32(b, 0x104 + 8 * std::size_t(k) + 4)));
  return c;
}

std::vector<std::string> library_lines(const LibraryEntry& e, int chars, const Font* measure, int width) {
  std::vector<std::string> out;
  auto measured = [&](const std::string& s, std::size_t from) {
    return line_end(s, from, [&](std::size_t a, std::size_t b) { return text_width(*measure, s.substr(a, b - a)) <= width; });
  };
  // the heading: leading spaces and line ends skipped, cut at `chars` (back to a space)
  std::string h = e.heading;
  std::size_t p = 0;
  while (p < h.size()) {
    while (p < h.size() && (h[p] == ' ' || h[p] == '\r')) ++p;
    if (p >= h.size()) break;
    if (measure) {
      const std::size_t to = measured(h, p);
      out.push_back(h.substr(p, to - p));
      p = to;
      continue;
    }
    std::size_t n = 0, q = p;
    while (q < h.size()) {
      ++n;
      ++q;
      if (q >= h.size() || h[q] == '\r' || int(n) >= chars) break;
    }
    if (int(n) == chars)
      while (q > p && q < h.size() && h[q] != ' ') { --q; --n; }
    out.push_back(h.substr(p, n));
    p += n;
  }
  // the text
  const std::string& s = e.text;
  p = 0;
  while (p < s.size() && out.size() < 320) {
    std::size_t n;
    if (s[p] == '\r') {
      n = (p + 1 < s.size() && s[p + 1] == '\r') ? 2 : 1;
      out.push_back(std::string());
      if (n == 2) out.back() = "";
      p += n;
      continue;
    }
    while (p < s.size() && s[p] == ' ') ++p;
    if (measure && p < s.size()) {
      const std::size_t to = measured(s, p);
      if (to > p) out.push_back(s.substr(p, to - p));
      p = to;
      if (p < s.size() && s[p] == '\n') ++p;
      continue;
    }
    std::size_t q = p;
    n = 0;
    bool no_space = true;
    do {
      ++n;
      ++q;
      if (q < s.size() && s[q] == ' ') no_space = false;
    } while (q < s.size() && s[q] != '\r' && int(n) < chars);
    if (int(n) == chars)
      while (q < s.size() && s[q] != ' ' && !no_space) { --q; --n; }
    out.push_back(s.substr(p, n));
    p += n;
  }
  return out;
}

void tricorder_open(Tricorder& t, ComputerState& c, const std::vector<std::uint8_t>& db, int sector, int reading) {
  t.sector = sector;
  t.conversations = false;
  t.index = 0;
  t.page = 0;
  t.pressed = -1;
  t.list.clear();
  for (std::int32_t v : c.readings)
    if (v / 10000 == sector) t.list.push_back(v);
  if (reading == 0x8000) {
    show(t, c, db, -1);
  } else {
    const int n = reading < 0 ? -reading : reading;
    for (int k = 9; k >= 0; --k)
      if (find_reading(sector * 10000 + n * 10 + k)) show(t, c, db, n * 10 + k + sector * 10000);
  }
  t.open = reading >= 0;
}

void tricorder_draw(sprite::Canvas& c, Tricorder& t, SpriteBank& bank, const Font& text, const Font& numbers) {
  if (!t.open) return;
  if (t.device) sprite::draw_sprite(c, t.device->s, bank);
  const int ox = t.origin_x, oy = t.origin_y;
  auto button = [&](const Box& b, int normal, int pressed, int off, bool disabled, int id) {
    const int pic = disabled ? off : (t.pressed == id ? pressed : normal);
    if (pic >= 0 && pic < int(t.pictures.size())) blit(c, t.pictures[std::size_t(pic)], ox + b.x0, oy + b.y0);
  };
  button(kPageUp, 3, 4, 2, t.page == 0, 0);
  button(kPageDown, 6, 7, 5, t.page == t.pages, 1);
  const int last = t.conversations ? std::max(0, t.conversation_count - 1) : int(t.list.size()) - 1;
  button(kPrev, 9, 10, 8, t.index <= 0, 2);
  button(kNext, 12, 13, 11, t.index >= last, 3);
  button(kResume, 14, 15, -1, false, 4);
  if (t.pictures.size() > 1) blit(c, t.pictures[t.conversations ? 1 : 0], ox + kSwitch.x0, oy + kSwitch.y0);
  // the text (0x4086b): from the window's top + 8, 20 apart; a picture first, centred
  for (int y = kText.y0; y <= kText.y1; ++y)
    for (int x = kText.x0; x <= kText.x1; ++x)
      if (ox + x >= 0 && ox + x < c.width && oy + y >= 0 && oy + y < c.height)
        c.put(ox + x, oy + y, 0);
  int y = kText.y0 + 8, count = kLinesPerPage;
  const std::size_t first = std::size_t(std::max(0, t.offset));
  if (t.page == 0 && t.picture) {
    blit(c, *t.picture, ox + ((kText.x0 + kText.x1) - int(t.picture->width)) / 2, oy + y);
    y += int(t.picture->height) + 6;
    count = t.first_lines;
  }
  for (int k = 0; k < count && first + std::size_t(k) < t.lines.size(); ++k, y += 0x14)
    draw_text(c, text, ox + kText.x0 + 4, oy + y, t.lines[first + std::size_t(k)]);
  // the numbers, centred in their windows
  auto number = [&](const Box& b, int v) {
    const std::string s = std::to_string(v);
    draw_text(c, numbers, ox + (b.x0 + b.x1 + 1) / 2 - text_width(numbers, s) / 2, oy + b.y0 + 3, s);
  };
  number(kPageNo, t.page + 1);
  number(kPages, t.pages + 1);
  number(kReadingNo, t.index + 1);
  number(kReadings, last + 1);
}

bool tricorder_press(Tricorder& t, ComputerState& c, const std::vector<std::uint8_t>& db, int x, int y,
                     std::string& sound) {
  x -= t.origin_x;
  y -= t.origin_y;
  const int last = t.conversations ? std::max(0, t.conversation_count - 1) : int(t.list.size()) - 1;
  if (inside(kPageUp, x, y) && t.page > 0) {  // 0x4042d
    t.pressed = 0;
    sound = "softbop.mac";
    --t.page;  // the start is counted again in whole pages (the first page's picture is not allowed for)
    t.offset = std::min<int>(t.page * kLinesPerPage, int(t.lines.size()));
  } else if (inside(kPageDown, x, y) && t.page != t.pages) {  // 0x40504
    t.pressed = 1;
    sound = "softbop.mac";
    t.offset += t.page == 0 ? t.first_lines : kLinesPerPage;
    ++t.page;
  } else if (inside(kPrev, x, y) && t.index > 0) {  // 0x405cc
    t.pressed = 2;
    sound = "softbop.mac";
    --t.index;
    if (!t.conversations) show(t, c, db, t.list[std::size_t(t.index)]);
    else { show_conversation(t); t.page = 0; t.offset = 0; t.pages = last_page(t); }
  } else if (inside(kNext, x, y) && t.index < last) {  // 0x4070f
    t.pressed = 3;
    sound = "softbop.mac";
    ++t.index;
    if (!t.conversations) show(t, c, db, t.list[std::size_t(t.index)]);
    else { show_conversation(t); t.page = 0; t.offset = 0; t.pages = last_page(t); }
  } else if (inside(kResume, x, y)) {  // 0x4084e: closes
    t.open = false;
    t.device.reset();
    return false;
  } else if (inside(kSwitch, x, y)) {  // 0x4021c: A readings / B conversations
    sound = "beep14.mac";
    t.conversations = !t.conversations;
    t.index = 0;
    t.picture.reset();
    t.first_lines = kLinesPerPage;
    if (!t.conversations) {
      show(t, c, db, -1);
    } else {
      show_conversation(t);
      t.page = 0;
      t.offset = 0;
      t.pages = last_page(t);
    }
  }
  return true;
}

void tricorder_release(Tricorder& t) { t.pressed = -1; }

}  // namespace afu::away
