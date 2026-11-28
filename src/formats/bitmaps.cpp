#include "afu/bitmaps.h"

namespace afu {
namespace {
struct Reader {
  std::span<const std::uint8_t> d;
  std::size_t pos = 0;
  bool eof() const { return pos >= d.size(); }
  bool has(std::size_t n) const { return d.size() - pos >= n; }
  std::uint8_t u8() { return d[pos++]; }
  std::uint16_t u16() { auto v = static_cast<std::uint16_t>(d[pos] | d[pos + 1] << 8); pos += 2; return v; }
  std::uint32_t u32() { std::uint32_t v = d[pos] | d[pos + 1] << 8 | d[pos + 2] << 16 | static_cast<std::uint32_t>(d[pos + 3]) << 24; pos += 4; return v; }
};

bool read_bitmap(Reader& r, IndexedBitmap& b) {
  if (!r.has(4)) return false;
  b.width = r.u16();
  b.height = r.u16();
  std::size_t n = std::size_t{b.width} * b.height;
  if (!r.has(n)) return false;
  b.pixels.assign(r.d.begin() + r.pos, r.d.begin() + r.pos + n);
  r.pos += n;
  return true;
}
}  // namespace

std::optional<std::vector<IndexedBitmap>> parse_mrg(std::span<const std::uint8_t> file) {
  Reader r{file};
  if (!r.has(2)) return std::nullopt;
  std::size_t count = r.u16();
  if (!r.has(count * 4 + 4)) return std::nullopt;
  std::vector<std::uint32_t> offsets(count);
  for (auto& o : offsets) o = r.u32();
  std::uint32_t eof = r.u32();
  std::vector<IndexedBitmap> out(count);
  for (std::size_t i = 0; i < count; ++i) {
    if (r.pos > offsets[i] || offsets[i] > file.size()) return std::nullopt;
    while (r.pos < offsets[i]) if (r.u8() != 0) return std::nullopt;  // padding must be zero
    if (!read_bitmap(r, out[i])) return std::nullopt;
  }
  if (r.pos != eof) return std::nullopt;
  return out;
}

std::optional<std::vector<IndexedBitmap>> parse_cursors(std::span<const std::uint8_t> file) {
  Reader r{file};
  std::vector<IndexedBitmap> out;
  while (!r.eof()) {
    IndexedBitmap b;
    if (!read_bitmap(r, b)) return std::nullopt;
    out.push_back(std::move(b));
  }
  return out;
}

std::optional<Font> parse_font(std::span<const std::uint8_t> file) {
  Reader r{file};
  if (!r.has(9) || r.u8() != 1) return std::nullopt;
  Font f;
  f.height = r.u8();
  f.first = r.u8();
  f.last = r.u8();
  f.size = r.u16();
  if (r.u8() != 0) return std::nullopt;
  f.type = r.u8();
  f.data_width = r.u8();
  if (f.type > 1 || f.last < f.first) return std::nullopt;
  if (f.type == 0 && f.data_width != 0) return std::nullopt;
  for (unsigned c = f.first; c <= f.last && !r.eof(); ++c) {
    FontGlyph g;
    g.width = r.u8();
    if (f.type == 0) {
      if (!r.has(f.height)) break;  // truncated tail: some fonts end early
      g.pixels.assign(std::size_t{g.width} * f.height, 0);
      for (unsigned y = 0; y < f.height; ++y) {
        std::uint8_t row = r.u8();
        for (unsigned x = 0; x < g.width && x < 8; ++x) g.pixels[y * g.width + x] = (row & (0x80 >> x)) ? 1 : 0;
      }
    } else {
      if (g.width == 0xFF) g.width = f.data_width;
      std::size_t n = std::size_t{f.height} * f.data_width;
      if (!r.has(n)) break;
      g.pixels.resize(std::size_t{g.width} * f.height);
      for (unsigned y = 0; y < f.height; ++y)
        for (unsigned x = 0; x < f.data_width; ++x) {
          std::uint8_t v = r.u8();
          if (x < g.width) g.pixels[y * g.width + x] = v;
        }
    }
    f.glyphs.push_back(std::move(g));
  }
  return f;
}

}  // namespace afu
