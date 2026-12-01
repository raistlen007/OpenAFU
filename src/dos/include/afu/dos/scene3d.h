// SPDX-License-Identifier: GPL-3.0-or-later
// Native drawing of the game's 3D views (space combat), at any resolution.
//
// The game's 3D library hands every visible polygon to one routine, 0xbcd70 (cdecl: vertices,
// material, flags, vertex count, shade), which fills it into the 8-bit screen back buffer with a
// 1/z depth buffer. Scene3D listens there: it records each polygon with what it needs to be drawn
// again (corners, lighting, texture or colour, where the view sits on the screen) and can draw a
// whole frame of them itself, at a multiple of the original resolution. Corner positions are taken
// before the game rounds them to whole pixels (the projection routine 0xc87b8 still has them as
// floating point), so a larger picture is also a sharper one.
//
// Drawing rules, as the original span fillers do them (8-bit mode, tables 0x188aec/0x188a2c):
//   - depth: a pixel is written when its 1/z value (vertex z = 2^20 / camera z) is greater than the
//     depth buffer's (cleared to 0 per frame), so nearer wins and ties keep the first;
//   - light: vertex light is 16.16 (1.0 = normal); row (light + 0x800) >> 12 of the shade table at
//     0x24e384 (256 bytes per row; rows below 16 darken, above brighten) maps a colour index to the
//     lit one; light is interpolated across the polygon;
//   - flags & 0x1f == 5: textured; material = texture record (+0x0c width, +0x14 8-bit pixels),
//     vertex u/v 16.16, texel = pixels[v * width + u], affine;
//   - flags & 0x1f == 7: one colour; material = 15-bit RGB, palette index from the table at 0x23db84;
//   - flags & 0x1f == 11: textured, unlit (the texel as it is), texel 0 see-through (no depth either).
// Translucent polygons (shade 0x100..0x3fff, e.g. shields): alpha a = shade >> 8 of 64; the colour
// becomes table[dst_word + src_word] (0x23db84), with dst_word the 16-bit entry for the colour already
// there (signed byte index) in the row at 0x245f84 + a * 0x200 and src_word the entry for the new
// colour in the row at 0x245f84 + (64 - a) * 0x200 (fillers 0xd14e8, 0xd2134). Shade 0x4000 draws
// nothing. Other modes are left to the original routine.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "afu/machine/cpu.h"
#include "afu/machine/memory.h"

namespace afu::dos {

// One frame of the game's 3D, ready for a graphics card: triangles in screen pixels with the
// texture, colour and lighting rules of the original (see Scene3D), the textures they use, and the
// screen pixels where the 3D must not show (the game drew over it afterwards, or the screen has
// changed since).
struct GpuFrame {
  struct Vertex {
    float x, y;      // screen pixels (640 x 480), sub-pixel
    float depth;     // 0..1, greater is nearer (1/z)
    float light;     // 16.16 as the game has it: shade row (light + 0x800) >> 12
    float u, v;      // texels
  };
  struct Triangle {
    Vertex v[3];
    int texture = -1;   // index in textures, modes 5 and 11
    uint8_t mode = 0;   // 5 textured + lit, 7 one colour + lit, 11 textured unlit (texel 0 see-through)
    uint8_t colour = 0; // palette index, mode 7
    float alpha = 1;    // weight of the new colour; below 1 for translucent polygons
  };
  struct Texture {
    uint64_t key = 0;   // changes when the pixels do
    int width = 0, height = 0;
    std::vector<uint8_t> pixels;  // palette indices
  };
  std::vector<Triangle> triangles;
  std::vector<Texture> textures;
  std::vector<uint8_t> hidden;          // 640 x 480
  std::array<uint8_t, 33 * 256> shade{};  // the game's shade table (row per light level)

  bool save(const std::string& path) const;
  bool load(const std::string& path);
};

class Scene3D {
 public:
  struct Vertex {
    double x, y;      // view pixels (sub-pixel when known)
    int32_t ix, iy;   // the whole pixels the original uses
    int32_t z;        // 2^20 / camera z: larger is nearer
    int32_t light;    // 16.16
    int32_t u, v;     // 16.16 texel coordinates
  };
  struct Polygon {
    int mode = 0;                 // 5 textured, 7 one colour, 11 textured unlit
    uint32_t blend_dst = 0, blend_src = 0;  // translucent: the two 16-bit tables (guest addresses), else 0
    uint32_t texture = 0;         // texture pixels (guest address), modes 5 and 11
    int32_t tex_height = 0;
    int32_t tex_width = 0;
    uint8_t colour = 0;           // palette index, mode 7
    uint32_t view = 0;            // guest address of the view's top-left pixel in the back buffer
    int snapshot = -1;            // Frame::snapshots entry taken when its view began
    std::vector<Vertex> v;
  };
  struct Frame {
    std::vector<Polygon> polygons;
    uint32_t base = 0;  // guest address of the back buffer's top-left pixel
    // The back buffer when each view's 3D began, and when the frame was shown. Where they differ the
    // game drew something over the 3D afterwards (beams, markers, text) - only exact when replacing.
    std::vector<std::vector<uint8_t>> snapshots;
    std::vector<uint8_t> shown;
  };

  // shift: where the program was loaded (DosMachine's kShift).
  Scene3D(machine::Memory& mem, uint32_t shift) : mem_(mem), shift_(shift) {}

  // Starts listening to the game. With `replace`, polygons Scene3D can draw are not drawn by the
  // original routine any more (the caller then draws them, e.g. with render()).
  // Returns false (and listens to nothing) when the game program is not the version Scene3D knows
  // (1.01a): its code at the listening places differs.
  bool attach(machine::Cpu& cpu, bool replace);

  // The last complete frame (polygons between two screen updates of the game).
  const Frame& last_frame() const { return last_; }
  // Whether the game is drawing 3D now (it was in one of the last few screen updates).
  bool active() const { return !last_.polygons.empty() && flushes_since_ < 8; }

  // Draws a frame's polygons into an 8-bit image of the back buffer starting at guest address
  // `base` (row pitch `pitch` bytes), each original pixel becoming scale x scale pixels; `image`
  // is width x height. Pixels not covered stay as they are. Uses the game's current tables.
  void render(const Frame& f, int scale, std::vector<uint8_t>& image, int width, int height, uint32_t base,
              int pitch) const;
  // render_layer() laid over an RGB picture of the whole (enlarged) screen, for tests.
  void render_rgb(const Frame& f, int scale, std::vector<uint32_t>& rgb, int width, int height,
                  const uint8_t* screen, const uint32_t palette[256]) const;

  // For the window: draws the last frame's 3D at `scale` as a layer to lay over the (enlarged)
  // screen. rect gets the screen area it covers (x, y, width, height in screen pixels) and layer
  // its rect[2]*scale x rect[3]*scale pixels, 0xAARRGGBB, 0 (see-through) where the screen should
  // show: no polygon, something the game drew over the 3D afterwards, or (with `screen`, the
  // 640 x 480 colour indices shown now) a place that changed since that frame. False: nothing.
  bool render_layer(const Frame& f, int scale, const uint8_t* screen, const uint32_t palette[256],
                    std::vector<uint32_t>& layer, int rect[4]) const;

  // The frame for a graphics card (GpuFrame); `screen` as for render_layer. False: nothing to draw.
  bool build_gpu(const Frame& f, const uint8_t* screen, GpuFrame& out) const;

  uint64_t captured() const { return captured_; }

 private:
  void on_polygon(machine::Cpu& c);
  void on_projected(machine::Cpu& c);
  void end_frame();
  void fill_depth(const Polygon& p);

  machine::Memory& mem_;
  uint32_t shift_;
  bool replace_ = false;
  Frame building_, last_;
  uint32_t last_view_ = 0;
  int flushes_since_ = 0;
  uint64_t captured_ = 0;
  // Sub-pixel projection results of this frame: key (x, y, z) as rounded by the game.
  std::map<std::array<int32_t, 3>, std::pair<double, double>> precise_;
};

}  // namespace afu::dos
