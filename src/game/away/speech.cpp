// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/language.h"
#include "afu/away/speech.h"

#include <cstring>
#include <algorithm>

#include "afu/away/panel.h"

namespace afu::away {

std::optional<SpeechArt> load_speech_art(const LoadedRoom& r) {
  auto d = find_game_file(r.folders, "dialog.mrg");
  auto f = find_game_file(r.folders, "font2.fon");
  auto f0 = find_game_file(r.folders, "font0.fon");
  if (!d || !f || !f0) return std::nullopt;
  auto pics = parse_mrg(*d);
  auto font = language::font(*f);
  auto small = language::font(*f0);
  if (!pics || pics->size() < 9 || !font || !small) return std::nullopt;
  SpeechArt a;
  a.dialog = std::move(*pics);
  a.font = std::move(*font);
  a.small = std::move(*small);
  const IndexedBitmap& frame = a.dialog[8];
  a.fill = frame.pixels[std::size_t(frame.height / 2) * frame.width + frame.width / 2];
  return a;
}

std::uint8_t nearest(const FullPalette& pal, int r, int g, int b) {
  int best = 0, best_d = 1 << 30;
  for (int i = 0; i < 256; ++i) {
    const int dr = pal[std::size_t(i)].r - r, dg = pal[std::size_t(i)].g - g, db = pal[std::size_t(i)].b - b;
    const int d = dr * dr + dg * dg + db * db;
    if (d < best_d) { best_d = d; best = i; }
  }
  return std::uint8_t(best);
}

int text_width(const Font& f, const std::string& s) {
  int w = 0;
  each_letter(s, [&](const Letter& l) { if (const FontGlyph* g = f.glyph(l)) w += g->width; });
  return w;
}

std::vector<std::string> wrap(const Font& f, const std::string& text, int width) {
  // 0x5efac: a line grows a letter at a time while it is narrower than `width`, then goes back to the
  // last space (none: three letters back); a line break ends the line and adds an empty one; spaces
  // at the start of a line are skipped (the ctype table's space class, 0x102880 bit 2)
  auto space = [](char ch) { return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f'; };
  auto end = [](char ch) { return ch == 0 || ch == '\r' || ch == '\n'; };
  const std::size_t n = text.size();
  auto at = [&](std::size_t k) { return k < n ? text[k] : char(0); };
  std::vector<std::string> lines;
  std::size_t p = 0;
  while (space(at(p))) ++p;
  if (at(p) == 0) return {std::string()};
  if (has_wide(text)) {  // a language pack's: by letters, and not only at spaces
    while (at(p) != 0) {
      const std::size_t q = line_end(text, p, [&](std::size_t a, std::size_t b) { return text_width(f, text.substr(a, b - a)) < width; });
      lines.push_back(text.substr(p, q - p));
      p = q;
      if (at(q) == '\r' || at(q) == '\n') lines.emplace_back();
      while (space(at(p))) ++p;
    }
    return lines;
  }
  while (at(p) != 0) {
    std::size_t len = 1, q = p;
    while (text_width(f, text.substr(p, len)) < width) {
      ++len;
      ++q;
      if (end(at(q))) break;
    }
    std::size_t take = len - 1;
    if (!end(at(q))) {
      std::size_t k = len - 2;
      while (!space(at(p + k)) && k != 0) --k;
      take = k == 0 ? len - 3 : k;
    }
    lines.push_back(text.substr(p, take));
    p += take;
    if (at(q) == '\r' || at(q) == '\n') lines.emplace_back();
    while (space(at(p))) ++p;
  }
  return lines;
}

// word-by-word wrapping as the tricorder screen was measured with
std::vector<std::string> wrap_words(const Font& f, const std::string& text, int width) {
  std::vector<std::string> lines;
  if (has_wide(text)) {
    for (std::size_t p = 0; p < text.size();) {
      const std::size_t q = line_end(text, p, [&](std::size_t a, std::size_t b) { return text_width(f, text.substr(a, b - a)) <= width; });
      lines.push_back(text.substr(p, q - p));
      p = q;
      while (p < text.size() && text[p] == ' ') ++p;
      if (text.compare(p, 2, "\r\n") == 0) p += 2;
      else if (p < text.size() && (text[p] == '\n' || text[p] == '\r')) ++p;
    }
    return lines;
  }
  std::string line, word;
  auto flush_word = [&] {
    if (word.empty()) return;
    const std::string trial = line.empty() ? word : line + " " + word;
    if (!line.empty() && text_width(f, trial) > width) { lines.push_back(line); line = word; }
    else line = trial;
    word.clear();
  };
  for (char ch : text) {
    if (ch == ' ' || ch == '\n') { flush_word(); if (ch == '\n') { lines.push_back(line); line.clear(); } }
    else word += ch;
  }
  flush_word();
  if (!line.empty()) lines.push_back(line);
  return lines;
}

void draw_text(sprite::Canvas& c, const Font& f, int x, int y, const std::string& s, std::uint8_t ink) {
  each_letter(s, [&](const Letter& l) {
    const FontGlyph* g = f.glyph(l);
    if (!g) return;
    for (int gy = 0; gy < f.rows(*g); ++gy)
      for (int gx = 0; gx < g->width; ++gx) {
        const std::uint8_t v = g->pixels[std::size_t(gy * g->width + gx)];
        if (!v) continue;
        const int px = x + gx, py = y + g->top + gy;
        c.put(px, py, f.type == 0 ? ink : v);
      }
    x += g->width;
  });
}

void draw_frame(sprite::Canvas& c, const SpeechArt& art, int left, int top, int width, int height) {
  for (int y = top + 4; y < top + height - 4; ++y)
    for (int x = left + 4; x < left + width - 4; ++x)
      c.put(x, y, art.fill);
  const int right = left + width - 8, bottom = top + height - 8;
  for (int x = left + 8; x < right; x += 8) {
    blit(c, art.dialog[4], std::min(x, right - 8), top);
    blit(c, art.dialog[5], std::min(x, right - 8), bottom);
  }
  for (int y = top + 8; y < bottom; y += 8) {
    blit(c, art.dialog[6], left, std::min(y, bottom - 8));
    blit(c, art.dialog[7], right, std::min(y, bottom - 8));
  }
  blit(c, art.dialog[0], left, top);
  blit(c, art.dialog[1], right, top);
  // (0x1cd1d centres the corners on y1 - 4: the bottom ones sit a row above the bottom edge)
  blit(c, art.dialog[2], left, bottom - 1);
  blit(c, art.dialog[3], right, bottom - 1);
}

std::array<int, 4> draw_speech(sprite::Canvas& c, const SpeechArt& art, const std::vector<std::string>& lines, Actor* portrait,
                               SpriteBank& bank, int left, int top_at, int bottom) {
  int w = 0;
  for (const auto& l : lines) w = std::max(w, text_width(art.font, l));
  const int n = std::max<int>(1, int(lines.size()));
  // one or two lines: 64 + 24 per line with the text centred (the minimum size of 0x1e3d0);
  // the bottom stays above 211 on the away screen
  const int width = (w + 53 + 7) / 8 * 8;
  left = c.box_left(left, width, 23);
  // 0x1e3d0: rows 16 + 8 between, 16 above and 12 below inside (more above when under 78), rounded
  // up to 8 (0x1d5cb), + the frame; three or more lines: roundup(24n + 20, 8) + 16, text 24 down
  const int height = n <= 2 ? 64 + 24 * n : (24 * n + 20 + 7) / 8 * 8 + 16;
  const int top = std::min(top_at, bottom - height);
  const int text_top = n <= 2 ? top + 35 - 8 * (n - 1) : top + 24;
  draw_frame(c, art, left, top, width, height);
  for (int k = 0; k < int(lines.size()); ++k) draw_text(c, art.font, left + 37, text_top + 24 * k, lines[std::size_t(k)]);
  // the head's frame sits at half the box's height (0x1e3d0: window at -25, height / 2 - 19), the head
  // 54 below the frame's top
  const int frame_y = top + height / 2 - 27;
  blit(c, art.dialog[8], left - 23, frame_y);
  if (portrait) {
    Actor a = *portrait;
    const std::int16_t x = std::int16_t(left + kSpeechHeadX - 181), y = std::int16_t(frame_y + 54);
    std::memcpy(&a.s[sprite::spr::kX], &x, 2);
    std::memcpy(&a.s[sprite::spr::kY], &y, 2);
    sprite::draw_sprite(c, a.s, bank);
  }
  return {left, top, left + width - 1, top + height - 1};
}

std::vector<std::array<int, 4>> draw_requester(sprite::Canvas& c, const SpeechArt& art, const std::string& text,
                                               const std::vector<std::string>& buttons, Actor* icon, SpriteBank& bank,
                                               std::uint8_t, int left, int top, const Font* lit, int mouse_x, int mouse_y,
                                               std::array<int, 4>* frame) {
  // 0x1ffb2 (lib/newwins.cpp): the text wrapped at 320 (0x5efac), rows 16 + 8 between, padding 29
  // left / 8 right / 16 top and bottom (top raised while under 78), 20 more below for the buttons; the
  // buttons share the width equally (each at least its label + 37); the inside rounded up to 8 (0x1d5cb)
  // and framed (style 0x102f1c), kept on the screen
  const auto lines = wrap(art.font, text, 320);
  int w = 0;
  for (const auto& l : lines) w = std::max(w, text_width(art.font, l));
  int h = 24 * int(lines.size()) - 8, pad_top = 16;
  if (const int all = 16 + h + 16; all < 0x4e) {
    pad_top += (0x4e - all) / 3;
    h = 16 + (all - pad_top);
  }
  h += 0x14;
  int widest = 0;
  for (const auto& b : buttons) widest = std::max(widest, text_width(art.font, b));
  const int n = std::max<int>(1, int(buttons.size()));
  int slot = widest + 0x21 + 4;
  if (slot * n - w == 0 || slot * n < w) slot = w / n;
  else w = slot * n;
  const int inner_w = (w + 8 + 29 + 7) / 8 * 8, inner_h = (h + pad_top + 16 + 7) / 8 * 8;
  const int width = inner_w + 16, height = inner_h + 16;
  left = c.box_left(left, width, 23);
  if (top + height >= 480) top = 480 - height;
  draw_frame(c, art, left, top, width, height);
  if (frame) *frame = {left, top, left + width - 1, top + height - 1};
  for (std::size_t k = 0; k < lines.size(); ++k) draw_text(c, art.font, left + 8 + 29, top + 8 + pad_top + 24 * int(k), lines[k]);
  // the head's frame: a window at (-25, inner height / 2 - 19); the icon 54 below its top
  const int frame_y = top + inner_h / 2 - 19;
  blit(c, art.dialog[8], left - 23, frame_y);
  if (icon) {
    const std::int16_t x = std::int16_t(left + 5), y = std::int16_t(frame_y + 54);
    std::memcpy(&icon->s[sprite::spr::kX], &x, 2);
    std::memcpy(&icon->s[sprite::spr::kY], &y, 2);
    sprite::draw_sprite(c, icon->s, bank);
  }
  // each button a strip (29 + k * slot, inner height - 21) wide `slot` (0x1fe10): the picture (dialog.mrg
  // 10, 9 under the pointer) centred on (x + 11, y + 5) and the label 26 in, both centred in the strip
  std::vector<std::array<int, 4>> boxes;
  for (int k = 0; k < int(buttons.size()); ++k) {
    const int x0 = left + 8 + 29 + k * slot, x1 = x0 + slot, y0 = top + 8 + inner_h - 0x15, y1 = top + 8 + inner_h;
    const bool on = mouse_x >= x0 && mouse_x <= x1 && mouse_y >= y0 && mouse_y <= y1;
    const int item = text_width(art.font, buttons[std::size_t(k)]) + 0x21 + 4;
    const int bx = x0 + std::max(0, (x1 - x0 - item) / 2);
    const IndexedBitmap& pic = art.dialog[on ? 9 : 10];
    blit(c, pic, bx + 0xb - pic.width / 2, y0 + 5 - pic.height / 2);
    draw_text(c, (on && lit) ? *lit : art.font, bx + 4 + 0x16, y0, buttons[std::size_t(k)]);
    boxes.push_back({x0, y0, x1, y1});
  }
  return boxes;
}

void draw_status(sprite::Canvas& c, const SpeechArt& art, const std::string& text) { draw_text(c, art.font, 0, 402, text); }

ChoiceBox layout_choices(const SpeechArt& art, const std::vector<std::string>& choices, int x, int y,
                         std::optional<ChoiceArea> area) {
  ChoiceBox b;
  b.area = area;
  if (!area) {
    // rows 16 high, 5 between lines, 2 padding sides 8 left / 37 right (the button), 16 top / 12 bottom;
    // between choices 16 * 3 / 2 - 5; at most 250 high; the inside rounded up to 8 (0x1d5cb, style 0x102f1c)
    int w = 0, h = 0;
    for (std::size_t k = 0; k < choices.size(); ++k) {
      b.lines.push_back(wrap(art.font, choices[k], 320));
      for (const auto& l : b.lines.back()) {
        w = std::max(w, text_width(art.font, l));
        h += 16 + 5;
      }
      if (k + 1 < choices.size()) h += 16 * 3 / 2 - 5;
    }
    h -= 5;
    if (h > 250) h = 250 / 21 * 21;
    b.inner_w = (w + 37 + 8 + 7) / 8 * 8;
    b.inner_h = (h + 12 + 16 + 7) / 8 * 8;
    b.width = b.inner_w + 16;
    b.height = b.inner_h + 16;
    if (x + b.width + 0x1e >= 640) x = 640 - b.width - 0x1e;
    if (y + b.height >= 480) y = 480 - b.height;
    b.x = x;
    b.y = y;
  } else {
    b.x = area->left;
    b.y = area->top;
    b.inner_w = area->right - area->left + 1;
    b.inner_h = area->bottom - area->top + 1 - 5;
    b.width = b.inner_w;
    b.height = b.inner_h;
    for (const auto& c : choices) b.lines.push_back(wrap(art.font, c, b.inner_w));
  }
  return b;
}

namespace {
constexpr int kInset = 16, kRow = 16, kAvailable = 480 - 2 * kInset;

// Keep the first ten shortcuts stable while scrolling. Later replies can still be clicked.
std::string choice_label(int choice) {
  return std::to_string(choice == 9 ? 0 : choice + 1) + ".";
}

void draw_expanded(sprite::Canvas& c, const SpeechArt& art, const Font* lit, ChoiceBox& b, int mx, int my) {
  auto& e = *b.expanded;
  draw_frame(c, art, b.x, b.y, b.width, b.height);
  b.regions.clear();
  int end = e.first;
  const int origin = b.y + kInset - e.rows[e.first].y;
  while (end < int(e.rows.size())) {
    const auto& row = e.rows[end];
    const int y = origin + row.y;
    if (y + kRow > b.y + b.height - kInset) break;
    if (b.regions.empty() || b.regions.back()[4] != row.choice) {
      int top = y - 4;
      if (!b.regions.empty()) {
        top = (b.regions.back()[3] + 1 + y) / 2;
        b.regions.back()[3] = top - 1;
      }
      b.regions.push_back({b.x + 8, top, b.x + b.width - 9 - b.overhang(), y + kRow - 1, row.choice});
    } else {
      b.regions.back()[3] = y + kRow - 1;
    }
    ++end;
  }
  int hover = -1;
  for (const auto& r : b.regions)
    if (mx >= r[0] && mx <= r[2] && my >= r[1] && my <= r[3]) hover = r[4];
  for (int i = e.first; i < end; ++i) {
    const auto& row = e.rows[i];
    const int y = origin + row.y;
    if (i == e.first || !row.line)
      draw_text(c, lit ? *lit : art.font, b.x + kInset, y, choice_label(row.choice));
    draw_text(c, row.choice == hover && lit ? *lit : art.font, b.x + kInset + e.indent, y,
              b.lines[row.choice][row.line]);
  }
  b.up_enabled = e.first > 0;
  b.down_enabled = e.first < e.last_start;
}
}  // namespace

ChoiceBox layout_expanded_choices(const SpeechArt& art, const std::vector<std::string>& choices,
                                  int x, int y, int pad, int keep_choice) {
  ChoiceBox b;
  auto& e = b.expanded.emplace();
  e.pad = pad;
  for (int i = 0; i < int(choices.size()); ++i)
    e.indent = std::max(e.indent, text_width(art.font, choice_label(i)) + 9);
  const int available = (640 + 2 * pad) / 8 * 8 - 2 * kInset - e.indent;
  int longest = 0, rows = 0;
  auto measure = [&](int width) {
    b.lines.clear();
    rows = longest = 0;
    for (const auto& text : choices) {
      b.lines.push_back(wrap(art.font, text, width + 1));
      rows += int(b.lines.back().size());
      for (const auto& line : b.lines.back()) longest = std::max(longest, text_width(art.font, line));
    }
  };
  // Prefer readable line lengths. Use the rest of a wide window before reducing
  // spacing, and reserve room for the original scroll buttons only on overflow.
  constexpr int preferred = 880;
  measure(std::min(preferred, available));
  const int gaps = std::max(0, int(choices.size()) - 1);
  if (available > preferred && rows * 21 - 5 + gaps * 9 > kAvailable) measure(available);
  const bool scroll = rows * kRow > kAvailable;
  if (scroll) measure(available - 60);
  // Once scrolling is unavoidable, keep normal spacing between wrapped replies.
  const int spare = scroll ? rows * 5 + gaps * 9 : kAvailable - rows * kRow;
  const int gap = gaps ? std::min(9, spare / gaps) : 0;
  const int leading = rows > 1 ? std::min(5, (spare - gap * gaps) / (rows - 1)) : 0;
  int height = 0;
  for (int k = 0; k < int(b.lines.size()); ++k) {
    if (k) height += gap;
    for (int line = 0; line < int(b.lines[k].size()); ++line) {
      if (height) height += leading;
      e.rows.push_back({k, line, height});
      height += kRow;
    }
  }
  while (e.last_start < rows && height - e.rows[e.last_start].y > kAvailable) ++e.last_start;
  while (e.first < e.last_start && e.rows[e.first].choice < keep_choice) ++e.first;
  b.width = (longest + e.indent + 2 * kInset + b.overhang() + 7) / 8 * 8;
  b.height = (std::min(height, kAvailable) + 2 * kInset + 7) / 8 * 8;
  b.inner_w = b.width - 16;
  b.inner_h = b.height - 16;
  // Prefer the room for ordinary lists. Centre an oversized list across the
  // room and both margins, unless the player has dragged it elsewhere.
  const int footprint = b.width + b.overhang();
  b.x = footprint <= 640 ? std::clamp(x, 0, 640 - footprint) : (640 - footprint) / 2;
  b.y = std::clamp(y, 0, 480 - b.height);
  return b;
}

void scroll_choices(ChoiceBox& b, float rows) {
  if (!b.expanded) return;
  auto& e = *b.expanded;
  e.wheel += rows;
  const int steps = int(e.wheel);
  e.wheel -= float(steps);
  e.first = std::clamp(e.first + steps, 0, e.last_start);
  if ((e.first == 0 && e.wheel < 0) || (e.first == e.last_start && e.wheel > 0)) e.wheel = 0;
}

int choice_shortcut(const ChoiceBox& b, int digit) {
  if (!b.expanded || digit < 0 || digit > 9) return -1;
  const int pick = digit ? digit - 1 : 9;
  return pick < int(b.lines.size()) ? pick : -1;
}

static void draw_original_choices(sprite::Canvas& c, const SpeechArt& art, const Font* lit, ChoiceBox& b, int mouse_x, int mouse_y) {
  const bool area = b.area.has_value();
  // the text window: inside the frame (8, 8), or the whole area
  const int tx = area ? b.x : b.x + 8, ty = area ? b.y : b.y + 8;
  const int pad_top = area ? 5 : 16, pad_bottom = area ? 5 : 12, pad_left = 8, pad_right = area ? 8 : 37;
  if (!area) {
    draw_frame(c, art, b.x, b.y, b.width, b.height);
  } else {  // 0x1f049: the area cleared
    for (int yy = b.y; yy < b.y + b.height; ++yy)
      for (int xx = b.x; xx < b.x + b.width; ++xx)
        c.put(xx, yy, 0);
  }
  // 0x1f09b: lines from the scroll position while they fit; each shown choice is a clickable strip
  b.regions.clear();
  int y = pad_top, k = b.first_choice, l = b.first_line, start = y;
  // (the original compares with the text window's bottom in the box's coordinates: + its top inset)
  // In the text area the original shows one line more than that reading gives: measured on the
  // viewscreen (Pentara: the second choice's first line at +63 shows, +84 does not, down stays on).
  const int limit = (area ? 16 : 8) + b.inner_h - (16 + pad_bottom + 8);
  // which choice is under the pointer: found from the strips as they come
  std::vector<std::pair<int, std::vector<std::pair<int, std::string>>>> shown;  // choice, (y, line)
  bool more = false;
  while (k < int(b.lines.size())) {
    const bool fits = y < limit;
    if (!fits || l >= int(b.lines[std::size_t(k)].size())) {  // the choice ends (or the room does)
      b.regions.push_back({tx + pad_left, ty + start, tx + b.inner_w - pad_right, ty + y - 1, k});
      // down stays on while a line is left: the one that did not fit, or another choice
      more = (!fits && l < int(b.lines[std::size_t(k)].size())) || k + 1 < int(b.lines.size());
      start = y;
      y += 16;
      l = 0;
      ++k;
      if (!fits || k >= int(b.lines.size())) break;
      continue;
    }
    if (shown.empty() || shown.back().first != k) shown.push_back({k, {}});
    shown.back().second.push_back({y, b.lines[std::size_t(k)][std::size_t(l)]});
    y += 16 + b.line_gap;
    ++l;
  }
  int hover = -1;
  for (const auto& r : b.regions)
    if (mouse_x >= r[0] && mouse_x <= r[2] && mouse_y >= r[1] && mouse_y <= r[3]) hover = r[4];
  // Clip glyphs before writing to either the reference picture or the UI layer.
  const int old_height = c.height;
  c.height = std::min(c.height, b.y + b.height);
  for (const auto& [choice, rows] : shown)
    for (const auto& [ry, text] : rows)
      draw_text(c, (choice == hover && lit) ? *lit : art.font, tx + pad_left, ty + ry, text);
  c.height = old_height;
  // the buttons: up off at the top, down off when the last line is shown
  b.up_enabled = b.first_choice != 0 || b.first_line != 0;
  b.down_enabled = more;
}

void draw_choice_box(sprite::Canvas& c, const SpeechArt& art, const Font* lit, ChoiceBox& b, int mouse_x, int mouse_y) {
  if (b.expanded) {
    if (b.expanded->rows.empty()) return;
    draw_expanded(c, art, lit, b, mouse_x, mouse_y);
    if (!b.overhang()) return;
  } else {
    draw_original_choices(c, art, lit, b, mouse_x, mouse_y);
  }
  const bool area = b.area.has_value();
  const int cx = area ? b.area->button_x : b.x + 8 + b.inner_w + 4, cy = area ? b.area->button_y : b.y + (8 + b.inner_h + 8) / 2;
  b.up = {cx - 0x1d, cy - 0x1d, cx + 0x1d, cy};
  b.down = {cx - 0x1d, cy + 1, cx + 0x1d, cy + 0x1e};
  const int base = area ? 0x19 : 0xb;
  if (art.dialog.size() > std::size_t(base + 5)) {
    const int up_pic = !b.up_enabled ? 2 : b.pressed == 0 ? 1 : 0, down_pic = !b.down_enabled ? 2 : b.pressed == 1 ? 1 : 0;
    blit(c, art.dialog[std::size_t(base + up_pic)], b.up[0], b.up[1]);
    blit(c, art.dialog[std::size_t(base + 3 + down_pic)], b.down[0], b.down[1]);
  }
}

int choice_box_press(ChoiceBox& b, int x, int y) {
  auto in = [&](const std::array<int, 4>& r) { return x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]; };
  if (b.overhang() && in(b.up)) {  // 0x1ee85: a line back
    if (!b.up_enabled) return -2;
    if (b.expanded) { scroll_choices(b, -1); return -2; }
    if (b.first_line > 0) --b.first_line;
    else if (b.first_choice > 0) {
      --b.first_choice;
      b.first_line = int(b.lines[std::size_t(b.first_choice)].size()) - 1;
    }
    return -2;
  }
  if (b.overhang() && in(b.down)) {  // 0x1ef76: a line on
    if (!b.down_enabled) return -2;
    if (b.expanded) { scroll_choices(b, 1); return -2; }
    if (b.first_line + 1 < int(b.lines[std::size_t(b.first_choice)].size())) ++b.first_line;
    else if (b.first_choice + 1 < int(b.lines.size())) {
      ++b.first_choice;
      b.first_line = 0;
    }
    return -2;
  }
  for (const auto& r : b.regions)
    if (x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]) return r[4];
  return -1;
}

}  // namespace afu::away
