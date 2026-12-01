// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/dos/scene3d.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace afu::dos {

using machine::Cpu;

namespace {
constexpr uint32_t kDrawPolygon = 0xbcd70;   // cdecl (vertices, material, flags, count, shade)
constexpr uint32_t kProjected = 0xc88f7;     // in 0xc87b8, after the vertex's y was rounded (edx = record)
constexpr uint32_t kScreenFlush = 0x343ee;   // the game copies its back buffer to the screen
constexpr uint32_t kViewPointer = 0x2114ac;  // top-left pixel of the current 3D view in the back buffer
constexpr uint32_t kPolygonCount = 0x2369b8;
constexpr uint32_t kShadeTable = 0x24e384;   // 33 rows x 256
constexpr uint32_t kColourTable = 0x23db84;  // 15-bit RGB -> palette index
constexpr uint32_t kBlendTables = 0x245f84;  // 16-bit colour parts for translucency, rows of 0x200 bytes
constexpr uint32_t kBackBufferRows = 0x150350;  // row pointers of the 640 x 480 back buffer

float as_float(uint32_t v) { float f; std::memcpy(&f, &v, 4); return f; }
double as_double(uint64_t v) { double d; std::memcpy(&d, &v, 8); return d; }
}  // namespace

bool Scene3D::attach(Cpu& cpu, bool replace) {
  // The code at each listening place, as in version 1.01a (after loading).
  struct Expect { uint32_t at; std::array<uint8_t, 9> bytes; };
  static const Expect kExpect[] = {
      {kDrawPolygon, {0x53, 0x56, 0x57, 0x83, 0xec, 0x04, 0x8b, 0x5c, 0x24}},
      {kProjected, {0x8b, 0x42, 0x04, 0x39, 0xe8, 0x7d, 0x0a, 0x80, 0x4a}},
      {kScreenFlush, {0x06, 0x55, 0x53, 0x56, 0x57, 0xc7, 0x05, 0x9c, 0x83}},
  };
  for (const auto& e : kExpect)
    for (size_t i = 0; i < e.bytes.size(); ++i)
      if (mem_.read8(shift_ + e.at + uint32_t(i)) != e.bytes[i]) return false;
  replace_ = replace;
  cpu.add_probe(shift_ + kDrawPolygon, [this](Cpu& c) { on_polygon(c); });
  cpu.add_probe(shift_ + kProjected, [this](Cpu& c) { on_projected(c); });
  cpu.add_probe(shift_ + kScreenFlush, [this](Cpu&) { end_frame(); });
  return true;
}

// The projection routine has just rounded the vertex to whole pixels; keep the unrounded position.
void Scene3D::on_projected(Cpu& c) {
  const uint32_t rec = c.r[machine::EDX];
  const double xc = as_float(mem_.read32(rec + 0xc)), yc = as_float(mem_.read32(rec + 0x10)), zc = as_float(mem_.read32(rec + 0x14));
  if (zc == 0) return;
  const double inv = 1.0 / zc;
  const double bias = as_double(mem_.read64(shift_ + 0x1024cc));
  const double fx = xc * as_double(mem_.read64(shift_ + 0x211e74)) * inv + bias + int32_t(mem_.read32(shift_ + 0x211ecc));
  const double fy = yc * as_double(mem_.read64(shift_ + 0x211e7c)) * inv + bias + int32_t(mem_.read32(shift_ + 0x211ec8));
  const std::array<int32_t, 3> key{int32_t(mem_.read32(rec)), int32_t(mem_.read32(rec + 4)), int32_t(mem_.read32(rec + 8))};
  if (precise_.size() < 200000) precise_[key] = {fx, fy};
}

void Scene3D::on_polygon(Cpu& c) {
  const uint32_t sp = c.seg[machine::SS].base + c.r[machine::ESP];
  auto arg = [&](int k) { return mem_.read32(sp + 4 + 4 * uint32_t(k)); };
  const uint32_t verts = arg(0), material = arg(1), flags = arg(2), count = arg(3);
  const int32_t shade = int32_t(arg(4));
  const int mode = int(flags & 0x1f);
  if (shade == 0x4000 || shade > 0x3fff || (mode != 5 && mode != 7 && mode != 11) || count < 3 || count > 64)
    return;  // left to the original (0x4000 draws nothing there)
  // Only the full-detail layout (one view pixel per screen pixel, 640 bytes a row).
  if (mem_.read32(shift_ + 0x211f14) != 640 || mem_.read32(shift_ + 0x211ed8) != 0) return;

  Polygon p;
  p.mode = mode;
  if (shade > 0xff) {
    p.blend_dst = shift_ + kBlendTables + uint32_t(shade >> 8) * 0x200;
    p.blend_src = shift_ + kBlendTables + uint32_t(0x40 - (shade >> 8)) * 0x200;
  }
  p.view = mem_.read32(shift_ + kViewPointer);
  if (building_.polygons.empty() || p.view != last_view_) {  // a view begins: remember the back buffer
    if (building_.polygons.empty()) building_.base = mem_.read32(shift_ + kBackBufferRows);
    if (building_.snapshots.size() < 16) {
      building_.snapshots.emplace_back(640 * 480);
      mem_.read(building_.base, building_.snapshots.back().data(), 640 * 480);
    }
    last_view_ = p.view;
  }
  p.snapshot = int(building_.snapshots.size()) - 1;
  if (mode == 5 || mode == 11) {
    p.tex_width = int32_t(mem_.read32(material + 0xc));
    p.tex_height = int32_t(mem_.read32(material + 0x10));
    p.texture = mem_.read32(material + 0x14);
  } else {
    p.colour = mem_.read8(shift_ + kColourTable + (material & 0x7fff));
  }
  p.v.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t a = verts + i * 0x1c;
    Vertex v;
    const int32_t x = int32_t(mem_.read32(a)), y = int32_t(mem_.read32(a + 4));
    v.ix = x;
    v.iy = y;
    v.z = int32_t(mem_.read32(a + 8));
    v.light = int32_t(mem_.read32(a + 0x10));
    v.u = int32_t(mem_.read32(a + 0x14));
    v.v = int32_t(mem_.read32(a + 0x18));
    auto it = precise_.find({x, y, v.z});
    if (it != precise_.end() && std::abs(it->second.first - x) <= 1.0 && std::abs(it->second.second - y) <= 1.0) {
      v.x = it->second.first;
      v.y = it->second.second;
    } else {
      v.x = x;
      v.y = y;
    }
    p.v.push_back(v);
  }
  building_.polygons.push_back(std::move(p));
  ++captured_;
  if (replace_) {  // the original does not draw it: return to the caller (cdecl, caller pops)
    fill_depth(building_.polygons.back());  // what is drawn later (beams, shields) is still hidden behind it
    mem_.write32(shift_ + kPolygonCount, mem_.read32(shift_ + kPolygonCount) + 1);
    c.eip = c.pop32();
  }
}

// The original's depth buffer: one dword per view pixel, rows of [0x211ed4] dwords from [0x236f0c];
// a row is cleared (0) the first time a view's polygon touches it (flag bytes from 0x236a14, reset
// per view). A pixel takes the polygon's 1/z (x 2048) when that is greater.
void Scene3D::fill_depth(const Polygon& p) {
  const uint32_t zbuf = mem_.read32(shift_ + 0x236f0c);
  const int32_t pitch = int32_t(mem_.read32(shift_ + 0x211ed4));
  const int32_t width = int32_t(mem_.read32(shift_ + 0x211eec));
  const int32_t rows = int32_t(mem_.read32(shift_ + 0x211ee8));
  if (zbuf == 0 || pitch <= 0 || width <= 0 || rows <= 0) return;
  for (size_t k = 1; k + 1 < p.v.size(); ++k) {
    const Vertex* t[3] = {&p.v[0], &p.v[k], &p.v[k + 1]};
    const double x0 = t[0]->ix, y0 = t[0]->iy, x1 = t[1]->ix, y1 = t[1]->iy, x2 = t[2]->ix, y2 = t[2]->iy;
    const double area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (std::abs(area) < 1e-9) continue;
    const int top = std::max(0, int(std::min({y0, y1, y2}))), bottom = std::min(rows - 1, int(std::max({y0, y1, y2})));
    const int left = std::max(0, int(std::min({x0, x1, x2}))), right = std::min(width - 1, int(std::max({x0, x1, x2})));
    for (int y = top; y <= bottom; ++y) {
      const uint32_t flag = shift_ + 0x236a14 + uint32_t(y);
      const uint32_t row = zbuf + uint32_t(pitch * y * 4);
      if (mem_.read8(flag) == 0) {
        mem_.write8(flag, 1);
        for (int x = 0; x < width; ++x) mem_.write32(row + uint32_t(x * 4), 0);
      }
      for (int x = left; x <= right; ++x) {
        const double cx = x + 0.5, cy = y + 0.5;
        double w0 = (x1 - cx) * (y2 - cy) - (x2 - cx) * (y1 - cy);
        double w1 = (x2 - cx) * (y0 - cy) - (x0 - cx) * (y2 - cy);
        double w2 = (x0 - cx) * (y1 - cy) - (x1 - cx) * (y0 - cy);
        if (area < 0) { w0 = -w0; w1 = -w1; w2 = -w2; }
        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        const double sum = w0 + w1 + w2;
        // The span fillers keep 1/z with 11 more fraction bits than the vertices (2^31 / camera z).
        const uint32_t z = uint32_t((w0 * t[0]->z + w1 * t[1]->z + w2 * t[2]->z) / sum * 2048.0);
        const uint32_t at = row + uint32_t(x * 4);
        if (p.mode == 11) {  // see-through texels leave the depth alone
          const int u = int((w0 * t[0]->u + w1 * t[1]->u + w2 * t[2]->u) / sum / 65536.0);
          const int v = int((w0 * t[0]->v + w1 * t[1]->v + w2 * t[2]->v) / sum / 65536.0);
          if (mem_.read8(p.texture + uint32_t(std::max(0, v) * p.tex_width + std::max(0, u))) == 0) continue;
        }
        if (mem_.read32(at) < z) mem_.write32(at, z);
      }
    }
  }
}

void Scene3D::end_frame() {
  if (!building_.polygons.empty()) {
    // What the game drew after its 3D (phaser beams, markers, text) stays in front of it.
    building_.shown.resize(640 * 480);
    mem_.read(building_.base, building_.shown.data(), 640 * 480);
    last_ = std::move(building_);
    building_ = Frame{};
    flushes_since_ = 0;
  } else if (flushes_since_ < 1000) {
    ++flushes_since_;
  }
  precise_.clear();
}

// ---------------------------------------------------------------- drawing

namespace {
template <typename Put>
// Draws into a width x height picture whose top-left is screen pixel (rx, ry), each screen pixel
// becoming scale x scale; put(polygon, x, y, colour index) stores a pixel.
void draw(const Scene3D::Frame& f, int scale, int width, int height, int rx, int ry, const uint8_t* shade,
          const machine::Memory& mem, Put put) {
  std::vector<float> depth(size_t(width) * size_t(height), 0.0f);
  for (const Scene3D::Polygon& p : f.polygons) {
    const int64_t dv = int64_t(p.view) - int64_t(f.base);  // the view's top-left in the back buffer
    if (dv < 0) continue;
    const double ox = double(dv % 640 - rx) * scale, oy = double(dv / 640 - ry) * scale;
    for (size_t k = 1; k + 1 < p.v.size(); ++k) {
      const Scene3D::Vertex* t[3] = {&p.v[0], &p.v[k], &p.v[k + 1]};
      double px[3], py[3];
      for (int i = 0; i < 3; ++i) { px[i] = t[i]->x * scale + ox; py[i] = t[i]->y * scale + oy; }
      const double area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0]);
      if (std::abs(area) < 1e-9) continue;
      const int x0 = std::max(0, int(std::floor(std::min({px[0], px[1], px[2]})))),
                x1 = std::min(width - 1, int(std::ceil(std::max({px[0], px[1], px[2]})))),
                y0 = std::max(0, int(std::floor(std::min({py[0], py[1], py[2]})))),
                y1 = std::min(height - 1, int(std::ceil(std::max({py[0], py[1], py[2]}))));
      for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
          const double cx = x + 0.5, cy = y + 0.5;
          double w0 = (px[1] - cx) * (py[2] - cy) - (px[2] - cx) * (py[1] - cy);
          double w1 = (px[2] - cx) * (py[0] - cy) - (px[0] - cx) * (py[2] - cy);
          double w2 = (px[0] - cx) * (py[1] - cy) - (px[1] - cx) * (py[0] - cy);
          if (area < 0) { w0 = -w0; w1 = -w1; w2 = -w2; }
          if (w0 < 0 || w1 < 0 || w2 < 0) continue;
          const double s = w0 + w1 + w2;
          if (s <= 0) continue;
          w0 /= s; w1 /= s; w2 /= s;
          const float z = float(w0 * t[0]->z + w1 * t[1]->z + w2 * t[2]->z);
          float& d = depth[size_t(y) * size_t(width) + size_t(x)];
          if (!(z > d)) continue;
          uint8_t index;
          if (p.mode == 5 || p.mode == 11) {
            const int u = int((w0 * t[0]->u + w1 * t[1]->u + w2 * t[2]->u) / 65536.0);
            const int v = int((w0 * t[0]->v + w1 * t[1]->v + w2 * t[2]->v) / 65536.0);
            index = mem.read8(p.texture + uint32_t(std::max(0, v) * p.tex_width + std::max(0, u)));
          } else {
            index = p.colour;
          }
          if (p.mode == 11) {
            if (index == 0) continue;  // see-through
          } else {
            const double light = w0 * t[0]->light + w1 * t[1]->light + w2 * t[2]->light;
            const int row = std::clamp(int((light + 0x800) / 4096.0), 0, 32);
            index = shade[row * 256 + index];
          }
          d = z;
          put(p, x, y, index);
        }
      }
    }
  }
}
// A translucent polygon's colour over the colour already there (see scene3d.h).
uint8_t blend(const machine::Memory& mem, uint32_t shift, const Scene3D::Polygon& p, uint8_t src, uint8_t dst) {
  const uint32_t d = mem.read16(uint32_t(int64_t(p.blend_dst) + 2 * int64_t(int8_t(dst))));
  const uint32_t s = mem.read16(p.blend_src + 2u * src);
  return mem.read8(shift + kColourTable + ((d + s) & 0xffff));
}
}  // namespace

void Scene3D::render(const Frame& f, int scale, std::vector<uint8_t>& image, int width, int height, uint32_t base,
                     int pitch) const {
  uint8_t shade[33 * 256];
  mem_.read(shift_ + kShadeTable, shade, sizeof shade);
  const int64_t d = int64_t(base) - int64_t(f.base);
  draw(f, scale, width, height, int(d % pitch), int(d / pitch), shade, mem_,
       [&](const Scene3D::Polygon& p, int x, int y, uint8_t c) {
         uint8_t& at = image[size_t(y) * size_t(width) + size_t(x)];
         at = p.blend_dst ? blend(mem_, shift_, p, c, at) : c;
       });
}

void Scene3D::render_rgb(const Frame& f, int scale, std::vector<uint32_t>& rgb, int width, int height,
                         const uint8_t* screen, const uint32_t palette[256]) const {
  std::vector<uint32_t> layer;
  int rect[4];
  if (!render_layer(f, scale, screen, palette, layer, rect)) return;
  const int w = rect[2] * scale, h = rect[3] * scale;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const uint32_t c = layer[size_t(y) * size_t(w) + size_t(x)];
      const int X = rect[0] * scale + x, Y = rect[1] * scale + y;
      if (c && X < width && Y < height) rgb[size_t(Y) * size_t(width) + size_t(X)] = c;
    }
}

bool Scene3D::render_layer(const Frame& f, int scale, const uint8_t* screen, const uint32_t palette[256],
                           std::vector<uint32_t>& layer, int rect[4]) const {
  if (f.polygons.empty() || f.shown.size() != 640 * 480) return false;
  int x0 = 640, y0 = 480, x1 = -1, y1 = -1;  // the screen area the polygons cover
  for (const Polygon& p : f.polygons) {
    const int64_t dv = int64_t(p.view) - int64_t(f.base);
    if (dv < 0) continue;
    const int vx = int(dv % 640), vy = int(dv / 640);
    for (const Vertex& v : p.v) {
      x0 = std::min(x0, vx + int(std::floor(v.x)) - 1);
      y0 = std::min(y0, vy + int(std::floor(v.y)) - 1);
      x1 = std::max(x1, vx + int(std::ceil(v.x)) + 1);
      y1 = std::max(y1, vy + int(std::ceil(v.y)) + 1);
    }
  }
  x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, 639); y1 = std::min(y1, 479);
  if (x1 < x0 || y1 < y0) return false;
  rect[0] = x0; rect[1] = y0; rect[2] = x1 - x0 + 1; rect[3] = y1 - y0 + 1;
  const int width = rect[2] * scale, height = rect[3] * scale;
  // Colour indices as the game would have them, starting from the screen before the 3D (so that
  // translucent polygons mix with what is behind them), and which pixels the 3D covers.
  const std::vector<uint8_t>& under = f.snapshots.empty() ? f.shown : f.snapshots.back();
  std::vector<uint8_t> idx(size_t(width) * size_t(height)), covered(idx.size(), 0);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x)
      idx[size_t(y) * size_t(width) + size_t(x)] = under[size_t(y0 + y / scale) * 640 + size_t(x0 + x / scale)];
  uint8_t shade[33 * 256];
  mem_.read(shift_ + kShadeTable, shade, sizeof shade);
  const bool overlay = replace_;
  draw(f, scale, width, height, x0, y0, shade, mem_, [&](const Polygon& p, int x, int y, uint8_t c) {
    const size_t i = size_t(y0 + y / scale) * 640 + size_t(x0 + x / scale);
    if (overlay && p.snapshot >= 0 && f.shown[i] != f.snapshots[size_t(p.snapshot)][i]) return;  // drawn over
    const size_t k = size_t(y) * size_t(width) + size_t(x);
    idx[k] = p.blend_dst ? blend(mem_, shift_, p, c, idx[k]) : c;
    covered[k] = 1;
  });
  layer.assign(idx.size(), 0);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const size_t k = size_t(y) * size_t(width) + size_t(x);
      if (!covered[k]) continue;
      if (screen && screen[size_t(y0 + y / scale) * 640 + size_t(x0 + x / scale)] != f.shown[size_t(y0 + y / scale) * 640 + size_t(x0 + x / scale)])
        continue;  // the screen has changed there since
      layer[k] = palette[idx[k]];
    }
  return true;
}

bool Scene3D::build_gpu(const Frame& f, const uint8_t* screen, GpuFrame& out) const {
  out.triangles.clear();
  out.textures.clear();
  if (f.polygons.empty() || f.shown.size() != 640 * 480) return false;
  mem_.read(shift_ + kShadeTable, out.shade.data(), out.shade.size());
  // Where the 3D must not show: in each view's area, what changed after its 3D began (drawn over
  // it), and anywhere the screen no longer shows this frame.
  out.hidden.assign(640 * 480, 0);
  if (screen)
    for (size_t i = 0; i < out.hidden.size(); ++i) out.hidden[i] = screen[i] != f.shown[i];
  if (replace_) {
    std::vector<std::array<int, 4>> area(f.snapshots.size(), {640, 480, -1, -1});
    for (const Polygon& p : f.polygons) {
      const int64_t dv = int64_t(p.view) - int64_t(f.base);
      if (dv < 0 || p.snapshot < 0) continue;
      auto& a = area[size_t(p.snapshot)];
      for (const Vertex& v : p.v) {
        a[0] = std::min(a[0], int(dv % 640) + int(std::floor(v.x)) - 1);
        a[1] = std::min(a[1], int(dv / 640) + int(std::floor(v.y)) - 1);
        a[2] = std::max(a[2], int(dv % 640) + int(std::ceil(v.x)) + 1);
        a[3] = std::max(a[3], int(dv / 640) + int(std::ceil(v.y)) + 1);
      }
    }
    for (size_t k = 0; k < area.size(); ++k) {
      const auto& a = area[k];
      for (int y = std::max(a[1], 0); y <= std::min(a[3], 479); ++y)
        for (int x = std::max(a[0], 0); x <= std::min(a[2], 639); ++x) {
          const size_t i = size_t(y) * 640 + size_t(x);
          if (f.shown[i] != f.snapshots[k][i]) out.hidden[i] = 1;
        }
    }
  }
  std::map<std::pair<uint32_t, int32_t>, int> textures;  // (pixels, width) -> index
  for (const Polygon& p : f.polygons) {
    const int64_t dv = int64_t(p.view) - int64_t(f.base);
    if (dv < 0) continue;
    const float ox = float(dv % 640), oy = float(dv / 640);
    int tex = -1;
    if (p.mode != 7) {
      if (p.tex_width <= 0 || p.tex_height <= 0 || p.tex_width > 1024 || p.tex_height > 1024) continue;
      auto [it, added] = textures.try_emplace({p.texture, p.tex_width}, int(out.textures.size()));
      if (added) {
        GpuFrame::Texture t;
        t.width = p.tex_width;
        t.height = p.tex_height;
        t.pixels.resize(size_t(t.width) * size_t(t.height));
        mem_.read(p.texture, t.pixels.data(), t.pixels.size());
        uint64_t h = 1469598103934665603ull ^ (uint64_t(t.width) << 32 | uint32_t(t.height));
        for (uint8_t b : t.pixels) h = (h ^ b) * 1099511628211ull;
        t.key = h;
        out.textures.push_back(std::move(t));
      }
      tex = it->second;
    }
    // Translucent: the new colour's weight is its table row, 64 - shade/256 of 64.
    const float alpha = p.blend_src ? float((p.blend_src - (shift_ + kBlendTables)) / 0x200) / 64.0f : 1.0f;
    for (size_t k = 1; k + 1 < p.v.size(); ++k) {
      GpuFrame::Triangle t;
      const Vertex* c[3] = {&p.v[0], &p.v[k], &p.v[k + 1]};
      for (int i = 0; i < 3; ++i)
        t.v[i] = {float(c[i]->x) + ox, float(c[i]->y) + oy, float(c[i]->z) / 1048576.0f, float(c[i]->light),
                  float(c[i]->u) / 65536.0f, float(c[i]->v) / 65536.0f};
      t.texture = tex;
      t.mode = uint8_t(p.mode);
      t.colour = p.colour;
      t.alpha = alpha;
      out.triangles.push_back(t);
    }
  }
  return !out.triangles.empty();
}

// A simple file of the frame, for testing the graphics-card drawing away from the game.
bool GpuFrame::save(const std::string& path) const {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  auto put = [&](const void* d, size_t n) { std::fwrite(d, 1, n, f); };
  const uint32_t nt = uint32_t(triangles.size()), nx = uint32_t(textures.size());
  put("AFG1", 4);
  put(&nt, 4);
  put(triangles.data(), triangles.size() * sizeof(Triangle));
  put(&nx, 4);
  for (const Texture& t : textures) {
    put(&t.key, 8); put(&t.width, 4); put(&t.height, 4); put(t.pixels.data(), t.pixels.size());
  }
  put(hidden.data(), hidden.size());
  put(shade.data(), shade.size());
  std::fclose(f);
  return true;
}

bool GpuFrame::load(const std::string& path) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  auto get = [&](void* d, size_t n) { return std::fread(d, 1, n, f) == n; };
  char magic[4];
  uint32_t nt = 0, nx = 0;
  bool ok = get(magic, 4) && std::memcmp(magic, "AFG1", 4) == 0 && get(&nt, 4);
  if (ok) { triangles.resize(nt); ok = get(triangles.data(), nt * sizeof(Triangle)) && get(&nx, 4); }
  if (ok) {
    textures.resize(nx);
    for (Texture& t : textures) {
      ok = ok && get(&t.key, 8) && get(&t.width, 4) && get(&t.height, 4);
      if (!ok) break;
      t.pixels.resize(size_t(t.width) * size_t(t.height));
      ok = get(t.pixels.data(), t.pixels.size());
    }
  }
  hidden.resize(640 * 480);
  ok = ok && get(hidden.data(), hidden.size()) && get(shade.data(), shade.size());
  std::fclose(f);
  return ok;
}

}  // namespace afu::dos
