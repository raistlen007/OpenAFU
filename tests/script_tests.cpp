// Differential tests for the script interpreter: each vector is a synthetic scenario that was run through the
// ORIGINAL game routine in an emulator (tools/verify/cond_vectors.py); our port must give identical results.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "afu/script/condition.h"
#include "afu/script/layout.h"

using namespace afu::script;

namespace {
struct Obj { std::vector<std::uint8_t> m; bool stunned = false, away = false; std::int32_t id = 0; };

struct Host : ConditionHost {
  std::vector<Obj> objs;
  std::vector<int> list;
  int cur = 0, screen = 0;
  std::vector<std::uint32_t> rvals, rargs;
  std::string walk = "none";
  int tri = 0;
  std::span<std::uint8_t> by_id(std::int32_t id) { for (auto& o : objs) if (o.id == id) return o.m; return {}; }
  const Obj* owner(std::span<const std::uint8_t> s) { for (auto& o : objs) if (o.m.data() == s.data()) return &o; return nullptr; }
  std::span<std::uint8_t> object_find(std::int32_t id) override { return by_id(id); }
  std::span<std::uint8_t> object_find_loaded(std::int32_t id) override { return by_id(id); }
  std::span<std::uint8_t> current_character() override { return objs[cur].m; }
  std::int32_t current_screen() override { return screen; }
  bool in_away_team(std::span<const std::uint8_t> o) override { return owner(o)->away; }
  bool is_stunned(std::span<const std::uint8_t> o) override { return owner(o)->stunned; }
  std::vector<std::span<std::uint8_t>> objects_for_position_test() override { std::vector<std::span<std::uint8_t>> v; for (int i : list) v.push_back(objs[i].m); return v; }
  std::uint32_t random(std::uint32_t n) override { rargs.push_back(n); return rargs.size() <= rvals.size() ? rvals[rargs.size() - 1] : 0; }
  void walk_to(std::int32_t who, std::int32_t x, std::int32_t y) override { walk = std::to_string(who) + "," + std::to_string(x) + "," + std::to_string(y); }
  void tricorder_sound() override { tri = 1; }
};

std::vector<std::uint8_t> unhex(const std::string& s) {
  std::vector<std::uint8_t> v;
  for (std::size_t i = 0; i + 1 < s.size(); i += 2) v.push_back(static_cast<std::uint8_t>(std::stoul(s.substr(i, 2), nullptr, 16)));
  return v;
}
std::vector<std::string> split(const std::string& s, char c) {
  std::vector<std::string> v; std::string t; std::istringstream is(s);
  while (std::getline(is, t, c)) v.push_back(t);
  return v;
}
void put32(std::vector<std::uint8_t>& m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
}  // namespace

int main(int argc, char** argv) {
  std::string path = argc > 1 ? argv[1] : "tests/vectors/condition.txt";
  std::ifstream in(path);
  if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
  std::string line;
  int n = 0, bad = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::map<std::string, std::string> kv;
    for (auto& tok : split(line, ' ')) { auto e = tok.find('='); if (e != std::string::npos && tok != "=>") kv[tok.substr(0, e)] = tok.substr(e + 1); }
    Host h;
    for (auto& o : split(kv["objs"], ',')) {
      auto f = split(o, ':');
      Obj ob; ob.m.assign(0x108, 0); ob.id = std::stoi(f[0]);
      put32(ob.m, obj::kId, ob.id); ob.m[obj::kFlags] = static_cast<std::uint8_t>(std::stoi(f[1])); ob.m[obj::kState] = static_cast<std::uint8_t>(std::stoi(f[2]));
      put32(ob.m, obj::kWorldX, std::stoi(f[3])); put32(ob.m, obj::kWorldY, std::stoi(f[4]));
      put32(ob.m, obj::kUnivX, std::stoi(f[5])); put32(ob.m, obj::kUnivY, std::stoi(f[6])); put32(ob.m, obj::kUnivZ, std::stoi(f[7]));
      ob.m[obj::kScreen] = static_cast<std::uint8_t>(std::stoi(f[8]));
      std::uint16_t sk = static_cast<std::uint16_t>(std::stoi(f[9])); std::memcpy(&ob.m[obj::kSkills], &sk, 2);
      ob.stunned = f[10] == "1" && f[11] == "1"; ob.away = f[12] == "1";
      h.objs.push_back(std::move(ob));
    }
    std::string l = kv["list"]; l.pop_back();
    for (auto& s : split(l, ',')) if (!s.empty()) h.list.push_back(std::stoi(s));
    for (auto& s : split(kv["rvals"], ',')) h.rvals.push_back(static_cast<std::uint32_t>(std::stoul(s)));
    h.cur = std::stoi(kv["cur"]); h.screen = std::stoi(kv["screen"]);
    auto c = unhex(kv["cond"]);
    auto before = c;
    ConditionContext ctx{h.objs[std::stoi(kv["self"])].m, std::stoi(kv["other"]), std::stoi(kv["who"])};
    std::uint32_t r = evaluate_condition(h, ctx, c);
    std::string rargs;
    for (auto a : h.rargs) rargs += (rargs.empty() ? "" : ",") + std::to_string(a);
    rargs += ";";
    char tail[16]; std::snprintf(tail, sizeof tail, "%02x%02x%02x%02x", c[0xcc], c[0xcd], c[0xce], c[0xcf]);
    bool head_same = std::equal(c.begin(), c.begin() + 0xcc, before.begin());
    bool ok = r == std::stoul(kv["ret"], nullptr, 16) && kv["tail"] == tail && head_same &&
              ctx.self[obj::kFlags104] == std::stoul(kv["f104"], nullptr, 16) && kv["walk"] == h.walk &&
              std::stoi(kv["tri"]) == h.tri && kv["rargs"] == rargs;
    ++n;
    if (!ok) { if (bad < 10) std::printf("MISMATCH case %d: got ret=%x tail=%s walk=%s tri=%d rargs=%s | want ret=%s tail=%s walk=%s tri=%s rargs=%s\n", n, r, tail, h.walk.c_str(), h.tri, rargs.c_str(), kv["ret"].c_str(), kv["tail"].c_str(), kv["walk"].c_str(), kv["tri"].c_str(), kv["rargs"].c_str()); ++bad; }
  }
  std::printf("condition vectors: %d cases, %d mismatches\n", n, bad);
  return bad || n == 0 ? 1 : 0;
}
