// SPDX-License-Identifier: GPL-3.0-or-later
// Outline letters for on-screen text in cinematic scenes (Enhancements/Fonts/*.json) and their drawing into
// a coverage picture. The file format is in docs/agent-notes/cinematic-format.md.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "afu/enhance/cinematic.h"
#include "afu/enhance/json.h"

namespace afu::enhance {

struct Glyph {
  // closed outlines (x, y, x, y, ...): 1/1000 of a capital letter, baseline at 0, y down, holes by the even-odd rule
  std::vector<std::vector<float>> outlines;
  float right = 0;    // where its ink ends
  float advance = 0;  // to the next letter
  float bearing = 0;  // added in front of it, except at the start of a line
};

struct Lettering {
  struct Style { float space = 500, tracking = 0; };
  std::map<std::string, Glyph> glyphs;  // by UTF-8 character, or by name (a logo)
  std::map<std::string, float> kerning; // "AV", or with a space between two letters: ". A"
  std::map<std::string, Style> styles;
};

// Coverage (0..255), top row first. left and top: where it stands, in pixels from the text's origin.
struct TextPicture {
  int w = 0, h = 0, left = 0, top = 0;
  std::vector<std::uint8_t> coverage;
};

bool parse_lettering(const Json& j, Lettering& out, std::string& error);
bool read_lettering(const std::string& path, Lettering& out, std::string& error);
// The first character of the lines that the lettering lacks ("" if it has all).
std::string missing_glyph(const Lettering& l, const std::vector<SceneTextLine>& lines);
// The lines, each centred on its x, drawn for a picture `height` pixels high. The origin is the middle of the picture.
TextPicture draw_text(const Lettering& l, const std::vector<SceneTextLine>& lines, float height);

}  // namespace afu::enhance
