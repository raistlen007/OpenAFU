// SPDX-License-Identifier: GPL-3.0-or-later
#include "film_subtitles.h"

#include <algorithm>
#include <utility>

#include "afu/away/load.h"
#include "afu/away/speech.h"
#include "afu/language.h"

namespace afu {

FilmSubtitles::FilmSubtitles(std::vector<Subtitle> list, const std::vector<std::filesystem::path>& folders, const FullPalette& palette, bool smooth)
    : list_(std::move(list)), palette_(palette), smooth_(smooth) {
  if (list_.empty()) return;
  if (const auto f = away::find_game_file(folders, "font3.fon")) font_ = language::font(*f);
}

bool FilmSubtitles::at(std::uint64_t ms) {
  const int k = subtitle_at(list_, std::int64_t(ms));
  if (k == now_) return false;
  now_ = k;
  lines_.clear();
  if (k >= 0)
    for (auto& l : away::wrap_words(*font_, list_[std::size_t(k)].text, 600))
      if (!l.empty()) lines_.push_back(std::move(l));
  return true;
}

// Calls put(x, y, level) for every pixel of the subtitle in a picture of w x h: its black edge (level 0), then the letters.
template <class F>
void FilmSubtitles::paint(int w, int h, F put) const {
  const int step = font_->height + 2;
  // calls f(x, y, level) for the letters' pixels; a letter's darkest colours are its cell, not the letter
  auto letters = [&](auto f) {
    int y = h - 14 - step * int(lines_.size());
    for (const std::string& line : lines_) {
      int x = (w - away::text_width(*font_, line)) / 2;
      for (const char ch : line) {
        const FontGlyph* g = font_->glyph(static_cast<unsigned char>(ch));
        if (!g) continue;
        for (int gy = 0; gy < font_->height; ++gy)
          for (int gx = 0; gx < g->width; ++gx) {
            const std::uint8_t v = g->pixels[std::size_t(gy) * g->width + std::size_t(gx)];
            if (!v) continue;
            const Rgb& c = palette_[v];
            const int level = font_->type == 0 ? 255 : std::max({int(c.r), int(c.g), int(c.b)});
            if (level >= 64) f(x + gx, y + gy, level);
          }
        x += g->width;
      }
      y += step;
    }
  };
  auto inside = [&](int x, int y, int level) {
    if (x >= 0 && x < w && y >= 0 && y < h) put(x, y, std::min(level, 255));
  };
  letters([&](int x, int y, int) {
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) inside(x + dx, y + dy, 0);
  });
  letters(inside);
}

bool FilmSubtitles::picture(std::vector<std::uint8_t>& rgba, int& width, int& height) const {
  if (now_ < 0 || lines_.empty()) return false;
  width = 640, height = 400;  // as draw() makes it from the 320x200 film
  rgba.assign(std::size_t(width) * std::size_t(height) * 4, 0);
  paint(width, height, [&](int x, int y, int level) {
    std::uint8_t* p = &rgba[(std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4];
    p[0] = p[1] = p[2] = std::uint8_t(level);
    p[3] = 255;
  });
  return true;
}

void FilmSubtitles::draw(const std::uint32_t*& rgb, int& width, int& height) {
  const int w = width * 2, h = height * 2;
  out_.resize(std::size_t(w) * std::size_t(h));
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      std::uint32_t& to = out_[std::size_t(y) * std::size_t(w) + std::size_t(x)];
      if (!smooth_) { to = rgb[std::size_t(y / 2) * std::size_t(width) + std::size_t(x / 2)]; continue; }
      // between the four nearest pixels' centres, 3 to 1 each way
      const int nx = x / 2, ny = y / 2;
      const int fx = std::clamp(nx + (x & 1 ? 1 : -1), 0, width - 1), fy = std::clamp(ny + (y & 1 ? 1 : -1), 0, height - 1);
      const std::uint32_t a = rgb[ny * width + nx], b = rgb[ny * width + fx], c = rgb[fy * width + nx], d = rgb[fy * width + fx];
      to = 0;
      for (const int s : {0, 8, 16})
        to |= ((((a >> s) & 255) * 9 + ((b >> s) & 255) * 3 + ((c >> s) & 255) * 3 + ((d >> s) & 255) + 8) / 16) << s;
    }
  paint(w, h, [&](int x, int y, int level) { out_[std::size_t(y) * std::size_t(w) + std::size_t(x)] = std::uint32_t(level) * 0x010101u; });
  rgb = out_.data();
  width = w;
  height = h;
}

}  // namespace afu
