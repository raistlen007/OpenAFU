// SPDX-License-Identifier: GPL-3.0-or-later
// Vector tests for the file-format ports that do not need the game's files. Vectors were made by running the
// original routines in an emulator (tools/verify/*_vectors.py).
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "maps_text.h"
#include "phaser_text.h"

static std::vector<std::uint8_t> from_hex(const std::string& h) {
  std::vector<std::uint8_t> v;
  if (h == "-") return v;
  for (std::size_t i = 0; i + 1 < h.size(); i += 2) v.push_back(static_cast<std::uint8_t>(std::stoi(h.substr(i, 2), nullptr, 16)));
  return v;
}

int main(int argc, char** argv) {
  if (argc < 2) { std::puts("usage: afu-format-tests VECTOR_DIR"); return 2; }
  std::ifstream in(std::string(argv[1]) + "/maps.txt");
  if (!in) { std::puts("cannot read maps.txt"); return 1; }
  std::string line, kind, hex;
  int cases = 0, bad = 0, flag_i = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (line.rfind("out ", 0) == 0) continue;
    std::istringstream ls(line);
    ls >> kind >> flag_i >> hex;
    std::string out_line;
    std::getline(in, out_line);
    const std::string want = out_line.substr(4);
    const auto data = from_hex(hex);
    const std::string got = mapstext::run(kind, flag_i == 0x7e, data);
    ++cases;
    if (got != want) { if (bad < 10) std::printf("MISMATCH %s case %d\n  want %s\n  got  %s\n", kind.c_str(), cases, want.c_str(), got.c_str()); ++bad; }
  }
  std::printf("text maps: %d cases, %d mismatches\n", cases, bad);

  std::ifstream pin(std::string(argv[1]) + "/phaser.txt");
  if (!pin) { std::puts("cannot read phaser.txt"); return 1; }
  int pcases = 0, pbad = 0;
  while (std::getline(pin, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::string out_line;
    std::getline(pin, out_line);
    const auto data = from_hex(line);
    ++pcases;
    const std::string got = phasertext::run(data);
    if (got != out_line.substr(4)) { if (pbad < 10) std::printf("MISMATCH phaser case %d\n  want %s\n  got  %s\n", pcases, out_line.substr(4).c_str(), got.c_str()); ++pbad; }
  }
  std::printf("phaser files: %d cases, %d mismatches\n", pcases, pbad);
  return bad || pbad ? 1 : 0;
}
