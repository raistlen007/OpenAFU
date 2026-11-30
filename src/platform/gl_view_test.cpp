// SPDX-License-Identifier: GPL-3.0-or-later
// afu-gl-test <stem> <scale> <out.ppm>: draws <stem>.gpu (a GpuFrame) over <stem>.screen (640 x 480
// colour indices, then 256 palette entries 0xAARRGGBB) with OpenGL at scale x 640 x 480.
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "gl_view.h"

int main(int argc, char** argv) {
  if (argc < 4) return 2;
  const std::string stem = argv[1];
  const int scale = std::atoi(argv[2]);
  afu::dos::GpuFrame frame;
  if (!frame.load(stem + ".gpu")) { std::fprintf(stderr, "cannot read %s.gpu\n", stem.c_str()); return 1; }
  std::vector<uint8_t> screen(640 * 480);
  uint32_t palette[256];
  std::FILE* f = std::fopen((stem + ".screen").c_str(), "rb");
  if (!f || std::fread(screen.data(), 1, screen.size(), f) != screen.size() || std::fread(palette, 4, 256, f) != 256) {
    std::fprintf(stderr, "cannot read %s.screen\n", stem.c_str());
    return 1;
  }
  std::fclose(f);
  std::vector<uint32_t> rgb(screen.size());
  for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = palette[screen[i]];
  if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_Window* w = SDL_CreateWindow("afu-gl-test", 64, 48, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  afu::platform::GlView view;
  if (!w || !view.init(w)) { std::fprintf(stderr, "OpenGL: %s %s\n", view.error().c_str(), SDL_GetError()); return 1; }
  std::vector<uint32_t> out;
  const int W = 640 * scale, H = 480 * scale;
  const uint64_t t0 = SDL_GetTicksNS();
  if (!view.capture(rgb.data(), 640, 480, &frame, palette, W, H, out)) { std::fprintf(stderr, "capture failed\n"); return 1; }
  std::fprintf(stderr, "%zu triangles, %zu textures, %.2f ms (first, with uploads)\n", frame.triangles.size(),
               frame.textures.size(), double(SDL_GetTicksNS() - t0) / 1e6);
  std::FILE* o = std::fopen(argv[3], "wb");
  std::fprintf(o, "P6\n%d %d\n255\n", W, H);
  for (uint32_t c : out) { const uint8_t b[3] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; std::fwrite(b, 1, 3, o); }
  std::fclose(o);
  SDL_DestroyWindow(w);
  SDL_Quit();
  return 0;
}
