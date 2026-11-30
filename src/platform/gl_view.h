// SPDX-License-Identifier: GPL-3.0-or-later
// The window's picture drawn with OpenGL 3.3: the game's screen as it is, and the space combat's
// 3D (afu::dos::GpuFrame) drawn by the graphics card at the window's full resolution, with a depth
// buffer, anti-aliased edges and the game's own textures, lighting table and palette (the shader
// does the same table lookups as the original span fillers).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "afu/dos/scene3d.h"

namespace afu::platform {

class GlView {
 public:
  // Makes an OpenGL context for the window (created with SDL_WINDOW_OPENGL). False, with a
  // reason in error(), when the graphics driver cannot (the caller then uses SDL's renderer).
  bool init(SDL_Window* window);
  ~GlView();
  const std::string& error() const { return error_; }

  // Draws one picture and shows it. rgb: the game's screen (0xAARRGGBB, width x height, stretched
  // to 4:3); frame: the 3D to draw over it, or null; palette: the game's colours.
  void present(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256]);
  // The same picture into an image of out_w x out_h pixels (for tests).
  bool capture(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256],
               int out_w, int out_h, std::vector<uint32_t>& out);

  // Window coordinates (as in mouse events) to the game's 640 x 480 screen.
  void to_game(float wx, float wy, float& gx, float& gy) const;

 private:
  void draw(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256],
            int vx, int vy, int vw, int vh, int total_w, int total_h);
  bool place(const dos::GpuFrame::Texture& t, int& x, int& y);

  SDL_Window* window_ = nullptr;
  SDL_GLContext context_ = nullptr;
  std::string error_;
  unsigned screen_prog_ = 0, scene_prog_ = 0;
  unsigned screen_tex_ = 0, atlas_ = 0, shade_tex_ = 0, palette_tex_ = 0, hidden_tex_ = 0;
  unsigned vao_ = 0, vbo_ = 0, quad_vao_ = 0;
  int screen_w_ = 0, screen_h_ = 0;
  // Texture atlas (palette indices): shelves of textures, emptied when full.
  static constexpr int kAtlas = 2048;
  std::map<uint64_t, std::pair<int, int>> placed_;
  int shelf_x_ = 0, shelf_y_ = 0, shelf_h_ = 0;
  struct GlVertex {
    float x, y, depth, light, u, v;
    float ax, ay, aw, ah;  // the texture's place in the atlas
    float alpha;
    int32_t mode, colour;
  };
  std::vector<GlVertex> vertices_;
};

}  // namespace afu::platform
