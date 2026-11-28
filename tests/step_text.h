// SPDX-License-Identifier: GPL-3.0-or-later
// Replays runner vectors (tools/verify/step_vectors.py): afu::ConversationStore::open with run=1 and the step routine,
// with the original's callees scripted and traced.
#pragma once
#include <deque>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "store_text.h"

namespace steptext {

inline std::string hex(const std::string& s) {
  if (s.empty()) return "-";
  std::string o; char b[3];
  for (unsigned char c : s) { std::snprintf(b, 3, "%02x", c); o += b; }
  return o;
}

struct Sprite { int f1 = 0, f2 = 0, id = 0, x = 0, y = 0; };

struct Host : afu::ConversationHost {
  std::map<std::pair<int, int>, std::vector<std::uint8_t>> files;
  afu::ConvWorld w;
  std::map<int, afu::ConvObject> objs;
  std::set<int> team;
  std::map<int, Sprite> spr;
  int exec = -1;
  std::map<std::string, std::deque<int>> q;
  std::vector<std::string> trace;
  int hc = 0, vc = 0;
  std::set<int> menus;

  int pop(const char* name) { auto& d = q[name]; if (d.empty()) return 0; int v = d.front(); d.pop_front(); return v; }
  static std::string tok(int h) { return h == 0x18aa44 ? "S" : h >= 0x1000 ? "s" + std::to_string(h) : "h" + std::to_string(h); }

  std::vector<std::uint8_t> file(std::int8_t wd, std::int8_t n) override {
    auto it = files.find({wd, n});
    return it == files.end() ? std::vector<std::uint8_t>{} : it->second;
  }
  const afu::ConvWorld& world() override { return w; }
  afu::ConvObject* find_object(int id) override {
    trace.push_back("F" + std::to_string(id));
    auto it = objs.find(id);
    return it == objs.end() ? nullptr : &it->second;
  }
  bool in_away_team(const afu::ConvObject* o) override {
    trace.push_back("T" + std::to_string(o ? o->id : 0));
    return o && team.count(o->id);
  }
  afu::ConvObject* executing_object() override { auto it = objs.find(exec); return exec >= 0 && it != objs.end() ? &it->second : nullptr; }
  std::uint32_t sprite_flags(int h) override { trace.push_back("f" + std::to_string(h)); return spr.count(h) ? spr[h].f1 : 0; }
  afu::ConvSpriteInfo sprite_info(int h) override {
    trace.push_back("i" + std::to_string(h));
    if (!spr.count(h)) return {};
    return {spr[h].id, spr[h].x, spr[h].y};
  }
  std::uint32_t sprite_state_flags(int h) override { trace.push_back("g" + std::to_string(h)); return spr.count(h) ? spr[h].f2 : 0; }
  void sprite_play(int h, int a) override { trace.push_back("p" + std::to_string(h) + "," + std::to_string(a)); }
  int sprite_animation(int h) override { trace.push_back("n" + std::to_string(h)); return pop("anim"); }
  int run_dialog(int h, int mode) override {
    trace.push_back("r" + tok(h) + "," + std::to_string(mode));
    return (menus.count(h) && mode == 6) ? pop("menu") : 0;
  }
  void pump() override { trace.push_back("P"); }
  void scroll_to(int v) override { trace.push_back("c" + std::to_string(v)); }
  int menu_create(const std::vector<std::string>& t) override {
    std::string s = "M";
    for (std::size_t i = 0; i < t.size(); ++i) s += (i ? "," : "") + hex(t[i]);
    trace.push_back(s);
    menus.insert(++hc);
    return hc;
  }
  void menu_destroy(int h) override { trace.push_back("m" + std::to_string(h)); }
  int voice(int who, int a, int b, int c, bool defined) override {
    auto f = [&](int v) { return defined ? std::to_string(v) : std::string("?"); };
    trace.push_back("V" + std::to_string(who) + "," + f(a) + "," + f(b) + "," + f(c));
    return ++vc;
  }
  int dialog_create(const std::string& t, int who, int v, int a, int b) override {
    trace.push_back("D" + hex(t) + "," + std::to_string(who) + "," + std::to_string(v) + "," + std::to_string(a) + "," + std::to_string(b));
    return ++hc;
  }
  void dialog_destroy(int h) override { trace.push_back("d" + std::to_string(h)); }
  int random() override { trace.push_back("R"); return pop("rand"); }
  void run_results(const afu::ConvRunContext& c, const std::vector<afu::ResultBlock>&) override {
    trace.push_back("X" + std::to_string(c.event) + "," + std::to_string(c.self_id) + "," + std::to_string(c.other) + "," + std::to_string(c.who) + "," + std::to_string(c.x) + "," + std::to_string(c.y));
  }
  void log(const std::string& m) override { trace.push_back("L" + hex(m)); }
  void settle() override { trace.push_back("Z"); }
};

// One vector: the text lines F K O T S Q A. Returns the line that follows "out ".
inline std::string run(const std::vector<std::string>& lines) {
  Host h;
  for (const auto& l : lines) {
    std::istringstream is(l.substr(2));
    std::string t;
    switch (l[0]) {
      case 'F':
        while (is >> t) {
          const auto dot = t.find('.'), colon = t.find(':');
          h.files[{std::stoi(t.substr(0, dot)), std::stoi(t.substr(dot + 1, colon - dot - 1))}] = storetext::from_hex(t.substr(colon + 1));
        }
        break;
      case 'K':
        while (is >> t) {
          const auto eq = t.find('=');
          const std::string k = t.substr(0, eq);
          const int v = std::stoi(t.substr(eq + 1));
          if (k == "flag") h.w.flag = v != 0; else if (k == "sector") h.w.sector = v; else if (k == "screen") h.w.screen = v;
          else if (k == "dspk") h.w.default_speaker = v; else if (k == "exec") h.exec = v; else if (k == "replay") h.q["replay"].push_back(v);
        }
        break;
      case 'O':
        while (is >> t) {
          int v[7]; char c;
          std::istringstream ts(t);
          for (int i = 0; i < 7; ++i) { ts >> v[i]; if (i < 6) ts >> c; }
          afu::ConvObject o;
          o.id = v[0]; o.flags = static_cast<std::uint32_t>(v[1]); o.x = v[2]; o.y = v[3]; o.screen = static_cast<std::int8_t>(v[4]); o.sprite = v[5]; o.sprite_kind = v[6];
          h.objs[o.id] = o;
        }
        break;
      case 'T': while (is >> t) if (t != "-") h.team.insert(std::stoi(t)); break;
      case 'S':
        while (is >> t) {
          int v[6]; char c;
          std::istringstream ts(t);
          for (int i = 0; i < 6; ++i) { ts >> v[i]; if (i < 5) ts >> c; }
          h.spr[v[0]] = {v[1], v[2], v[3], v[4], v[5]};
        }
        break;
      case 'Q':
        while (is >> t) {
          const auto colon = t.find(':');
          std::string rest = t.substr(colon + 1), x;
          std::istringstream rs(rest);
          while (std::getline(rs, x, ',')) if (x != "-") h.q[t.substr(0, colon)].push_back(std::stoi(x));
        }
        break;
      default: break;
    }
  }
  const bool replay = !h.q["replay"].empty() && h.q["replay"].front() != 0;
  afu::ConversationStore store;
  store.replay_enabled = replay;
  std::string outs;
  for (const auto& l : lines) {
    if (l[0] != 'A') continue;
    std::istringstream is(l.substr(2));
    std::string t;
    while (is >> t) {
      int v[4]; char c;
      std::istringstream ts(t);
      for (int i = 0; i < 4; ++i) { ts >> v[i]; if (i < 3) ts >> c; }
      bool flag = false;
      store.open(h, v[0], v[1], v[2], v[3], true, flag);
      outs += (outs.empty() ? "" : ",") + std::string(flag ? "1" : "0");
    }
  }
  std::string tr;
  for (const auto& x : h.trace) tr += (tr.empty() ? "" : " ") + x;
  std::string rl;
  for (const auto& b : store.replay_list()) {
    std::string s; char hb[3];
    for (auto x : b) { std::snprintf(hb, 3, "%02x", x); s += hb; }
    rl += (rl.empty() ? "" : "/") + s;
  }
  const auto& sp = store.speaker;
  return tr + " | OUT=" + outs + " " + storetext::dump(store) + " RL=" + (rl.empty() ? "-" : rl) + " SP=" + std::to_string(sp.sprite) + "," + std::to_string(sp.anim) + "," + std::to_string(sp.anim_a) + "," + std::to_string(sp.anim_b);
}

// Equal, except that a "V" token with ? fields (uninitialised in the original) matches anything in those fields.
inline bool same(const std::string& want, const std::string& got) {
  if (want == got) return true;
  std::istringstream a(want), b(got);
  std::string x, y;
  while (true) {
    const bool ga = static_cast<bool>(a >> x), gb = static_cast<bool>(b >> y);
    if (ga != gb) return false;
    if (!ga) return true;
    if (x == y) continue;
    if (x[0] != 'V' || y[0] != 'V') return false;
    std::istringstream xs(x.substr(1)), ys(y.substr(1));
    std::string p, q;
    while (std::getline(xs, p, ',')) {
      if (!std::getline(ys, q, ',')) return false;
      if (p != q && q != "?") return false;
    }
  }
}

}  // namespace steptext
