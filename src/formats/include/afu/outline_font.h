// SPDX-License-Identifier: GPL-3.0-or-later
// TrueType and OpenType fonts (by FreeType), for the letters the game's own fonts lack.
#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "afu/bitmaps.h"

namespace afu {

struct LetterPicture {
  int width = 0, height = 0;
  int left = 0, top = 0;  // from the pen to its left edge, and from the baseline up to its top edge
  float advance = 0;
  std::vector<std::uint8_t> coverage;  // width * height, 0..255
};

// One or more fonts: a letter comes from the first that has it. May be used from several threads.
class OutlineFonts {
 public:
  OutlineFonts();
  ~OutlineFonts();
  bool add(std::vector<std::uint8_t> file);  // false: not a font that can be used
  bool add(const std::filesystem::path& file);
  bool empty() const;
  bool has(char32_t c) const;
  // `em`: the font's size in pixels. `crisp`: only full pixels. False if no font has the letter.
  bool draw(char32_t c, float em, bool crisp, LetterPicture& out) const;
  // The height of a capital H, for a size of 1.
  float capital_height() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// The fonts in a folder (.ttf, .otf, .ttc), in the order of their names; null if there is none that can be used.
std::shared_ptr<const OutlineFonts> load_outline_fonts(const std::filesystem::path& folder);

// Lets one of the game's fonts draw wide letters, in its size and colours. With `all_latin` the letters A to Z and the
// accented ones are replaced too, so that they match in a language that needs others.
void add_outline_letters(Font& font, std::shared_ptr<const OutlineFonts> fonts, bool all_latin);

}  // namespace afu
