// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cmath>

#include "afu/away/panel.h"
#include "afu/away/speech.h"
#include "afu/sprite/layers.h"

namespace afu::away {

// Side panels that hide themselves: each slides in while it is wanted, and out again a moment after.
struct AutoHide {
  static constexpr double kSlide = 180, kLinger = 350;  // milliseconds
  double out[2] = {0, 0};     // 0 in place, 1 gone
  double unused[2] = {0, 0};  // since the panel was last wanted
  bool gone(int side) const { return out[side] >= 1; }
  void step(double ms, bool left, bool right) {
    const bool wanted[2] = {left, right};
    for (int k = 0; k < 2; ++k) {
      unused[k] = wanted[k] ? 0 : unused[k] + ms;
      if (wanted[k]) out[k] = std::max(0., out[k] - ms / kSlide);
      else if (unused[k] > kLinger) out[k] = std::min(1., out[k] + std::min(ms, unused[k] - kLinger) / kSlide);
    }
  }
  // The panel's way out in pixels, starting and stopping softly; 'margin' is the space beside the room.
  int slide(int side, int margin) const {
    const double t = out[side];
    return int(std::lround(margin * t * t * (3 - 2 * t)));
  }
};

struct SideControls {
  enum class Kind { None, Crew, Action, Computer, Hail, Phaser, Item, Scroll };
  struct Hit {
    Kind kind = Kind::None;
    int value = -1;
  };
  struct Member {
    int id, health, stun;
    bool enabled;
  };
  using Point = sprite::AwayView::Point;
  using Order = std::vector<std::int32_t>;

  int top = 0, limit = 0, columns = 1;
  int source = -1, dragging = -1;
  Point origin{};
  std::int32_t next_scroll = 0;
  void press_item(int slot, Point point) {
    source = slot;
    origin = point;
    dragging = -1;
  }
  void update_drag(Point point, const Order& order, int held);
  void cancel() {
    source = dragging = -1;
    next_scroll = 0;
  }
  void scroll(int n) { top = std::clamp(top + n, 0, limit); }
  void arrange(bool wide, const Order& order);
  static int at(const Order& order, int slot) { return slot >= 0 && slot < int(order.size()) ? order[slot] : -1; }
  static bool move(Order& order, int from, int to);
  Hit hit(Point p) const;
  void draw(sprite::Layers& layers, LoadedRoom& r, const Panel& panel, const SpeechArt& art, const Font& lit,
            const Order& order, const std::vector<Member>& team, int active, int hand, Point mouse);
  void draw_hand(sprite::Canvas& c, int id, int x, int y) const;
  void invalidate() {
    icons.clear();
    cancel();
  }

 private:
  struct Box {
    Hit hit;
    int x, y, w, h;
  };
  std::vector<Box> boxes;
  std::map<int, sprite::Picture> icons;
  std::optional<Font> heading;
  sprite::Picture caps;
  const sprite::Picture& icon(LoadedRoom& r, const Panel& panel, int id, bool portrait);
};

}  // namespace afu::away
