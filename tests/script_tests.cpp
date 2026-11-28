// Differential tests for the script interpreter: each vector is a synthetic scenario that was run through the
// ORIGINAL game routine in an emulator (tools/verify/*_vectors.py); our port must give identical results.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "afu/script/condition.h"
#include "afu/script/layout.h"
#include "afu/script/results.h"

using namespace afu::script;

namespace {
struct TObj { Object o; bool stunned = false, away = false; };

struct Host : ResultHost {
  std::vector<TObj> objs;
  std::vector<int> list;
  int cur = 0, screen = 0;
  std::vector<std::uint32_t> rvals, rargs;
  std::string walk = "none", trace;
  int tri = 0;
  bool flag0 = false; std::int32_t w8 = 0;
  std::vector<int> tc;
  std::int32_t g350 = 0, g354 = 0;
  template <class... A> void T(const char* fmt, A... a) { char b[400]; std::snprintf(b, sizeof b, fmt, a...); trace += b; trace += "|"; }
  static std::int32_t id(const Object& o) { return rd_i32(o.m, obj::kId); }
  const TObj& owner(const Object& o) { for (auto& t : objs) if (&t.o == &o) return t; std::abort(); }
  Object* by_id(std::int32_t i) { for (auto& t : objs) if (id(t.o) == i) return &t.o; return nullptr; }
  // ConditionHost
  Object* object_find(std::int32_t i) override { T("find(%d)", i); return by_id(i); }
  Object* object_find_loaded(std::int32_t i) override { return by_id(i); }
  Object* current_character() override { return &objs[cur].o; }
  std::int32_t current_screen() override { return screen; }
  bool in_away_team(const Object& o) override { return owner(o).away; }
  bool is_stunned(const Object& o) override { return owner(o).stunned; }
  std::vector<Object*> objects_for_position_test() override { std::vector<Object*> v; for (int i : list) v.push_back(&objs[i].o); return v; }
  std::uint32_t random(std::uint32_t n) override { rargs.push_back(n); return rargs.size() <= rvals.size() ? rvals[rargs.size() - 1] : 0; }
  void walk_to(std::int32_t who, std::int32_t x, std::int32_t y) override { walk = std::to_string(who) + "," + std::to_string(x) + "," + std::to_string(y); }
  void tricorder_sound() override { tri = 1; }
  // ResultHost
  bool world_flag0() override { return flag0; }
  std::int32_t world_field8() override { return w8; }
  std::int32_t now() override { return 1000; }
  void f3fa61(int k, std::int32_t x, std::int32_t y, std::int32_t& c4, std::int16_t& v) override { T("f3fa61(%d,%d,%d)", k, x, y); c4 = 0x55; v = 7; }
  void f24749(std::uint32_t s, std::int32_t v) override { T("f24749(%d,%d)", (int)s, v); }
  void sprite_move(std::uint32_t s, std::int32_t x, std::int32_t y) override { T("move(%d,%d,%d)", (int)s, x, y); }
  void f124b8(std::uint32_t s, std::int32_t v) override { T("f124b8(%d,%d)", (int)s, v); }
  void set_time(std::int32_t v) override { T("settime(%d)", v); }
  void set_global_210350(std::int32_t v) override { g350 = v; }
  void set_global_210354(std::int32_t v) override { g354 = v; }
  void queue_travel(std::int32_t i, std::int32_t st, std::int32_t d, const std::int32_t f[3], const std::int32_t t[3]) override { T("travel(%d,%d,%d,%d,%d,%d,%d,%d,%d)", i, st, d, f[0], f[1], f[2], t[0], t[1], t[2]); }
  void object_get(Object& o) override { T("get(%d)", id(o)); }
  void object_drop(Object& o) override { T("drop(%d)", id(o)); }
  void object_activate(Object& o) override { T("activate(%d)", id(o)); }
  void object_deactivate(Object& o) override { T("deactivate(%d)", id(o)); }
  void execute(Object* s, int e, std::int32_t a, std::int32_t b, std::int32_t x, std::int32_t y) override { T("exec(%d,%d,%d,%d,%d,%d)", s ? id(*s) : -999, e, a, b, x, y); }
  void f56c2(Object& o) override { T("f56c2(%d)", id(o)); }
  void f56a3() override { T("%s", "f56a3()"); }
  void f570c(Object& o) override { T("f570c(%d)", id(o)); }
  void f57ad(Object& o) override { T("f57ad(%d)", id(o)); }
  bool timed_contains(Object& o) override { T("tcontains(%d)", id(o)); if (tc.empty()) return false; int v = tc.front(); tc.erase(tc.begin()); return v; }
  void timed_add(Object& o) override { T("tadd(%d)", id(o)); }
  void timed_remove(Object& o) override { T("tremove(%d)", id(o)); }
  void f5fcf2() override { T("%s", "f5fcf2()"); }
  void f24090(std::uint32_t s) override { T("f24090(%d)", (int)s); }
  void f20d30(std::uint32_t s) override { T("f20d30(%d)", (int)s); }
  void f24492(std::uint32_t s, std::int32_t v) override { T("f24492(%d,%d)", (int)s, v); }
  void wait_for_sprite(std::uint32_t, std::int32_t) override { T("%s", "pump()"); }
  void talk(std::int32_t w, Object& self, std::int32_t sp, const char* text, std::int32_t a, std::int32_t b, std::int32_t c) override {
    std::string hex; for (const char* p = text; *p; ++p) { char h[3]; std::snprintf(h, 3, "%02x", (unsigned char)*p); hex += h; }
    T("talk(%d,%d,%d,%s,%d,%d,%d)", w, id(self), sp, hex.c_str(), a, b, c);
  }
  void faaf8e(std::int32_t who, Object& o) override { T("faaf8e(%d,%d)", who, id(o)); }
  void fabe6a(Object& o) override { T("fabe6a(%d)", id(o)); }
};

std::vector<std::uint8_t> unhex(const std::string& s) {
  std::vector<std::uint8_t> v;
  for (std::size_t i = 0; i + 1 < s.size(); i += 2) v.push_back(static_cast<std::uint8_t>(std::stoul(s.substr(i, 2), nullptr, 16)));
  return v;
}
std::vector<std::string> split(const std::string& s, char c) {
  std::vector<std::string> v; std::string t; std::istringstream is(s);
  while (std::getline(is, t, c)) v.push_back(t);
  if (!s.empty() && s.back() == c) v.push_back("");
  return v;
}
void put32(std::vector<std::uint8_t>& m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
std::vector<std::uint8_t> unsparse(const std::string& s, std::size_t size) {
  std::vector<std::uint8_t> m(size, 0);
  if (s != "-") for (auto& p : split(s, ',')) { if (p.empty()) continue; auto c = p.find(':'); m[std::stoul(p.substr(0, c), nullptr, 16)] = static_cast<std::uint8_t>(std::stoul(p.substr(c + 1), nullptr, 16)); }
  return m;
}
std::map<std::string, std::string> fields(const std::string& line) {
  std::map<std::string, std::string> kv;
  std::string tok; std::istringstream is(line);
  while (is >> tok) { auto e = tok.find('='); if (e != std::string::npos && tok != "=>") kv[tok.substr(0, e)] = tok.substr(e + 1); }
  return kv;
}

int run_condition(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h;
    for (auto& o : split(kv["objs"], ',')) {
      auto f = split(o, ':');
      TObj ob; auto& m = ob.o.m;
      put32(m, obj::kId, std::stoi(f[0])); m[obj::kFlags] = static_cast<std::uint8_t>(std::stoi(f[1])); m[obj::kState] = static_cast<std::uint8_t>(std::stoi(f[2]));
      put32(m, obj::kWorldX, std::stoi(f[3])); put32(m, obj::kWorldY, std::stoi(f[4]));
      put32(m, obj::kUnivX, std::stoi(f[5])); put32(m, obj::kUnivY, std::stoi(f[6])); put32(m, obj::kUnivZ, std::stoi(f[7]));
      m[obj::kScreen] = static_cast<std::uint8_t>(std::stoi(f[8]));
      std::uint16_t sk = static_cast<std::uint16_t>(std::stoi(f[9])); std::memcpy(&m[obj::kSkills], &sk, 2);
      ob.stunned = f[10] == "1" && f[11] == "1"; ob.away = f[12] == "1";
      h.objs.push_back(std::move(ob));
    }
    std::string l = kv["list"]; l.pop_back();
    for (auto& s : split(l, ',')) if (!s.empty()) h.list.push_back(std::stoi(s));
    for (auto& s : split(kv["rvals"], ',')) if (!s.empty()) h.rvals.push_back(static_cast<std::uint32_t>(std::stoul(s)));
    h.cur = std::stoi(kv["cur"]); h.screen = std::stoi(kv["screen"]);
    auto c = unhex(kv["cond"]); auto before = c;
    ConditionContext ctx{&h.objs[std::stoi(kv["self"])].o, std::stoi(kv["other"]), std::stoi(kv["who"])};
    std::uint32_t r = evaluate_condition(h, ctx, c);
    std::string rargs;
    for (auto a : h.rargs) rargs += (rargs.empty() ? "" : ",") + std::to_string(a);
    rargs += ";";
    char tail[16]; std::snprintf(tail, sizeof tail, "%02x%02x%02x%02x", c[0xcc], c[0xcd], c[0xce], c[0xcf]);
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && kv["tail"] == tail && std::equal(c.begin(), c.begin() + 0xcc, before.begin()) &&
              ctx.self->m[obj::kFlags104] == std::stoul(kv["f104"], nullptr, 16) && kv["walk"] == h.walk && std::stoi(kv["tri"]) == h.tri && kv["rargs"] == rargs;
    ++n;
    if (!ok) { if (bad < 10) std::printf("CONDITION MISMATCH case %d: got ret=%x want %s\n", n, r, kv["ret"].c_str()); ++bad; }
  }
  std::printf("condition vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0;
}

int run_alter(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h;
    h.flag0 = kv["flag0"] == "1"; h.screen = std::stoi(kv["screen"]); h.w8 = std::stoi(kv["w8"]); h.cur = std::stoi(kv["cur"]);
    for (auto& s : split(kv["tc"], ',')) if (!s.empty()) h.tc.push_back(std::stoi(s));
    auto alter = unsparse(kv["alter"], 0xc4);
    int li = std::stoi(kv["li"]);
    auto objs = split(kv["objs"], ';'), conds = split(kv["conds"], ';'), after = split(kv["after"], ';');
    std::vector<std::vector<std::uint8_t>> before;
    for (std::size_t k = 0; k < objs.size(); ++k) {
      TObj ob; ob.o.m = unsparse(objs[k], 0x108); before.push_back(ob.o.m);
      if (conds[k] != "-") for (auto& e : split(conds[k], ',')) { if (e.empty()) continue; Entry en; en.order = std::stoi(split(e, ':')[0]); en.condition = afu::RecordImage(0xd0, 0); ob.o.lists[li].push_back(std::move(en)); }
      h.objs.push_back(std::move(ob));
    }
    ConditionContext ctx{&h.objs[std::stoi(kv["self"])].o, -1, std::stoi(kv["who"])};
    std::uint32_t r = execute_alter(h, ctx, alter);
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && (h.trace.empty() ? "|" : h.trace) == kv["trace"];
    char g[40]; std::snprintf(g, sizeof g, "%d,%d", h.g350, h.g354);
    ok = ok && kv["g"] == g;
    for (std::size_t k = 0; k < objs.size() && ok; ++k) {
      std::string d;
      for (std::size_t i = 0; i < 0x108; ++i) if (h.objs[k].o.m[i] != before[k][i]) { char b[16]; std::snprintf(b, sizeof b, "%zx:%02x", i, h.objs[k].o.m[i]); d += (d.empty() ? "" : ","); d += b; }
      if (d.empty()) d = "-";
      if (d != after[k]) { ok = false; if (bad < 10) std::printf("  object %zu diff: got %s want %s\n", k, d.c_str(), after[k].c_str()); }
      std::string cs;
      for (auto& e : h.objs[k].o.lists[li]) { char b[40]; std::snprintf(b, sizeof b, "%d:%d:%d", e.order, rd_i16(*e.condition, cond::kCounter), (*e.condition)[cond::kCounterMode]); cs += (cs.empty() ? "" : ","); cs += b; }
      if (cs.empty()) cs = "-";
      if (cs != conds[k]) { ok = false; if (bad < 10) std::printf("  conds %zu: got %s want %s\n", k, cs.c_str(), conds[k].c_str()); }
    }
    ++n;
    if (!ok) { if (bad < 10) std::printf("ALTER MISMATCH case %d: ret=%x want %s\n  got  %s\n  want %s\n", n, r, kv["ret"].c_str(), h.trace.c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("alter vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0;
}
}  // namespace

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : "tests/vectors";
  int bad = run_condition(dir + "/condition.txt");
  bad += run_alter(dir + "/alter.txt");
  return bad ? 1 : 0;
}
