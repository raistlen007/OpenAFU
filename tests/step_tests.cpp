// SPDX-License-Identifier: GPL-3.0-or-later
// The conversation runner against vectors from the original (0x9d0fc with run=1, step 0x9ac1c).
#include <cstdio>
#include <fstream>
#include <string>

#include "step_text.h"

int main(int argc, char** argv) {
  if (argc < 2) { std::puts("usage: afu-step-tests VECTOR_DIR"); return 2; }
  std::ifstream in(std::string(argv[1]) + "/step.txt");
  if (!in) { std::puts("cannot read step.txt"); return 1; }
  std::string line;
  std::vector<std::string> lines;
  int cases = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (line.rfind("out ", 0) != 0) { lines.push_back(line); continue; }
    const std::string want = line.substr(4);
    const std::string got = steptext::run(lines);
    ++cases;
    if (!steptext::same(want, got)) {
      if (bad < 3) std::printf("MISMATCH case %d\n  want %s\n  got  %s\n", cases, want.c_str(), got.c_str());
      ++bad;
    }
    lines.clear();
  }
  std::printf("conversation runner: %d cases, %d mismatches\n", cases, bad);
  return bad ? 1 : 0;
}
