// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace afu {

// Placeholder for the deterministic game state. No SDL here, so it can run headless in tests.
class Game {
 public:
  void tick();
  unsigned ticks() const { return ticks_; }

 private:
  unsigned ticks_ = 0;
};

}  // namespace afu
