// SPDX-License-Identifier: GPL-3.0-or-later
// Replays store vectors (tools/verify/store_vectors.py) against afu::ConversationStore.
#pragma once
#include <cstdint>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "afu/conversation/store.h"

namespace storetext {

inline std::vector<std::uint8_t> from_hex(const std::string& h) {
  std::vector<std::uint8_t> v;
  for (std::size_t i = 0; i + 1 < h.size(); i += 2) v.push_back(static_cast<std::uint8_t>(std::stoi(h.substr(i, 2), nullptr, 16)));
  return v;
}

struct Host : afu::ConversationHost {
  std::map<std::pair<int, int>, std::vector<std::uint8_t>> files;
  std::vector<std::uint8_t> file(std::int8_t w, std::int8_t n) override {
    auto it = files.find({w, n});
    return it == files.end() ? std::vector<std::uint8_t>{} : it->second;
  }
  int step(afu::ConversationStore&, afu::ConvEntry&, int, int, bool&) override { return -1; }
};

inline std::string dump(const afu::ConversationStore& s) {
  std::string t, p, b;
  for (const auto& e : s.table()) t += (t.empty() ? "" : ",") + std::to_string(e.conv.world) + "." + std::to_string(e.conv.number) + "." + std::to_string(e.situation_count()) + "." + std::to_string(e.pool_index);
  for (const auto& e : s.situation_pool()) p += (p.empty() ? "" : ",") + std::to_string(e.count) + "." + std::to_string(e.offset);
  char c[3];
  for (auto x : s.state_pool()) { std::snprintf(c, 3, "%02x", x); b += c; }
  return "cap=" + std::to_string(s.table_capacity()) + "," + std::to_string(s.situation_capacity()) + "," + std::to_string(s.state_capacity()) +
         " used=" + std::to_string(s.table().size()) + "," + std::to_string(s.situation_pool().size()) + "," + std::to_string(s.state_pool().size()) +
         " T=" + (t.empty() ? "-" : t) + " P=" + (p.empty() ? "-" : p) + " B=" + (b.empty() ? "-" : b);
}

// `files_line` = "w.n:hex ...", `ops_line` = "o,w,n,sit s,w,n,sit,resp,val ...". Returns the same text as the generator's "out" line.
inline std::string run(const std::string& files_line, const std::string& ops_line, afu::ConversationStore* keep = nullptr) {
  Host host;
  std::istringstream fs(files_line);
  std::string tok;
  while (fs >> tok) {
    const auto dot = tok.find('.'), colon = tok.find(':');
    host.files[{std::stoi(tok.substr(0, dot)), std::stoi(tok.substr(dot + 1, colon - dot - 1))}] = from_hex(tok.substr(colon + 1));
  }
  afu::ConversationStore local;
  afu::ConversationStore& store = keep ? *keep : local;
  std::string res;
  std::istringstream os(ops_line);
  while (os >> tok) {
    std::vector<int> a;
    std::istringstream ts(tok.substr(2));
    std::string x;
    while (std::getline(ts, x, ',')) a.push_back(std::stoi(x));
    bool stop = false;
    if (tok[0] == 'o') {
      bool flag = false;
      store.open(host, a[0], a[1], a[2], 0, false, flag);
      res += res.empty() ? "o" : " o";
    } else {
      const auto r = store.set_state(host, a[0], a[1], a[2], a[3], static_cast<std::uint8_t>(a[4]));
      const char* k = r == afu::ConversationStore::SetState::ok ? "k" : r == afu::ConversationStore::SetState::bad_action_id ? "b" : "f";
      res += res.empty() ? k : std::string(" ") + k;
      stop = r == afu::ConversationStore::SetState::situation_not_found;
    }
    if (stop) break;
  }
  return res + " | " + dump(store);
}

}  // namespace storetext
