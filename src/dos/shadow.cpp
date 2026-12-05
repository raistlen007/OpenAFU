// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/dos/shadow.h"

#include <cstdio>
#include <unordered_map>

namespace afu::dos {

namespace {

using machine::Cpu;
using machine::Memory;

// The game's memory directly (replace mode).
class RealGuest : public Guest {
 public:
  explicit RealGuest(Memory& m) : m_(m) {}
  uint8_t r8(uint32_t a) override { return m_.read8(a); }
  void w8(uint32_t a, uint8_t v) override { m_.write8(a, v); }

 private:
  Memory& m_;
};

// Memory as it was at the call (shadow mode): pages the original changed are read from their
// saved copies; writes go to a scratch area.
class ScratchGuest : public Guest {
 public:
  ScratchGuest(Memory& m, const Memory::Journal& before) : m_(m), before_(before) {}
  uint8_t r8(uint32_t a) override {
    if (auto w = writes.find(a); w != writes.end()) return w->second;
    return original(a);
  }
  void w8(uint32_t a, uint8_t v) override { writes[a] = v; }
  uint8_t original(uint32_t a) const {
    if (auto p = before_.find(a >> Memory::kPageBits); p != before_.end()) return p->second[a & (Memory::kPageSize - 1)];
    return m_.read8(a);
  }
  std::unordered_map<uint32_t, uint8_t> writes;

 private:
  Memory& m_;
  const Memory::Journal& before_;
};

const char* mode_name(Shadow::Mode m) {
  return m == Shadow::Mode::Replace ? "replace" : m == Shadow::Mode::Shadow ? "shadow" : "off";
}

}  // namespace

void Shadow::add(uint32_t original, std::string name, Signature sig, NativeFn fn, Mode mode) {
  Entry& e = entries_[original];
  e.name = std::move(name);
  e.sig = sig;
  e.fn = std::move(fn);
  e.mode = mode;
  if (mode == Mode::Off) return;
  m_.cpu().add_probe(original + DosMachine::kProgramShift, [this, original](Cpu&) { on_entry(original); });
}

void Shadow::on_entry(uint32_t original) {
  Entry& e = entries_[original];
  Cpu& c = m_.cpu();
  ++e.stats.calls;
  if (e.mode == Mode::Replace) {
    // On a scratch area first; the writes reach the game only if the native code finished.
    static const Memory::Journal none;
    ScratchGuest g(m_.memory(), none);
    NativeCall call{g, c.r[machine::ESP], c.r[machine::EAX], c.r[machine::EDX], c.r[machine::EBX], c.r[machine::ECX],
                    DosMachine::kProgramShift};
    uint64_t result = 0;
    try {
      result = e.fn(call);
    } catch (const NotHandled&) {
      ++e.stats.not_handled;  // the original runs this time
      return;
    } catch (const machine::PageFault&) {
      ++e.stats.not_handled;
      return;
    }
    try {  // every write must land in the game's memory, or the original runs instead
      for (const auto& [a, v] : g.writes) (void)m_.memory().read8(a);
    } catch (const machine::PageFault&) {
      ++e.stats.not_handled;
      return;
    }
    for (const auto& [a, v] : g.writes) m_.memory().write8(a, v);
    if (e.sig.returns != Signature::Returns::Nothing) c.r[machine::EAX] = uint32_t(result);
    if (e.sig.returns == Signature::Returns::EdxEax) c.r[machine::EDX] = uint32_t(result >> 32);
    c.eip = c.pop32();  // back to the caller
    if (e.sig.callee_pops) c.r[machine::ESP] += 4 * uint32_t(e.sig.stack_args);
    ++e.stats.replaced;
    return;
  }
  if (active_) {  // inside another call being compared: compared only on its own
    ++e.stats.nested;
    return;
  }
  active_ = true;
  active_fn_ = original;
  entry_esp_ = c.r[machine::ESP];
  entry_regs_[0] = c.r[machine::EAX];
  entry_regs_[1] = c.r[machine::EDX];
  entry_regs_[2] = c.r[machine::EBX];
  entry_regs_[3] = c.r[machine::ECX];
  entry_outside_ = m_.outside_events();
  entry_ms_ = m_.game_time_ms();
  journal_.clear();
  m_.memory().start_journal(&journal_);
  const uint32_t ret = m_.memory().read32(entry_esp_);
  const uint32_t after = entry_esp_ + 4 + (e.sig.callee_pops ? 4 * uint32_t(e.sig.stack_args) : 0);
  c.watch_return(ret, after, [this, original](Cpu&) { on_return(original); });
}

void Shadow::on_return(uint32_t original) {
  Memory& mem = m_.memory();
  mem.stop_journal();
  active_ = false;
  Entry& e = entries_[original];
  if (m_.outside_events() != entry_outside_) {
    ++e.stats.outside;
    return;
  }
  ScratchGuest g(mem, journal_);
  NativeCall call{g, entry_esp_, entry_regs_[0], entry_regs_[1], entry_regs_[2], entry_regs_[3], DosMachine::kProgramShift};
  uint64_t result = 0;
  try {
    result = e.fn(call);
  } catch (const NotHandled&) {
    ++e.stats.not_handled;
    return;
  } catch (const machine::PageFault&) {
    ++e.stats.different;  // the native code read memory that is not there
    return;
  }
  // Not compared: the function's own stack frame (below the return address) and its argument slots,
  // which belong to it during the call.
  const uint32_t frame_low = entry_esp_ >= 0x10000 ? entry_esp_ - 0x10000 : 0;
  const uint32_t frame_high = entry_esp_ + 4 + 4 * uint32_t(e.sig.stack_args);
  std::map<uint32_t, uint8_t> changed;
  for (const auto& [page, before] : journal_) {
    const uint32_t base = page << Memory::kPageBits;
    for (uint32_t k = 0; k < Memory::kPageSize; ++k) {
      const uint32_t a = base + k;
      if (a >= frame_low && a < frame_high) continue;
      const uint8_t now = mem.read8(a);
      if (now != before[k]) changed[a] = now;
    }
  }
  std::vector<std::string> diffs;
  char b[160];
  const uint32_t eax = m_.cpu().r[machine::EAX], edx = m_.cpu().r[machine::EDX];
  if (e.sig.returns != Signature::Returns::Nothing && uint32_t(result) != eax) {
    std::snprintf(b, sizeof b, "returned %x, the original %x", uint32_t(result), eax);
    diffs.push_back(b);
  }
  if (e.sig.returns == Signature::Returns::EdxEax && uint32_t(result >> 32) != edx) {
    std::snprintf(b, sizeof b, "returned edx %x, the original %x", uint32_t(result >> 32), edx);
    diffs.push_back(b);
  }
  for (const auto& [a, v] : changed) {
    auto w = g.writes.find(a);
    if (w == g.writes.end()) {
      std::snprintf(b, sizeof b, "%08x: original wrote %02x, native did not write", a - DosMachine::kProgramShift, v);
      diffs.push_back(b);
    } else if (w->second != v) {
      std::snprintf(b, sizeof b, "%08x: original wrote %02x, native %02x", a - DosMachine::kProgramShift, v, w->second);
      diffs.push_back(b);
    }
  }
  for (const auto& [a, v] : g.writes) {
    if (a >= frame_low && a < frame_high) continue;
    if (changed.count(a)) continue;
    uint8_t was = 0;
    try {
      was = g.original(a);
    } catch (const machine::PageFault&) {  // the native code wrote where the game has no memory
      std::snprintf(b, sizeof b, "%08x: native wrote %02x outside the game's memory", a - DosMachine::kProgramShift, v);
      diffs.push_back(b);
      continue;
    }
    if (v != was) {
      std::snprintf(b, sizeof b, "%08x: native wrote %02x, original left %02x", a - DosMachine::kProgramShift, v, was);
      diffs.push_back(b);
    }
  }
  if (diffs.empty()) {
    ++e.stats.same;
    return;
  }
  ++e.stats.different;
  if (log_ && e.logged < 5) {
    ++e.logged;
    std::string line = "native " + e.name + " differs from the original (args";
    for (int i = 0; i < 4; ++i) {
      std::snprintf(b, sizeof b, " %x", call.arg(i));
      line += b;
    }
    line += "): ";
    for (size_t i = 0; i < diffs.size() && i < 6; ++i) line += (i ? "; " : "") + diffs[i];
    if (diffs.size() > 6) line += "; ... (" + std::to_string(diffs.size()) + " differences)";
    log_(line);
  }
}

void Shadow::tick() {
  if (!active_ || m_.game_time_ms() - entry_ms_ < 2000) return;
  Entry& e = entries_[active_fn_];
  ++e.stats.abandoned;
  if (log_ && e.logged < 5) {
    ++e.logged;
    log_("native " + e.name + ": the original did not return within 2 s of game time; that call is not compared");
  }
  reset();
}

void Shadow::reset() {
  if (!active_) return;
  m_.memory().stop_journal();
  m_.cpu().clear_return_watch();
  journal_.clear();
  active_ = false;
}

std::string Shadow::report() const {
  std::string out;
  char b[256];
  for (const auto& [addr, e] : entries_) {
    const Stats& s = e.stats;
    if (!s.calls) continue;
    std::snprintf(b, sizeof b,
                  "native %s (%x, %s): %llu calls, %llu same, %llu different, %llu skipped (outside world %llu, "
                  "nested %llu, not handled %llu, abandoned %llu), %llu replaced\n",
                  e.name.c_str(), addr, mode_name(e.mode), (unsigned long long)s.calls, (unsigned long long)s.same,
                  (unsigned long long)s.different, (unsigned long long)(s.outside + s.nested + s.not_handled + s.abandoned),
                  (unsigned long long)s.outside, (unsigned long long)s.nested, (unsigned long long)s.not_handled,
                  (unsigned long long)s.abandoned, (unsigned long long)s.replaced);
    out += b;
  }
  return out;
}

const std::map<uint32_t, Shadow::Stats>& Shadow::stats() const {
  stats_view_.clear();
  for (const auto& [addr, e] : entries_) stats_view_[addr] = e.stats;
  return stats_view_;
}

}  // namespace afu::dos
