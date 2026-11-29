// SPDX-License-Identifier: GPL-3.0-or-later
// Lockstep check of the x86 core against a reference trace.
//
// The reference trace is made outside this repository by running the same game snapshot
// on an independent emulator and recording all registers before every instruction
// (format below). This program runs our core from the same snapshot and reports every
// place where the registers differ. It needs the user's own game data, so it is not part
// of the normal test run.
//
// Snapshot (AFURAW01): "AFURAW01", u32 region count, per region u32 address, u32 size, bytes;
//   then u32 eax ebx ecx edx esi edi ebp esp eip eflags cs ds es fs gs ss, u32 gdt base, limit.
// AFURAW02 (written by tests/dos_run.cpp) adds a has-data byte per region and the x87 state.
// Trace record: u32 eip eax ecx edx ebx esp ebp esi edi eflags flags
//   flags bit0: registers were set by the reference tool's host (INT/IN) -> copy them
//   flags bit1: a timer interrupt was injected before this record -> do the same here
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <vector>

#include "afu/machine/cpu.h"

using namespace afu::machine;

namespace {

std::vector<uint8_t> read_file(const char* path) {
  std::ifstream f(path, std::ios::binary);
  return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

uint32_t u32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }

// The same tiny host as the reference tool: only the VESA bank switch changes memory.
struct TestHost : Host {
  uint32_t bank = 0;
  static constexpr uint32_t kWindow = 0xa0000, kFrame = 0x4200000;
  void interrupt(Cpu& cpu, uint8_t v) override {
    if (v == 0x10 && (cpu.r[EAX] & 0xffff) == 0x4f05 && ((cpu.r[EBX] >> 8) & 0xff) == 0) {
      std::vector<uint8_t> buf(0x10000);
      cpu.mem.read(kWindow, buf.data(), buf.size());
      cpu.mem.write(kFrame + bank * 0x10000, buf.data(), buf.size());
      bank = cpu.r[EDX] & 0xffff;
      cpu.mem.read(kFrame + bank * 0x10000, buf.data(), buf.size());
      cpu.mem.write(kWindow, buf.data(), buf.size());
    }
  }
  uint32_t port_in(Cpu&, uint16_t, int) override { return 0; }
  void port_out(Cpu&, uint16_t, int, uint32_t) override {}
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr, "usage: %s snapshot.raw trace.bin timer-handler-hex [max-reports]\n", argv[0]);
    return 2;
  }
  const int max_reports = argc > 4 ? std::atoi(argv[4]) : 20;
  auto snap = read_file(argv[1]);
  auto trace = read_file(argv[2]);
  uint32_t timer = uint32_t(std::strtoul(argv[3], nullptr, 16));
  const bool v2 = snap.size() >= 12 && std::memcmp(snap.data(), "AFURAW02", 8) == 0;
  if (!v2 && (snap.size() < 12 || std::memcmp(snap.data(), "AFURAW01", 8) != 0)) { std::fprintf(stderr, "bad snapshot\n"); return 2; }

  Memory mem;
  TestHost host;
  Cpu cpu(mem, host);
  size_t p = 8;
  uint32_t regions = u32(&snap[p]); p += 4;
  for (uint32_t i = 0; i < regions; ++i) {
    uint32_t a = u32(&snap[p]), s = u32(&snap[p + 4]); p += 8;
    bool data = true;
    if (v2) data = snap[p++] != 0;
    mem.map(a, s);
    if (data) { mem.write(a, &snap[p], s); p += s; }
  }
  const uint32_t* R = reinterpret_cast<const uint32_t*>(&snap[p]);
  cpu.gdt_base = R[16]; cpu.gdt_limit = R[17];
  const int seg_order[6] = {CS, DS, ES, FS, GS, SS};
  for (int i = 0; i < 6; ++i) cpu.load_segment(seg_order[i], uint16_t(R[10 + i]));
  cpu.r[EAX] = R[0]; cpu.r[EBX] = R[1]; cpu.r[ECX] = R[2]; cpu.r[EDX] = R[3];
  cpu.r[ESI] = R[4]; cpu.r[EDI] = R[5]; cpu.r[EBP] = R[6]; cpu.r[ESP] = R[7];
  cpu.eip = R[8]; cpu.eflags = R[9];
  if (v2) {  // x87 state follows the registers
    size_t q = p + 18 * 4;
    uint16_t cw, sw, tw;
    std::memcpy(&cw, &snap[q], 2); std::memcpy(&sw, &snap[q + 2], 2); std::memcpy(&tw, &snap[q + 4], 2);
    cpu.fpu.control = cw; cpu.fpu.set_status_word(sw); cpu.fpu.set_tag_word(tw);
    for (int i = 0; i < 8; ++i) cpu.fpu.st_regs[i] = Fpu::from_ext(&snap[q + 6 + 10 * i]);
  }

  const size_t n = trace.size() / 44;
  const uint32_t* T = reinterpret_cast<const uint32_t*>(trace.data());
  const int order[8] = {EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI};
  const char* names[8] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
  const uint32_t flag_mask = CF | PF | ZF | SF | IF | DF | OF;  // AF is not used by the game
  std::map<uint32_t, int> reported;
  int reports = 0;
  uint32_t last_eip = 0;
  size_t mismatches = 0;

  for (size_t k = 0; k < n; ++k) {
    const uint32_t* t = T + k * 11;  // reference state before the next instruction
    // A repeated string instruction (REP MOVS etc.) runs to completion in one step here,
    // while the reference records every repetition: skip those records.
    while (k + 1 < n && k > 0 && t[0] == last_eip && cpu.eip != last_eip && !(t[10] & 3)) {
      ++k;
      t = T + k * 11;
    }
    // Flags the previous instruction left undefined: take the reference's values
    // (before a timer interrupt pushes them).
    const uint32_t undef = cpu.undefined_flags | AF;
    if (t[10] & 2) {
      // The handler starts with the interrupted flags minus IF, so those are t[9] | IF.
      cpu.eflags = (cpu.eflags & ~undef) | ((t[9] | IF) & undef);
      cpu.external_interrupt(timer);
    } else {
      cpu.eflags = (cpu.eflags & ~undef) | (t[9] & undef);
    }
    if (t[10] & 1) {
      for (int i = 0; i < 8; ++i) cpu.r[order[i]] = t[1 + i];
      cpu.eflags = t[9];
    }
    bool bad = cpu.eip != t[0] || ((cpu.eflags ^ t[9]) & flag_mask);
    for (int i = 0; i < 8; ++i) bad |= cpu.r[order[i]] != t[1 + i];
    if (bad) {
      ++mismatches;
      if (reported[last_eip]++ == 0 && reports < max_reports) {
        ++reports;
        std::printf("record %zu: after instruction at %08x\n  ours: eip=%08x", k, last_eip, cpu.eip);
        for (int i = 0; i < 8; ++i) std::printf(" %s=%08x", names[i], cpu.r[order[i]]);
        std::printf(" fl=%08x\n  ref:  eip=%08x", cpu.eflags, t[0]);
        for (int i = 0; i < 8; ++i) std::printf(" %s=%08x", names[i], t[1 + i]);
        std::printf(" fl=%08x\n", t[9]);
      }
      cpu.eip = t[0];
      for (int i = 0; i < 8; ++i) cpu.r[order[i]] = t[1 + i];
      cpu.eflags = t[9];
    }
    if (k + 1 == n) break;
    last_eip = cpu.eip;
    if (!cpu.step()) {
      std::printf("record %zu: core stopped: %s\n", k, cpu.fault.c_str());
      return 1;
    }
  }
  std::printf("%zu records, %zu mismatching, %d distinct places\n", n, mismatches, int(reported.size()));
  return mismatches ? 1 : 0;
}
