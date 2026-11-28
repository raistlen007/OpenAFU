// SPDX-License-Identifier: GPL-3.0-or-later
// Text form of a parsed phaser file (same format as tools/verify/phaser_vectors.py).
#pragma once
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include "afu/records.h"

namespace phasertext {

inline std::string blocks(const std::vector<afu::ResultBlock>& v) {  // per block: condition flag / result kinds in list order
  std::string o;
  for (std::size_t i = 0; i < v.size(); ++i) {
    std::string kinds;
    for (const auto& x : v[i].results) kinds += (kinds.empty() ? "" : ".") + std::to_string(x.image.size() > 0xb ? x.image[0xb] : 0);
    o += (i ? "," : "") + std::string(v[i].condition ? "1" : "0") + "/" + (kinds.empty() ? "-" : kinds);
  }
  return o.empty() ? "-" : o;
}

inline std::string run(std::span<const std::uint8_t> data) {
  auto p = afu::parse_phaser_file(data);
  if (!p) return "fatal";
  std::string h;
  char b[3];
  for (std::uint8_t c : p->image) { std::snprintf(b, 3, "%02x", c); h += b; }
  return "hdr=" + h + " stun=" + blocks(p->stun) + " gtp=" + blocks(p->gtp) + " kill=" + blocks(p->kill);
}

}  // namespace phasertext
