// SPDX-License-Identifier: GPL-3.0-or-later
// Text form of a loaded conversation (same format as tools/verify/conv_vectors.py).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "afu/conversation.h"

namespace convtext {

inline std::string hex(const std::string& s) {
  std::string o; char b[3];
  for (unsigned char c : s) { std::snprintf(b, 3, "%02x", c); o += b; }
  return o.empty() ? "-" : o;
}

inline std::string dump(const afu::Conversation& c) {
  std::string out;
  auto tok = [&](const std::string& t) { out += (out.empty() ? "" : " ") + t; };
  char b[160];
  for (std::size_t k = 0; k < c.situations.size(); ++k) {
    const auto& s = c.situations[k];
    std::string st;
    if (s.has_states && s.state_count > 0) for (int i = 0; i < s.state_count; ++i) { std::snprintf(b, sizeof b, "%02x", s.states[static_cast<std::size_t>(i)]); st += b; }
    else st = "-";
    std::snprintf(b, sizeof b, "S%zu:n=%d:st=", k, s.state_count);
    tok(b + st);
    for (const auto& r : s.responses) {
      std::string ch;
      for (int j = 0; j < 4; ++j) {
        std::string l;
        for (const auto& x : r.changes[j]) { std::snprintf(b, sizeof b, "%u.%u", x.a, x.b); l += (l.empty() ? "" : "/") + std::string(b); }
        ch += (j ? "," : "") + (l.empty() ? std::string("-") : l);
      }
      std::string res;
      for (const auto& blk : r.results) {
        std::string kinds;
        for (const auto& x : blk.results) kinds += (kinds.empty() ? "" : ".") + std::to_string(x.image.size() > 0xb ? x.image[0xb] : 0);
        res += (res.empty() ? "" : ";") + std::string(blk.condition ? "1" : "0") + "/" + (kinds.empty() ? "-" : kinds);
      }
      std::string tx;
      for (const auto& t : r.texts) { std::snprintf(b, sizeof b, "|%d|%d|%d", t.f04, t.f08, t.f0c); tx += (tx.empty() ? "" : ";") + hex(t.text) + b; }
      std::string line = "R:" + std::to_string(r.id) + ":" + hex(r.text);
      std::snprintf(b, sizeof b, ":%d:%d:%u:%x:%d:%d:", r.f08, r.f0c, r.f10, r.who_can_say, r.f18, r.f1c);
      line += b + ch + ":" + (res.empty() ? "-" : res);
      std::snprintf(b, sizeof b, ":%d:%d:", r.f34, r.f38);
      line += b + (tx.empty() ? std::string("-") : tx);
      tok(line);
    }
  }
  return out.empty() ? "-" : out;
}

}  // namespace convtext
