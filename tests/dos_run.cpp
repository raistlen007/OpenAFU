// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the original game without a window for a given time and saves the picture as a
// PPM image. Used to check the machine on a computer without a display.
//   afu-dos-run STTNG.OVL write-folder seconds out.ppm data-folder...
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "afu/dos/dos_machine.h"

int main(int argc, char** argv) {
  if (argc < 6) {
    std::fprintf(stderr, "usage: %s STTNG.OVL write-folder seconds out.ppm data-folder...\n", argv[0]);
    return 2;
  }
  afu::dos::Config cfg;
  cfg.program = argv[1];
  cfg.write_folder = argv[2];
  for (int i = 5; i < argc; ++i) cfg.data_folders.emplace_back(argv[i]);
  cfg.log_calls = std::getenv("AFU_LOG") != nullptr;
  const double seconds = std::atof(argv[3]);
  const uint32_t ipms = std::getenv("AFU_IPMS") ? uint32_t(std::atoi(std::getenv("AFU_IPMS"))) : 50000;
  afu::dos::DosMachine m(cfg);
  m.boot();
  auto t0 = std::chrono::steady_clock::now();
  m.run(seconds * 1000, ipms);
  double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("game time %.1f s, wall time %.1f s, %.1f M instructions/s, %s\n", seconds, wall,
              double(m.cpu().instructions) / wall / 1e6, m.finished() ? m.stop_reason().c_str() : "still running");
  std::vector<uint8_t> px;
  std::array<uint32_t, 256> pal;
  m.frame(px, pal);
  std::FILE* f = std::fopen(argv[4], "wb");
  std::fprintf(f, "P6\n640 480\n255\n");
  for (uint8_t p : px) { uint32_t c = pal[p]; uint8_t rgb[3] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; std::fwrite(rgb, 1, 3, f); }
  std::fclose(f);
  return 0;
}
