// SPDX-License-Identifier: GPL-3.0-or-later
// A language pack's subtitles on a film, or on the scene that replaces it. The original has none: this is OpenAFU's, and without subtitles the film's
// picture goes to the screen untouched.
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "afu/bitmaps.h"
#include "afu/palette.h"
#include "afu/subtitles.h"

namespace afu {

class FilmSubtitles {
 public:
  // `smooth`: the film's picture is enlarged smoothly (Enhanced), else pixel by pixel as the screen does.
  FilmSubtitles(std::vector<Subtitle> list, const std::vector<std::filesystem::path>& folders, const FullPalette& palette, bool smooth);
  explicit operator bool() const { return font_ && !list_.empty(); }
  // Goes to that time; true if another subtitle (or none) shows now.
  bool at(std::uint64_t ms);
  // Makes the picture to show from the film's: twice its size, so that the letters are legible, with the subtitle at
  // the bottom. Changes the arguments to it; it stays valid until the next call.
  void draw(const std::uint32_t*& rgb, int& width, int& height);
  // The subtitle that shows now, alone, as a picture that covers the film's 4:3 screen (RGBA, clear around the
  // letters). False if none shows.
  bool picture(std::vector<std::uint8_t>& rgba, int& width, int& height) const;

 private:
  template <class F>
  void paint(int w, int h, F put) const;

  std::vector<Subtitle> list_;
  std::optional<Font> font_;
  FullPalette palette_;
  bool smooth_;
  int now_ = -1;
  std::vector<std::string> lines_;
  std::vector<std::uint32_t> out_;
};

}  // namespace afu
