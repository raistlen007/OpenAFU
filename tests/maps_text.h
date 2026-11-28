// SPDX-License-Identifier: GPL-3.0-or-later
// Text form of the parsed text maps, shared by the vector test and the golden test (same format as tools/verify/maps_vectors.py).
#pragma once
#include <cstdint>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "afu/maps.h"

namespace mapstext {

inline std::string hex(const std::string& s) {
  std::string o;
  char b[3];
  for (unsigned char c : s) { std::snprintf(b, 3, "%02x", c); o += b; }
  return o;
}

// Returns the vector line text, or "fatal" when the port reports the original ran off its buffer.
inline std::string run(const std::string& kind, bool flag, std::span<const std::uint8_t> data) {
  char b[32];
  std::string o;
  if (kind == "phaser") {
    auto r = afu::parse_phaser_map(data);
    if (!r) return "fatal";
    if (r->empty()) return "null";
    for (std::size_t i = 0; i < r->size(); ++i) { std::snprintf(b, sizeof b, "%x", (*r)[i]); o += (i ? "," : "") + std::string(b); }
    return o;
  }
  if (kind == "icon") {
    auto r = afu::parse_icon_map(data);
    if (!r) return "fatal";
    for (std::size_t i = 0; i < r->size(); ++i) { std::snprintf(b, sizeof b, "%x", (*r)[i].id); o += (i ? ";" : "") + std::string(b) + ":" + hex((*r)[i].name); }
    return o.empty() ? "-" : o;
  }
  auto r = afu::parse_movie_map(data, flag);
  if (!r) return "fatal";
  for (std::size_t i = 0; i < r->size(); ++i) {
    std::snprintf(b, sizeof b, "%d", (*r)[i].id);
    o += (i ? ";" : "") + std::string(b) + "|" + hex((*r)[i].file) + "|" + hex((*r)[i].comment) + "|" + (flag ? "1" : "0");
  }
  return o.empty() ? "-" : o;
}

}  // namespace mapstext
