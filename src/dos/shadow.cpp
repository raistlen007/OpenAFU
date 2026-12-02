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

void Shadow::add(uint32_t original, std::string name, NativeFn fn, Mode mode) {
  Entry& e = entries_[original];
  e.name = std::move(name);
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
    RealGuest g(m_.memory());
    NativeCall call{g, c.r[machine::ESP], c.r[machine::EAX], c.r[machine::EDX], c.r[machine::EBX], c.r[machine::ECX],
                    DosMachine::kProgramShift};
    try {
      const uint32_t result = e.fn(call);
      c.r[machine::EAX] = result;
      c.eip = c.pop32();  // return to the caller (cdecl: the caller removes the arguments)
      ++e.stats.replaced;
    } catch (const NotHandled&) {
      ++e.stats.not_handled;  // the original runs this time
    }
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
  journal_.clear();
  m_.memory().start_journal(&journal_);
  const uint32_t ret = m_.memory().read32(entry_esp_);
  c.watch_return(ret, entry_esp_ + 4, [this, original](Cpu&) { on_return(original); });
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
  uint32_t result = 0;
  try {
    result = e.fn(call);
  } catch (const NotHandled&) {
    ++e.stats.not_handled;
    return;
  } catch (const machine::PageFault&) {
    ++e.stats.different;  // the native code read memory that is not there
    return;
  }
  const uint32_t expected = m_.cpu().r[machine::EAX];
  // What the original changed, outside its own stack frame (below the return address).
  std::map<uint32_t, uint8_t> changed;
  const uint32_t frame_low = entry_esp_ >= 0x10000 ? entry_esp_ - 0x10000 : 0;
  for (const auto& [page, before] : journal_) {
    const uint32_t base = page << Memory::kPageBits;
    for (uint32_t k = 0; k < Memory::kPageSize; ++k) {
      const uint32_t a = base + k;
      if (a >= frame_low && a < entry_esp_) continue;
      const uint8_t now = mem.read8(a);
      if (now != before[k]) changed[a] = now;
    }
  }
  std::vector<std::string> diffs;
  char b[160];
  if (result != expected) {
    std::snprintf(b, sizeof b, "returned %x, the original %x", result, expected);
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
    if (a >= frame_low && a < entry_esp_) continue;
    if (!changed.count(a) && v != g.original(a)) {
      std::snprintf(b, sizeof b, "%08x: native wrote %02x, original left %02x", a - DosMachine::kProgramShift, v, g.original(a));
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

std::string Shadow::report() const {
  std::string out;
  char b[256];
  for (const auto& [addr, e] : entries_) {
    const Stats& s = e.stats;
    if (!s.calls) continue;
    std::snprintf(b, sizeof b,
                  "native %s (%x, %s): %llu calls, %llu same, %llu different, %llu skipped (outside world %llu, "
                  "nested %llu, not handled %llu), %llu replaced\n",
                  e.name.c_str(), addr, mode_name(e.mode), (unsigned long long)s.calls, (unsigned long long)s.same,
                  (unsigned long long)s.different, (unsigned long long)(s.outside + s.nested + s.not_handled),
                  (unsigned long long)s.outside, (unsigned long long)s.nested, (unsigned long long)s.not_handled,
                  (unsigned long long)s.replaced);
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
