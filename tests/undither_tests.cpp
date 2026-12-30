// SPDX-License-Identifier: GPL-3.0-or-later
// The Smooth upscaling: a gradient mixed from a few colours by error diffusion must come back close to itself.
#include "undither.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using afu::undither::Cleaner;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %d %s\n", __LINE__, #c); ++failures; } } while (0)

constexpr int W = 100, H = 70, S = afu::undither::kScale;
static float truth(int x, int y, int k) { return k == 0 ? 60 + x * .9f : k == 1 ? 50 + y * 1.2f : 170 - float(x + y) * .5f; }

static std::vector<uint32_t> dots() {
  std::vector<float> e(std::size_t((W + 2) * (H + 1) * 3));
  std::vector<uint32_t> out;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      uint32_t p = 0;
      for (int k = 0; k < 3; ++k) {
        auto err = [&](int u, int v) -> float& { return e[std::size_t((v * (W + 2) + u + 1) * 3 + k)]; };
        const float want = truth(x, y, k) + err(x, y), got = std::clamp(std::round(want / 32) * 32, 0.f, 255.f), d = want - got;
        err(x + 1, y) += d * 7 / 16, err(x - 1, y + 1) += d * 3 / 16, err(x, y + 1) += d * 5 / 16, err(x + 1, y + 1) += d / 16;
        p = p << 8 | uint32_t(got);
      }
      out.push_back(p);
    }
  return out;
}

// The mean difference from the gradient, away from the borders.
static double wrong(const uint32_t* p, int scale) {
  double sum = 0;
  int n = 0;
  for (int y = 8 * scale; y < (H - 8) * scale; ++y)
    for (int x = 8 * scale; x < (W - 8) * scale; ++x)
      for (int k = 0; k < 3; ++k, ++n) sum += std::abs(float(p[y * W * scale + x] >> (16 - 8 * k) & 255) - truth(x / scale, y / scale, k));
  return sum / n;
}

int main() {
  const auto from = dots();
  Cleaner cleaner(2);
  Cleaner::Picture pic;
  cleaner.update(pic, from.data(), W, W, H);
  cleaner.finish();
  cleaner.update(pic, from.data(), W, W, H);
  CHECK(pic.settled && pic.out.size() == std::size_t(W * H * S * S));
  const double before = wrong(from.data(), 1), after = wrong(pic.out.data(), S);
  std::printf("gradient: %.2f with dots, %.2f cleaned\n", before, after);
  CHECK(after < 3 && after * 3 < before);
  cleaner.update(pic, from.data(), W, W, H);
  CHECK(pic.changed.empty());

  // A figure that passes: what is far from it stays exactly, and all is as before once it has gone.
  const auto still = pic.out;
  auto with = from;
  for (int y = 20; y < 40; ++y) for (int x = 10; x < 20; ++x) with[std::size_t(y * W + x)] = 0xff0000;
  cleaner.update(pic, with.data(), W, W, H);
  cleaner.finish();
  cleaner.update(pic, with.data(), W, W, H);
  CHECK(pic.settled && pic.out != still);
  bool same = true;
  for (int y = 0; y < H * S; ++y) for (int x = 25 * S; x < W * S; ++x) same &= pic.out[std::size_t(y * W * S + x)] == still[std::size_t(y * W * S + x)];
  CHECK(same);
  cleaner.update(pic, from.data(), W, W, H);
  CHECK(pic.settled && pic.out == still);

  // A sprite: see-through stays see-through, solid stays solid, colours are premultiplied.
  auto figure = from;
  for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) figure[std::size_t(y * W + x)] = x < 40 ? figure[std::size_t(y * W + x)] | 255u << 24 : 0;
  uint64_t first = 0, last = 0;
  cleaner.sprite(figure.data(), W, H, first);
  cleaner.finish();
  const uint32_t* p = cleaner.sprite(figure.data(), W, H, last);
  CHECK(p && last != first);
  for (int i = 0; p && i < W * H * S * S; ++i) {
    const int x = i % (W * S) / S;
    const uint32_t a = p[i] >> 24;
    if ((x < 38 && a != 255) || (x > 41 && p[i]) || (p[i] >> 16 & 255) > a || (p[i] & 255) > a) { CHECK(!"sprite"); break; }
  }
  if (!failures) std::puts("undither: ok");
  return failures != 0;
}
