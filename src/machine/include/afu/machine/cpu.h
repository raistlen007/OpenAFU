// SPDX-License-Identifier: GPL-3.0-or-later
// A small x86 interpreter for running the original game code (32-bit flat protected mode,
// the way DOS/4G runs it) inside OpenAFU. It covers the 386 integer instructions and the
// x87 instructions a 1995 Watcom-compiled program uses. Everything outside the CPU
// (DOS, DPMI, video BIOS, mouse, ports) is provided by the host through the Host interface.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "afu/machine/fpu.h"
#include "afu/machine/memory.h"

namespace afu::machine {

enum Reg : int { EAX = 0, ECX, EDX, EBX, ESP, EBP, ESI, EDI };
enum Seg : int { ES = 0, CS, SS, DS, FS, GS };

// EFLAGS bits.
enum Flag : uint32_t {
  CF = 1u << 0, PF = 1u << 2, AF = 1u << 4, ZF = 1u << 6, SF = 1u << 7,
  TF = 1u << 8, IF = 1u << 9, DF = 1u << 10, OF = 1u << 11,
};

class Cpu;

// The machine around the CPU. The game reaches DOS, DPMI, BIOS and the mouse driver
// with INT instructions, and the hardware with IN/OUT; the host answers those.
class Host {
 public:
  virtual ~Host() = default;
  virtual void interrupt(Cpu& cpu, uint8_t vector) = 0;
  virtual uint32_t port_in(Cpu& cpu, uint16_t port, int bytes) = 0;
  virtual void port_out(Cpu& cpu, uint16_t port, int bytes, uint32_t value) = 0;
};

// Why run() returned.
enum class Stop { Budget, Halted, Requested, Fault };

class Cpu {
 public:
  Cpu(Memory& memory, Host& host) : mem(memory), host_(host) {}

  // Registers, in x86 encoding order (EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI).
  uint32_t r[8] = {};
  uint32_t eip = 0;
  uint32_t eflags = 0x202;
  struct Segment { uint16_t selector = 0; uint32_t base = 0; };
  Segment seg[6];
  uint32_t gdt_base = 0, gdt_limit = 0;
  Fpu fpu;
  Memory& mem;

  // Load a segment register the way the CPU does: the base comes from the GDT entry.
  void load_segment(int s, uint16_t selector);

  // Execute up to `count` instructions. Stops early on HLT, a fault or request_stop().
  Stop run(uint64_t count);
  // Execute exactly one instruction (used by tests). Returns false on a fault.
  bool step();
  void request_stop() { stop_requested_ = true; }

  // Call `fn` instead of executing the instruction at `address` (function replacement).
  // The hook must leave eip pointing at the next instruction to run (usually it emulates a RET).
  using Hook = std::function<void(Cpu&)>;
  void add_hook(uint32_t address, Hook fn);

  // Stack helpers, also for hooks and the host.
  void push32(uint32_t v) { r[ESP] -= 4; mem.write32(seg[SS].base + r[ESP], v); }
  uint32_t pop32() { uint32_t v = mem.read32(seg[SS].base + r[ESP]); r[ESP] += 4; return v; }

  // Raise an interrupt as hardware would (timer, keyboard, sound card): push EFLAGS, CS and
  // EIP, switch to the handler's code segment and turn interrupts off until IRETD.
  // Returns false when interrupts are off.
  bool external_interrupt(uint32_t handler, uint16_t code_selector = 0x08);

  // After a fault: what happened.
  std::string fault;
  uint64_t instructions = 0;
  // Flags whose value the last instruction left undefined (for comparison tests).
  uint32_t undefined_flags = 0;

 private:
  void execute();
  void execute_0f();
  void execute_fpu(uint8_t op);
  [[noreturn]] void raise(const std::string& what);

  // Decoding state for the current instruction.
  struct ModRM { int mod, reg, rm; uint32_t address; bool is_reg; int def_seg; };  // address includes the segment base
  uint8_t fetch8();
  uint16_t fetch16();
  uint32_t fetch32();
  ModRM decode_modrm();
  uint32_t seg_base(int default_seg) const { return seg[seg_override_ >= 0 ? seg_override_ : default_seg].base; }

  // Operand access by size (1, 2 or 4 bytes).
  uint32_t get_reg(int n, int size) const;
  void set_reg(int n, int size, uint32_t v);
  uint32_t read_mem(uint32_t a, int size) const;
  void write_mem(uint32_t a, int size, uint32_t v);
  uint32_t get_rm(const ModRM& m, int size) const { return m.is_reg ? get_reg(m.rm, size) : read_mem(m.address, size); }
  void set_rm(const ModRM& m, int size, uint32_t v) { if (m.is_reg) set_reg(m.rm, size, v); else write_mem(m.address, size, v); }

  // Arithmetic with flags.
  uint32_t alu(int op, uint32_t a, uint32_t b, int size);
  uint32_t shift(int op, uint32_t v, uint32_t count, int size);
  void set_szp(uint32_t result, int size);
  bool condition(int cc) const;
  void set_flag(uint32_t f, bool on) { eflags = on ? (eflags | f) : (eflags & ~f); }
  bool flag(uint32_t f) const { return (eflags & f) != 0; }

  // Far control transfers and string instructions.
  void far_jump(uint16_t selector, uint32_t offset) { load_segment(CS, selector); eip = offset; }
  void string_op(uint8_t op);
  void push(uint32_t v, int size);
  uint32_t pop(int size);

  Host& host_;
  int op_size_ = 4, addr_size_ = 4, seg_override_ = -1, rep_ = 0;
  uint32_t start_eip_ = 0;
  bool halted_ = false, stop_requested_ = false;
  std::unordered_map<uint32_t, Hook> hooks_;
  std::vector<uint8_t> hook_pages_;  // one byte per 4 KB page: any hook on this page?
};

}  // namespace afu::machine
