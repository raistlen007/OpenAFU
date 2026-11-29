// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the original game without a window for a given time and saves the picture as a
// PPM image. Used to check the machine on a computer without a display.
//   afu-dos-run STTNG.OVL write-folder seconds out.ppm data-folder...
// Environment: AFU_EVENTS="ms:m:x:y:buttons,ms:k:scancode,ms:shot,..." injects mouse moves/clicks,
// key scan codes and extra pictures (out.ppm.<ms>.ppm) at the given game times.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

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
  auto save = [&](const std::string& path) {
    std::vector<uint8_t> px;
    std::array<uint32_t, 256> pal;
    m.frame(px, pal);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    std::fprintf(f, "P6\n640 480\n255\n");
    for (uint8_t p : px) { uint32_t c = pal[p]; uint8_t rgb[3] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; std::fwrite(rgb, 1, 3, f); }
    std::fclose(f);
  };
  struct Ev { double ms; char kind; int a, b, c; };
  std::vector<Ev> evs;
  if (const char* e = std::getenv("AFU_EVENTS")) {
    std::string s = e;
    size_t p = 0;
    while (p < s.size()) {
      size_t q = s.find(',', p);
      std::string item = s.substr(p, q == std::string::npos ? std::string::npos : q - p);
      p = q == std::string::npos ? s.size() : q + 1;
      Ev ev{};
      char kind[8] = {};
      int n = std::sscanf(item.c_str(), "%lf:%7[a-z]:%i:%i:%i", &ev.ms, kind, &ev.a, &ev.b, &ev.c);
      if (n >= 2) { ev.kind = kind[0]; evs.push_back(ev); }
    }
  }
  auto t0 = std::chrono::steady_clock::now();
  for (const Ev& ev : evs) {
    if (ev.ms > m.game_time_ms()) m.run(ev.ms - m.game_time_ms(), ipms);
    if (m.finished()) break;
    if (ev.kind == 'm') m.mouse(ev.a, ev.b, ev.c);
    else if (ev.kind == 'k') m.key(uint8_t(ev.a));
    else if (ev.kind == 's') save(std::string(argv[4]) + "." + std::to_string(int(ev.ms)) + ".ppm");
  }
  if (!m.finished() && seconds * 1000 > m.game_time_ms()) m.run(seconds * 1000 - m.game_time_ms(), ipms);
  double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("game time %.1f s, wall time %.1f s, %.1f M instructions/s, %s\n", seconds, wall,
              double(m.cpu().instructions) / wall / 1e6, m.finished() ? m.stop_reason().c_str() : "still running");
  std::printf("timer divisor %u (%.1f Hz), %llu timer interrupts delivered\n", m.timer_divisor(),
              1193182.0 / m.timer_divisor(), (unsigned long long)m.timer_ticks());
  save(argv[4]);
  return 0;
}
