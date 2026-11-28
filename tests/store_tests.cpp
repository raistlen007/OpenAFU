// SPDX-License-Identifier: GPL-3.0-or-later
// Conversation store against vectors from the original routines, plus savegame and replay checks.
#include <cstdio>
#include <fstream>
#include <string>

#include "store_text.h"

int main(int argc, char** argv) {
  if (argc < 2) { std::puts("usage: afu-store-tests VECTOR_DIR"); return 2; }
  std::ifstream in(std::string(argv[1]) + "/store.txt");
  if (!in) { std::puts("cannot read store.txt"); return 1; }
  std::string line, files, ops;
  int cases = 0, bad = 0, save_bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (line.rfind("F ", 0) == 0) { files = line.substr(2); continue; }
    if (line.rfind("O ", 0) == 0) { ops = line.substr(2); continue; }
    if (line.rfind("out ", 0) != 0) continue;
    const std::string want = line.substr(4);
    afu::ConversationStore store;
    const std::string got = storetext::run(files, ops, &store);
    ++cases;
    if (got != want) { if (bad < 5) std::printf("MISMATCH case %d\n  want %s\n  got  %s\n", cases, want.c_str(), got.c_str()); ++bad; }
    // The savegame part must round-trip.
    afu::ConversationStore again;
    const auto bytes = store.save();
    again.buffers14[1][3] = 9;
    if (!again.load(bytes) || again.save() != bytes || storetext::dump(again) != storetext::dump(store)) ++save_bad;
  }
  std::printf("conversation store: %d cases, %d mismatches, %d save round-trip failures\n", cases, bad, save_bad);

  // Replay buffers: an empty one is dropped, a used one is closed with ff ff and the list keeps nine.
  afu::ConversationStore s;
  int replay_bad = 0;
  for (int i = 0; i < 12; ++i) {
    s.replay_begin();
    s.replay()->push_back(static_cast<std::uint8_t>(i));
    s.replay_close();
  }
  if (s.replay_list().size() != 9) ++replay_bad;
  const auto& newest = s.replay_list().front();
  if (newest.size() != 7 || newest[0] != 7 || newest[4] != 11 || newest[5] != 0xff || newest[6] != 0xff) ++replay_bad;
  if (afu::grow_capacity(0, 1, 12) != 42 || afu::grow_capacity(0, 3, 1) != 511 || afu::grow_capacity(511, 511, 1) != 1022) ++replay_bad;
  std::printf("replay and growth: %d failures\n", replay_bad);
  return (bad || save_bad || replay_bad) ? 1 : 0;
}
