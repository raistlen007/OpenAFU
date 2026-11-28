// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/sprite.h"

#include <algorithm>
#include <cstring>

namespace afu {

namespace {

bool n_is_list(const std::string& n) { return n == "LIST"; }

std::uint32_t rd32(std::span<const std::uint8_t> d, std::size_t o) {
  return d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (static_cast<std::uint32_t>(d[o + 3]) << 24);
}
std::uint16_t rd16(std::span<const std::uint8_t> d, std::size_t o) {
  return static_cast<std::uint16_t>(d[o] | (d[o + 1] << 8));
}

// Block names are stored backwards in the file ("TRPS" for "SPRT").
std::string block_name(std::span<const std::uint8_t> d, std::size_t o) {
  return std::string{static_cast<char>(d[o + 3]), static_cast<char>(d[o + 2]),
                     static_cast<char>(d[o + 1]), static_cast<char>(d[o])};
}

// Most-significant-bit-first bit reader, as used by the picture decoders.
class Bits {
 public:
  Bits(const std::uint8_t* p, const std::uint8_t* end) : p_(p), end_(end) {}
  // Peek the next n bits (n <= 24) without consuming; bits past the end read as zero.
  std::uint32_t peek(int n) {
    while (count_ < n) {
      std::uint32_t byte = (p_ < end_) ? *p_ : 0;
      if (p_ < end_) ++p_;
      buf_ |= static_cast<std::uint64_t>(byte) << (56 - count_);
      count_ += 8;
    }
    return static_cast<std::uint32_t>(buf_ >> (64 - n));
  }
  std::uint32_t take(int n) {
    std::uint32_t v = peek(n);
    buf_ <<= n;
    count_ -= n;
    return v;
  }

 private:
  const std::uint8_t* p_;
  const std::uint8_t* end_;
  std::uint64_t buf_ = 0;
  int count_ = 0;
};

// Writes `n` copies of `v` at out[pos], limited to the end of the picture.
void fill(std::vector<std::uint8_t>& out, std::size_t& pos, std::size_t n, std::uint8_t v) {
  const std::size_t room = out.size() - pos;
  n = std::min(n, room);
  std::memset(out.data() + pos, v, n);
  pos += n;
}

// Type 2: two-bit commands.
bool decode_type2(Bits& bits, SpriteImage& img) {
  std::size_t pos = 0;
  const std::size_t total = img.pixels.size();
  while (pos < total) {
    switch (bits.take(2)) {
      case 0: fill(img.pixels, pos, bits.take(8) + 1, img.blank()); break;
      case 1: fill(img.pixels, pos, 1, static_cast<std::uint8_t>(bits.take(8))); break;
      case 2: {
        std::uint8_t v = static_cast<std::uint8_t>(bits.take(8));
        fill(img.pixels, pos, bits.take(3) + 1, v);
        break;
      }
      default: {
        std::uint8_t v = static_cast<std::uint8_t>(bits.take(8));
        fill(img.pixels, pos, bits.take(8) + 1, v);
        break;
      }
    }
  }
  return true;
}

// Type 1: prefix codes, mostly small changes to the previous colour. The running colour
// starts at 255 and all colour arithmetic wraps at 8 bits.
bool decode_type1(Bits& bits, SpriteImage& img) {
  std::size_t pos = 0;
  const std::size_t total = img.pixels.size();
  std::uint8_t colour = 0xFF;
  const std::uint8_t blank = img.blank();
  while (pos < total) {
    if (bits.take(1) == 0) {  // 0 ccc: one pixel, colour +/- small step
      std::uint32_t o = bits.take(3);
      colour = (o & 4) ? static_cast<std::uint8_t>(colour - 1 - (o & 3))
                       : static_cast<std::uint8_t>(colour + 1 + o);
      fill(img.pixels, pos, 1, colour);
    } else if (bits.take(1) == 0) {  // 10 oo lll: run of 1-8, colour +/- small step
      std::uint32_t o = bits.take(2);
      std::size_t n = bits.take(3) + 1;
      colour = (o & 2) ? static_cast<std::uint8_t>(colour + 1 - o)
                       : static_cast<std::uint8_t>(colour + 1 + o);
      fill(img.pixels, pos, n, colour);
    } else if (bits.take(1) == 0) {  // 110 + 7-bit colour (upper palette half) + 1-bit length
      colour = static_cast<std::uint8_t>(bits.take(7) + 128);
      fill(img.pixels, pos, bits.take(1) + 1, colour);
    } else if (bits.take(1) == 0) {  // 1110 + 5-bit length: blank run
      colour = blank;
      fill(img.pixels, pos, bits.take(5) + 1, colour);
    } else if (bits.take(1) == 0) {  // 11110 + 7-bit upper colour + 4-bit length
      colour = static_cast<std::uint8_t>(bits.take(7) + 128);
      fill(img.pixels, pos, bits.take(4) + 1, colour);
    } else if (bits.take(1) == 0) {  // 111110 + 8-bit colour + 8-bit length
      colour = static_cast<std::uint8_t>(bits.take(8));
      fill(img.pixels, pos, bits.take(8) + 1, colour);
    } else {  // 111111 + 1 spare bit: a whole row of blank
      bits.take(1);
      colour = blank;
      fill(img.pixels, pos, img.width, colour);
    }
  }
  return true;
}

}  // namespace

std::uint32_t Sprite::block_dword(const SpriteBlock& b, int index) const {
  const std::size_t o = b.offset + 8 + static_cast<std::size_t>(index) * 4;
  return o + 4 <= file.size() ? rd32(file, o) : 0;
}

std::optional<Sprite> parse_sprite(std::span<const std::uint8_t> file) {
  if (file.size() < 20 || block_name(file, 0) != "SPRT") return std::nullopt;
  const std::uint32_t total = rd32(file, 4);
  if (total > file.size() || rd32(file, 8) != 0x100) return std::nullopt;

  Sprite s;
  s.file = file;
  std::size_t pos = 12;
  while (pos + 8 <= total) {
    SpriteBlock b;
    b.name = block_name(file, pos);
    b.offset = static_cast<std::uint32_t>(pos);
    b.length = rd32(file, pos + 4);
    if (n_is_list(b.name)) {
      // LIST's stored length covers the rest of the file; the block itself is the header,
      // a count and that many offsets, and the next block follows immediately.
      if (pos + 12 > file.size()) return std::nullopt;
      const std::uint32_t count = rd32(file, pos + 8);
      if (pos + 12 + 4ull * count > file.size()) return std::nullopt;
      b.length = 12 + 4 * count;
      for (std::uint32_t i = 0; i < count; ++i)
        s.list_offsets.push_back(static_cast<std::uint32_t>(pos) + rd32(file, pos + 12 + 4 * i));
      s.blocks.push_back(b);
      pos += b.length;
      continue;
    }
    if (b.length < 8 || pos + b.length > file.size()) return std::nullopt;

    // Payload size in dwords (after the 8-byte header) for the fixed-size blocks.
    int expect = -1;
    const std::string& n = b.name;
    if (n == "PAUS" || n == "EXIT" || n == "STAT" || n == "MARK" || n == "MASK" || n == "SNDW" ||
        n == "PLAY" || n == "SILE" || n == "BSON")
      expect = 0;
    else if (n == "SETF" || n == "TIME" || n == "JUMP" || n == "OBJS") expect = 1;
    else if (n == "POSN" || n == "RPOS" || n == "MPOS" || n == "RAND") expect = 2;
    else if (n == "SNDF") expect = 6;  // volume, zero, 16 bytes of file name
    else if (n == "RGBP") expect = 192;
    if (expect >= 0 && b.length != 8u + 4u * expect) b.well_formed = false;

    if (false) {
    } else if (n == "RGBP" && b.well_formed) {
      FullPalette p;
      auto lo = parse_half_palette(file.subspan(pos + 8, kHalfPaletteBytes));
      auto hi = parse_half_palette(file.subspan(pos + 8 + kHalfPaletteBytes, kHalfPaletteBytes));
      if (lo && hi) s.palette = combine_palettes(*lo, *hi);
    }
    s.blocks.push_back(b);
    pos += b.length;
  }
  return s;
}

std::optional<SpriteImage> decode_sprite_image(std::span<const std::uint8_t> file,
                                               std::uint32_t block_offset) {
  // Block header (8) then: width, height (dwords), encoding, type (words), then data.
  if (static_cast<std::size_t>(block_offset) + 20 > file.size()) return std::nullopt;
  const std::string name = block_name(file, block_offset);
  if (name != "COMP" && name != "SCOM") return std::nullopt;
  const std::uint32_t block_len = rd32(file, block_offset + 4);
  if (block_len < 20 || static_cast<std::size_t>(block_offset) + block_len > file.size())
    return std::nullopt;

  SpriteImage img;
  img.width = rd32(file, block_offset + 8);
  img.height = rd32(file, block_offset + 12);
  img.encoding = rd16(file, block_offset + 16);
  img.type = rd16(file, block_offset + 18);
  const std::uint64_t pixels = static_cast<std::uint64_t>(img.width) * img.height;
  if (pixels > (1u << 24)) return std::nullopt;

  const std::uint8_t* data = file.data() + block_offset + 20;
  const std::uint8_t* end = file.data() + block_offset + block_len;

  if (img.type == 3) {
    // The picture data is that of an earlier block, found by stepping back from this block.
    if (block_len < 24) return std::nullopt;
    const std::uint32_t back = rd32(file, block_offset + 20);
    if (back > block_offset) return std::nullopt;
    auto ref = decode_sprite_image(file, block_offset - back);
    if (!ref || ref->type == 3) return std::nullopt;
    // The game decodes the referenced data using this block's width and height.
    if (ref->width != img.width || ref->height != img.height) return std::nullopt;
    return ref;
  }

  img.pixels.assign(pixels, img.blank());
  if (img.type == 4) {
    if (static_cast<std::uint64_t>(end - data) < pixels) return std::nullopt;
    std::memcpy(img.pixels.data(), data, pixels);  // blank pixels already equal the blank index
    return img;
  }
  Bits bits(data, end);
  if (img.type == 1) decode_type1(bits, img);
  else if (img.type == 2) decode_type2(bits, img);
  else return std::nullopt;
  return img;
}

}  // namespace afu
