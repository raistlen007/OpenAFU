// SPDX-License-Identifier: GPL-3.0-or-later
// Reading a game copy out of CD images. The images are made here, with a tiny disc of a few made-up files.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "afu/dos/game_files.h"

namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static void big(Bytes& b, std::uint64_t v, int bytes) { while (bytes--) b.push_back(std::uint8_t(v >> (8 * bytes))); }
static void text(Bytes& b, const char* s) { b.insert(b.end(), s, s + std::strlen(s)); }

struct Item { std::string name; Bytes data; };

static std::vector<Item> disc_files() {
  Bytes program(5000), data(3000);  // more than one sector each
  for (std::size_t k = 0; k < program.size(); ++k) program[k] = std::uint8_t(k * 7 + k / 256);
  for (std::size_t k = 0; k < data.size(); ++k) data[k] = std::uint8_t(k * 3 + 1);
  Bytes zip(22);  // an archive with nothing in it
  std::memcpy(zip.data(), "PK\5\6", 4);
  return {{"STTNG.OVL", program}, {"BRIDGE.RM", data}, {"STANDARD.PAL", Bytes(768, 9)}, {"STTNG.ZIP", zip}};
}

// The disc's 2048-byte sectors (ISO 9660: the volume descriptor in sector 16, the root folder in 18).
static Bytes make_iso() {
  Bytes iso(19 * 2048), root;
  auto record = [](const std::string& name, std::uint32_t sector, std::uint32_t size, bool folder) {
    Bytes r(33 + name.size() + (name.size() % 2 ? 0 : 1));
    r[0] = std::uint8_t(r.size());
    for (int k = 0; k < 4; ++k) {
      r[std::size_t(2 + k)] = r[std::size_t(9 - k)] = std::uint8_t(sector >> (8 * k));
      r[std::size_t(10 + k)] = r[std::size_t(17 - k)] = std::uint8_t(size >> (8 * k));
    }
    r[25] = folder ? 2 : 0;
    r[28] = r[31] = 1;
    r[32] = std::uint8_t(name.size());
    std::memcpy(&r[33], name.data(), name.size());
    return r;
  };
  for (const Item& f : disc_files()) {
    const Bytes r = record(f.name + ";1", std::uint32_t(iso.size() / 2048), std::uint32_t(f.data.size()), false);
    root.insert(root.end(), r.begin(), r.end());
    iso.insert(iso.end(), f.data.begin(), f.data.end());
    iso.resize((iso.size() + 2047) / 2048 * 2048);
  }
  std::memcpy(&iso[18 * 2048], root.data(), root.size());
  iso[16 * 2048] = 1;
  std::memcpy(&iso[16 * 2048 + 1], "CD001\x01", 6);
  const Bytes r = record(std::string(1, '\0'), 18, 2048, true);
  std::memcpy(&iso[16 * 2048 + 156], r.data(), r.size());
  return iso;
}

struct Layout { std::uint8_t mode; std::uint32_t sector, header; };

// The same disc as Nero writes it: `gap` sectors before the track, sectors of another size, the list at the end.
static Bytes make_nrg(const Layout& l, bool at_once, bool v2, std::uint32_t gap, bool sound_first = false) {
  const Bytes iso = make_iso();
  Bytes b(std::size_t(gap) * l.sector, 0xee);
  for (std::size_t at = 0; at < iso.size(); at += 2048) {
    b.resize(b.size() + l.header, 0xee);
    b.insert(b.end(), iso.begin() + long(at), iso.begin() + long(at + 2048));
    b.resize(b.size() + l.sector - l.header - 2048, 0xee);
  }
  const std::uint64_t start = std::uint64_t(gap) * l.sector, end = b.size();
  const int wide = v2 ? 8 : 4;
  Bytes tracks;
  auto track = [&](std::uint8_t mode, std::uint32_t sector, std::uint64_t from, std::uint64_t to) {
    if (at_once) {  // disc at once
      tracks.resize(tracks.size() + 12);
      big(tracks, sector, 2);
      big(tracks, mode, 1);
      big(tracks, 1, 3);
      big(tracks, 0, wide);
      big(tracks, from, wide);
      big(tracks, to, wide);
    } else {
      big(tracks, from, wide);
      big(tracks, to - from, wide);
      big(tracks, mode, 4);
      big(tracks, 0, 4);
      big(tracks, 0, wide);
    }
  };
  if (sound_first) track(7, 2352, 0, start);
  track(l.mode, l.sector, start, end);
  if (at_once) tracks.insert(tracks.begin(), 22, 0);
  text(b, v2 ? "CUEX" : "CUES");  // a chunk of no interest here
  big(b, 16, 4);
  b.resize(b.size() + 16);
  text(b, at_once ? (v2 ? "DAOX" : "DAOI") : (v2 ? "ETN2" : "ETNF"));
  big(b, tracks.size(), 4);
  b.insert(b.end(), tracks.begin(), tracks.end());
  text(b, "END!");
  big(b, 0, 4);
  text(b, v2 ? "NER5" : "NERO");
  big(b, end, wide);
  return b;
}

static void write(const fs::path& p, const Bytes& b) {
  std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}

static bool reads(const fs::path& picked) {
  std::string report;
  const auto game = afu::dos::GameFiles::detect(picked, report);
  if (!game) { std::printf("  %s\n", report.c_str()); return false; }
  for (const Item& f : disc_files())
    if (game->resource(f.name) != f.data) { std::printf("  %s is different\n", f.name.c_str()); return false; }
  return true;
}

int main() {
  const fs::path dir = fs::temp_directory_path() / "afu-game-files-tests";
  fs::remove_all(dir);
  fs::create_directories(dir);
  const fs::path iso = dir / "game.iso", nrg = dir / "game.nrg";

  write(iso, make_iso());
  CHECK(reads(iso));
  fs::remove(iso);

  const Layout layouts[] = {{0, 2048, 0}, {2, 2048, 0}, {3, 2336, 8}, {5, 2352, 16}, {6, 2352, 24}, {0x0f, 2448, 16}, {0x11, 2448, 24}};
  for (const Layout& l : layouts)
    for (const bool at_once : {false, true})
      for (const bool v2 : {false, true})
        for (const std::uint32_t gap : {0u, 150u}) {
          write(nrg, make_nrg(l, at_once, v2, gap));
          const bool ok = reads(nrg);
          if (!ok) std::printf("  mode %d, disc at once %d, v2 %d, gap %u\n", l.mode, at_once, v2, gap);
          CHECK(ok);
        }
  write(nrg, make_nrg(layouts[0], true, true, 300, true));  // the data track is not the first
  CHECK(reads(nrg));
  CHECK(reads(dir));  // found in its folder

  // Damaged lists of tracks: refused, or read where the disc is at the start of the file; never a crash or a hang.
  const Bytes good = make_nrg(layouts[0], true, true, 150);
  std::string report;
  const std::size_t list = good.size() - 150;
  for (std::size_t at = list; at < good.size(); ++at)
    for (const int v : {0x00, 0x7f, 0xff}) {
      Bytes bad = good;
      bad[at] = std::uint8_t(v);
      write(nrg, bad);
      afu::dos::GameFiles::detect(nrg, report);
    }
  write(nrg, Bytes(good.begin(), good.begin() + long(list)));  // cut off: no list
  CHECK(!afu::dos::GameFiles::detect(nrg, report));
  CHECK(report == "game.nrg: not a readable CD image");
  write(nrg, Bytes(5, 1));
  CHECK(!afu::dos::GameFiles::detect(nrg, report));

  fs::remove_all(dir);
  if (failures) std::printf("%d failures\n", failures);
  else std::printf("all passed\n");
  return failures ? 1 : 0;
}
