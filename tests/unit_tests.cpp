// SPDX-License-Identifier: GPL-3.0-or-later
// Tests that need no game files.
#include <cstdio>
#include <vector>

#include "afu/audio.h"
#include "afu/background.h"
#include "afu/game.h"
#include "afu/palette.h"
#include "sha256.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main() {
  // SHA-256 of "abc"
  const std::uint8_t abc[3] = {'a', 'b', 'c'};
  CHECK(sha::sha256_hex(abc, 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  afu::Game g;
  g.tick();
  CHECK(g.ticks() == 1);

  // Palette: 6-bit values scale by 4.
  std::vector<std::uint8_t> pal(384, 0);
  pal[0] = 63; pal[1] = 1; pal[2] = 0;
  auto p = afu::parse_half_palette(pal);
  CHECK(p && (*p)[0].r == 252 && (*p)[0].g == 4 && (*p)[0].b == 0);
  CHECK(!afu::parse_half_palette(std::span<const std::uint8_t>(pal.data(), 383)));

  // Audio: a zero byte decodes to two samples; the first is the low nibble.
  const std::uint8_t one[1] = {0x00};
  auto a = afu::decode_audio(one, 1);
  CHECK(a.samples.size() == 2);
  // nibble 0 from state (0, step 7): diff = 7>>3 = 0 -> sample 0
  CHECK(a.samples[0] == 0);
  CHECK(!afu::decode_audio_by_extension(one, ".wav"));
  CHECK(afu::decode_audio_by_extension(one, ".RAC")->channels == 2);

  // Background: unsupported size is rejected.
  std::vector<std::uint8_t> small(100, 0);
  afu::HalfPalette gp{};
  CHECK(!afu::parse_background(small, gp));

  if (failures) return 1;
  std::puts("ok");
  return 0;
}
