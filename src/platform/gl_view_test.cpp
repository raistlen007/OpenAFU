// SPDX-License-Identifier: GPL-3.0-or-later
// afu-gl-test <stem> <scale> <out.ppm>: draws <stem>.gpu (a GpuFrame) over <stem>.screen (640 x 480
// colour indices, then 256 palette entries 0xAARRGGBB) with OpenGL at scale x 640 x 480.
// afu-gl-test --filters <prefix> <width> <height>: a made-up picture shown with every upscaling and CRT
// setting in a hidden window of that size, as <prefix>_<plain|layers|away>_<upscaling>_<crt>.bmp, with the time
// each takes. Fails if "off" is not the classic picture pixel by pixel.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "afu/sprite/layers.h"
#include "gl_view.h"

namespace {

int filters(const std::string& prefix, int w, int h) {
  using afu::sprite::Layout;
  if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_Window* window = SDL_CreateWindow("afu-gl-test", w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN | SDL_WINDOW_BORDERLESS);
  afu::platform::GlView view;
  if (!window || !view.init(window)) {
    std::fprintf(stderr, "OpenGL: %s %s\n", view.error().c_str(), SDL_GetError());
    return 1;
  }
  SDL_GL_SetSwapInterval(0);
  uint32_t palette[256];
  for (int i = 0; i < 256; ++i) palette[i] = 0xff000000u | uint32_t(i) * 0x010101u;
  palette[1] = 0xffff9c30; palette[2] = 0xff3060d0; palette[3] = 0xffc02020; palette[4] = 0xfff0f0f0;
  // shades, discs, slanted lines and lettering
  std::vector<uint8_t> room(640 * 480);
  const char* const letters[7] = {"0111001110111101111", "1000101000100001000", "1000101000100001000", "1000101111111101110",
                                  "1000101000100001000", "1000101000100001000", "0111001000100001000"};
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 640; ++x) {
      uint8_t c = uint8_t(16 + (x + y) / 12);
      for (int k = 0; k < 4; ++k) {
        const int dx = x - 90 - 150 * k, dy = y - 110, r = 12 + 18 * k;
        if (dx * dx + dy * dy < r * r) c = uint8_t(1 + k);
      }
      for (int k = 1; k < 6; ++k)
        if (y > 220 && y < 320 && (x * k / 3 + y) % 60 < 2) c = uint8_t(k % 2 ? 4 : 1);
      if (y >= 350 && y < 364 && x >= 40 && x < 600 && letters[(y - 350) / 2][((x - 40) / 2) % 24 % 19] == '1' && (x - 40) / 2 % 24 < 19) c = 4;
      if (y >= 380 && y < 387 && x >= 40 && x < 600 && (x - 40) % 24 < 19 && letters[y - 380][(x - 40) % 24] == '1') c = 1;
      room[size_t(y * 640 + x)] = c;
    }
  std::vector<uint32_t> rgb(room.size());
  for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = palette[room[i]];
  const Layout layout = Layout::fit(w, h);
  afu::sprite::Layers layers;
  layers.pad = layout.pad;
  layers.background = room;
  layers.actors.assign(640 * 480, 0);
  layers.ui.assign(size_t(layers.width()) * 480, 0);
  for (int y = 400; y < 460; ++y)  // a round-cornered dialogue box reaching into the left margin
    for (int x = 0; x < 300; ++x) {
      const int dx = x < 12 ? 12 - x : x > 287 ? x - 287 : 0, dy = y < 412 ? 412 - y : y > 447 ? y - 447 : 0;
      if (dx * dx + dy * dy <= 144) layers.ui[size_t(y * layers.width() + x + 20)] = uint16_t((y % 12 < 2 ? 4 : 2) + 1);
    }
  const char* const up[] = {"off", "lanczos", "xbr", "smooth"};
  const char* const crt[] = {"off", "soft", "strong"};
  long bad[3] = {}, ties = 0;
  const char* const ways[] = {"_plain_", "_layers_", "_away_", "_sliding_"};
  const auto away = afu::sprite::AwayView::fit(layout);  // (none in a window that is not wide)
  for (int way = 0; way < (away ? 4 : 2); ++way) {
    if (way == 2) {  // a widescreen away mission: the room between two side panels, each its own half of one picture
      layers.away = away;
      std::fill(layers.ui.begin(), layers.ui.end(), uint16_t(0));
      layers.sides.width = 2 * away.panel;
      layers.sides.height = away.rows;
      layers.sides.pixels.resize(size_t(layers.sides.width) * size_t(away.rows));
      for (int y = 0; y < away.rows; ++y)
        for (int x = 0; x < layers.sides.width; ++x)
          layers.sides.pixels[size_t(y * layers.sides.width + x)] = uint8_t(x < away.panel ? 40 + (x + y) % 60 : 140 + (x + 2 * y) % 60);
    }
    if (way == 3) {  // the same with the left panel on its way out and the right one gone
      layers.away.slide[0] = away.left / 3;
      layers.away.slide[1] = away.left;
    }
    for (int u = 0; u < 4; ++u)
      for (int c = 0; c < (way == 3 ? 1 : 3); ++c) {
        view.set_filters(u, c);
        auto show = [&] {
          if (way) view.present_layers(layers, palette);
          else view.present(rgb.data(), 640, 480, nullptr, palette);
        };
        std::vector<uint32_t> out;
        int ow = 0, oh = 0;
        show();
        view.finish_cleaning();
        view.keep_next();
        show();
        if (!view.kept(out, ow, oh)) return 1;
        const uint64_t t0 = SDL_GetTicksNS();
        const int runs = 20;
        for (int i = 0; i < runs; ++i) show();
        view.keep_next();  // (reading back waits for the card)
        show();
        const double ms = double(SDL_GetTicksNS() - t0) / 1e6 / (runs + 1);
        std::vector<uint32_t> ignored;
        int iw, ih;
        view.kept(ignored, iw, ih);
        if (!u && !c && !way)
          for (int y = layout.y; y < layout.y + layout.h; ++y)
            for (int x = layout.x; x < layout.x + layout.w; ++x) {
              const int sx = (2 * (x - layout.x) + 1) * 320 / layout.w, sy = (2 * (y - layout.y) + 1) * 240 / layout.h;
              if (!((out[size_t(y) * size_t(ow) + size_t(x)] ^ rgb[size_t(sy * 640 + sx)]) & 0xffffff)) continue;
              // a pixel whose middle is on the line between two texels: the card may show either
              if ((2 * (x - layout.x) + 1) * 320 % layout.w && (2 * (y - layout.y) + 1) * 240 % layout.h) ++bad[0];
              else ++ties;
            }
        if (!u && !c && way == 1)
          for (int y = layout.y; y < layout.y + layout.h; ++y)
            for (int x = layout.x; x < layout.x + layout.w; ++x) {
              const int sx = (2 * (x - layout.x) + 1) * 320 / layout.w, sy = (2 * (y - layout.y) + 1) * 240 / layout.h;
              const uint16_t v = layers.ui[size_t(sy * layers.width() + sx + layers.pad)];
              if ((out[size_t(y) * size_t(ow) + size_t(x)] ^ (v ? palette[v - 1] : rgb[size_t(sy * 640 + sx)])) & 0xffffff) ++bad[1];
            }
        if (!u && !c && way >= 2)
          for (int y = 0; y < oh; ++y)
            for (int x = 0; x < ow; ++x) {
              const auto at = layers.away.pixel(x, y);
              if (at.area == afu::sprite::AwayView::Area::Room) continue;
              const uint32_t want = at.area == afu::sprite::AwayView::Area::Side ? palette[layers.sides.pixels[size_t(at.y * layers.sides.width + at.x)]] : 0;
              if ((out[size_t(y) * size_t(ow) + size_t(x)] ^ want) & 0xffffff) ++bad[2];
            }
        const std::string file = prefix + ways[way] + up[u] + "_" + crt[c] + ".bmp";
        SDL_Surface* s = SDL_CreateSurfaceFrom(ow, oh, SDL_PIXELFORMAT_XRGB8888, out.data(), ow * 4);
        const bool saved = s && SDL_SaveBMP(s, file.c_str());
        SDL_DestroySurface(s);
        std::printf("%s  %d x %d  %.2f ms%s\n", file.c_str(), ow, oh, ms, saved ? "" : "  NOT SAVED");
      }
  }
  std::printf("off: %ld plain, %ld layered and %ld side panel pixels differ from the classic picture (%ld ties)\n", bad[0], bad[1], bad[2], ties);
  return bad[0] || bad[1] || bad[2];
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 5 && std::string(argv[1]) == "--filters") return filters(argv[2], std::atoi(argv[3]), std::atoi(argv[4]));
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
