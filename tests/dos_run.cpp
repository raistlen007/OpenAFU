// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the original game without a window for a given time and saves the picture as a
// PPM image. Used to check the machine on a computer without a display.
//   afu-dos-run STTNG.OVL write-folder seconds out.ppm data-folder...
// Environment: AFU_EVENTS="ms:m:x:y:buttons,ms:k:scancode,ms:shot,..." injects mouse moves/clicks,
// key scan codes, extra pictures (out.ppm.<ms>.ppm) and machine snapshots ("ms:n", out.ppm.<ms>.snap)
// at the given game times.
#include <atomic>
#include <chrono>
#include <map>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "afu/dos/dos_machine.h"
#include "afu/dos/scene3d.h"
#include "afu/dos/shadow.h"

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
  if (const char* g = std::getenv("AFU_GAME")) {  // the player's copy: folder, CD drive or CD image
    std::string report;
    cfg.game = afu::dos::GameFiles::detect(g, report);
    std::fprintf(stderr, "game: %s\n", report.c_str());
    if (!cfg.game) return 1;
    if (const char* out = std::getenv("AFU_SAVEDIR")) {  // write the game's STTNG.DIR (as found or made)
      auto f = cfg.game->open("sttng.dir");
      std::vector<uint8_t> d(f ? size_t(f->size()) : 0);
      if (f) f->read(d.data(), d.size());
      std::FILE* o = std::fopen(out, "wb");
      std::fwrite(d.data(), 1, d.size(), o);
      std::fclose(o);
    }
  }
  cfg.log_files = std::getenv("AFU_FILES") != nullptr;
  cfg.skip_title = std::getenv("AFU_SKIPTITLE") != nullptr;
  cfg.log_all_voices = std::getenv("AFU_VOICES") != nullptr;
  cfg.log = [](const std::string& line) { std::fprintf(stderr, "log: %s\n", line.c_str()); };
  double seconds = std::atof(argv[3]);  // "+n": n seconds after the loaded state's time
  const uint32_t ipms = std::getenv("AFU_IPMS") ? uint32_t(std::atoi(std::getenv("AFU_IPMS"))) : 50000;
  afu::dos::DosMachine m(cfg);
  if (const char* st = std::getenv("AFU_LOAD")) m.load_state(st); else m.boot();
  std::fprintf(stderr, "game clock: %08x, starting at %.1f s\n", m.game_clock(), m.game_time_ms() / 1000.0);
  // Native functions (AFU_NATIVE=shadow|replace): checked against the original, report at the end.
  afu::dos::Shadow shadow(m);
  if (const char* nv = std::getenv("AFU_NATIVE")) {
    shadow.set_log([](const std::string& line) { std::fprintf(stderr, "log: %s\n", line.c_str()); });
    afu::dos::add_natives(shadow, {{"*", std::string(nv) == "replace" ? afu::dos::Shadow::Mode::Replace : afu::dos::Shadow::Mode::Shadow}});
  }
  if (argv[3][0] == '+') seconds += m.game_time_ms() / 1000.0;
  if (std::getenv("AFU_NOSKIP")) m.set_skip_waiting(false);
  // AFU_TITLEPROBE: the title card's animation frame each time its loop polls the keyboard.
  if (std::getenv("AFU_TITLEPROBE")) {
    m.cpu().add_probe(0x13f90 + 0x7ff0000, [&m](afu::machine::Cpu& c) {
      const uint32_t sp = c.mem.read32(c.seg[afu::machine::SS].base + c.r[afu::machine::EBP] - 0xc);
      std::fprintf(stderr, "%9.0f title frame %d of %d, flags %x\n", m.game_time_ms(), int(c.mem.read32(sp + 0x8c)),
                   int(c.mem.read32(sp + 0x94)), c.mem.read32(sp + 0x38));
    });
  }
  // AFU_R3D=scale[:replace]: native 3D drawing (scene3d.h). Each "ms:g" event writes, from the last
  // complete frame, <out>.<ms>.orig.ppm (the game's back buffer), .r1.ppm (redrawn at 1x over it, with
  // a count of differing pixels) and .rN.ppm (redrawn at N x over an enlarged copy).
  static afu::dos::Scene3D scene(m.memory(), 0x7ff0000);
  int r3d_scale = 0;
  if (const char* r = std::getenv("AFU_R3D")) {
    r3d_scale = std::atoi(r);
    if (!scene.attach(m.cpu(), std::string(r).find("replace") != std::string::npos))
      std::fprintf(stderr, "3d: unknown program version, not attached\n");
  }
  // AFU_FLUSHLOG: for each screen update, how many polygons the rasterizer got, by kind
  // (mode/translucent), so gaps in the 3D and polygons Scene3D leaves to the original show.
  if (std::getenv("AFU_FLUSHLOG")) {
    static std::map<std::string, int> kinds;
    m.cpu().add_probe(0xbcd70 + 0x7ff0000, [](afu::machine::Cpu& c) {
      const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
      const uint32_t flags = c.mem.read32(sp + 12), shade = c.mem.read32(sp + 20);
      char k[32];
      std::snprintf(k, sizeof k, "m%u%s", flags & 0x1f, shade > 0xff ? "t" : "");
      ++kinds[k];
    });
    m.cpu().add_probe(0x343ee + 0x7ff0000, [&m](afu::machine::Cpu&) {
      std::string line;
      for (auto& [k, n] : kinds) line += " " + k + "=" + std::to_string(n);
      std::fprintf(stderr, "%9.0f flush:%s\n", m.game_time_ms(), line.empty() ? " none" : line.c_str());
      kinds.clear();
    });
  }
  // AFU_POLYS=n: print the first n polygons handed to the 3D rasterizer (0xbcd70, cdecl:
  // vertices, material, flags, count, shade), with every vertex as 7 dwords.
  if (const char* pn = std::getenv("AFU_POLYS")) {
    static int left = std::atoi(pn);
    m.cpu().add_probe(0xbcd70 + 0x7ff0000, [&m](afu::machine::Cpu& c) {
      if (left <= 0) return;
      --left;
      const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
      auto arg = [&](int k) { return c.mem.read32(sp + 4 + 4 * uint32_t(k)); };
      const uint32_t v = arg(0), n = arg(3);
      std::fprintf(stderr, "%9.0f poly mat=%x flags=%x n=%u shade=%x:", m.game_time_ms(), arg(1), arg(2), n, arg(4));
      if ((arg(2) & 0x1f) != 7) {
        std::fprintf(stderr, " material[");
        for (uint32_t k = 0; k < 8; ++k) std::fprintf(stderr, " %x", c.mem.read32(arg(1) + 4 * k));
        std::fprintf(stderr, " ]");
      }
      for (uint32_t i = 0; i < n && i < 12; ++i) {
        std::fprintf(stderr, " [");
        for (int k = 0; k < 7; ++k) std::fprintf(stderr, "%s%d", k ? " " : "", int(c.mem.read32(v + i * 0x1c + uint32_t(k) * 4)));
        std::fprintf(stderr, "]");
      }
      std::fprintf(stderr, "\n");
    });
  }
  // AFU_SPANS=n: the first n span-filler calls of textured mode 5 (0xd5c34): the polygon set-up
  // record at [0x236f50] (fields +0x14 .. +0xe8) to learn the lighting/texture addressing.
  if (const char* sn = std::getenv("AFU_SPANS")) {
    static int left = std::atoi(sn);
    m.cpu().add_probe(0xd5c34 + 0x7ff0000, [&m](afu::machine::Cpu& c) {
      if (left <= 0) return;
      --left;
      const uint32_t rec = c.mem.read32(0x236f50 + 0x7ff0000);
      std::fprintf(stderr, "span rec=%x:", rec);
      for (uint32_t o = 0x14; o <= 0xe8; o += 4) std::fprintf(stderr, " %x=%x", o, c.mem.read32(rec + o));
      std::fprintf(stderr, " | c4=%x cc=%x b4=%x b8=%x ac=%x d8=%x\n", c.mem.read32(0x2370c4 + 0x7ff0000),
                   c.mem.read32(0x2370cc + 0x7ff0000), c.mem.read32(0x2370b4 + 0x7ff0000), c.mem.read32(0x2370b8 + 0x7ff0000),
                   c.mem.read32(0x2370ac + 0x7ff0000), c.mem.read32(0x2370d8 + 0x7ff0000));
    });
  }
  // Probes (AFU_PROBE="a3ff5,a26ec"): print the registers whenever the game reaches these original addresses,
  // and the dword at +0x14 of every register that points at readable memory (script records keep an id there).
  if (const char* pr = std::getenv("AFU_PROBE")) {
    std::string list = pr;
    for (size_t p = 0; p < list.size();) {
      size_t q = list.find(',', p);
      const uint32_t orig = uint32_t(std::stoul(list.substr(p, q - p), nullptr, 16));
      m.cpu().add_probe(orig + 0x7ff0000, [&m, orig](afu::machine::Cpu& c) {
        std::fprintf(stderr, "%9.0f probe %x eax=%08x edx=%08x ebx=%08x ecx=%08x", m.game_time_ms(), orig, c.r[0], c.r[2], c.r[3], c.r[1]);
        try {
          const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
          std::fprintf(stderr, " stack");
          for (uint32_t k = 0; k < 6; ++k) std::fprintf(stderr, " %x", c.mem.read32(sp + 4 * k));
        } catch (...) {}
        for (int k : {0, 2, 3, 1}) {
          try { std::fprintf(stderr, " [%d+14]=%x", k, c.mem.read32(c.r[k] + 0x14)); } catch (...) {}
        }
        std::fprintf(stderr, "\n");
      });
      p = q == std::string::npos ? list.size() : q + 1;
    }
  }
  auto save = [&](const std::string& path) {
    std::vector<uint32_t> px;
    int w = 0, h = 0;
    m.frame(px, w, h);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (uint32_t c : px) { uint8_t rgb[3] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; std::fwrite(rgb, 1, 3, f); }
    std::fclose(f);
  };
  // Machine snapshot for the lockstep check (format AFURAW02, read by tests/machine_lockstep.cpp):
  // "AFURAW02", u32 runs; per run u32 address, u32 size, u8 has_data, data if has_data (else zero);
  // u32 eax ebx ecx edx esi edi ebp esp eip eflags cs ds es fs gs ss, gdt base, gdt limit;
  // u16 fpu control, status word, tag word; 8 x 10 bytes physical x87 registers 0..7.
  auto snapshot = [&](const std::string& path) {
    using namespace afu::machine;
    std::FILE* f = std::fopen(path.c_str(), "wb");
    std::fwrite("AFURAW02", 1, 8, f);
    struct Run { uint32_t addr, size; bool data; std::vector<const uint8_t*> pages; };
    std::vector<Run> runs;
    m.memory().for_each_page([&](uint32_t a, const uint8_t* p) {
      bool data = false;
      for (uint32_t i = 0; i < Memory::kPageSize && !data; ++i) data = p[i] != 0;
      if (!runs.empty() && runs.back().addr + runs.back().size == a && runs.back().data == data) {
        runs.back().size += Memory::kPageSize;
        runs.back().pages.push_back(p);
      } else runs.push_back({a, Memory::kPageSize, data, {p}});
    });
    uint32_t n = uint32_t(runs.size());
    std::fwrite(&n, 4, 1, f);
    for (const Run& r : runs) {
      std::fwrite(&r.addr, 4, 1, f); std::fwrite(&r.size, 4, 1, f);
      uint8_t d = r.data; std::fwrite(&d, 1, 1, f);
      if (r.data) for (const uint8_t* p : r.pages) std::fwrite(p, 1, Memory::kPageSize, f);
    }
    Cpu& c = m.cpu();
    uint32_t regs[18] = {c.r[EAX], c.r[EBX], c.r[ECX], c.r[EDX], c.r[ESI], c.r[EDI], c.r[EBP], c.r[ESP], c.eip, c.eflags,
                         c.seg[CS].selector, c.seg[DS].selector, c.seg[ES].selector, c.seg[FS].selector, c.seg[GS].selector,
                         c.seg[SS].selector, c.gdt_base, c.gdt_limit};
    std::fwrite(regs, 4, 18, f);
    uint16_t fw[3] = {c.fpu.control, c.fpu.status_word(), c.fpu.tag_word()};
    std::fwrite(fw, 2, 3, f);
    for (int i = 0; i < 8; ++i) { uint8_t b[10]; Fpu::to_ext(c.fpu.st_regs[i], b); std::fwrite(b, 1, 10, f); }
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
  // Watchdog (AFU_WATCH=1): every 2 s report the instruction count and position, to find hangs.
  std::atomic<bool> done{false};
  std::thread watch;
  if (std::getenv("AFU_WATCH")) {
    watch = std::thread([&] {
      while (!done) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        std::fprintf(stderr, "watch: game %.1f ms, %llu instructions, eip %08x ecx %08x\n", m.game_time_ms(),
                     (unsigned long long)m.cpu().instructions, m.cpu().eip, m.cpu().r[afu::machine::ECX]);
      }
    });
  }
  auto t0 = std::chrono::steady_clock::now();
  std::vector<int16_t> sound_so_far;  // drained by "ms:a" events, which report the sound produced
  double last_a = m.game_time_ms();
  for (const Ev& ev : evs) {
    if (ev.ms < m.game_time_ms()) continue;  // event before the loaded state
    while (ev.ms > m.game_time_ms() && !m.finished()) {
      m.run(std::min(100.0, ev.ms - m.game_time_ms()), ipms);
      shadow.tick();
    }
    if (m.finished()) break;
    if (ev.kind == 'm') m.mouse(ev.a, ev.b, ev.c);
    else if (ev.kind == 'k') m.key(uint8_t(ev.a));
    else if (ev.kind == 's') save(std::string(argv[4]) + "." + std::to_string(int(ev.ms)) + ".ppm");
    else if (ev.kind == 'v') m.save_state(std::string(argv[4]) + "." + std::to_string(int(ev.ms)) + ".state");
    else if (ev.kind == 'a') {
      std::vector<int16_t> part;
      int rate = 22050;
      m.audio(part, rate);
      std::fprintf(stderr, "%9.0f sound: %.0f ms of sound in %.0f ms of game time (rate %d)\n", ev.ms,
                   part.size() / 2 * 1000.0 / rate, ev.ms - last_a, rate);
      last_a = ev.ms;
      sound_so_far.insert(sound_so_far.end(), part.begin(), part.end());
    }
    else if (ev.kind == 'r') {  // "ms:r:address": print a dword of the game's memory (original address)
      const uint32_t a = uint32_t(ev.a) + 0x7ff0000;
      std::fprintf(stderr, "%9.0f [%08x] = %u\n", ev.ms, uint32_t(ev.a), m.memory().read32(a));
    }
    else if (ev.kind == 'b') {  // "ms:b": likely return addresses on the stack (original addresses)
      auto& c = m.cpu();
      std::fprintf(stderr, "%9.0f stack eip=%x:", ev.ms, c.eip - 0x7ff0000);
      const uint32_t sp = c.seg[afu::machine::SS].base + c.r[afu::machine::ESP];
      for (uint32_t k = 0; k < 400; ++k) {
        uint32_t v = 0;
        try { v = m.memory().read32(sp + k * 4); } catch (...) { break; }
        if (v >= 0x8000000 && v < 0x80e0000) std::fprintf(stderr, " %x", v - 0x7ff0000);
      }
      std::fprintf(stderr, "\n");
    }
    else if (ev.kind == 'd') {  // "ms:d:address:length": raw bytes of game memory (original address) to <out>.<address>.bin
      std::vector<uint8_t> buf(size_t(ev.b));
      m.memory().read(uint32_t(ev.a) + 0x7ff0000, buf.data(), buf.size());
      char name[64];
      std::snprintf(name, sizeof name, ".%x.bin", uint32_t(ev.a));
      std::FILE* f = std::fopen((std::string(argv[4]) + name).c_str(), "wb");
      std::fwrite(buf.data(), 1, buf.size(), f);
      std::fclose(f);
    }
    else if (ev.kind == 'g' && r3d_scale > 0) {
      const uint32_t base = m.memory().read32(0x150350 + 0x7ff0000);  // back buffer row 0
      std::vector<uint8_t> back(640 * 480);
      m.memory().read(base, back.data(), back.size());
      auto write = [&](const std::string& name, const std::vector<uint8_t>& img, int w, int h) {
        std::FILE* f = std::fopen(name.c_str(), "wb");
        std::fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (uint8_t i : img) {
          auto c = m.palette()[i];
          uint8_t rgb[3] = {uint8_t((c[0] & 63) * 4), uint8_t((c[1] & 63) * 4), uint8_t((c[2] & 63) * 4)};
          std::fwrite(rgb, 1, 3, f);
        }
        std::fclose(f);
      };
      const std::string stem = std::string(argv[4]) + "." + std::to_string(int(ev.ms));
      if (!scene.last_frame().shown.empty()) back = scene.last_frame().shown;  // as it was shown
      if (std::getenv("AFU_ZDUMP")) {  // depth buffer scale against the polygons' 1/z
        const uint32_t zb = m.memory().read32(0x236f0c + 0x7ff0000), pitch = m.memory().read32(0x211ed4 + 0x7ff0000);
        uint32_t zmin = ~0u, zmax = 0; int32_t vmin = INT32_MAX, vmax = INT32_MIN;
        for (uint32_t i = 0; i < pitch * 240; ++i) { uint32_t z = m.memory().read32(zb + i * 4); if (z) { zmin = std::min(zmin, z); zmax = std::max(zmax, z); } }
        for (auto& p : scene.last_frame().polygons) for (auto& v : p.v) { vmin = std::min(vmin, v.z); vmax = std::max(vmax, v.z); }
        std::fprintf(stderr, "zbuf %x..%x  vertices %x..%x pitch %u  row step %d, offset %d\n", zmin, zmax, vmin, vmax, pitch,
                     int(m.memory().read32(0x211f14 + 0x7ff0000)), int(m.memory().read32(0x211ed8 + 0x7ff0000)));
        for (int y = 60; y <= 130; y += 10) {
          std::fprintf(stderr, "row %d flag %d:", y, m.memory().read8(0x236a14 + 0x7ff0000 + y));
          for (int x = 110; x <= 220; x += 10) std::fprintf(stderr, " %x", m.memory().read32(zb + (y * pitch + x) * 4));
          std::fprintf(stderr, "\n");
        }
      }
      write(stem + ".orig.ppm", back, 640, 480);
      std::vector<uint8_t> one = scene.last_frame().snapshots.empty() ? back : scene.last_frame().snapshots.back();  // before the 3D
      scene.render(scene.last_frame(), 1, one, 640, 480, base, 640);
      size_t diff = 0;
      for (size_t i = 0; i < one.size(); ++i) diff += one[i] != back[i];
      write(stem + ".r1.ppm", one, 640, 480);
      const int s = r3d_scale, W = 640 * s, H = 480 * s;
      std::vector<uint8_t> big(size_t(W) * H);
      for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) big[size_t(y) * W + x] = back[size_t(y / s) * 640 + size_t(x / s)];
      scene.render(scene.last_frame(), s, big, W, H, base, 640);
      write(stem + ".r" + std::to_string(s) + ".ppm", big, W, H);
      {  // as the window would show it: enlarged screen with the native 3D over it (beams kept in front)
        uint32_t pal[256];
        for (int i = 0; i < 256; ++i) {
          auto c = m.palette()[size_t(i)];
          pal[i] = 0xff000000u | uint32_t((c[0] & 63) * 4) << 16 | uint32_t((c[1] & 63) * 4) << 8 | uint32_t((c[2] & 63) * 4);
        }
        std::vector<uint32_t> rgb(size_t(W) * H);
        for (int y = 0; y < H; ++y)
          for (int x = 0; x < W; ++x) rgb[size_t(y) * W + x] = pal[back[size_t(y / s) * 640 + size_t(x / s)]];
        std::vector<uint32_t> vga_rgb;
        std::vector<uint8_t> vga;
        int vw = 0, vh = 0;
        m.frame(vga_rgb, vw, vh, &vga, nullptr);  // what the window would show under the layer
        if (vga.size() == 640 * 480)
          for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) rgb[size_t(y) * W + x] = pal[vga[size_t(y / s) * 640 + size_t(x / s)]];
        scene.render_rgb(scene.last_frame(), s, rgb, W, H, vga.size() == 640 * 480 ? vga.data() : nullptr, pal);
        {  // the same frame for the OpenGL drawing (afu-gl-test): <stem>.gpu and <stem>.screen
          afu::dos::GpuFrame g;
          if (vga.size() == 640 * 480 && scene.build_gpu(scene.last_frame(), vga.data(), g)) {
            g.save(stem + ".gpu");
            std::FILE* f = std::fopen((stem + ".screen").c_str(), "wb");
            std::fwrite(vga.data(), 1, vga.size(), f);
            std::fwrite(pal, 4, 256, f);
            std::fclose(f);
          }
        }
        std::vector<uint32_t> layer;
        int rect[4] = {};
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 10; ++k) scene.render_layer(scene.last_frame(), s, vga.data(), pal, layer, rect);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 10;
        std::fprintf(stderr, "layer %dx%d at %d,%d (x%d): %.2f ms\n", rect[2], rect[3], rect[0], rect[1], s, ms);
        std::FILE* f = std::fopen((stem + ".c" + std::to_string(s) + ".ppm").c_str(), "wb");
        std::fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (uint32_t c : rgb) { uint8_t b[3] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; std::fwrite(b, 1, 3, f); }
        std::fclose(f);
      }
      std::fprintf(stderr, "%9.0f 3d: %zu polygons in the last frame, %zu pixels differ at 1x, %llu captured\n", ev.ms,
                   scene.last_frame().polygons.size(), diff, (unsigned long long)scene.captured());
    }
    else if (ev.kind == 'u') {  // "ms:u": the game's sound list (lib\\sounds.cpp) and the sound card
      auto& mem = m.memory();
      const uint32_t S = 0x7ff0000;
      std::fprintf(stderr, "%9.0f sounds: on=%d, %s\n%s", ev.ms, mem.read8(S + 0x189558), m.describe_sound().c_str(),
                   m.describe_game_sounds().c_str());
      uint32_t node = mem.read32(S + 0x18ee78);
      for (int n = 0; node && n < 64; ++n) {
        const uint32_t obj = mem.read32(node);
        char name[16] = {};
        for (int k = 0; k < 15; ++k) name[k] = char(mem.read8(obj + 0x78 + uint32_t(k)));
        const uint32_t idx = mem.read32(obj);
        std::fprintf(stderr, "          %-14s state %u, slot %d, handle %x\n", name, mem.read8(obj + 0x5c), int32_t(idx),
                     idx < 0x1000 ? mem.read32(S + 0x20ef14 + 4 * idx) : 0xffffffffu);
        node = mem.read32(node + 8);
      }
    }
    else if (ev.kind == 'p') {  // "ms:p": the palette (256 x 3 bytes as the DAC holds them) to <out>.pal
      std::FILE* f = std::fopen((std::string(argv[4]) + ".pal").c_str(), "wb");
      for (const auto& c : m.palette()) std::fwrite(c.data(), 1, 3, f);
      std::fclose(f);
    }
    else if (ev.kind == 'f') {  // "ms:f": colour indices used in the picture above the panel, with their palette
      std::vector<uint8_t> px(640 * 380);
      m.memory().read(0x4200000, px.data(), px.size());
      int count[256] = {};
      for (uint8_t v : px) ++count[v];
      std::fprintf(stderr, "%9.0f picture:", ev.ms);
      for (int k = 0; k < 256; ++k)
        if (count[k] > 200) {
          auto p = m.palette()[k];
          std::fprintf(stderr, " %d:%d(%d,%d,%d)", k, count[k], p[0], p[1], p[2]);
        }
      std::fprintf(stderr, "\n");
    }
    else if (ev.kind == 'n') snapshot(std::string(argv[4]) + "." + std::to_string(int(ev.ms)) + ".snap");
  }
  // Profile (AFU_PROFILE=out.txt): after the events, run 1 ms at a time and record where the
  // processor is at the end of each millisecond (code selector and offset).
  if (const char* prof = std::getenv("AFU_PROFILE")) {
    std::FILE* pf = std::fopen(prof, "w");
    while (!m.finished() && m.game_time_ms() < seconds * 1000) {
      m.run(1.0, ipms);
      std::fprintf(pf, "%04x %08x\n", m.cpu().seg[afu::machine::CS].selector, m.cpu().eip);
    }
    std::fclose(pf);
  }
  while (!m.finished() && seconds * 1000 > m.game_time_ms()) {
    m.run(std::min(100.0, seconds * 1000 - m.game_time_ms()), ipms);
    shadow.tick();
  }
  double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("game time %.1f s, wall time %.1f s, %.1f M instructions/s, %s\n", seconds, wall,
              double(m.cpu().instructions) / wall / 1e6, m.finished() ? m.stop_reason().c_str() : "still running");
  std::printf("sound card interrupts taken back before delivery: %llu\n", (unsigned long long)m.sb_irqs_dropped());
  std::printf("%s", shadow.report().c_str());
  std::printf("timer divisor %u (%.1f Hz), %llu timer interrupts delivered\n", m.timer_divisor(),
              1193182.0 / m.timer_divisor(), (unsigned long long)m.timer_ticks());
  save(argv[4]);
  // Sound (AFU_WAV=file): everything the game played, as a WAV file at the last rate used.
  if (const char* wav = std::getenv("AFU_WAV")) {
    std::vector<int16_t> s = sound_so_far;
    int rate = 22050;
    m.audio(s, rate);
    std::FILE* f = std::fopen(wav, "wb");
    uint32_t data = uint32_t(s.size() * 2), riff = 36 + data, fmt = 16, byte_rate = uint32_t(rate) * 4;
    uint16_t pcm = 1, ch = 2, align = 4, bits = 16;
    uint32_t r = uint32_t(rate);
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
    std::fwrite(&fmt, 4, 1, f); std::fwrite(&pcm, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&r, 4, 1, f);
    std::fwrite(&byte_rate, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f); std::fwrite(s.data(), 2, s.size(), f);
    std::fclose(f);
    std::printf("sound: %zu samples at %d Hz\n", s.size() / 2, rate);
  }
  done = true;
  if (watch.joinable()) watch.join();
  return 0;
}
