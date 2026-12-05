// SPDX-License-Identifier: GPL-3.0-or-later
// The script layer's native ports (src/game/script) connected to the running game: each one reads
// the game's own structures in guest memory, runs the port, and writes back what the port changed.
// Anything the port cannot do without running other original code (loading an object from disk,
// sending a character walking, playing a sound, the debug screen) is left to the original
// (NotHandled), so these natives never guess.
#include <cstdint>
#include <array>
#include <map>
#include <span>
#include <string>
#include <memory>
#include <vector>

#include "afu/dos/natives_script.h"
#include "afu/script/condition.h"
#include "afu/script/results.h"

namespace afu::dos {

namespace {

// Program addresses (English 1.01a).
constexpr uint32_t kObjectList = 0x2115b0;  // list of loaded objects (node: +0 object, +8 next)
constexpr uint32_t kWorld = 0x2115b8;       // pointer to the world structure
constexpr uint32_t kMonoEnabled = 0x1896ac; // MonoPrint writes to the debug screen when non-zero
constexpr uint32_t kRandState = 0x1687f4;   // Watcom rand() state
constexpr uint32_t kTriggerList = 0x2115a4; // list of triggers (node: +0 trigger, +8 next)

// Original objects as the port's Object copies, written back after the port has run.
class GuestObjects {
 public:
  explicit GuestObjects(NativeCall& c) : c_(c) {}

  script::Object* view(uint32_t addr) {
    if (!addr) return nullptr;
    auto it = by_addr_.find(addr);
    if (it != by_addr_.end()) return it->second.obj.get();
    Copy cp;
    cp.obj = std::make_unique<script::Object>();
    for (uint32_t k = 0; k < 0x108; ++k) cp.obj->m[k] = c_.mem.r8(addr + k);
    cp.before = cp.obj->m;
    if (const uint32_t p = c_.mem.r32(addr + 0x44)) {
      std::array<uint8_t, 0x28> d{};
      for (uint32_t k = 0; k < 0x28; ++k) d[k] = c_.mem.r8(p + k);
      cp.obj->phaser = d;
    }
    script::Object* o = cp.obj.get();
    addr_of_[o] = addr;
    by_addr_.emplace(addr, std::move(cp));
    return o;
  }
  uint32_t addr_of(const script::Object& o) const { return addr_of_.at(&o); }

  void write_back() {
    for (auto& [addr, cp] : by_addr_)
      for (uint32_t k = 0; k < 0x108; ++k)
        if (cp.obj->m[k] != cp.before[k]) c_.mem.w8(addr + k, cp.obj->m[k]);
  }

 private:
  struct Copy {
    std::unique_ptr<script::Object> obj;
    std::vector<uint8_t> before;
  };
  NativeCall& c_;
  std::map<uint32_t, Copy> by_addr_;
  std::map<const script::Object*, uint32_t> addr_of_;
};

// Walks a game list (node: +0 data, +8 next) and returns the first data for which f is true.
template <typename F>
uint32_t list_find(Guest& m, uint32_t node, F f) {
  for (int n = 0; node && n < 100000; ++n, node = m.r32(node + 8))
    if (f(m.r32(node))) return m.r32(node);
  return 0;
}

class GuestHost : public script::ResultHost {
 public:
  using Object = script::Object;
  GuestHost(NativeCall& c, GuestObjects& objs) : c_(c), objs_(objs) {}

  uint32_t world() { return c_.mem.r32(c_.at(kWorld)); }

  // ---- ConditionHost
  script::Object* object_find_loaded(int32_t id) override {  // 0xa9023
    return objs_.view(list_find(c_.mem, c_.mem.r32(c_.at(kObjectList)), [&](uint32_t o) { return int32_t(c_.mem.r32(o)) == id; }));
  }
  script::Object* object_find(int32_t id) override {  // 0xa908e
    if (id < 0 || id > 0x610000 || id == 0x10) return nullptr;  // "incorrect?" (MonoPrint only)
    if (script::Object* o = object_find_loaded(id)) return o;
    throw NotHandled{"ObjectFind would load the object from disk"};
  }
  script::Object* current_character() override { return objs_.view(c_.mem.r32(world() + 0x10)); }
  int32_t current_screen() override { return int32_t(c_.mem.r32(world() + 0x20)); }
  bool in_away_team(const script::Object& o) override {
    const uint32_t a = objs_.addr_of(o);
    return list_find(c_.mem, c_.mem.r32(world() + 0x7c), [&](uint32_t d) { return d == a; }) != 0;
  }
  bool is_stunned(const script::Object& o) override {
    return o.phaser && int8_t((*o.phaser)[7]) <= int8_t((*o.phaser)[9]);
  }
  std::vector<script::Object*> objects_for_position_test() override {
    // 0xa78a5(0x20) builds a list on the heap and frees it again; the heap bookkeeping is not
    // reproduced here, so the original does these.
    throw NotHandled{"position test (heap list)"};
  }
  uint32_t random(uint32_t n) override {  // Random 0x281dd over rand 0xb1b57
    const uint32_t at = c_.at(kRandState);
    const uint32_t state = c_.mem.r32(at) * 0x41c64e6du + 0x3039u;
    c_.mem.w32(at, state);
    const uint32_t v = ((((state >> 16) & 0x7fff) & 0xff) * n + 0x80) >> 8;
    if (v > n) throw NotHandled{"Random: result above n"};
    return v;
  }
  void walk_to(int32_t, int32_t, int32_t) override { throw NotHandled{"walk (ObjectDelay/ObjectExecute)"}; }
  void tricorder_sound() override { throw NotHandled{"tricorder sound"}; }
  int32_t low_memory_dword(uint32_t address) override { return int32_t(c_.mem.r32(address)); }

  // ---- ResultHost: the parts connected so far
  std::span<uint8_t> world_bytes() override {  // the world structure (0xb0 bytes are enough for every user)
    if (world_.empty()) {
      world_addr_ = world();
      world_.resize(kWorldSize);
      for (uint32_t k = 0; k < kWorldSize; ++k) world_[k] = c_.mem.r8(world_addr_ + k);
      world_before_ = world_;
    }
    return world_;
  }
  std::array<uint8_t, 0x20>* trigger_find(int32_t id) override {  // 0xa6885: list 0x2115a4, first dword = id
    const uint32_t t = list_find(c_.mem, c_.mem.r32(c_.at(kTriggerList)), [&](uint32_t d) { return int32_t(c_.mem.r32(d)) == id; });
    if (!t) return nullptr;
    auto [it, added] = triggers_.try_emplace(t);
    if (added) {
      for (uint32_t k = 0; k < 0x20; ++k) it->second.now[k] = c_.mem.r8(t + k);
      it->second.before = it->second.now;
    }
    return &it->second.now;
  }
  void fatal(const char* message) override { throw NotHandled{std::string("fatal: ") + message}; }
#include "natives_script_stubs.inc"

  // Writes back what the port changed in the world structure and the triggers.
  void write_back() {
    for (uint32_t k = 0; k < world_.size(); ++k)
      if (world_[k] != world_before_[k]) c_.mem.w8(world_addr_ + k, world_[k]);
    for (auto& [a, t] : triggers_)
      for (uint32_t k = 0; k < 0x20; ++k)
        if (t.now[k] != t.before[k]) c_.mem.w8(a + k, t.now[k]);
  }

 private:
  static constexpr uint32_t kWorldSize = 0xb0;
  struct Trigger {
    std::array<uint8_t, 0x20> now{}, before{};
  };
  NativeCall& c_;
  GuestObjects& objs_;
  uint32_t world_addr_ = 0;
  std::vector<uint8_t> world_, world_before_;
  std::map<uint32_t, Trigger> triggers_;
};

}  // namespace

// EvaluateCondition(ctx, cond) (0xa5939), port: src/game/script/condition.cpp.
// ScriptContext: +0 event (u8), +4 self, +8 other, +0xc who, +0x10 x, +0x14 y. Condition: 0xd0 bytes.
uint64_t native_evaluate_condition(NativeCall& c) {
  if (c.mem.r32(c.at(kMonoEnabled)) != 0) throw NotHandled{"debug screen on"};
  const uint32_t ctx = c.arg(0), cond = c.arg(1);
  GuestObjects objs(c);
  GuestHost host(c, objs);
  script::ConditionContext cc;
  cc.event = c.mem.r8(ctx);
  cc.self = objs.view(c.mem.r32(ctx + 4));
  cc.other = int32_t(c.mem.r32(ctx + 8));
  cc.who = int32_t(c.mem.r32(ctx + 0xc));
  cc.x = int32_t(c.mem.r32(ctx + 0x10));
  cc.y = int32_t(c.mem.r32(ctx + 0x14));
  if (!cc.self) throw NotHandled{"no self object"};
  std::vector<uint8_t> cd(0xd0), before;
  for (uint32_t k = 0; k < 0xd0; ++k) cd[k] = c.mem.r8(cond + k);
  before = cd;
  const uint32_t result = script::evaluate_condition(host, cc, cd);
  objs.write_back();
  for (uint32_t k = 0; k < 0xd0; ++k)
    if (cd[k] != before[k]) c.mem.w8(cond + k, cd[k]);
  return result;
}


namespace {
// Shared by the small result executors: ExecX(ctx, rec), record copied (0x40 bytes cover all
// fields they read), world structure and triggers written back.
template <typename F>
uint64_t run_executor(NativeCall& c, F exec) {
  if (c.mem.r32(c.at(kMonoEnabled)) != 0) throw NotHandled{"debug screen on"};
  const uint32_t ctx = c.arg(0), rec = c.arg(1);
  GuestObjects objs(c);
  GuestHost host(c, objs);
  script::ConditionContext cc;
  cc.event = c.mem.r8(ctx);
  cc.self = objs.view(c.mem.r32(ctx + 4));
  cc.other = int32_t(c.mem.r32(ctx + 8));
  cc.who = int32_t(c.mem.r32(ctx + 0xc));
  cc.x = int32_t(c.mem.r32(ctx + 0x10));
  cc.y = int32_t(c.mem.r32(ctx + 0x14));
  std::vector<uint8_t> r(0x40);
  for (uint32_t k = 0; k < r.size(); ++k) r[k] = c.mem.r8(rec + k);
  const uint32_t result = exec(host, cc, std::span<const uint8_t>(r));
  host.write_back();
  objs.write_back();
  return result;
}
}  // namespace

// ExecBeamDown (0xa49bb), ExecTrigger (0xa4a86), ExecPlanet (0xa5047), ExecEncounter (0xa50a6);
// port: src/game/script/small.cpp.
uint64_t native_exec_beam_down(NativeCall& c) { return run_executor(c, script::execute_beam_down); }
uint64_t native_exec_trigger(NativeCall& c) { return run_executor(c, script::execute_trigger); }
uint64_t native_exec_planet(NativeCall& c) { return run_executor(c, script::execute_planet); }
uint64_t native_exec_encounter(NativeCall& c) {
  if (c.mem.r32(c.at(kMonoEnabled)) != 0) throw NotHandled{"debug screen on"};
  return 0;  // "Encounter react type not implemented" (debug screen only)
}

}  // namespace afu::dos
