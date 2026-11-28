// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdio>

#include "afu/game.h"

int main() {
  afu::Game g;
  g.tick();
  if (g.ticks() != 1) {
    std::puts("FAIL: tick counter");
    return 1;
  }
  std::puts("ok");
  return 0;
}
