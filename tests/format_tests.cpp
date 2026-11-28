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
#include "conv_text.h"
#include "afu/options.h"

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

  std::ifstream cin_(std::string(argv[1]) + "/conversation.txt");
  if (!cin_) { std::puts("cannot read conversation.txt"); return 1; }
  int ccases = 0, cbad = 0;
  while (std::getline(cin_, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::string out_line;
    std::getline(cin_, out_line);
    afu::Conversation conv;
    bool ok = true;
    std::istringstream ls(line);
    std::string load;
    while (ok && ls >> load) ok = afu::load_conversation(conv, from_hex(load.substr(2)), load[0] == '1');
    const std::string got = ok ? convtext::dump(conv) : "fatal";
    ++ccases;
    if (got != out_line.substr(4)) { if (cbad < 5) std::printf("MISMATCH conversation case %d\n  want %.600s\n  got  %.600s\n", ccases, out_line.substr(4).c_str(), got.c_str()); ++cbad; }
  }
  std::printf("conversation files: %d cases, %d mismatches\n", ccases, cbad);
  pbad += cbad;

  // options.dat: a hand-built file in the layout the original routines read and write, round trip, and the refusals.
  int obad = 0;
  {
    std::vector<std::uint8_t> f = {0x14, 0x23, 0x32, 0x41, 1, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 3, 0, 0, 0, 4, 0, 0, 0};
    for (int i = 0; i < 16; ++i) f.insert(f.end(), {static_cast<std::uint8_t>(i + 10), 0, 0, 0});
    f.insert(f.end(), {0x14, 0x23, 0x32, 0x41});
    auto o = afu::parse_options(f);
    if (!o || o->g211488 != 1 || o->g168384 != -1 || o->g21148c != 3 || o->g211484 != 4 || o->g211404[0] != 10 || o->g211404[15] != 25) { std::puts("OPTIONS PARSE"); ++obad; }
    else if (afu::serialize_options(*o) != f) { std::puts("OPTIONS ROUND TRIP"); ++obad; }
    auto bad_tail = f; bad_tail.back() = 0;
    auto bad_head = f; bad_head[0] = 0;
    auto shorter = f; shorter.pop_back();
    if (afu::parse_options(bad_tail) || afu::parse_options(bad_head) || afu::parse_options(shorter)) { std::puts("OPTIONS REFUSALS"); ++obad; }
  }
  std::printf("options.dat: %d problems\n", obad);
  return bad || pbad || obad ? 1 : 0;
}
