// Drawing sprites into a 640x480 indexed picture: ports of the original's sprite draw handler
// (lib/sprite.cpp, 0x26358), its unscaled drawer (0x36113) and its scaled drawer (0x32c44, 0x32c81,
// 0x32cfc, 0x32fb0, 0x32fcb, 0x32f3b).
//
// Pictures are drawn the way the original draws them: decoded into a buffer, then copied with colour
// 0x0d (the blank index of the game's sprites) as transparent.
#pragma once
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

#include "afu/sprite.h"

namespace afu::sprite {

struct ScaledPicture;

// An indexed picture (one palette index per pixel) with the clip box of the original screen code.
struct Canvas {
  int width = 640, height = 480;
  std::vector<std::uint8_t> pixels = std::vector<std::uint8_t>(640 * 480);
  // Clip box (globals 0x1041a8..0x1041ae): left, top, right (drawn), bottom (not drawn by the scaled drawer).
  int clip_left = 0, clip_top = 0, clip_right = 639, clip_bottom = 479;

  // Zero is transparent. Subtract one for the palette index (low byte)
  // and the number of scaled pictures below this write (high byte).
  std::span<std::uint16_t> plane{};
  std::vector<ScaledPicture>* scaled = nullptr;
  std::uint16_t plane_base = 1;
  int pad = 0;
  // Original positions stay inside 640 until the player moves a window.
  bool floating = false;
  int box_left(int x, int w, int overhang = 0) const {
    if (!floating) return x < width - w ? x : width - w;
    const int lo = -pad + overhang, hi = width + pad - w;
    return x < lo ? lo : x > hi ? hi : x;
  }
  void put(int x, int y, std::uint8_t value) {
    if (y < 0 || y >= height || x < -pad || x >= width + pad) return;
    if (x >= 0 && x < width) pixels[std::size_t(y * width + x)] = value;
    if (!plane.empty()) plane[std::size_t(y * (width + 2 * pad) + x + pad)] = value + plane_base;
  }
  void invert(int x, int y) {
    if (y < 0 || y >= height || x < -pad || x >= width + pad) return;
    if (x >= 0 && x < width) put(x, y, pixels[std::size_t(y * width + x)] ^ 0xff);
    else {
      auto& v = plane[std::size_t(y * (width + 2 * pad) + x + pad)];
      v = v ? 257 - v : 256;
    }
  }
};

// A picture as the original's buffer holds it: one palette index per pixel, blank pixels as the blank index.
struct Picture {
  int width = 0, height = 0;
  std::vector<std::uint8_t> pixels;
};
Picture make_picture(const SpriteImage& image);

// Original frame and fractional top-left in 1/512 room pixels. The extra
// bit keeps the centre of odd-width sprites fixed when scaling by n/256.
struct ScaledPicture {
  Picture image;
  int x, y, scale;
  int left, top, right, bottom;  // room clip, exclusive end
  struct Beam {
    float seconds = -1, opacity = 1, progress = 0, tail = 0, seed = 0;
    int reference_height = 0;  // room pixels for beam speed and spacing, zero follows the sprite
    explicit operator bool() const { return seconds >= 0; }
    // `seconds` after its start: the figure fades until `linger` seconds before the end, then only glitter is left.
    static Beam at(float seconds, bool out, float duration, float linger) {
      const float fade_end = duration - linger - .055f, x = std::clamp((seconds - .55f) / (fade_end - .55f), 0.f, 1.f);
      const float progress = x * x * (3.f - 2.f * x);
      return {seconds, out ? 1.f - progress : progress, progress, std::clamp((seconds - fade_end) / linger, 0.f, 1.f)};
    }
  } beam{};
};

// 0x36113: copies the picture with its top-left at (x, y); colour 0x0d is transparent. Like the
// original it does not clip: pixels outside the canvas are dropped here instead of corrupting memory.
void draw(Canvas& c, const Picture& p, int x, int y);

// 0x32c44: draws the picture scaled by scale/256 with its top-left at (x, y), clipped to the clip box.
void draw_scaled(Canvas& c, const Picture& p, int x, int y, int scale);

// The pictures a sprite shows, looked up by the data pointers in its structure (see player.h).
class PictureSource {
 public:
  virtual ~PictureSource() = default;
  // The picture whose data starts at `data` (a COMP/SCOM block + 0x10); nullptr if none.
  virtual const Picture* picture(std::uint32_t data) = 0;
  // The byte at a data pointer (for pictures drawn straight from their packed data); 0 if unknown.
  virtual std::uint8_t byte(std::uint32_t) { return 0; }
};

// 0x337df: draws a packed picture straight from its data (header u32: low byte = the colour left out,
// bits 16.. = kind: 1 or 2 two bit codes, 3 = the picture at data - [data + 4]) with its top-left at
// (x, y), w pixels a row, h rows (rows below the canvas are left out).
void draw_direct(Canvas& c, PictureSource& pictures, int x, int y, int w, int h, std::uint32_t data);

// 0x26358: draws one sprite (structure image `s`, see spr::) the way the original's draw handler does.
// `box` is the window backing buffer's box (x, y, w, h), used for sprites with their own box (+0x15 bit 0).
// Returns false where the original takes a path not ported yet (flag 0x08); nothing is drawn then.
bool draw_sprite(Canvas& c, std::span<std::uint8_t> s, PictureSource& pictures, const std::int16_t* box = nullptr);

}  // namespace afu::sprite
