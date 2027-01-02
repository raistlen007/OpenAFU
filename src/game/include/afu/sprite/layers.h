// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "afu/sprite/render.h"

namespace afu::sprite {

// Keep room coordinates unchanged. A left-side control has a negative x, the
// right strip starts at 640. The same pixel rectangle drives GL and input.
struct Layout {
  static constexpr int kControlsPad = 100;  // the least room beside the picture for the side controls
  int x = 0, y = 0, w = 640, h = 480, pad = 0;
  // `compact`: the side controls are on. Their smallest layout is for 16:9. Windows a little narrower than that
  // (16:10, 3:2) get it too, as wide as the window and centred, with a thin bar above and below.
  static Layout fit(int width, int height, bool wide = true, bool compact = false) {
    if (width < 2 || height < 2) return {};
    if (wide && compact && std::int64_t(width) * 100 >= std::int64_t(height) * 149) {
      const int rows = int(std::int64_t(width) * 9 / 16);
      if (rows < height && fit(width, height).pad < kControlsPad) {
        Layout l = fit(width, rows);
        l.y = (height - rows) / 2;
        return l;
      }
    }
    const int w = std::min(width, height * 4 / 3);
    const int h = std::min(height, width * 3 / 4);
    const int x = (width - w) / 2;
    // Round inwards for whole controls. Bound the allocation during extreme resizes.
    const int pad = wide ? int(std::min<std::int64_t>(1728, std::int64_t(x) * 640 / w)) : 0;
    return {x, (height - h) / 2, w, h, pad};
  }
  float game_x(float px) const { return (px - float(x)) * 640.f / float(w); }
  float game_y(float py) const { return (py - float(y)) * 480.f / float(h); }
  // Screens opt individual elements into the margins. Fixed art uses Room,
  // movable boxes use Canvas, side controls can occupy either strip.
  enum class Area { Room, Canvas, Left, Right };
  struct Bounds {
    int begin, end;
    int place(int x, int width) const { return std::clamp(x, begin, std::max(begin, end - width)); }
    bool contains(int x) const { return x >= begin && x < end; }
  };
  Bounds bounds(Area area) const {
    switch (area) {
      case Area::Canvas: return {left(), right()};
      case Area::Left: return {left(), 0};
      case Area::Right: return {640, right()};
      default: return {0, 640};
    }
  }
  int left() const { return -pad; }
  int right() const { return 640 + pad; }  // exclusive
  bool contains(int px, int py) const { return bounds(Area::Canvas).contains(px) && py >= 0 && py < 480; }
  static bool room(int px, int py) { return px >= 0 && px < 640 && py >= 0 && py < 480; }
};

// World coordinates stay 640x400. The two side panels share one texture.
// Dialogues and the pointer still use the 480-row canvas over both.
struct AwayView {
  int left = 0, width = 0, strip = 0, height = 0;  // drawable pixels
  int panel = 0, rows = 0;  // source pixels per side
  int slide[2] = {};        // how far the left and right panels have moved out towards the window's edges
  bool wide() const { return panel == 220; }
  explicit operator bool() const { return strip > 0; }
  static AwayView fit(const Layout& l) {
    const int w = l.h * 8 / 5, x = l.x - (w - l.w) / 2;
    if (l.pad < Layout::kControlsPad || x < 1) return {};
    const bool wide = l.pad >= 200;
    const int panel = wide ? 220 : 64, rows = wide ? 600 : 720;
    return {x, w, std::min(x, l.h * panel / rows), l.h, panel, rows};
  }
  enum class Area { Outside, Room, Side };
  struct Point { Area area; int x, y; };
  Point pixel(int x, int y) const {
    if (!strip || y < 0 || y >= height) return {Area::Outside, -1, -1};
    x -= left;
    if (x >= 0 && x < width) return {Area::Room, (2*x+1)*320/width, (2*y+1)*200/height};
    const int sx = x < 0 ? x + strip + slide[0] : x - width - slide[1];
    if (sx < 0 || sx >= strip) return {Area::Outside, -1, -1};
    return {Area::Side, (x < 0 ? 0 : panel) + (2*sx+1)*panel/(2*strip), (2*y+1)*rows/(2*height)};
  }
  static int screen_x(const Layout& l, int x) { return l.x + ((2*x+1)*l.w - (x < 0 ? 1279 : 0))/1280; }
  Point locate(const Layout& l, int x, int y) const { return pixel(screen_x(l,x), (2*y+1)*l.h/960); }
  // The space beside the room that a point is in, with or without a panel there: 0 left, 1 right, -1 neither.
  int margin(const Layout& l, int x) const {
    const int px = screen_x(l,x);
    return !strip ? -1 : px < left ? 0 : px >= left + width ? 1 : -1;
  }
};

// A fixed ship console uses one native indexed picture under the 480-line
// dialogue and pointer layer. Scale the whole picture uniformly, even on 32:9.
struct ShipView {
  int left = 0, top = 0, width = 0, height = 0, cols = 0, rows = 0;
  bool ultra = false;
  explicit operator bool() const { return width > 0; }
  static ShipView fit(const Layout& l, bool transporter) {
    if (l.pad < Layout::kControlsPad || l.h < 2) return {};
    const bool u = l.pad >= 200;
    const int cols = !u ? 752 : transporter ? 966 : 850;
    const int rows = !u ? 423 : transporter ? 414 : 364;
    return panel(l,cols,rows);
  }
  static ShipView panel(const Layout& l, int cols, int rows) {
    if (l.pad < Layout::kControlsPad || l.h < 2) return {};
    const bool u = l.pad >= 200;
    const int available = 2*l.x + l.w;
    const int w = std::min(available, l.h*cols/rows);
    const int h = std::min(l.h, available*rows/cols);
    return {(available-w)/2, (l.h-h)/2, w,h,cols,rows,u};
  }
  struct Point { int x, y; };
  // First screen pixel whose centre falls in this logical cell.
  int edge_x(int x) const { return left+(2*x*width+cols-1)/(2*cols); }
  int edge_y(int y) const { return top+(2*y*height+rows-1)/(2*rows); }
  Point pixel(int x, int y) const {
    x -= left;
    y -= top;
    if (x < 0 || x >= width || y < 0 || y >= height) return {-1,-1};
    return {(2*x+1)*cols/(2*width), (2*y+1)*rows/(2*height)};
  }
  Point locate(const Layout& l, int x, int y) const {
    return pixel(l.x + ((2*x+1)*l.w - (x < 0 ? 1279 : 0))/1280, (2*y+1)*l.h/960);
  }
};

// Work in units shared by the original texels (pitch) and screen pixels
// (step). Start at the first visible pixel so the shader never needs a
// large absolute-coordinate product, even on an ultrawide monitor.
struct SpriteAxis {
  int first, end, offset, step, pitch;
  static SpriteAxis fit(int origin, int size, int scale, int lo, int hi, int pixels, int room) {
    using I = std::int64_t;
    const int step = room*512, pitch = scale*2*pixels;
    const I start = I(origin)*pixels;
    auto clip = [&](int v) { return int((I(std::clamp(v,0,room))*pixels*2+room-1)/(2*room)); };
    const int first = std::max(clip(lo),int(std::max<I>(0,start)/step));
    const int end = std::min(clip(hi),int((start+I(size)*pitch+step-1)/step));
    return {first,end,int(I(first)*step-start),step,pitch};
  }
};

struct SpriteProjection {
  SpriteAxis x, y;
  SpriteProjection(const ScaledPicture& s, const Layout& l, const AwayView& a, const ShipView& ship = {}) {
    // The wide transporter console centres the 640-pixel pad picture at its top.
    const int left = ship ? (ship.cols-640)/2 : 0;
    const int cols = ship ? ship.cols : 640, rows = ship ? ship.rows : a ? 400 : 480;
    const int w = ship ? ship.width : a ? a.width : l.w, h = ship ? ship.height : l.h;
    x = SpriteAxis::fit(s.x+left*512,s.image.width,s.scale,s.left+left,s.right+left,w,cols);
    y = SpriteAxis::fit(s.y,s.image.height,s.scale,s.top,ship ? 289 : s.bottom,h,rows);
    if (s.beam) {
      // Allow the light to spill outside the sprite, keeping its sampling origin.
      const int halo = std::max(2, (y.end-y.first)/5);
      auto expand = [](SpriteAxis& axis, int size, int margin) {
        const int first = std::max(0,axis.first-margin);
        axis.offset -= (axis.first-first)*axis.step;
        axis.first = first;
        axis.end = std::min(size,axis.end+margin);
      };
      expand(x,w,std::max(halo,(x.end-x.first)/10));
      expand(y,ship ? ship.edge_y(289)-ship.top : h,halo);
    }
  }
};

// Capture actual writes, including opaque pixels identical to the layer below.
// Keep the 640x480 composite for transitions, game logic and reference checks.
struct Layers {
  // sx..sh: the 640 x 480 picture's rectangle; x..h: where it goes (logical cells); ax..ah: (when aw > 0)
  // the whole panel around it, which the graphics card fills with the 3D at the same scale.
  struct SceneRect { int sx,sy,sw,sh,x,y,w,h; int ax=0,ay=0,aw=0,ah=0; };
  std::vector<SceneRect> scenes;  // regions to composite from the high resolution 3D target
  struct Preview {
    int x = 0, y = 0, w = 0, h = 0;
    std::span<const std::uint32_t> pixels;
  } preview;
  // The bridge's main viewer showing a picture that has a 3D scene (Enhancements/Cinematics): the picture's
  // file, and where the room's first 364 rows show it (640 x 364, 255 inside the viewer's frame).
  struct Viewer {
    std::string picture;
    std::span<const std::uint8_t> opening;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // the opening's bounds
    unsigned version = 0;                // a new number when the opening at the same address has changed
    explicit operator bool() const { return !picture.empty() && opening.size() == 640 * 364 && x1 > x0 && y1 > y0; }
  } viewer;
  AwayView away;
  ShipView ship;
  Canvas sides;
  std::vector<std::uint8_t> background;
  std::vector<std::uint16_t> actors, ui;
  std::vector<ScaledPicture> scaled;
  int pad = 0;
  int width() const { return 640 + 2 * pad; }

  void begin(Canvas& c, const Layout& layout, std::span<const std::uint8_t> picture, bool sprite_scaling = false) {
    scaled.clear();
    c.scaled = sprite_scaling ? &scaled : nullptr;
    c.plane_base = 1;
    scenes.clear();
    preview = {};
    viewer = {};
    away = {};
    ship = {};
    pad = layout.pad;
    background.assign(picture.begin(), picture.end());
    background.resize(640 * 480);
    actors.assign(640 * 480, 0);
    ui.assign(std::size_t(width()) * 480, 0);
    c.plane = actors;
    c.pad = 0;
  }
  void interface(Canvas& c) {
    c.scaled = nullptr;
    c.plane_base = 1;
    c.plane = ui;
    c.pad = pad;
  }
  // Engineering, the library computer and frozen transitions supply a complete picture.
  void replace(Canvas& c) {
    scaled.clear();
    scenes.clear();
    preview = {};
    ship = {};
    background = c.pixels;
    std::fill(actors.begin(), actors.end(), 0);
    std::fill(ui.begin(), ui.end(), 0);
    interface(c);
  }
};

}  // namespace afu::sprite
