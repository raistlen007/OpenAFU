// Differential tests for the script interpreter: each vector is a synthetic scenario that was run through the
// ORIGINAL game routine in an emulator (tools/verify/*_vectors.py); our port must give identical results.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "afu/script/condition.h"
#include "afu/script/event.h"
#include "afu/script/layout.h"
#include "afu/script/results.h"

using namespace afu::script;

namespace {
struct TObj { Object o; bool stunned = false, away = false; };

struct Host : EventHost {
  std::vector<TObj> objs;
  std::vector<int> list;
  int cur = 0, screen = 0;
  std::vector<std::uint32_t> rvals, rargs;
  std::string walk = "none", trace;
  int tri = 0;
  bool flag0 = false; std::int32_t w8 = 0;
  std::vector<int> tc;
  std::int32_t g350 = 0, g354 = 0;
  // react scenario state
  std::vector<int> away, room;
  std::int32_t sector = 0;
  std::vector<std::uint32_t> rand_q;
  std::vector<std::int32_t> r275_q, ad7_q;
  std::vector<std::uint8_t> p9_q;
  std::vector<std::pair<std::uint32_t, std::int32_t>> a7_q;
  // screen scenario state
  std::vector<std::uint8_t> world = std::vector<std::uint8_t>(0xb0, 0);
  std::int32_t leader = 0, clk = 0, g2114dc = 0;
  std::vector<std::pair<std::int32_t, std::array<std::uint8_t, 36>>> infos;
  std::map<std::uint32_t, std::int32_t> gl;
  std::array<std::uint8_t, 9> comm{};
  std::vector<std::pair<std::int32_t, std::int32_t>> b09_q;
  int pick_v = 0, g66c = 0;
  std::vector<int> cq;
  std::array<std::uint8_t, 0x20> trig{}; bool has_trig = false;
  std::map<std::uint32_t, int> spr;  // sprite handle -> object index; stays valid after the sprite is disposed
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
  void f3fa61(int k, std::int32_t x, std::int32_t y, std::int32_t& c4, std::int32_t& v) override { T("f3fa61(%d,%d,%d)", k, x, y); c4 = 0x55; v = 7; }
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

  // react services
  template <class T0> static T0 take(std::vector<T0>& q, T0 dflt) { if (q.empty()) return dflt; T0 v = q.front(); q.erase(q.begin()); return v; }
  Object* object_from_sprite(std::uint32_t h) override { auto i = spr.find(h); return i == spr.end() ? nullptr : &objs[i->second].o; }
  std::vector<Object*> away_team() override { std::vector<Object*> v; for (int i : away) v.push_back(&objs[i].o); return v; }
  std::vector<Object*> room_objects() override { std::vector<Object*> v; for (int i : room) v.push_back(&objs[i].o); return v; }
  std::int32_t current_sector() override { return sector; }
  std::uint32_t rand_b1b57() override { return take(rand_q, 0u); }
  std::int32_t f275d0(std::uint32_t s) override { T("f275d0(%d)", (int)s); return take(r275_q, 0); }
  void damage(Object& o, std::int32_t slot, std::int8_t amt) override {
    T("fab389(%d,%d,%d)", id(o), slot, (int)amt);
    std::uint8_t v = take(p9_q, std::uint8_t(0));
    if (o.phaser) (*o.phaser)[9] = v;
  }
  void fab55e(Object* self, Object& t) override { T("fab55e(%d,%d)", self ? id(*self) : -999, id(t)); }
  void fa5415(Object& o) override { T("fa5415(%d)", id(o)); }
  void fa52f8(Object& o, int f) override { T("fa52f8(%d,%d)", id(o), f); }
  void fa7eac(Object& o) override {
    T("fa7eac(%d)", id(o));
    if (a7_q.empty()) return;
    auto v = take(a7_q, std::pair<std::uint32_t, std::int32_t>(0, 0));
    std::memcpy(&o.m[0xe8], &v.first, 4); std::memcpy(&o.m[0xec], &v.second, 4);
    for (std::size_t k = 0; k < objs.size(); ++k) if (&objs[k].o == &o) spr[v.first] = static_cast<int>(k);
  }
  std::int32_t fad7e4(std::int32_t i) override { T("fad7e4(%d)", i); return take(ad7_q, -1); }
  void fad1a8(std::int32_t i) override { T("fad1a8(%d)", i); }
  void fad301(Object& o, std::int32_t sc) override { T("fad301(%d,%d)", id(o), sc); }
  void f62be4(const std::vector<std::uint32_t>& sp, int a, int b) override {
    std::string l; for (auto h : sp) l += (l.empty() ? "" : ";") + std::to_string(h);
    T("f62be4(%s,%d,%d,%d,%d)", l.c_str(), (int)sp.size(), a, 0, b);
  }
  void f23940(int a, int b) override { T("f23940(%d,%d)", a, b); }
  void f3f7b5(std::int32_t sc, std::int32_t e, std::int32_t i, std::int32_t& x, std::int32_t& y) override {
    T("f3f7b5(%d,%d,%d)", sc, e, i); x = 100 + sc * 7 + e * 3 + i; y = 50 + sc * 5 + e * 11 + i * 2;
  }
  void remove_from_away_team(Object& o) override { T("rem(%d)", id(o)); }
  void remove_from_room(Object& o) override { T("rem(%d)", id(o)); }
  void remove_from_list_a4(Object& o) override { T("rem(%d)", id(o)); }
  void remove_from_list_74(Object& o) override { T("rem74(%d)", id(o)); }
  void dispose_sprite(std::uint32_t h) override { T("f240f2(%d)", (int)h); T("free(%d)", 819); }
  [[noreturn]] void fatal(const char* m) override { std::fprintf(stderr, "fatal: %s\n", m); std::abort(); }

  // screen services
  std::span<std::uint8_t> world_bytes() override { return world; }
  std::int32_t leader_id() override { return leader; }
  std::array<std::uint8_t, 36>* screen_info(std::int32_t i) override { for (auto& p : infos) if (p.first == i) return &p.second; return nullptr; }
  void f3c405(Object& o, std::int16_t x, std::int16_t y) override { T("f3c405(%d,%d,%d,%d)", id(o), (int)x, (int)y, 0); }
  void wait_game_ticks(std::int32_t n) override { std::int32_t target = clk + n; while (clk < target) { T("%s", "pump()"); clk += 0x20; } }
  void f24d94(std::uint32_t sp) override { T("f24d94(%d)", (int)sp); }
  void f3b38c(std::int32_t a, std::int32_t b) override { T("f3b38c(%d,%d)", a, b); }
  void f3ccc4(std::int32_t a, std::int32_t b) override { T("f3ccc4(%d,%d)", a, b); }
  static std::string hex(std::span<const std::uint8_t> b) { std::string h; for (auto c : b) { char t[3]; std::snprintf(t, 3, "%02x", c); h += t; } return h; }
  void fad435(std::span<std::uint8_t> i) override { T("fad435(%s)", hex(i).c_str()); }
  void fad6d4(std::span<std::uint8_t> i) override { T("fad6d4(%s)", hex(i).c_str()); }
  void set_global_2114dc(std::int32_t v) override { g2114dc = v; }

  // small-executor services
  void f3ff40(std::int32_t v) override { T("f3ff40(%d)", v); }
  void f3ff6e(std::int32_t v) override { T("f3ff6e(%d)", v); }
  void f24b72(std::uint32_t sp, std::uint32_t slot, std::span<std::uint8_t> d) override { T("f24b72(%d,%d,%s)", (int)sp, (int)slot, hex(d.first(16)).c_str()); }
  std::array<std::uint8_t, 0x20>* trigger_find(std::int32_t i) override { T("trigger_find(%d)", i); return has_trig ? &trig : nullptr; }
  void start_conversation(std::int32_t a, std::int32_t b, std::int32_t c, std::int32_t d, std::int8_t e) override { T("conv(%d,%d,%d,%d,%d)", a, b, c, d, (int)e); }

  // general / communicate / choice services
  static std::string cs_hex(const char* p, std::size_t mx) { std::size_t n = 0; while (n < mx && p[n]) ++n; return hex(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(p), n)); }
  std::int32_t global_i32(std::uint32_t a) override { return gl[a]; }
  void f19ec1(std::int32_t v) override { T("f19ec1(%d)", v); }
  void f148f8() override { T("%s", "f148f8()"); }
  void f345ba(std::int32_t a, std::int32_t b, std::int32_t c, std::int32_t d) override { T("f345ba(%d,%d,%d,%d)", a, b, c, d); }
  void f14964() override { T("%s", "f14964()"); }
  void f23b58(std::int32_t v) override { T("f23b58(%d)", v); }
  void set_flag_21066c() override { g66c = 1; }
  void f505e4(std::int32_t v) override { T("f505e4(%d)", v); }
  void f628e0(std::int32_t v) override { T("f628e0(%d)", v); }
  void f76c9() override { T("%s", "f76c9()"); }
  void f6ed42(std::int32_t a, std::int32_t b, std::int32_t c) override { T("f6ed42(%d,%d,%d)", a, b, c); }
  void f70173() override { T("%s", "f70173()"); }
  void f5732a(std::int32_t g, std::int32_t i) override { T("f5732a(%d,%d)", g, i); }
  void f572f8(std::int32_t g, std::int32_t i) override { T("f572f8(%d,%d)", g, i); }
  void f572c9(std::int32_t g, std::int32_t i) override { T("f572c9(%d,%d)", g, i); }
  std::span<std::uint8_t> comm_globals() override { return comm; }
  void fb09df(const char* name, std::int32_t& a, std::int32_t& b) override { T("fb09df(%s)", cs_hex(name, 0x20).c_str()); auto v = take(b09_q, std::pair<std::int32_t, std::int32_t>(0, 0)); a = v.first; b = v.second; }
  void f659b0() override { T("%s", "f659b0()"); }
  std::int16_t choice_dialog(std::int32_t a, std::int32_t b, const char* t, const char* o0, const char* o1, std::int32_t c) override {
    T("dialog(%d,%d,%s,%s,%s,%d)", a, b, cs_hex(t, 100).c_str(), cs_hex(o0, 16).c_str(), cs_hex(o1, 16).c_str(), c);
    return static_cast<std::int16_t>(pick_v);
  }
  void f1be4d_after_choice() override { T("%s", "f1be4d(7)"); }


  // event-core services (Execute / Delay / queue)
  EventState ev;
  std::vector<std::uint32_t> run_q;
  struct WalkR { int r; bool set; int x, y; };
  std::vector<WalkR> walk_q;
  std::int32_t sect2 = 0, lead = 0;
  std::vector<int> l7c, l8c;
  // scripted behaviour of Execute for the queue tests: status and re-entrant actions per call
  struct Act { char kind; int a, b; ConditionContext ctx; };
  struct Script { std::uint32_t status = 0; std::vector<Act> acts; };
  std::vector<Script> exec_q;
  std::string ctxs(const ConditionContext& c) {
    char b[120]; std::snprintf(b, sizeof b, "%d,%d,%d,%d,%d,%d", (int)c.event, c.self ? id(*c.self) : -999, c.other, c.who, c.x, c.y); return b;
  }
  EventState& events() override { return ev; }
  void set_leader_id(std::int32_t i) override { lead = i; }
  void f3db6a(int on) override { T("f3db6a(%d)", on); }
  std::uint32_t run_list(const ConditionContext& c, Object& owner, int l) override { T("run(%s;%d,%d)", ctxs(c).c_str(), id(owner), l); return take(run_q, 0u); }
  void delay(ConditionContext& c, int q) override {
    if (delay_real) { delay_event(*this, c, q); return; }
    T("delay(%s;%d)", ctxs(c).c_str(), q);
    if (c.who == 0x10) std::memcpy(&c.who, &world[8], 4);
  }
  bool delay_real = false;
  bool walk_start(Object& o, std::int16_t& x, std::int16_t& y) override {
    T("walk(%d,%d,%d)", id(o), (int)x, (int)y);
    WalkR w = take(walk_q, WalkR{0, false, 0, 0});
    if (w.set) { x = static_cast<std::int16_t>(w.x); y = static_cast<std::int16_t>(w.y); }
    return w.r != 0;
  }
  void faced6(Object& o) override { T("faced6(%d)", id(o)); }
  std::vector<Object*> list_objects(std::size_t l) override { std::vector<Object*> v; for (int i : (l == 0x7c ? l7c : l8c)) v.push_back(&objs[i].o); return v; }
  void fa139a(std::int32_t sc, int f) override { T("fa139a(%d,%d)", sc, f); std::memcpy(&world[0x24], &sect2, 4); }
  void f3b13f() override { T("%s", "f3b13f()"); }
  std::uint32_t execute_event(Object* s, std::uint8_t e, std::int32_t who, std::int32_t other, std::int32_t x, std::int32_t y) override {
    ConditionContext c; c.self = s; c.event = e; c.who = who; c.other = other; c.x = x; c.y = y;
    { std::int32_t w8v; std::memcpy(&w8v, &world[8], 4); T("exec(%s;%d)", ctxs(c).c_str(), w8v); }
    Script sc = take(exec_q, Script{});
    for (Act& a : sc.acts) {
      if (a.kind == 'd') { ConditionContext cc = a.ctx; delay_event(*this, cc, a.a); }
      else process_queue(*this, a.a >= 0 ? &objs[a.a].o : nullptr, a.b);
    }
    return sc.status;
  }

  // object-setup services
  std::vector<int> r3fa_q; std::uint32_t spr_new = 0; std::string bounds = "-"; int regdis = 0;
  bool f3fa61_r(int k, std::int32_t x, std::int32_t y, std::int32_t& c4, std::int32_t* v) override { T("f3fa61(%d,%d,%d)", k, x, y); c4 = 0x55; if (v) *v = 7; return take(r3fa_q, 0) != 0; }
  std::uint32_t sprite_create(std::int16_t b) override { T("sprite_create(%d)", (int)b); return spr_new; }
  void sprite_set_bounds(std::uint32_t, std::int16_t l, std::int16_t t, std::int16_t r, std::int16_t b) override { bounds = std::to_string(l) + "," + std::to_string(t) + "," + std::to_string(r) + "," + std::to_string(b); }
  std::uint32_t region_create(std::int16_t l, std::int16_t t, std::int16_t r, std::int16_t b) override { T("region(%d,%d,%d,%d)", (int)l, (int)t, (int)r, (int)b); return 0xa00200; }
  void region_disable(std::uint32_t) override { regdis = 1; }
  void dispose_region(std::uint32_t h) override { T("f1af91(%d)", (int)h); T("free(%d)", 820); }
  void sprite_set_owner(std::uint32_t sp, Object& o) override { T("owner(%d,%d)", (int)sp, id(o)); }

  // list / object-operation services
  bool list_contains(std::size_t l, Object& o) override { T("lcontains(%zx)", l); (void)o; return take(cq, 0) != 0; }
  void list_remove(std::size_t l, Object&) override { T("lremove(%zx)", l); }
  void list_push_front(std::size_t l, Object&) override { T("lpush(%zx)", l); }
  void list_append(std::size_t l, Object&) override { T("lappend(%zx)", l); }
  void f3986f(std::int32_t i) override { T("f3986f(%d)", i); }
  void f39be9(std::int32_t i) override { T("f39be9(%d)", i); }
  void queue_event(Object& o, int e) override { T("queue(%d,%d)", id(o), e); }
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

int run_react(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h;
    h.screen = std::stoi(kv["screen"]); h.sector = std::stoi(kv["sector"]);
    auto rec = unsparse(kv["rec"], 0x87);
    auto objs = split(kv["objs"], ';'), phs = split(kv["ph"], ';'), after = split(kv["after"], ';'), phafter = split(kv["phafter"], ';');
    std::vector<std::vector<std::uint8_t>> before, phbefore;
    for (std::size_t k = 0; k < objs.size(); ++k) {
      TObj ob; ob.o.m = unsparse(objs[k], 0x108); before.push_back(ob.o.m);
      if (phs[k] != "-") { auto b = unsparse(phs[k].substr(1), 16); std::array<std::uint8_t, 0x28> a{}; std::copy(b.begin(), b.end(), a.begin()); ob.o.phaser = a; }
      { std::uint32_t hd; std::memcpy(&hd, &ob.o.m[0xe8], 4); if (hd) h.spr[hd] = static_cast<int>(h.objs.size()); }
      h.objs.push_back(std::move(ob));
    }
    if (kv["away"] != "-") for (auto& s : split(kv["away"], ',')) h.away.push_back(std::stoi(s));
    if (kv["room"] != "-") for (auto& s : split(kv["room"], ',')) h.room.push_back(std::stoi(s));
    if (kv["rand"] != "-") for (auto& s : split(kv["rand"], ',')) h.rand_q.push_back(static_cast<std::uint32_t>(std::stoul(s)));
    for (auto& s : split(kv["r275"], ',')) if (!s.empty()) h.r275_q.push_back(std::stoi(s));
    for (auto& s : split(kv["p9"], ',')) if (!s.empty()) h.p9_q.push_back(static_cast<std::uint8_t>(std::stoi(s)));
    for (auto& s : split(kv["ad7"], ',')) if (!s.empty()) h.ad7_q.push_back(std::stoi(s));
    for (auto& s : split(kv["a7"], ',')) if (!s.empty()) { auto f = split(s, ':'); h.a7_q.push_back({static_cast<std::uint32_t>(std::stoul(f[0])), std::stoi(f[1])}); }
    ConditionContext ctx{&h.objs[std::stoi(kv["self"])].o, -1, std::stoi(kv["who"])};
    std::uint32_t r = execute_react(h, ctx, rec);
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && (h.trace.empty() ? "|" : h.trace) == kv["trace"];
    for (std::size_t k = 0; k < objs.size() && ok; ++k) {
      std::string d;
      for (std::size_t i = 0; i < 0x108; ++i) if (h.objs[k].o.m[i] != before[k][i]) { char b[16]; std::snprintf(b, sizeof b, "%zx:%02x", i, h.objs[k].o.m[i]); d += (d.empty() ? "" : ","); d += b; }
      if (d.empty()) d = "-";
      std::string pd = "-";
      if (h.objs[k].o.phaser) {
        pd.clear();
        for (std::size_t i = 0; i < 16; ++i) if ((*h.objs[k].o.phaser)[i]) { char b[16]; std::snprintf(b, sizeof b, "%zx:%02x", i, (*h.objs[k].o.phaser)[i]); pd += (pd.empty() ? "" : ","); pd += b; }
        if (pd.empty()) pd = "-";
      }
      if (d != after[k] || pd != phafter[k]) { ok = false; if (bad < 10) std::printf("  object %zu diff: got %s / %s want %s / %s\n", k, d.c_str(), pd.c_str(), after[k].c_str(), phafter[k].c_str()); }
    }
    ++n;
    if (!ok) { if (bad < 10) std::printf("REACT MISMATCH case %d: ret=%x want %s\n  got  %s\n  want %s\n", n, r, kv["ret"].c_str(), h.trace.c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("react vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0;
}

int run_command(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h; h.w8 = std::stoi(kv["w8"]);
    for (int i : {1, 3, 0x20}) { TObj ob; put32(ob.o.m, obj::kId, i); h.objs.push_back(std::move(ob)); }
    auto rec = unsparse(kv["rec"], 0x87);
    ConditionContext ctx{&h.objs[0].o, -1, std::stoi(kv["who"])};
    std::uint32_t r = execute_command(h, ctx, rec);
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && (h.trace.empty() ? "|" : h.trace) == kv["trace"];
    ++n;
    if (!ok) { if (bad < 10) std::printf("COMMAND MISMATCH case %d: ret=%x want %s\n  got  %s\n  want %s\n", n, r, kv["ret"].c_str(), h.trace.c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("command vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0;
}

std::string sparse_of(std::span<const std::uint8_t> b) {
  std::string d;
  for (std::size_t i = 0; i < b.size(); ++i) if (b[i]) { char t[32]; std::snprintf(t, sizeof t, "%zx:%02x", i, b[i]); d += (d.empty() ? "" : ","); d += t; }
  return d.empty() ? "-" : d;
}

int run_screen(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h; h.clk = std::stoi(kv["clk"]); h.g2114dc = std::stoi(kv["g"]); h.leader = std::stoi(kv["leader"]);
    auto w = unsparse(kv["w"], 0x30); std::copy(w.begin(), w.end(), h.world.begin());
    for (auto& s : split(kv["objs"], ';')) { TObj ob; ob.o.m = unsparse(s, 0x108); h.objs.push_back(std::move(ob)); }
    if (kv["away"] != "-") for (auto& s : split(kv["away"], ',')) h.away.push_back(std::stoi(s));
    if (kv["infos"] != "-") for (auto& s : split(kv["infos"], ';')) {
      auto f = split(s, ':'); std::array<std::uint8_t, 36> a; auto b = unhex(f[1]); std::copy(b.begin(), b.end(), a.begin());
      h.infos.push_back({std::stoi(f[0]), a});
    }
    auto rec = unsparse(kv["rec"], 0x90);
    ConditionContext ctx{&h.objs[0].o, -1, 1};
    std::uint32_t r = execute_screen(h, ctx, rec);
    std::string ia;
    for (auto& p : h.infos) { ia += (ia.empty() ? "" : ";") + std::to_string(p.first) + ":" + Host::hex(p.second); }
    if (ia.empty()) ia = "-";
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && (h.trace.empty() ? "|" : h.trace) == kv["trace"] &&
              sparse_of(std::span<const std::uint8_t>(h.world.data(), 0x30)) == kv["wafter"] && sparse_of(rec) == kv["recafter"] &&
              ia == kv["infosafter"] && std::to_string(h.g2114dc) == kv["g2"];
    ++n;
    if (!ok) { if (bad < 10) std::printf("SCREEN MISMATCH case %d: ret=%x want %s\n  got  %s\n  want %s\n  w %s / %s\n", n, r, kv["ret"].c_str(), h.trace.c_str(), kv["trace"].c_str(), sparse_of(std::span<const std::uint8_t>(h.world.data(), 0x30)).c_str(), kv["wafter"].c_str()); ++bad; }
  }
  std::printf("screen vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0;
}

int run_small(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h; h.has_trig = kv["trig"] == "1";
    auto t = unsparse(kv["t"], 0x20); std::copy(t.begin(), t.end(), h.trig.begin());
    auto w = unsparse(kv["w"], 0x40); std::copy(w.begin(), w.end(), h.world.begin());
    TObj ob; ob.o.m = unsparse(kv["obj"], 0x108); h.objs.push_back(std::move(ob));
    auto rec = unsparse(kv["rec"], 0x90);
    ConditionContext ctx{&h.objs[0].o, -1, 1};
    const std::string k = kv["kind"];
    std::uint32_t r = k == "beam" ? execute_beam_down(h, ctx, rec) : k == "planet" ? execute_planet(h, ctx, rec) : k == "enc" ? execute_encounter(h, ctx, rec)
                    : k == "trig" ? execute_trigger(h, ctx, rec) : k == "conv" ? execute_conversation(h, ctx, rec) : execute_path(h, ctx, rec);
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && (h.trace.empty() ? "|" : h.trace) == kv["trace"] &&
              sparse_of(std::span<const std::uint8_t>(h.world.data(), 0x40)) == kv["wafter"] && sparse_of(rec) == kv["recafter"] &&
              sparse_of(h.trig) == kv["tafter"];
    ++n;
    if (!ok) { if (bad < 10) std::printf("SMALL MISMATCH case %d (%s): ret=%x want %s\n  got  %s\n  want %s\n", n, k.c_str(), r, kv["ret"].c_str(), h.trace.c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("small vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0;
}

int run_misc(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h;
    h.gl[0x18955b] = std::stoi(kv["g18"]); h.gl[0x105340] = std::stoi(kv["g340"]); h.gl[0x105344] = std::stoi(kv["g344"]); h.gl[0x2107d8] = std::stoi(kv["g7d8"]);
    auto w = unsparse(kv["w"], 0x40); std::copy(w.begin(), w.end(), h.world.begin());
    auto cg = unhex(kv["cg"]); std::copy(cg.begin(), cg.end(), h.comm.begin());
    for (auto& s : split(kv["objs"], ';')) { TObj ob; ob.o.m = unsparse(s, 0x108); h.objs.push_back(std::move(ob)); }
    for (auto& s : split(kv["b09"], ',')) { auto f = split(s, ':'); h.b09_q.push_back({std::stoi(f[0]), std::stoi(f[1])}); }
    h.pick_v = std::stoi(kv["pick"]);
    std::vector<std::uint32_t> runret; for (auto& s : split(kv["runret"], ',')) runret.push_back(static_cast<std::uint32_t>(std::stoul(s)));
    auto rec = unsparse(kv["rec"], 0xa8);
    ConditionContext ctx{&h.objs[0].o, -1, 1};
    const std::string k = kv["kind"];
    std::uint32_t r;
    if (k == "gen") r = execute_general(h, ctx, rec);
    else if (k == "comm") r = execute_communicate(h, ctx, rec);
    else {
      afu::Result res; res.image = afu::RecordImage(0xa8, 0); std::copy(rec.begin(), rec.end(), res.image.begin());
      if (kv["la"] == "1") res.choice_a.emplace_back();
      if (kv["lb"] == "1") res.choice_b.emplace_back();
      r = execute_choice(h, ctx, res, [&](std::vector<afu::Result>& l) {
        h.T("run(%s)", &l == &res.choice_a ? "a" : "b");
        std::uint32_t v = runret.empty() ? 0 : runret.front(); if (!runret.empty()) runret.erase(runret.begin()); return v; });
      std::copy(res.image.begin(), res.image.end(), rec.begin());
    }
    char cgs[32]; std::string cga; for (auto c : h.comm) { std::snprintf(cgs, sizeof cgs, "%02x", c); cga += cgs; }
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && (h.trace.empty() ? "|" : h.trace) == kv["trace"] && sparse_of(rec) == kv["recafter"] &&
              cga == kv["cgafter"] && std::to_string(h.g66c) == kv["g66c"];
    ++n;
    if (!ok) { if (bad < 10) std::printf("MISC MISMATCH case %d (%s): ret=%x want %s\n  got  %s\n  want %s\n", n, k.c_str(), r, kv["ret"].c_str(), h.trace.c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("misc vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0;
}

int run_objops(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h; h.screen = std::stoi(kv["screen"]);
    for (auto& s : split(kv["ad7"], ',')) h.ad7_q.push_back(std::stoi(s));
    for (auto& s : split(kv["cq"], ',')) h.cq.push_back(std::stoi(s));
    TObj ob; ob.o.m = unsparse(kv["obj"], 0x108); auto before = ob.o.m; h.objs.push_back(std::move(ob));
    Object& o = h.objs[0].o; const std::string k = kv["kind"];
    if (k == "get") object_get_impl(h, o); else if (k == "drop") object_drop_impl(h, o); else if (k == "act") object_activate_impl(h, o);
    else if (k == "deact") object_deactivate_impl(h, o); else if (k == "f56c2") object_f56c2_impl(h, o); else if (k == "f570c") object_f570c_impl(h, o);
    else object_f57ad_impl(h, o);
    std::string d;
    for (std::size_t i = 0; i < 0x108; ++i) if (o.m[i] != before[i]) { char b[16]; std::snprintf(b, sizeof b, "%zx:%02x", i, o.m[i]); d += (d.empty() ? "" : ","); d += b; }
    if (d.empty()) d = "-";
    bool ok = d == kv["after"] && (h.trace.empty() ? "|" : h.trace) == kv["trace"];
    ++n;
    if (!ok) { if (bad < 10) std::printf("OBJOPS MISMATCH case %d (%s): got %s / %s\n  want %s / %s\n", n, k.c_str(), d.c_str(), h.trace.c_str(), kv["after"].c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("object-operation vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0;
}
}  // namespace

int run_execute(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h;
    h.world = unsparse(kv["world"], 0xb0);
    auto objs = split(kv["objs"], ';'), phs = split(kv["ph"], ';'), after = split(kv["after"], ';'), phafter = split(kv["phafter"], ';'), lists = split(kv["lists"], ';');
    std::vector<std::vector<std::uint8_t>> before;
    for (std::size_t k = 0; k < objs.size(); ++k) {
      TObj ob; ob.o.m = unsparse(objs[k], 0x108); before.push_back(ob.o.m);
      if (phs[k] != "-") { auto b = unsparse(phs[k].substr(1), 0x28); std::array<std::uint8_t, 0x28> a{}; std::copy(b.begin(), b.end(), a.begin()); ob.o.phaser = a; }
      for (int j = 0; j < 7; ++j) if (lists[k][j] == '1') (j < 4 ? ob.o.lists[j] : ob.o.phaser_lists[j - 4]).push_back(Entry{});
      h.objs.push_back(std::move(ob));
    }
    if (kv["l7c"] != "-") for (auto& s : split(kv["l7c"], ',')) h.l7c.push_back(std::stoi(s));
    if (kv["l8c"] != "-") for (auto& s : split(kv["l8c"], ',')) h.l8c.push_back(std::stoi(s));
    for (auto& s : split(kv["runret"], ',')) if (!s.empty()) h.run_q.push_back(static_cast<std::uint32_t>(std::stoul(s, nullptr, 16)));
    for (auto& s : split(kv["walk"], ',')) if (!s.empty()) { auto f = split(s, ':'); bool set = f[1] != "None"; h.walk_q.push_back({std::stoi(f[0]), set, set ? std::stoi(f[1]) : 0, set ? std::stoi(f[2]) : 0}); }
    h.sect2 = std::stoi(kv["sect2"]); h.lead = 77; h.ev.executing = kv["depth"] == "1";
    int selfk = std::stoi(kv["self"]);
    std::uint32_t r = execute_event_impl(h, selfk >= 0 ? &h.objs[selfk].o : nullptr, static_cast<std::uint8_t>(std::stoi(kv["event"])), std::stoi(kv["who"]),
                                         std::stoi(kv["other"]), std::stoi(kv["x"]), std::stoi(kv["y"]));
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && (h.trace.empty() ? "|" : h.trace) == kv["trace"] && h.lead == std::stoi(kv["lead"]) &&
              (h.ev.executing ? 1 : 0) == std::stoi(kv["depth2"]) && (h.ev.current ? Host::id(*h.ev.current) : 0) == std::stoi(kv["cur"]);
    for (std::size_t k = 0; k < objs.size() && ok; ++k) {
      std::string d;
      for (std::size_t i = 0; i < 0x108; ++i) if (h.objs[k].o.m[i] != before[k][i]) { char b[16]; std::snprintf(b, sizeof b, "%zx:%02x", i, h.objs[k].o.m[i]); d += (d.empty() ? "" : ","); d += b; }
      if (d.empty()) d = "-";
      std::string pd = "-";
      if (h.objs[k].o.phaser) {
        pd.clear();
        for (std::size_t i = 0; i < 0x28; ++i) if ((*h.objs[k].o.phaser)[i]) { char b[16]; std::snprintf(b, sizeof b, "%zx:%02x", i, (*h.objs[k].o.phaser)[i]); pd += (pd.empty() ? "" : ","); pd += b; }
        pd = "p" + (pd.empty() ? std::string("-") : pd);
      }
      if (d != after[k] || pd != phafter[k]) { ok = false; if (bad < 10) std::printf("  object %zu diff: got %s / %s want %s / %s\n", k, d.c_str(), pd.c_str(), after[k].c_str(), phafter[k].c_str()); }
    }
    ++n;
    if (!ok) { if (bad < 10) std::printf("EXECUTE MISMATCH case %d: ret=%x want %s\n  got  %s\n  want %s\n", n, r, kv["ret"].c_str(), h.trace.c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("execute: %d cases, %d mismatches\n", n, bad);
  return bad;
}

int run_queue(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h;
    h.delay_real = true;
    for (auto& o : split(kv["objs"], ';')) { TObj ob; ob.o.m = unsparse(o, 0x108); h.objs.push_back(std::move(ob)); }
    put32(h.world, 8, std::stoi(kv["w8"]));
    auto parse_ctx = [&](const std::vector<std::string>& f, std::size_t at) {
      ConditionContext c; c.event = static_cast<std::uint8_t>(std::stoi(f[at])); int k = std::stoi(f[at + 1]); c.self = k >= 0 ? &h.objs[k].o : nullptr;
      c.other = std::stoi(f[at + 2]); c.who = std::stoi(f[at + 3]); c.x = std::stoi(f[at + 4]); c.y = std::stoi(f[at + 5]); return c;
    };
    if (kv["script"] != "-") for (auto& sc : split(kv["script"], ';')) {
      auto parts = split(sc, '~');
      Host::Script script; script.status = static_cast<std::uint32_t>(std::stoul(parts[0], nullptr, 16));
      if (parts.size() > 1 && !parts[1].empty()) for (auto& a : split(parts[1], '+')) {
        auto f = split(a, ':');
        if (f[0] == "d") script.acts.push_back({'d', std::stoi(f[1]), 0, parse_ctx(f, 2)});
        else script.acts.push_back({'p', std::stoi(f[1]), std::stoi(f[2]), {}});
      }
      h.exec_q.push_back(std::move(script));
    }
    if (kv["setup"] != "-") for (auto& st : split(kv["setup"], ';')) { auto f = split(st, ':'); ConditionContext c = parse_ctx(f, 0); delay_event(h, c, std::stoi(f[6])); }
    auto op = split(kv["op"], ':');
    process_queue(h, &h.objs[std::stoi(op[0])].o, std::stoi(op[1]));
    auto dump = [&](std::list<QueuedEvent>& q) { std::string d; for (auto& e : q) d += (d.empty() ? "" : "/") + h.ctxs(e.ctx); return d.empty() ? std::string("-") : d; };
    std::int32_t w8; std::memcpy(&w8, &h.world[8], 4);
    std::string q0 = dump(h.ev.queue0), q1 = dump(h.ev.queue1);
    bool ok = q0 == kv["q0"] && q1 == kv["q1"] && w8 == std::stoi(kv["w8after"]) && (h.trace.empty() ? "|" : h.trace) == kv["trace"];
    ++n;
    if (!ok) { if (bad < 10) std::printf("QUEUE MISMATCH case %d\n  got  q0=%s q1=%s %s\n  want q0=%s q1=%s %s\n", n, q0.c_str(), q1.c_str(), h.trace.c_str(), kv["q0"].c_str(), kv["q1"].c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("event queue: %d cases, %d mismatches\n", n, bad);
  return bad;
}

int run_setup(const std::string& path) {
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line; int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    auto kv = fields(line);
    Host h;
    h.world = unsparse(kv["world"], 0xb0);
    { TObj ob; ob.o.m = unsparse(kv["obj"], 0x108); h.objs.push_back(std::move(ob)); }
    if (kv["team"] != "-") for (auto& t : split(kv["team"], ',')) {
      auto f = split(t, ':'); TObj ob; put32(ob.o.m, 0, std::stoi(f[0])); put32(ob.o.m, 0xc4, std::stoi(f[1]));
      h.l7c.push_back(static_cast<int>(h.objs.size())); h.objs.push_back(std::move(ob));
    }
    for (auto& c : split(kv["cq"], ',')) if (!c.empty()) h.cq.push_back(std::stoi(c));
    h.r3fa_q.push_back(std::stoi(kv["r3fa"])); h.spr_new = static_cast<std::uint32_t>(std::stoul(kv["spr"]));
    auto before = h.objs[0].o.m;
    object_setup_impl(h, h.objs[0].o);
    std::string d;
    for (std::size_t i = 0; i < 0x108; ++i) if (h.objs[0].o.m[i] != before[i]) { char b[16]; std::snprintf(b, sizeof b, "%zx:%02x", i, h.objs[0].o.m[i]); d += (d.empty() ? "" : ","); d += b; }
    if (d.empty()) d = "-";
    bool ok = d == kv["after"] && h.bounds == kv["bounds"] && h.regdis == std::stoi(kv["regdis"]) && (h.trace.empty() ? "|" : h.trace) == kv["trace"];
    ++n;
    if (!ok) { if (bad < 10) std::printf("SETUP MISMATCH case %d\n  got  %s %s %s\n  want %s %s %s\n", n, d.c_str(), h.bounds.c_str(), h.trace.c_str(), kv["after"].c_str(), kv["bounds"].c_str(), kv["trace"].c_str()); ++bad; }
  }
  std::printf("object setup: %d cases, %d mismatches\n", n, bad);
  return bad;
}

int main(int argc, char** argv) {
  std::string dir = argc > 1 ? argv[1] : "tests/vectors";
  int bad = run_condition(dir + "/condition.txt");
  bad += run_alter(dir + "/alter.txt");
  bad += run_react(dir + "/react.txt");
  bad += run_command(dir + "/command.txt");
  bad += run_screen(dir + "/screen.txt");
  bad += run_small(dir + "/small.txt");
  bad += run_misc(dir + "/misc.txt");
  bad += run_objops(dir + "/objops.txt");
  bad += run_execute(dir + "/execute.txt");
  bad += run_queue(dir + "/queue.txt");
  bad += run_setup(dir + "/setup.txt");
  return bad ? 1 : 0;
}
