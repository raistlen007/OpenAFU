// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D in the game's own pixels (pixel3d=on): a finished picture is averaged over each 640 x 480 pixel of the game.
// Works in whichever OpenGL 3.3 context is current at its first use.
#pragma once

namespace afu::platform {

// Where the game's pixels lie in a picture, in its pixels from the left and the top: pixel (i, j) starts at (x + i sx, y + j sy).
// They go on past the game's 640 x 480, so a wide film has the same pixels as the rooms.
struct PixelGrid {
  double x = 0, y = 0, sx = 1, sy = 1;
  // of the 4:3 screen in the middle of a w x h window
  static PixelGrid screen(int w, int h);
};

class PixelLook {
 public:
  // The rectangle (x, y from below, w x h) of a framebuffer that is fb_h pixels high. Averages light, not stored colours, so
  // small bright things such as stars keep their brightness. Nothing to do where the game's pixels are no larger than the
  // picture's. Leaves fbo bound, depth test, blending, culling and the scissor off, and its own viewport.
  void apply(unsigned fbo, int fb_h, int x, int y, int w, int h, const PixelGrid& grid);

 private:
  bool init();
  bool ready_ = false, failed_ = false;
  unsigned shrink_ = 0, enlarge_ = 0, vao_ = 0;
  unsigned tex_[2] = {}, fb_[2] = {};  // the picture's copy; one texel for each of the game's pixels
  int w_[2] = {}, h_[2] = {};
  bool room(int k, int w, int h);
};

}  // namespace afu::platform
