#include "afu/textures.h"

#include <cstring>

namespace afu {
namespace {
struct R {
  std::span<const std::uint8_t> d;
  std::size_t p = 0;
  bool has(std::size_t n) const { return p <= d.size() && d.size() - p >= n; }
  std::uint8_t u8() { return d[p++]; }
  std::uint16_t u16() { auto v = static_cast<std::uint16_t>(d[p] | d[p + 1] << 8); p += 2; return v; }
  std::uint32_t u32() { std::uint32_t v = d[p] | d[p + 1] << 8 | d[p + 2] << 16 | static_cast<std::uint32_t>(d[p + 3]) << 24; p += 4; return v; }
  std::uint16_t u16be() { auto v = static_cast<std::uint16_t>(d[p] << 8 | d[p + 1]); p += 2; return v; }
  std::uint32_t u32be() { std::uint32_t v = static_cast<std::uint32_t>(d[p]) << 24 | d[p + 1] << 16 | d[p + 2] << 8 | d[p + 3]; p += 4; return v; }
  float f32() { std::uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return f; }
  std::string cstr(std::size_t n) { std::string s; for (std::size_t i = 0; i < n; ++i) { char c = static_cast<char>(d[p + i]); if (c == 0) break; s += c; } p += n; return s; }
};

bool lzw_decode(const std::vector<std::uint8_t>& data, unsigned min_code, std::size_t want, std::vector<std::uint8_t>& out) {
  struct Entry { int prefix; std::uint8_t suffix; };
  std::vector<Entry> table(4096);
  unsigned clear = 1u << min_code, eoi = clear + 1, next = eoi + 1, size = min_code + 1;
  for (unsigned i = 0; i < clear; ++i) table[i] = {-1, static_cast<std::uint8_t>(i)};
  int prev = -1;
  std::uint32_t acc = 0; unsigned nbits = 0;
  std::vector<std::uint8_t> tmp;
  for (std::size_t i = 0; i < data.size() && out.size() < want;) {
    while (nbits < size && i < data.size()) { acc |= static_cast<std::uint32_t>(data[i++]) << nbits; nbits += 8; }
    if (nbits < size) break;
    unsigned code = acc & ((1u << size) - 1);
    acc >>= size; nbits -= size;
    if (code == clear) { next = eoi + 1; size = min_code + 1; prev = -1; continue; }
    if (code == eoi) break;
    int cur = static_cast<int>(code);
    std::uint8_t first;
    if (code < next) {
      tmp.clear();
      for (int c = cur; c >= 0; c = table[c].prefix) tmp.push_back(table[c].suffix);
      first = tmp.back();
    } else if (code == next && prev >= 0) {
      tmp.clear();
      for (int c = prev; c >= 0; c = table[c].prefix) tmp.push_back(table[c].suffix);
      first = tmp.back();
      tmp.insert(tmp.begin(), first);
    } else return false;
    for (auto it = tmp.rbegin(); it != tmp.rend() && out.size() < want; ++it) out.push_back(*it);
    if (prev >= 0 && next < 4096) { table[next++] = {prev, first}; if (next == (1u << size) && size < 12) ++size; }
    prev = cur;
  }
  return out.size() == want;
}
}  // namespace

std::optional<TextureImage> parse_gif(std::span<const std::uint8_t> file) {
  R r{file};
  if (!r.has(13) || std::memcmp(file.data(), "GIF8", 4) != 0) return std::nullopt;
  r.p = 10;
  std::uint8_t flags = r.u8();
  r.p += 2;  // background, aspect
  TextureImage img;
  auto read_table = [&](unsigned bits) {
    std::size_t n = std::size_t{1} << bits;
    if (!r.has(n * 3)) return false;
    img.palette.resize(n);
    for (auto& c : img.palette) { c = {r.u8(), r.u8(), r.u8()}; }
    return true;
  };
  if ((flags & 0x80) && !read_table((flags & 7) + 1)) return std::nullopt;
  while (r.has(1)) {
    std::uint8_t b = r.u8();
    if (b == 0x21) { if (!r.has(1)) return std::nullopt; r.u8(); while (r.has(1)) { std::uint8_t n = r.u8(); if (!n) break; r.p += n; } continue; }
    if (b != 0x2C) return std::nullopt;
    if (!r.has(9)) return std::nullopt;
    r.p += 4;
    img.width = r.u16(); img.height = r.u16();
    std::uint8_t lf = r.u8();
    if ((lf & 0x80) && !read_table((lf & 7) + 1)) return std::nullopt;
    if (!r.has(1)) return std::nullopt;
    unsigned min_code = r.u8();
    if (min_code < 1 || min_code > 11) return std::nullopt;
    std::vector<std::uint8_t> data;
    while (r.has(1)) { std::uint8_t n = r.u8(); if (!n) break; if (!r.has(n)) return std::nullopt; data.insert(data.end(), file.begin() + r.p, file.begin() + r.p + n); r.p += n; }
    std::vector<std::uint8_t> idx;
    std::size_t want = std::size_t{img.width} * img.height;
    if (!lzw_decode(data, min_code, want, idx)) return std::nullopt;
    if (lf & 0x40) {  // interlaced
      img.pixels.assign(want, 0);
      std::size_t src = 0;
      for (auto [start, step] : {std::pair{0u, 8u}, {4u, 8u}, {2u, 4u}, {1u, 2u}})
        for (unsigned y = start; y < img.height; y += step, ++src)
          std::memcpy(&img.pixels[std::size_t{y} * img.width], &idx[src * img.width], img.width);
    } else img.pixels = std::move(idx);
    return img;
  }
  return std::nullopt;
}

std::optional<TextureImage> parse_lbm(std::span<const std::uint8_t> file) {
  R r{file};
  if (!r.has(12) || std::memcmp(file.data(), "FORM", 4) != 0 || std::memcmp(file.data() + 8, "PBM ", 4) != 0) return std::nullopt;
  r.p = 4;
  if (r.u32be() != file.size() - 8) return std::nullopt;
  r.p = 12;
  TextureImage img;
  bool compressed = false, have_hdr = false, have_body = false;
  while (r.has(8)) {
    char type[5] = {};
    std::memcpy(type, file.data() + r.p, 4); r.p += 4;
    std::size_t size = r.u32be(), start = r.p;
    if (!r.has(size)) return std::nullopt;
    if (!std::strcmp(type, "BMHD")) {
      if (size < 20) return std::nullopt;
      img.width = r.u16be(); img.height = r.u16be(); r.p += 4;
      r.p += 2; compressed = r.u8() == 1;
      have_hdr = true;
    } else if (!std::strcmp(type, "CMAP")) {
      for (std::size_t i = 0; i + 2 < size; i += 3) img.palette.push_back({r.u8(), r.u8(), r.u8()});
    } else if (!std::strcmp(type, "BODY")) {
      if (!have_hdr) return std::nullopt;
      std::size_t end = start + size;
      if (compressed) {
        while (r.p < end) {
          std::uint8_t n = r.u8();
          if (n < 128) { if (r.p + n + 1 > end) return std::nullopt; for (unsigned i = 0; i <= n; ++i) img.pixels.push_back(r.u8()); }
          else if (n > 128) { if (r.p >= end) return std::nullopt; img.pixels.insert(img.pixels.end(), 257 - n, r.u8()); }
        }
      } else img.pixels.assign(file.begin() + r.p, file.begin() + end);
      have_body = true;
    }
    r.p = start + size;  // chunks in these files are not word-padded
  }
  if (!have_hdr || !have_body || img.pixels.size() != std::size_t{img.width} * img.height) return std::nullopt;
  return img;
}

std::optional<MaterialFile> parse_material(std::span<const std::uint8_t> file) {
  R r{file};
  if (!r.has(0x1e)) return std::nullopt;
  std::uint32_t size = r.u32(), n = r.u32();
  if (size != n * 36 || r.u16() != 110 || file.size() < 0x1e + size) return std::nullopt;  // the *x.mtl test files carry 10 trailing bytes
  r.p = 0x1e;
  MaterialFile m;
  for (std::uint32_t i = 0; i < n; ++i) {
    MaterialEntry e;
    r.p += 8; e.type = r.u32(); r.p += 4;
    e.image_file = r.cstr(13); e.object_name = r.cstr(7);
    m.entries.push_back(std::move(e));
  }
  return m;
}

std::optional<Model> parse_model(std::span<const std::uint8_t> file) {
  R r{file};
  constexpr std::size_t kHdr = 0x1e;
  if (!r.has(kHdr + 0x30)) return std::nullopt;
  std::uint32_t size = r.u32();
  if (file.size() != std::size_t{size} + kHdr || r.u16() != 110) return std::nullopt;
  Model m;
  r.p = 10;
  m.name = r.cstr(kHdr - 10);
  r.p = kHdr;
  auto at = [&](std::size_t off) { r.p = kHdr + off; };
  if (r.u32() != 0) return std::nullopt;
  std::uint32_t nmesh = r.u32(), mesh_off = r.u32();
  r.u32();
  for (auto& f : m.size) f = r.f32();
  for (auto& f : m.centre) f = r.f32();
  { std::uint32_t off = r.u32(); if (off != r.p - kHdr) return std::nullopt; }
  at(mesh_off);
  struct Hdr { std::int32_t n; std::uint32_t faces, vo, uo, fo, vno, fno, fdo; };
  std::vector<Hdr> hs;
  for (std::uint32_t i = 0; i < nmesh; ++i) {
    if (!r.has(44)) return std::nullopt;
    Hdr h{};
    h.n = static_cast<std::int32_t>(r.u32()); h.faces = r.u32();
    if (r.u32() != 2) return std::nullopt;
    h.vo = r.u32(); h.uo = r.u32();
    if (r.u32() != 0 || r.u32() != 0) return std::nullopt;
    h.fo = r.u32(); h.vno = r.u32(); h.fno = r.u32(); h.fdo = r.u32();
    hs.push_back(h);
  }
  for (const Hdr& h : hs) {
    Mesh me;
    me.vertices_flag = h.n < 0;
    std::size_t nv = h.n < 0 ? std::size_t(-static_cast<std::int64_t>(h.n)) : std::size_t(h.n);
    auto vec3s = [&](std::uint32_t off, std::size_t n, std::vector<std::array<float, 3>>& out) {
      at(off); if (!r.has(n * 12)) return false;
      for (std::size_t i = 0; i < n; ++i) out.push_back({r.f32(), r.f32(), r.f32()});
      return true;
    };
    if (!vec3s(h.vo, nv, me.vertices)) return std::nullopt;
    if (h.uo) { at(h.uo); if (!r.has(nv * 8)) return std::nullopt; for (std::size_t i = 0; i < nv; ++i) { std::uint32_t a = r.u32(), b = r.u32(); me.uvs.push_back({a, b}); } }
    if (h.fo) {
      at(h.fo); if (!r.has(std::size_t{h.faces} * 8)) return std::nullopt;
      for (std::uint32_t i = 0; i < h.faces; ++i) { Face f; std::uint16_t x = r.u16(); f.material = x & 0x7fff; f.flag = x & 0x8000; f.v = {r.u16(), r.u16(), r.u16()}; me.faces.push_back(f); }
    }
    if (h.vno && !vec3s(h.vno, nv, me.vertex_normals)) return std::nullopt;
    if (h.fno && !vec3s(h.fno, h.faces, me.face_normals)) return std::nullopt;
    if (h.fdo) { at(h.fdo); if (!r.has(std::size_t{h.faces} * 4)) return std::nullopt; for (std::uint32_t i = 0; i < h.faces; ++i) me.face_distances.push_back(r.f32()); }
    m.meshes.push_back(std::move(me));
  }
  return m;
}

}  // namespace afu
