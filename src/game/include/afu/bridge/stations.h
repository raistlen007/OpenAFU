// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "afu/away/speech.h"
#include "afu/bridge/computer.h"
#include "afu/sprite/layers.h"

namespace afu::bridge {

// Map the original game's interactive regions into the station's logical pixels.
// Each slice supplies both the art and the inverse pointer transformation.
class Stations {
 public:
  using Point = sprite::ShipView::Point;
  enum Name { None, Engineering, LibraryView, Astrogation, Holodeck, Tactical };
  Name active = None;
  sprite::ShipView view;
  void configure(Name name, const sprite::Layout& layout);
  void draw(sprite::Layers& layers, const sprite::Canvas& src, const away::SpeechArt& art,
            const Font& lit, const Font& title, int page, Computer& computer);
  Point map(Point p) const;
  Point locate(const sprite::Layout& l, int x, int y) const { return view.locate(l,x,y); }
  std::vector<std::string> films;
  int selected = 0, first = 0;
  int film_press(Point p);
  bool film_scroll(int n);
  void film_move(Point p);
  void release() { grab_ = -1; }
  void choose(int index);
  int root_row(Point p) const;
  bool branch = false;
  // Astrogation's system view: a second star at the chart's right edge, and planets that reach into its place.
  bool sister = false, crowded = false;
  bool scroll_text(int step);
 private:
  std::vector<sprite::Layers::SceneRect> slices_;
  int grab_ = -1, entry_ = -1, text_top_ = 0, text_limit_ = 0;
  std::vector<std::string> lines_;
  friend struct Deck;
};
}  // namespace afu::bridge
