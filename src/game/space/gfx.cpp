// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/space/gfx.h"

#include "afu/space/stars.h"
#include "afu/tactical_text.h"

#include <cstring>
#include <string>

namespace afu::space {

void gfx_set_colours(Mem& m, std::uint8_t main, std::uint8_t shadow) {
  m.w8(m.g(0x10532c), main);
  m.w8(m.g(0x10532d), shadow);
}

void gfx_save_state(Mem& m) {
  m.w32(m.g(0x105324), m.r32(m.g(0x1052f8)));
  m.w8(m.g(0x105330), m.r8(m.g(0x10532e)));
  m.w8(m.g(0x105331), m.r8(m.g(0x10532c)));
  m.w8(m.g(0x105332), m.r8(m.g(0x10532d)));
}

void gfx_restore_state(Mem& m) {
  m.w32(m.g(0x1052f8), m.r32(m.g(0x105324)));
  m.w8(m.g(0x10532e), m.r8(m.g(0x105330)));
  m.w8(m.g(0x10532c), m.r8(m.g(0x105331)));
  m.w8(m.g(0x10532d), m.r8(m.g(0x105332)));
}

void gfx_set_target(Mem& m, std::uint16_t n) {
  m.w8(m.g(0x10532e), std::uint8_t(n >> 8));
  m.w32(m.g(0x1052f8), m.r32(m.g(0x1052fc) + std::uint32_t(std::uint16_t((n & 0x3fff) << 2))));
}

namespace {

inline std::uint32_t lo16(std::uint32_t r, std::uint32_t v) { return (r & 0xffff0000u) | (v & 0xffff); }

// 0x33e76: glyphs of bytes. The header: [0] columns repeat, [1] rows, [2] first code, [4] glyph
// size (word), [6] fixed width (byte, 0 = each glyph's own), [8] cell width; glyphs from +9.
void text_bytes(Mem& m, std::uint32_t ebx, std::uint32_t y, std::uint32_t esi, std::uint8_t colour, std::uint32_t font) {
  m.w8(m.g(0x10532f), colour);
  m.w32(m.g(0x105338), m.r32(font));
  m.w32(m.g(0x10533c), m.r32(font + 4));
  const std::uint8_t cell = m.r8(font + 8);
  m.w8(m.g(0x105334), cell);
  const std::uint32_t base = font + 9;
  const std::uint32_t row0 = m.r32(m.g(0x150350) + y * 4);
  const std::uint32_t pitch = m.r32(m.g(0x105340));
  const std::int32_t end = std::int32_t(m.r32(m.g(0x10534c)) + 0x4b000);
  for (;;) {
    const std::uint8_t c = m.r8(esi++);
    if (c == 0) break;
    if (c == 0xff) continue;
    const std::uint8_t first = m.r8(m.g(0x10533a));
    if (c < first) continue;
    const std::uint32_t glyph = base + std::uint16_t(std::uint16_t(std::uint8_t(c - first)) * m.r16(m.g(0x10533c)));
    std::uint8_t width = m.r8(glyph);
    m.w8(m.g(0x105336), width);
    if (m.r8(m.g(0x10533e)) != 0) width = m.r8(m.g(0x10533e));
    m.w16(m.g(0x105328), std::uint16_t(ebx));
    const std::uint32_t next = lo16(ebx, ebx + width);
    std::uint32_t src = glyph + 1;
    m.w8(m.g(0x105335), width);
    std::uint16_t rows = m.r8(m.g(0x105339));
    std::uint32_t edi = row0;
    for (;;) {
      std::uint16_t reps = m.r8(m.g(0x105338));
      std::uint32_t bx = lo16(ebx, m.r16(m.g(0x105328)));
      do {
        std::uint8_t n = m.r8(m.g(0x105335));
        do {
          m.w8(edi + bx, m.r8(src));
          bx = lo16(bx, bx + 1);
          ++src;
        } while (--n != 0);
        std::uint8_t skip = std::uint8_t(m.r8(m.g(0x105334)) - m.r8(m.g(0x105335)));
        while (skip != 0) {
          bx = lo16(bx, bx + 1);
          ++src;
          --skip;
        }
      } while (--reps != 0);
      edi += pitch;
      if (std::int32_t(edi) >= end) break;
      if (--rows == 0) break;
    }
    ebx = next;
  }
}

// 0x33f6d: glyphs of bits (8 pixels a byte, high bit first); codes below the first one advance by
// the difference (signed bytes), with no bottom-of-screen check.
void text_bits(Mem& m, std::uint32_t ebx, std::uint32_t y, std::uint32_t esi, std::uint8_t colour, std::uint32_t font) {
  m.w8(m.g(0x10532f), colour);
  m.w32(m.g(0x105338), m.r32(font));
  m.w32(m.g(0x10533c), m.r32(font + 4));
  const std::uint32_t base = font + 9;
  const std::uint32_t row0 = m.r32(m.g(0x150350) + y * 4);
  const std::uint32_t pitch = m.r32(m.g(0x105340));
  for (;;) {
    const std::uint8_t c = m.r8(esi++);
    if (c == 0) break;
    if (c == 0xff) continue;
    const std::uint8_t first = m.r8(m.g(0x10533a));
    const std::uint8_t d = std::uint8_t(c - first);
    if (std::int8_t(c) < std::int8_t(first)) {
      ebx = lo16(ebx, ebx + std::uint16_t(-std::int16_t(std::int8_t(d))));
      continue;
    }
    const std::uint32_t glyph = base + std::uint16_t(std::uint16_t(d) * m.r16(m.g(0x10533c)));
    std::uint8_t width = m.r8(glyph);
    if (m.r8(m.g(0x10533e)) != 0) width = m.r8(m.g(0x10533e));
    m.w16(m.g(0x105328), std::uint16_t(ebx));
    const std::uint32_t next = lo16(ebx, ebx + width);
    std::uint32_t src = glyph + 1;
    std::uint16_t rows = m.r8(m.g(0x105339));
    const std::uint8_t ink = m.r8(m.g(0x10532f));
    std::uint32_t edi = row0;
    do {
      std::uint16_t bytes = m.r8(m.g(0x105338));
      std::uint32_t bx = lo16(ebx, m.r16(m.g(0x105328)));
      do {
        std::uint8_t bits = m.r8(src);
        if (bits == 0) {
          bx = lo16(bx, bx + 8);
        } else {
          for (int k = 0; k < 8; ++k) {
            if (bits & 0x80) m.w8(edi + bx, ink);
            bits = std::uint8_t(bits << 1);
            bx = lo16(bx, bx + 1);
          }
        }
        ++src;
      } while (--bytes != 0);
      edi += pitch;
    } while (--rows != 0);
    ebx = next;
  }
}

void text_pass(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text, std::uint8_t colour) {
  const std::uint32_t font = m.r32(m.g(0x1052f8));
  if (m.r8(font + 7) & 1)
    text_bytes(m, x, y, text, colour, font);
  else
    text_bits(m, x, y, text, colour, font);
}

// Not the original's: a language pack's text, with the letters the original's fonts lack.
void letters(Mem& m, std::uint32_t x, std::uint32_t y, const std::string& text, std::uint8_t colour, const Font& font) {
  each_letter(text, [&](const Letter& l) {
    const FontGlyph* g = font.glyph(l);
    if (!g) return;
    for (std::uint32_t row = 0; row < std::uint32_t(font.rows(*g)); ++row) {
      const std::int32_t at = std::int32_t(y + row) + g->top;
      if (at < 0 || at >= 480) continue;
      const std::uint32_t line = m.r32(m.g(0x150350) + 4 * std::uint32_t(at));
      for (std::uint32_t k = 0; k < g->width && x + k < 640; ++k) {
        const std::uint8_t v = g->pixels[row * g->width + k];
        if (font.type) m.w8(line + x + k, v);
        else if (v) m.w8(line + x + k, colour);
      }
    }
    x += g->width;
  });
}

bool translated_text(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text, std::uint32_t right) {
  if (m.fonts.empty()) return false;
  const auto font = m.fonts.find(m.r32(m.g(0x1052f8)));
  if (font == m.fonts.end()) return false;
  std::string s;
  for (std::uint8_t c; s.size() < 256 && (c = m.r8(text + std::uint32_t(s.size()))) != 0;) s += char(c);
  std::string shown = language::tactical(s);
  if (shown == s) return false;
  auto width = [&](const std::string& t) {
    std::uint32_t w = 0;
    each_letter(t, [&](const Letter& l) { if (const FontGlyph* g = font->second.glyph(l)) w += g->width; });
    return w;
  };
  if (x + width(shown) > right + 1) {
    while (!shown.empty() && x + width(shown + ".") > right + 1) pop_letter(shown);
    while (!shown.empty() && (shown.back() == ' ' || shown.back() == '.' || shown.back() == '-')) shown.pop_back();
    shown += '.';
  }
  const std::uint8_t style = m.r8(m.g(0x10532e));
  if (style & 0xc0) letters(m, x + 1, (style & 0x40) ? y + 1 : y, shown, m.r8(m.g(0x10532d)), font->second);
  letters(m, x, y, shown, m.r8(m.g(0x10532c)), font->second);
  return true;
}

}  // namespace

void gfx_text(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text, std::uint32_t right) {
  if (translated_text(m, x, y, text, right)) return;
  const std::uint8_t style = m.r8(m.g(0x10532e));
  if (style & 0xc0) text_pass(m, x + 1, (style & 0x40) ? y + 1 : y, text, m.r8(m.g(0x10532d)));
  text_pass(m, x, y, text, m.r8(m.g(0x10532c)));
}

void draw_sprite(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t sprite) {
  // 0x32a00, register for register (16-bit arithmetic on 32-bit registers).
  auto s16 = [](std::uint32_t v) { return std::int16_t(std::uint16_t(v)); };
  auto rw = [&](std::uint32_t a) { return m.r16(m.g(a)); };
  auto ww = [&](std::uint32_t a, std::uint32_t v) { m.w16(m.g(a), std::uint16_t(v)); };
  std::uint32_t ebx = std::uint32_t(std::int32_t(std::int16_t(x))), edi = std::uint32_t(std::int32_t(std::int16_t(y)));
  const std::uint32_t esi = sprite;
  const std::uint16_t w = m.r16(esi), h = m.r16(esi + 2);
  ww(0x1041cc, 0);
  std::uint32_t eax = std::uint32_t(std::int32_t(std::int16_t(w))) >> 1;
  std::uint32_t edx = ebx - eax;
  eax = lo16(eax, w) + edx;
  if (s16(edx) > s16(rw(0x1041ac))) return;
  if (s16(eax) < s16(rw(0x1041a8))) return;
  ww(0x1041d4, edx);
  ww(0x1041d8, eax);
  eax = lo16(eax, h) >> 1;
  edx = edi - eax;
  eax = lo16(eax, h) + edx;
  if (s16(edx) > s16(rw(0x1041ae))) return;
  if (s16(eax) < s16(rw(0x1041aa))) return;
  ww(0x1041d6, edx);
  ww(0x1041da, eax);
  std::uint16_t ax = std::uint16_t(rw(0x1041a8) - rw(0x1041d4));
  std::uint16_t bx;
  if (s16(rw(0x1041a8)) < s16(rw(0x1041d4))) {
    bx = rw(0x1041d4);
    ax = 0;
  } else {
    bx = rw(0x1041a8);
    ww(0x1041cc, rw(0x1041cc) + ax);
  }
  std::uint16_t dx = std::uint16_t(rw(0x1041d8) - rw(0x1041ac));
  if (std::int32_t(std::int16_t(dx)) - 1 < 0) dx = 0;  // dec / jge
  else --dx;
  ax = std::uint16_t(ax + dx);
  if (!(std::int16_t(w) > std::int16_t(ax))) return;
  const std::uint16_t width = std::uint16_t(w - ax);
  ww(0x1041d2, ax);
  ww(0x1041ce, width);
  std::uint16_t cx = h;
  std::uint16_t di = rw(0x1041d6);
  const std::uint16_t a2 = std::uint16_t(rw(0x1041aa) - di);
  if (s16(rw(0x1041aa)) > s16(di)) {
    cx = std::uint16_t(cx - a2);
    ww(0x1041cc, rw(0x1041cc) + std::uint16_t(a2 * w));
    di = rw(0x1041aa);
  }
  const std::uint16_t y2m = std::uint16_t(rw(0x1041da) - 1);
  if (s16(y2m) > s16(rw(0x1041ae))) cx = std::uint16_t(cx - std::uint16_t(y2m - rw(0x1041ae)));
  if (std::int16_t(cx) <= 0) return;
  ww(0x1041d0, cx);
  // 0x32b3e: the copy.
  const std::uint32_t row = std::uint32_t(std::int32_t(std::int16_t(di)));
  const std::uint32_t left = std::uint32_t(std::int32_t(std::int16_t(bx)));
  std::uint32_t dst = left + m.r32(m.g(0x150350) + row * 4);
  std::uint32_t src = esi + 4 + std::uint32_t(std::int32_t(s16(rw(0x1041cc))));
  const std::int32_t cols = s16(rw(0x1041ce));
  const std::uint32_t src_skip = std::uint32_t(std::int32_t(s16(rw(0x1041d2))));
  const std::uint32_t dst_skip = m.r32(m.g(0x105340)) - std::uint32_t(cols);
  const std::uint8_t clear = m.r8(m.g(0x1041b0));
  std::uint16_t rows = rw(0x1041d0);
  do {
    for (std::int32_t k = cols; k > 0; --k) {
      const std::uint8_t b = m.r8(src++);
      if (b != clear) m.w8(dst, b);
      ++dst;
    }
    src += src_skip;
    dst += dst_skip;
  } while (--rows != 0);
}

void put_picture(Mem& m, std::int32_t x, std::int32_t y, std::uint32_t picture) {
  const std::int32_t w = std::int16_t(m.r16(picture)), h = std::int16_t(m.r16(picture + 2));
  const std::uint32_t pitch = m.r32(m.g(0x105340));
  std::uint32_t dst = m.r32(m.g(0x10534c)) + std::uint32_t(x) + std::uint32_t(y) * pitch;
  std::uint32_t src = picture + 4;
  for (std::int32_t r = 0; r < h; ++r) {
    for (std::int32_t k = 0; k < w; ++k) {
      const std::uint8_t b = m.r8(src++);
      if (b != 0x0d) m.w8(dst, b);
      ++dst;
    }
    dst += pitch - std::uint32_t(w);
  }
}

void draw_button_picture(Mem& m, std::uint32_t b) {
  const std::uint32_t pic = m.r32(b + (m.r8(b + 1) == 0 ? 0x38 : 0x3c));
  if (pic == 0) return;
  put_picture(m, std::int32_t(m.r32(b + 8)), std::int32_t(m.r32(b + 0xc)), pic);
  mark_dirty_rows(m, std::int32_t(m.r32(b + 8)), std::int32_t(m.r32(b + 0xc)), std::int32_t(m.r32(b + 0x10)), std::int32_t(m.r32(b + 0x14)));
}

namespace {

inline std::int32_t I(Mem& m, std::uint32_t a) { return std::int32_t(m.r32(a)); }
inline void clear(Mem& m, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint8_t v) {
  clear_rows(m, x0, y0, x1, y1, v);
}
inline void vl(Mem& m, std::int32_t x, std::int32_t y0, std::int32_t y1, std::uint8_t c) {
  vline(m, std::uint32_t(x), std::uint32_t(y0), std::uint32_t(y1), c);
}
inline void hl(Mem& m, std::int32_t y, std::int32_t x0, std::int32_t x1, std::uint8_t c) {
  hline(m, std::uint32_t(y), std::uint32_t(x0), std::uint32_t(x1), c);
}
inline void clamp(Mem& m, std::uint32_t a, std::int32_t hi) {
  if (I(m, a) > hi) m.w32(a, std::uint32_t(hi));
  if (I(m, a) < 0) m.w32(a, 0);
}

void gauge_fives(Mem& m, std::uint32_t g) {  // 0x32116
  const std::int32_t x = I(m, g + 0x10), y = I(m, g + 0x14);
  clear(m, x, y, x + 0x79, y + 0x13, 0);
  if (I(m, g + 4) != 0) {
    const std::uint32_t n = std::uint32_t(I(m, g + 4) / 5);
    for (std::uint32_t i = 0; i < n; ++i) clear(m, x + 6 * std::int32_t(i), y, x + 6 + 6 * std::int32_t(i), y + 0x11, 0xaf);
  }
  const std::int32_t n = I(m, g) / 5;
  for (std::uint32_t i = 0; i < std::uint32_t(n); ++i)
    clear(m, x + 1 + 6 * std::int32_t(i), y + 1, x + 5 + 6 * std::int32_t(i), y + 0x10, 0xad);
  if (n < 0x14)
    for (std::uint32_t i = std::uint32_t(n); i < 0x14; ++i)
      clear(m, x + 1 + 6 * std::int32_t(i), y + 1, x + 5 + 6 * std::int32_t(i), y + 0x10, 0x84);
}

void gauge_cells_12(Mem& m, std::uint32_t g) {  // 0x31c7e
  clamp(m, g, 10);
  clamp(m, g + 4, 10);
  const std::int32_t x = I(m, g + 0x10), y = I(m, g + 0x14);
  if (m.r32(g + 0x28) != 0) put_picture(m, x, y, m.r32(g + 0x28));
  for (std::uint32_t i = m.r32(g); i < 10; ++i) {
    const std::int32_t k = 12 * std::int32_t(i);
    clear(m, x + 2 + k, y + 2, x + 0xa + k, y + 0x14, 0x82);
  }
  if (m.r32(g + 4) != 0)
    for (std::uint32_t i = 0; i < m.r32(g + 4); ++i) {
      const std::int32_t a = x + 12 * std::int32_t(i), b = x + 12 * std::int32_t(i + 1);
      vl(m, a, y + 1, y + 0x16, 0xaf);
      vl(m, b, y + 1, y + 0x16, 0xaf);
      hl(m, y + 1, a, b, 0xaf);
      hl(m, y + 0x16, a, b, 0xaf);
    }
}

void gauge_cells_10(Mem& m, std::uint32_t g) {  // 0x31e3a
  clamp(m, g, 10);
  clamp(m, g + 4, 10);
  const std::int32_t x = I(m, g + 0x10), y = I(m, g + 0x14);
  if (m.r32(g + 0x28) != 0) put_picture(m, x, y, m.r32(g + 0x28));
  for (std::uint32_t i = m.r32(g + 4); i < 10; ++i) {
    const std::int32_t k = 10 * std::int32_t(i);
    clear(m, x + 1 + k, y + 1, x + 9 + k, y + 0x11, 0x84);
    clear(m, x + 2 + k, y + 2, x + 8 + k, y + 0x10, 0x87);
    clear(m, x + 3 + k, y + 3, x + 7 + k, y + 0xf, 0x85);
  }
  if (I(m, g) == I(m, g + 4) || I(m, g) <= 0) return;
  const std::int32_t k = I(m, g) - 1, a = x + 10 * k, b = x + 10 * (k + 1);
  vl(m, a, y + 1, y + 0x11, 0xad);
  vl(m, b, y + 1, y + 0x11, 0xad);
  hl(m, y + 1, a, b, 0xad);
  hl(m, y + 0x12, a, b, 0xad);
}

void gauge_segments(Mem& m, std::uint32_t g) {  // 0x319a4
  clamp(m, g + 4, 10);
  const std::int32_t x = I(m, g + 0x10), y = I(m, g + 0x14);
  for (std::uint32_t i = 0; i < m.r32(g + 4); ++i) {
    const std::int32_t k = 10 * std::int32_t(i);
    put_picture(m, x + k, y, m.r32(g + 0x28));
    vl(m, x + 1 + k, y, y + 0x12, 0);
    vl(m, x + 0xb + k, y, y + 0x12, 0);
  }
  hl(m, y - 1, x, x + 0x67, 0);
  hl(m, y - 2, x, x + 0x67, 0);
  hl(m, y, x, x + 0x67, 0);
  hl(m, y + 0x12, x, x + 0x67, 0);
  hl(m, y + 0x11, x, x + 0x67, 0);
  if (I(m, g + 4) < 10)
    for (std::uint32_t i = m.r32(g + 4); i < 10; ++i) {
      const std::int32_t k = 10 * std::int32_t(i);
      clear(m, x + k, y, x + 9 + k, y + 0xf, 0);
      clear(m, x + 1 + k, y, x + 8 + k, y + 0xe, 0x84);
    }
  if (m.r32(g) != 0) {
    const std::int32_t b = x + 10 * I(m, g), a = x - 9 + 10 * I(m, g);
    vl(m, b, y, y + 0x11, 0xad);
    vl(m, a, y, y + 0x11, 0xad);
    hl(m, y, a, b, 0xad);
    hl(m, y + 0x11, a, b, 0xad);
  }
}

double rd(Mem& m, std::uint32_t a) {
  const std::uint64_t v = std::uint64_t(m.r32(a)) | std::uint64_t(m.r32(a + 4)) << 32;
  double d;
  std::memcpy(&d, &v, 8);
  return d;
}

}  // namespace

void draw_gauge(Mem& m, std::uint32_t g) {
  clamp(m, g + 4, 100);
  clamp(m, g, 100);
  const std::uint8_t f8 = m.r8(g + 0x18), f9 = m.r8(g + 0x19);
  const std::int32_t x = I(m, g + 0x10), y = I(m, g + 0x14);
  if (f9 & 4) {
    gauge_fives(m, g);
    mark_dirty_rows(m, x, y, x + 0x79, y + 0x13);
    return;
  }
  if (f8 & 0x40) {
    gauge_cells_12(m, g);
    mark_dirty_rows(m, x, y, x + 0x7d, y + 0x19);
    return;
  }
  if (f9 & 0x10) {
    gauge_cells_10(m, g);
    mark_dirty_rows(m, x, y, x + 0x65, y + 0x13);
    return;
  }
  vl(m, x - 4, y, y + 0xf, 0xad);
  vl(m, x - 3, y, y + 0xf, 0xad);
  if (f9 & 1) {
    gauge_segments(m, g);
    mark_dirty_rows(m, x, y, x + 0x6c, y + 0x13);
    return;
  }
  put_picture(m, x, y, m.r32(g + 0x28));
  const std::int32_t level = I(m, g + 4), q = level / 5, r = level % 5;
  if (q < 0x14) {
    for (std::uint32_t i = std::uint32_t(q + 1); i < 0x14; ++i)
      clear(m, x + 6 * std::int32_t(i), y, x + 4 + 6 * std::int32_t(i), y + 0xf, 0x84);
    if (r >= 0)
      for (std::uint32_t i = std::uint32_t(r); i < 5; ++i) vl(m, x + 6 * q + std::int32_t(i), y, y + 0xf, 0x84);
  }
  if (I(m, g + 4) == 0) {
    vl(m, x - 2, y, y + 0xf, 0);
    vl(m, x - 1, y, y + 0xf, 0);
  }
  if (m.r32(g) != 0) {
    const float a = float(double(I(m, g)) / rd(m, m.g(0xf3e29)));
    const float b = float(double(a) * rd(m, m.g(0xf3e31)));
    const std::uint32_t e = std::uint32_t(std::int32_t(b)) + m.r32(g + 0x10);  // frndint (chop), fistp
    const std::uint32_t ux = m.r32(g + 0x10);
    const std::int32_t ei = std::int32_t(e);
    if (e > ux) {
      for (std::uint32_t i = 0; i < 7; ++i) hl(m, y + std::int32_t(i), x - 2, ei, 0xad);
      if (!(ux + 4 > e)) hl(m, y + 6, x - 2, ei - 5, 0xa9);
      if (ux + 3 < e) hl(m, y + 6, ei - 4, ei, 0xad);
      if (ux + 2 < e) hl(m, y + 7, ei - 3, ei, 0xad);
      if (ux + 1 < e) hl(m, y + 8, ei - 2, ei, 0xad);
      if (e > ux) hl(m, y + 9, ei - 1, ei, 0xad);
    }
    vl(m, ei, y, y + 0xa, 0xae);
  }
  if ((m.r8(g + 0x19) & 2) && m.r32(g + 0x2c) != 0) {
    const std::uint32_t p = m.r32(g + 0x2c);
    clear(m, x, y + 0x13, x + 4, y + 0x17, 0xd);
    std::uint32_t n = std::uint32_t(I(m, p + 0x78) / 5);
    if (n < 1) n = 1;
    for (std::uint32_t i = 1; i <= n; ++i) clear(m, x + 6 * std::int32_t(i), y + 0x13, x + 4 + 6 * std::int32_t(i), y + 0x17, 0x23);
    for (std::uint32_t i = n; i < 0x14; ++i) clear(m, x + 6 * std::int32_t(i), y + 0x13, x + 4 + 6 * std::int32_t(i), y + 0x17, 0x10);
    mark_dirty_rows(m, x, y + 0x13, x + 0x77, y + 0x1a);
  }
  mark_dirty_rows(m, x, y, x + 0x77, y + 0x11);
}

void draw_label(Mem& m, std::uint32_t b) {
  gfx_save_state(m);
  gfx_set_target(m, 2);
  if (m.r32(b + 0x10) != 0) gfx_text(m, m.r32(b) + 1, m.r32(b + 4) + 2, m.r32(b + 0x10));
  mark_dirty_rows(m, I(m, b) + 1, I(m, b + 4) + 2, I(m, b + 8) + 1, I(m, b + 0xc) + 2);
  gfx_restore_state(m);
}

void draw_label_plain(Mem& m, std::uint32_t b) {
  gfx_save_state(m);
  gfx_set_target(m, 0);
  gfx_set_colours(m, 0xad, 0);
  if (m.r32(b + 0x10) != 0) gfx_text(m, m.r32(b) + 1, m.r32(b + 4) + 2, m.r32(b + 0x10));
  mark_dirty_rows(m, I(m, b) + 1, I(m, b + 4) + 2, I(m, b + 8) + 1, I(m, b + 0xc) + 2);
  gfx_restore_state(m);
}

void draw_frame(Mem& m, std::uint32_t f) {
  const std::int32_t x0 = std::int16_t(m.r16(f)), y0 = std::int16_t(m.r16(f + 2)), x1 = std::int16_t(m.r16(f + 4)),
                     y1 = std::int16_t(m.r16(f + 6));
  vl(m, x0, y0, y1, 0x84);
  vl(m, x1, y0, y1, 0x84);
  hl(m, y0, x0, x1, 0x84);
  hl(m, y1, x0, x1, 0x84);
  mark_dirty_rows(m, x0 - 1, y0 - 1, x1 + 1, y1 + 1);
}

void draw_switch_picture(Mem& m, std::uint32_t d) {  // 0x313bc
  if (m.r32(d + 4) == 0 || m.r32(d + 8) == 0) return;
  put_picture(m, I(m, d + 0x10), I(m, d + 0x14), m.r32(d + (m.r8(d) == 0 ? 8 : 4)));
  mark_dirty_rows(m, I(m, d + 0x10), I(m, d + 0x14), I(m, d + 0x18), I(m, d + 0x1c));
}

void draw_still(Mem& m, std::uint32_t d) {  // 0x3136a
  if (m.r32(d + 0x18) == 0) return;
  put_picture(m, I(m, d), I(m, d + 4), m.r32(d + 0x18));
  mark_dirty_rows(m, I(m, d), I(m, d + 4), I(m, d + 8), I(m, d + 0xc));
}

void draw_slider_pictures(Mem& m, std::uint32_t d) {  // 0x3174f
  put_picture(m, I(m, d + 8), I(m, d + 0xc), m.r32(d + 0x48));
  put_picture(m, I(m, d + 0x18), I(m, d + 0x1c), m.r32(d + 0x60));
  m.w8(d, 0);
  m.w32(d + 4, 0);
  mark_dirty_rows(m, I(m, d + 8), I(m, d + 0xc), I(m, d + 0x10), I(m, d + 0x14));
}

void draw_light(Mem& m, std::uint32_t d) {  // 0x314cc
  if (m.r32(d + 0x30) == 0 || m.r32(d + 0x34) == 0 || m.r32(d + 0x38) == 0) return;
  const std::uint32_t k = m.r32(d + 0x3c);
  std::uint32_t pic;
  if (k == 0) pic = m.r32(d + 0x30);
  else if (k < 2) pic = m.r32(d + 0x34);
  else if (k == 2) pic = m.r32(d + 0x38);
  else {
    m.w32(d + 0x3c, 0);
    pic = m.r32(d + 0x30);
  }
  put_picture(m, I(m, d), I(m, d + 4), pic);
  mark_dirty_rows(m, I(m, d), I(m, d + 4), I(m, d + 8), I(m, d + 0xc));
}

void draw_pair_pictures(Mem& m, std::uint32_t d) {  // 0x3143f
  if (m.r32(d + 0x30) == 0 || m.r32(d + 0x34) == 0) return;
  put_picture(m, 0x86, 0x13a, m.r32(d + 0x30));
  mark_dirty_rows(m, 0x86, 0x13a, 0xf5, 0x1a2);
  put_picture(m, 0xfe, 0x13a, m.r32(d + 0x34));
  mark_dirty_rows(m, 0xfe, 0x13a, 0x16d, 0x1a2);
}

void draw_cleared_box(Mem& m, std::uint32_t d) {  // 0x32073
  const bool thick = m.r8(d) != 0;  // inset 6 in black, else inset 2 in the colour at +0x14
  const std::int32_t in = thick ? 6 : 2;
  clear(m, I(m, d + 4) + in, I(m, d + 8) + in, I(m, d + 0xc) - in, I(m, d + 0x10) - in, thick ? 0 : m.r8(d + 0x14));
  mark_dirty_rows(m, I(m, d + 4), I(m, d + 8), I(m, d + 0xc), I(m, d + 0x10));
}

void draw_caption_button(Mem& m, std::uint32_t b) {  // 0x31649
  clear(m, I(m, b + 8) + 1, I(m, b + 0xc) + 1, I(m, b + 0x10), I(m, b + 0x14), 0);
  const std::uint32_t pic = m.r32(b + (m.r8(b + 1) != 0 ? 0x3c : 0x38));
  if (pic == 0) return;
  put_picture(m, I(m, b + 8), I(m, b + 0xc), pic);
  if (m.r32(b + 0x4c) != 0) {
    gfx_set_target(m, 2);
    gfx_text(m, m.r32(b + 0x50) + (m.r32(b + 0x48) != 0 ? 0xf : 0), m.r32(b + 0x54), m.r32(b + 0x4c), m.r32(b + 0x10) - 2);
  }
  mark_dirty_rows(m, I(m, b + 8), I(m, b + 0xc), I(m, b + 0x10), I(m, b + 0x14));
}

void draw_text_box(Mem& m, std::uint32_t x, std::uint32_t y, std::uint32_t text) {
  gfx_save_state(m);
  gfx_set_target(m, 2);
  gfx_text(m, x, y, text);
  gfx_restore_state(m);
  mark_dirty_rows(m, std::int32_t(x), std::int32_t(y), std::int32_t(x + 100), std::int32_t(y + 0x14));
}

void draw_items(Mem& m, Fallback& fallback, std::uint32_t list) {
  for (std::uint32_t i = 0; i < m.r32(list); ++i) {
    const std::uint32_t e = m.r32(list + 4) + i * 0x54;
    if (m.r8(e) == 0) continue;
    const std::uint32_t r = m.r32(e + 0x20);
    switch (m.r32(e + 0x1c)) {
      case 1: draw_button_picture(m, r); break;
      case 2: draw_label(m, r); break;
      case 3: draw_frame(m, r); break;
      case 4: draw_gauge(m, r); break;
      case 5: draw_switch_picture(m, r); break;
      case 6: draw_still(m, r); break;
      case 7: draw_slider_pictures(m, r); break;
      case 8: draw_light(m, r); break;
      case 9: draw_pair_pictures(m, r); break;
      case 10: draw_cleared_box(m, r); break;
      case 11: draw_caption_button(m, r); break;
      case 12: draw_label_plain(m, r); break;
      default:
        fallback.call(0x27eac, {m.g(0xf3e00), i, m.r32(e + 0x1c)});
        i = m.r32(list);
    }
  }
}

namespace {

std::uint32_t replicate(std::uint32_t c) { return (c & 0xff) * 0x01010101u; }

// 0x33115: ecx bytes of eax from edi (whole dwords; up to 3 bytes past the end); returns the new edi.
std::uint32_t fill_run(Mem& m, std::uint32_t edi, std::uint32_t eax, std::int32_t ecx) {
  std::int32_t ebx = std::int32_t(edi & 3);
  if (ebx != 0) {
    m.w32(edi, eax);
    ebx -= 4;
    edi -= std::uint32_t(ebx);
    ecx += ebx;
    if (ecx <= 0) return edi + std::uint32_t(ecx);
  }
  for (;;) {
    ebx = ecx;
    ecx -= 0x80;
    if (ecx <= 0) break;
    for (std::uint32_t o = 0; o < 0x80; o += 4) m.w32(edi + 0x7c - o, eax);
    edi += 0x80;
  }
  const std::uint32_t k = std::uint32_t(-ecx) >> 2;
  m.w32(m.g(0x103f84), m.g(0x331d6) + 3 * k);
  for (std::uint32_t o = 0x7c - 4 * k;; o -= 4) {
    m.w32(edi + o, eax);
    if (o == 0) break;
  }
  return edi + std::uint32_t(ebx);
}

}  // namespace

void unpack_picture(Mem& m, std::uint32_t width, std::uint32_t height, std::uint32_t src, std::uint32_t out) {
  std::uint32_t head = m.r32(src);
  std::uint32_t type = head >> 16;
  std::uint32_t p = src + 4;
  if (type == 4) {  // 0x3337d
    const std::uint8_t key = m.r8(src);
    m.w16(out, std::uint16_t(width));
    m.w16(out + 2, std::uint16_t(height));
    std::uint32_t edi = out + 4;
    std::uint32_t n = width * height;
    do {
      const std::uint8_t b = m.r8(p++);
      if (b != key) m.w8(edi, b);
      ++edi;
    } while (--n != 0);
    return;
  }
  if (type == 3) {
    src -= m.r32(src + 4);
    p = src + 4;
    head = m.r32(src);
    type = head >> 16;
  }
  if (type != 1 && type != 2) return;
  auto refill = [&](std::uint32_t& bits, std::int32_t& nbits) {
    while (nbits <= 0x18) {
      bits |= std::uint32_t(m.r8(p++)) << (0x18 - nbits);
      nbits += 8;
    }
  };
  m.w16(out, std::uint16_t(width));
  m.w16(out + 2, std::uint16_t(height));
  std::uint32_t edi = out + 4;
  std::int32_t remaining = std::int32_t(width * height);
  const std::uint32_t fallback_colour = replicate(head);
  std::uint32_t bits = 0;
  std::int32_t nbits = 0;
  if (type == 2) {  // 0x33240
    while (remaining > 0) {
      refill(bits, nbits);
      switch (bits >> 30) {  // (bits >> 28) & ~3 as a byte offset into 0x104188
        case 0: {  // 0x332b2
          const std::int32_t n = std::int32_t((bits >> 22) & 0xff) + 1;
          remaining -= n;
          nbits -= 10;
          bits <<= 10;
          edi = fill_run(m, edi, fallback_colour, n);
          break;
        }
        case 1:  // 0x332d4
          --remaining;
          m.w8(edi++, std::uint8_t(bits >> 22));
          nbits -= 10;
          bits <<= 10;
          break;
        case 2: {  // 0x332e7
          const std::uint32_t c = replicate(bits >> 22);
          std::int32_t n = std::int32_t((bits >> 19) & 7) + 1;
          remaining -= n;
          nbits -= 13;
          bits <<= 13;
          for (;;) {
            if (n >= 4) {
              m.w32(edi, c);
              edi += 4;
              n -= 4;
              if (n != 0) continue;
            } else if (n < 2) {
              m.w8(edi++, std::uint8_t(c));
            } else if (n == 2) {
              m.w16(edi, std::uint16_t(c));
              edi += 2;
            } else {
              m.w16(edi, std::uint16_t(c));
              m.w8(edi + 2, std::uint8_t(c));
              edi += 3;
            }
            break;
          }
          break;
        }
        case 3: {  // 0x33344
          const std::int32_t n = std::int32_t((bits >> 14) & 0xff) + 1;
          remaining -= n;
          const std::uint32_t c = replicate(bits >> 22);
          nbits -= 18;
          bits <<= 18;
          edi = fill_run(m, edi, c, n);
          break;
        }
      }
    }
    return;
  }
  if (type != 1) return;
  std::uint32_t last = 0xffffffff;  // 0x333f5
  while (remaining > 0) {
    refill(bits, nbits);
    const std::uint32_t code = bits >> 26;
    if (code < 32) {  // 0x335bc
      --remaining;
      std::uint8_t a = std::uint8_t((bits >> 28) & 7);
      std::uint32_t b = last;
      if ((a & 4) == 0) {
        ++b;
        a = std::uint8_t(a + std::uint8_t(b));
      } else {
        --b;
        a &= 3;
        a = std::uint8_t(-std::uint8_t(a - std::uint8_t(b)));
      }
      last = replicate(a);
      bits <<= 4;
      nbits -= 4;
      m.w8(edi++, a);
    } else if (code < 48) {  // 0x33570
      const std::int32_t n = std::int32_t((bits >> 25) & 7) + 1;
      remaining -= n;
      std::uint8_t a = std::uint8_t((bits >> 28) & 3);
      const std::uint8_t b = std::uint8_t(last + 1);
      if ((a & 2) == 0)
        a = std::uint8_t(a + b);
      else
        a = std::uint8_t(-std::uint8_t(a - b));
      last = replicate(a);
      bits <<= 7;
      nbits -= 7;
      m.w32(edi, last);
      m.w32(edi + 4, last);
      edi += std::uint32_t(n);
    } else if (code < 56) {  // 0x33535
      const std::int32_t n = std::int32_t((bits >> 21) & 1) + 1;
      remaining -= n;
      last = replicate(((bits >> 22) & 0x7f) + 0x80);
      bits <<= 11;
      nbits -= 11;
      m.w32(edi, last);
      edi += std::uint32_t(n);
    } else if (code < 60) {  // 0x3350e
      const std::int32_t n = std::int32_t((bits >> 23) & 0x1f) + 1;
      remaining -= n;
      last = fallback_colour;
      bits <<= 9;
      nbits -= 9;
      edi = fill_run(m, edi, fallback_colour, n);
    } else if (code < 62) {  // 0x334ca
      const std::int32_t n = std::int32_t((bits >> 16) & 0xf) + 1;
      remaining -= n;
      last = replicate(((bits >> 20) & 0x7f) + 0x80);
      bits <<= 16;
      nbits -= 16;
      for (std::uint32_t o = 0; o < 16; o += 4) m.w32(edi + o, last);
      edi += std::uint32_t(n);
    } else if (code == 62) {  // 0x3348f
      const std::int32_t n = std::int32_t((bits >> 10) & 0xff) + 1;
      remaining -= n;
      last = replicate(bits >> 18);
      bits <<= 22;
      nbits -= 22;
      edi = fill_run(m, edi, last, n);
    } else {  // 0x33471: a row of the default colour
      remaining -= std::int32_t(width);
      last = fallback_colour;
      bits <<= 7;
      nbits -= 7;
      edi = fill_run(m, edi, fallback_colour, std::int32_t(width));
    }
  }
}

}  // namespace afu::space
