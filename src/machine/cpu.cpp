// SPDX-License-Identifier: GPL-3.0-or-later
// x86 integer instructions. Reference: Intel 64 and IA-32 Architectures Software Developer's
// Manual, volume 2. Only 32-bit protected mode with a flat (or nearly flat) memory model is
// supported, which is how DOS/4G runs the game.
#include "afu/machine/cpu.h"

#include <bit>
#include <cstdio>
#include <stdexcept>

namespace afu::machine {

namespace {

struct CpuError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

constexpr uint32_t mask_of(int size) { return size == 4 ? 0xffffffffu : size == 2 ? 0xffffu : 0xffu; }
constexpr uint32_t sign_of(int size) { return size == 4 ? 0x80000000u : size == 2 ? 0x8000u : 0x80u; }

// Sign-extend a value of the given size to 32 bits.
constexpr int32_t sext(uint32_t v, int size) {
  return size == 4 ? int32_t(v) : size == 2 ? int32_t(int16_t(v)) : int32_t(int8_t(v));
}

bool even_parity(uint32_t v) { return (std::popcount(v & 0xffu) & 1) == 0; }

}  // namespace

// ---------------------------------------------------------------- run loop

void Cpu::add_hook(uint32_t address, Hook fn) {
  if (hook_pages_.empty()) hook_pages_.assign(1u << 20, 0);
  hook_pages_[address >> 12] = 1;
  hooks_[address] = std::move(fn);
}

void Cpu::add_probe(uint32_t address, Hook fn) {
  if (hook_pages_.empty()) hook_pages_.assign(1u << 20, 0);
  hook_pages_[address >> 12] = 1;
  probes_[address] = std::move(fn);
}

void Cpu::watch_return(uint32_t address, uint32_t esp_value, Hook fn) {
  if (hook_pages_.empty()) hook_pages_.assign(1u << 20, 0);
  hook_pages_[address >> 12] = 1;
  return_eip_ = address;
  return_esp_ = esp_value;
  return_hook_ = std::move(fn);
}

Stop Cpu::run(uint64_t count) {
  stop_requested_ = false;
  exit_ = false;
  uint64_t& done = batch_done_;
  done = 0;
  try {
    while (done < count) {
      if (!hook_pages_.empty() && hook_pages_[eip >> 12]) {
        if (return_hook_ && eip == return_eip_ && r[ESP] == return_esp_) {
          Hook h = std::move(return_hook_);
          return_hook_ = nullptr;
          flags_now();
          code_end_ = code_;
          h(*this);
        }
        auto it = hooks_.find(eip);
        if (it != hooks_.end()) {
          flags_now();
          code_end_ = code_;
          it->second(*this);
          ++done;
          continue;
        }
        if (auto p = probes_.find(eip); p != probes_.end()) {
          flags_now();
          code_end_ = code_;
          p->second(*this);
        }
      }
      execute();
      ++done;
      if (exit_) {
        exit_ = false;
        instructions += done;
        flags_now();
        if (halted_) { halted_ = false; return Stop::Halted; }
        return Stop::Requested;
      }
    }
  } catch (const PageFault& f) {
    instructions += done;
    lazy_ = false;  // flags of the faulting instruction are not kept
    on_fault_page(f);
    return Stop::Fault;
  } catch (const CpuError& e) {
    instructions += done;
    lazy_ = false;
    fault = e.what();
    eip = start_eip_;
    code_end_ = code_;
    return Stop::Fault;
  }
  instructions += done;
  done = 0;
  flags_now();
  return Stop::Budget;
}

void Cpu::on_fault_page(const PageFault& f) {
  char buf[96];
  std::snprintf(buf, sizeof buf, "page fault at %08x (%s) by the instruction at %04x:%08x", f.address,
                f.write ? "write" : "read", seg[CS].selector, start_eip_);
  fault = buf;
  eip = start_eip_;
  code_end_ = code_;
}

bool Cpu::step() {
  return run(1) != Stop::Fault;
}

void Cpu::raise(const std::string& what) {
  char buf[64];
  std::snprintf(buf, sizeof buf, " at eip=%08x", start_eip_);
  throw CpuError(what + buf);
}

bool Cpu::external_interrupt(uint32_t handler, uint16_t code_selector) {
  flags_now();
  if (!flag(IF)) return false;
  push32(eflags);
  push32(seg[CS].selector);
  push32(eip);
  eflags &= ~(IF | TF);  // an interrupt gate turns interrupts off until IRETD
  load_segment(CS, code_selector);
  eip = handler;
  return true;
}

void Cpu::load_segment(int s, uint16_t selector) {
  seg[s].selector = selector;
  if (s == CS) code_end_ = code_;  // the code base may change: find the fetch pointer again
  if ((selector & ~3u) == 0) { seg[s].base = 0; return; }
  uint32_t d = gdt_base + (selector & ~7u);
  seg[s].base = uint32_t(mem.read8(d + 2)) | uint32_t(mem.read8(d + 3)) << 8 |
                uint32_t(mem.read8(d + 4)) << 16 | uint32_t(mem.read8(d + 7)) << 24;
}

// ---------------------------------------------------------------- decoding helpers

uint8_t Cpu::slow_fetch8() {
  start_fetch();  // next page (or not mapped: then read8 below raises the page fault)
  if (code_ < code_end_) return fetch8();
  return mem.read8(seg[CS].base + eip++);
}

void Cpu::start_fetch() {
  code_ = code_start_ = mem.direct(seg[CS].base + eip, code_left_);
  code_end_ = code_ ? code_ + code_left_ : nullptr;
  code_start_eip_ = eip;
}

Cpu::ModRM Cpu::decode_modrm() {
  uint8_t b = fetch8();
  ModRM m{b >> 6, (b >> 3) & 7, b & 7, 0, false, DS};
  if (m.mod == 3) { m.is_reg = true; return m; }
  uint32_t a = 0;
  int def = DS;
  if (addr_size_ == 4) {
    if (m.rm == 4) {
      uint8_t sib = fetch8();
      int scale = sib >> 6, index = (sib >> 3) & 7, base = sib & 7;
      if (base == 5 && m.mod == 0) a = fetch32();
      else { a = r[base]; if (base == ESP || base == EBP) def = SS; }
      if (index != 4) a += r[index] << scale;
    } else if (m.rm == 5 && m.mod == 0) {
      a = fetch32();
      if (a == watch_address) watch_hit();  // absolute address: see Cpu::watch_address
    } else {
      a = r[m.rm];
      if (m.rm == EBP) def = SS;
    }
    if (m.mod == 1) a += uint32_t(int8_t(fetch8()));
    else if (m.mod == 2) a += fetch32();
  } else {  // 16-bit addressing (0x67 prefix); rare in 32-bit code
    static const int base_reg[8] = {EBX, EBX, EBP, EBP, ESI, EDI, EBP, EBX};
    static const int index_reg[8] = {ESI, EDI, ESI, EDI, -1, -1, -1, -1};
    if (m.mod == 0 && m.rm == 6) a = fetch16();
    else {
      a = r[base_reg[m.rm]] & 0xffff;
      if (m.rm < 4) a += r[index_reg[m.rm]] & 0xffff;
      if (m.rm == 2 || m.rm == 3 || m.rm == 6) def = SS;
    }
    if (m.mod == 1) a += uint32_t(int8_t(fetch8()));
    else if (m.mod == 2) a += fetch16();
    a &= 0xffff;
  }
  m.def_seg = def;
  m.address = seg_base(def) + a;
  return m;
}

void Cpu::push(uint32_t v, int size) {
  if (size == 4) { push32(v); return; }
  r[ESP] -= 2;
  mem.write16(seg[SS].base + r[ESP], uint16_t(v));
}

uint32_t Cpu::pop(int size) {
  if (size == 4) return pop32();
  uint32_t v = mem.read16(seg[SS].base + r[ESP]);
  r[ESP] += 2;
  return v;
}

// ---------------------------------------------------------------- flags and arithmetic

void Cpu::set_szp(uint32_t v, int size) {
  flags_now();
  v &= mask_of(size);
  set_flag(ZF, v == 0);
  set_flag(SF, (v & sign_of(size)) != 0);
  set_flag(PF, even_parity(v));
}

// ALU group: 0 ADD, 1 OR, 2 ADC, 3 SBB, 4 AND, 5 SUB, 6 XOR, 7 CMP. The flags are only
// recorded here (see materialize()).
uint32_t Cpu::alu(int op, uint32_t a, uint32_t b, int size) {
  const uint32_t m = mask_of(size);
  a &= m;
  b &= m;
  uint32_t cin = 0, res;
  switch (op) {
    case 0: res = a + b; break;
    case 2: cin = carry() ? 1 : 0; res = a + b + cin; break;
    case 3: cin = carry() ? 1 : 0; res = a - b - cin; break;
    case 5: case 7: res = a - b; break;
    case 1: res = a | b; undefined_flags |= AF; break;
    case 4: res = a & b; undefined_flags |= AF; break;
    default: res = a ^ b; undefined_flags |= AF; break;
  }
  res &= m;
  lf_op_ = uint8_t(op); lf_size_ = uint8_t(size); lf_cin_ = uint8_t(cin);
  lf_a_ = a; lf_b_ = b; lf_res_ = res;
  lazy_ = true;
  return res;
}

// INC / DEC: like ADD / SUB 1, but CF stays as it was.
uint32_t Cpu::incdec(bool dec, uint32_t v, int size) {
  const uint32_t m = mask_of(size);
  const bool cf = carry();
  v &= m;
  const uint32_t res = (dec ? v - 1 : v + 1) & m;
  lf_op_ = dec ? 9 : 8; lf_size_ = uint8_t(size); lf_cin_ = cf ? 1 : 0;
  lf_a_ = v; lf_b_ = 1; lf_res_ = res;
  lazy_ = true;
  return res;
}

bool Cpu::carry() {
  if (!lazy_) return (eflags & CF) != 0;
  switch (lf_op_) {
    case 0: case 2: return uint64_t(lf_a_) + lf_b_ + lf_cin_ > mask_of(lf_size_);
    case 3: case 5: case 7: return uint64_t(lf_a_) < uint64_t(lf_b_) + lf_cin_;
    case 8: case 9: return lf_cin_ != 0;
    default: return false;  // logical operations clear CF
  }
}

void Cpu::materialize() {
  lazy_ = false;
  const uint32_t sb = sign_of(lf_size_), a = lf_a_, b = lf_b_, res = lf_res_;
  uint32_t f = eflags & ~kArith;
  bool cf = false, of = false, af = false;
  switch (lf_op_) {
    case 0: case 2: case 8:
      cf = lf_op_ == 8 ? lf_cin_ != 0 : uint64_t(a) + b + lf_cin_ > mask_of(lf_size_);
      of = ((a ^ res) & (b ^ res) & sb) != 0;
      af = ((a ^ b ^ res) & 0x10) != 0;
      break;
    case 3: case 5: case 7: case 9:
      cf = lf_op_ == 9 ? lf_cin_ != 0 : uint64_t(a) < uint64_t(b) + lf_cin_;
      of = ((a ^ b) & (a ^ res) & sb) != 0;
      af = ((a ^ b ^ res) & 0x10) != 0;
      break;
    default: break;  // OR AND XOR: CF OF AF clear
  }
  if (cf) f |= CF;
  if (of) f |= OF;
  if (af) f |= AF;
  if (res == 0) f |= ZF;
  if (res & sb) f |= SF;
  if (even_parity(res)) f |= PF;
  eflags = f;
}

// Shift/rotate group: 0 ROL, 1 ROR, 2 RCL, 3 RCR, 4 SHL, 5 SHR, 6 SAL (=SHL), 7 SAR.
uint32_t Cpu::shift(int op, uint32_t v, uint32_t count, int size) {
  const uint32_t m = mask_of(size), sb = sign_of(size);
  const int bits = size * 8;
  v &= m;
  count &= 31;
  if (count == 0) return v;
  if (count != 1) undefined_flags |= OF;
  uint32_t res = v;
  switch (op) {
    case 0: {  // ROL
      int c = int(count % bits);
      if (c) res = ((v << c) | (v >> (bits - c))) & m;
      set_flag(CF, res & 1);
      set_flag(OF, ((res & sb) != 0) != flag(CF));
      return res;
    }
    case 1: {  // ROR
      int c = int(count % bits);
      if (c) res = ((v >> c) | (v << (bits - c))) & m;
      set_flag(CF, (res & sb) != 0);
      set_flag(OF, (((res << 1) ^ res) & sb) != 0);
      return res;
    }
    case 2: {  // RCL
      int c = size == 4 ? int(count) : int(count % (bits + 1));
      for (int i = 0; i < c; ++i) {
        bool out = (res & sb) != 0;
        res = ((res << 1) | (flag(CF) ? 1 : 0)) & m;
        set_flag(CF, out);
      }
      set_flag(OF, ((res & sb) != 0) != flag(CF));
      return res;
    }
    case 3: {  // RCR
      int c = size == 4 ? int(count) : int(count % (bits + 1));
      set_flag(OF, ((v & sb) != 0) != flag(CF));
      for (int i = 0; i < c; ++i) {
        bool out = res & 1;
        res = (res >> 1) | (flag(CF) ? sb : 0);
        set_flag(CF, out);
      }
      return res;
    }
    case 4: case 6: {  // SHL
      uint64_t wide = uint64_t(v) << count;
      res = uint32_t(wide) & m;
      set_flag(CF, count <= uint32_t(bits) ? ((wide >> bits) & 1) != 0 : false);
      set_flag(OF, ((res & sb) != 0) != flag(CF));
      break;
    }
    case 5:  // SHR
      res = count < 32 ? (v >> count) : 0;
      set_flag(CF, ((v >> (count - 1)) & 1) != 0);
      set_flag(OF, (v & sb) != 0);
      break;
    default: {  // SAR
      int32_t sv = sext(v, size);
      res = uint32_t(sv >> count) & m;
      set_flag(CF, ((sv >> (count - 1)) & 1) != 0);
      set_flag(OF, false);
      break;
    }
  }
  undefined_flags |= AF;
  set_szp(res, size);
  return res;
}

bool Cpu::condition(int cc) {
  if (lazy_) {
    // Common pairs (CMP/SUB/TEST/AND... then Jcc/SETcc) answered from the record directly.
    const uint32_t res = lf_res_, sb = sign_of(lf_size_);
    const bool sub = (lf_op_ == 5 || lf_op_ == 7) ;
    const bool logic = lf_op_ == 1 || lf_op_ == 4 || lf_op_ == 6;
    bool v;
    bool known = true;
    switch (cc >> 1) {
      case 2: v = res == 0; break;                                   // E / NE
      case 4: v = (res & sb) != 0; break;                            // S / NS
      case 1: if (sub) v = lf_a_ < lf_b_; else if (logic) v = false; else known = false; break;  // B / AE
      case 3: if (sub) v = lf_a_ <= lf_b_; else if (logic) v = res == 0; else known = false; break;  // BE / A
      case 6: if (sub) v = sext(lf_a_, lf_size_) < sext(lf_b_, lf_size_); else if (logic) v = (res & sb) != 0; else known = false; break;  // L / GE
      case 7: if (sub) v = sext(lf_a_, lf_size_) <= sext(lf_b_, lf_size_); else if (logic) v = res == 0 || (res & sb); else known = false; break;  // LE / G
      default: known = false; break;
    }
    if (known) return (cc & 1) ? !v : v;
    materialize();
  }
  bool v;
  switch (cc >> 1) {
    case 0: v = (eflags & OF) != 0; break;
    case 1: v = (eflags & CF) != 0; break;
    case 2: v = (eflags & ZF) != 0; break;
    case 3: v = (eflags & (CF | ZF)) != 0; break;
    case 4: v = (eflags & SF) != 0; break;
    case 5: v = (eflags & PF) != 0; break;
    case 6: v = ((eflags & SF) != 0) != ((eflags & OF) != 0); break;
    default: v = (eflags & ZF) || (((eflags & SF) != 0) != ((eflags & OF) != 0)); break;
  }
  return (cc & 1) ? !v : v;
}

// ---------------------------------------------------------------- string instructions

void Cpu::string_op(uint8_t op) {
  int size = (op & 1) ? op_size_ : 1;
  const bool a16 = addr_size_ == 2;
  auto index = [&](int reg) { return a16 ? (r[reg] & 0xffff) : r[reg]; };
  auto advance = [&](int reg) {
    uint32_t d = flag(DF) ? uint32_t(-size) : uint32_t(size);
    if (a16) r[reg] = (r[reg] & 0xffff0000u) | ((r[reg] + d) & 0xffff);
    else r[reg] += d;
  };
  auto count_left = [&]() { return a16 ? (r[ECX] & 0xffff) : r[ECX]; };
  auto count_dec = [&]() { if (a16) r[ECX] = (r[ECX] & 0xffff0000u) | ((r[ECX] - 1) & 0xffff); else --r[ECX]; };
  const uint32_t src_base = seg_base(DS), dst_base = seg[ES].base;
  const bool compares = (op & 0xfe) == 0xa6 || (op & 0xfe) == 0xae;

  for (;;) {
    if (rep_ && count_left() == 0) break;
    switch (op & 0xfe) {
      case 0xa4: write_mem(dst_base + index(EDI), size, read_mem(src_base + index(ESI), size)); advance(ESI); advance(EDI); break;
      case 0xa6: alu(7, read_mem(src_base + index(ESI), size), read_mem(dst_base + index(EDI), size), size); advance(ESI); advance(EDI); break;
      case 0xaa: write_mem(dst_base + index(EDI), size, get_reg(EAX, size)); advance(EDI); break;
      case 0xac: set_reg(EAX, size, read_mem(src_base + index(ESI), size)); advance(ESI); break;
      case 0xae: alu(7, get_reg(EAX, size), read_mem(dst_base + index(EDI), size), size); advance(EDI); break;
      case 0x6c: write_mem(dst_base + index(EDI), size, host_.port_in(*this, uint16_t(r[EDX]), size)); advance(EDI); break;
      case 0x6e: host_.port_out(*this, uint16_t(r[EDX]), size, read_mem(src_base + index(ESI), size)); advance(ESI); break;
    }
    if (!rep_) break;
    count_dec();
    if (compares && ((rep_ == 3 && !flag(ZF)) || (rep_ == 2 && flag(ZF)))) break;
  }
}

// ---------------------------------------------------------------- main decoder

void Cpu::execute() {
  start_eip_ = eip;
  sync_fetch();
  op_size_ = 4;
  addr_size_ = 4;
  seg_override_ = -1;
  rep_ = 0;
  undefined_flags = 0;

  uint8_t op;
  for (;;) {
    op = fetch8();
    switch (op) {
      case 0x66: op_size_ = 2; continue;
      case 0x67: addr_size_ = 2; continue;
      case 0x26: seg_override_ = ES; continue;
      case 0x2e: seg_override_ = CS; continue;
      case 0x36: seg_override_ = SS; continue;
      case 0x3e: seg_override_ = DS; continue;
      case 0x64: seg_override_ = FS; continue;
      case 0x65: seg_override_ = GS; continue;
      case 0xf0: continue;  // LOCK: nothing to do on a single CPU
      case 0xf2: rep_ = 2; continue;
      case 0xf3: rep_ = 3; continue;
    }
    break;
  }
  const int osz = op_size_;

  // 00-3F: the eight ALU operations in six forms each.
  if (op < 0x40 && (op & 7) < 6) {
    int aop = op >> 3;
    uint32_t res;
    switch (op & 7) {
      case 0: { ModRM m = decode_modrm(); res = alu(aop, get_rm(m, 1), get_reg(m.reg, 1), 1); if (aop != 7) set_rm(m, 1, res); break; }
      case 1: { ModRM m = decode_modrm(); res = alu(aop, get_rm(m, osz), get_reg(m.reg, osz), osz); if (aop != 7) set_rm(m, osz, res); break; }
      case 2: { ModRM m = decode_modrm(); res = alu(aop, get_reg(m.reg, 1), get_rm(m, 1), 1); if (aop != 7) set_reg(m.reg, 1, res); break; }
      case 3: { ModRM m = decode_modrm(); res = alu(aop, get_reg(m.reg, osz), get_rm(m, osz), osz); if (aop != 7) set_reg(m.reg, osz, res); break; }
      case 4: res = alu(aop, get_reg(EAX, 1), fetch8(), 1); if (aop != 7) set_reg(EAX, 1, res); break;
      default: { uint32_t imm = osz == 4 ? fetch32() : fetch16(); res = alu(aop, get_reg(EAX, osz), imm, osz); if (aop != 7) set_reg(EAX, osz, res); break; }
    }
    return;
  }

  switch (op) {
    case 0x06: push(seg[ES].selector, osz); return;
    case 0x07: load_segment(ES, uint16_t(pop(osz))); return;
    case 0x0e: push(seg[CS].selector, osz); return;
    case 0x16: push(seg[SS].selector, osz); return;
    case 0x17: load_segment(SS, uint16_t(pop(osz))); return;
    case 0x1e: push(seg[DS].selector, osz); return;
    case 0x1f: load_segment(DS, uint16_t(pop(osz))); return;
    case 0x0f: execute_0f(); return;

    case 0x27: case 0x2f: {  // DAA / DAS
      uint8_t al = uint8_t(r[EAX]), old_al = al;
      bool old_cf = flag(CF), cf = false;
      bool sub = op == 0x2f;
      if ((al & 0x0f) > 9 || flag(AF)) {
        al = uint8_t(sub ? al - 6 : al + 6);
        cf = old_cf || (sub ? old_al < 6 : old_al > 0xf9);
        set_flag(AF, true);
      } else set_flag(AF, false);
      if (old_al > 0x99 || old_cf) { al = uint8_t(sub ? al - 0x60 : al + 0x60); cf = true; }
      set_flag(CF, cf);
      set_reg(EAX, 1, al);
      set_szp(al, 1);
      undefined_flags |= OF;
      return;
    }
    case 0x37: case 0x3f: {  // AAA / AAS
      if ((r[EAX] & 0x0f) > 9 || flag(AF)) {
        uint16_t ax = uint16_t(r[EAX]);
        ax = op == 0x37 ? uint16_t(ax + 0x106) : uint16_t(ax - 6 - 0x100);
        r[EAX] = (r[EAX] & 0xffff0000u) | ax;
        set_flag(AF, true); set_flag(CF, true);
      } else { set_flag(AF, false); set_flag(CF, false); }
      r[EAX] &= 0xffffff0fu;
      undefined_flags |= OF | SF | ZF | PF;
      return;
    }

    case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
    case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
      set_reg(op & 7, osz, incdec(op >= 0x48, get_reg(op & 7, osz), osz));
      return;
    case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57:
      push(get_reg(op & 7, osz), osz);
      return;
    case 0x58: case 0x59: case 0x5a: case 0x5b: case 0x5c: case 0x5d: case 0x5e: case 0x5f:
      set_reg(op & 7, osz, pop(osz));
      return;
    case 0x60: {  // PUSHAD
      uint32_t sp = r[ESP];
      for (int i = 0; i < 8; ++i) push(i == ESP ? sp : r[i], osz);
      return;
    }
    case 0x61:  // POPAD
      for (int i = 7; i >= 0; --i) { uint32_t v = pop(osz); if (i != ESP) set_reg(i, osz, v); }
      return;
    case 0x68: push(osz == 4 ? fetch32() : fetch16(), osz); return;
    case 0x6a: push(uint32_t(int8_t(fetch8())), osz); return;
    case 0x69: case 0x6b: {  // IMUL r, rm, imm
      ModRM m = decode_modrm();
      int64_t a = sext(get_rm(m, osz), osz);
      int64_t b = op == 0x6b ? int8_t(fetch8()) : sext(osz == 4 ? fetch32() : fetch16(), osz);
      int64_t p = a * b;
      uint32_t res = uint32_t(p) & mask_of(osz);
      set_reg(m.reg, osz, res);
      bool overflow = p != sext(res, osz);
      set_flag(CF, overflow); set_flag(OF, overflow);
      set_szp(res, osz);
      undefined_flags |= SF | ZF | AF | PF;
      return;
    }
    case 0x6c: case 0x6d: case 0x6e: case 0x6f: string_op(op); return;

    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
    case 0x78: case 0x79: case 0x7a: case 0x7b: case 0x7c: case 0x7d: case 0x7e: case 0x7f: {
      int32_t d = int8_t(fetch8());
      if (condition(op & 15)) eip += uint32_t(d);
      return;
    }
    case 0x80: case 0x81: case 0x82: case 0x83: {
      int size = (op & 1) ? osz : 1;
      ModRM m = decode_modrm();
      uint32_t imm = op == 0x81 ? (osz == 4 ? fetch32() : fetch16()) : op == 0x83 ? uint32_t(int8_t(fetch8())) : fetch8();
      uint32_t res = alu(m.reg, get_rm(m, size), imm, size);
      if (m.reg != 7) set_rm(m, size, res);
      return;
    }
    case 0x84: case 0x85: {
      int size = (op & 1) ? osz : 1;
      ModRM m = decode_modrm();
      alu(4, get_rm(m, size), get_reg(m.reg, size), size);
      return;
    }
    case 0x86: case 0x87: {
      int size = (op & 1) ? osz : 1;
      ModRM m = decode_modrm();
      uint32_t a = get_rm(m, size), b = get_reg(m.reg, size);
      set_rm(m, size, b);
      set_reg(m.reg, size, a);
      return;
    }
    case 0x88: { ModRM m = decode_modrm(); set_rm(m, 1, get_reg(m.reg, 1)); return; }
    case 0x89: { ModRM m = decode_modrm(); set_rm(m, osz, get_reg(m.reg, osz)); return; }
    case 0x8a: { ModRM m = decode_modrm(); set_reg(m.reg, 1, get_rm(m, 1)); return; }
    case 0x8b: { ModRM m = decode_modrm(); set_reg(m.reg, osz, get_rm(m, osz)); return; }
    case 0x8c: {
      ModRM m = decode_modrm();
      uint32_t sel = seg[m.reg].selector;
      if (m.is_reg) set_reg(m.rm, osz, sel); else mem.write16(m.address, uint16_t(sel));
      return;
    }
    case 0x8d: {  // LEA: the offset only, without the segment base
      ModRM m = decode_modrm();
      if (m.is_reg) raise("LEA with register operand");
      uint32_t offset = m.address - seg_base(m.def_seg);
      if (addr_size_ == 2) offset &= 0xffff;
      set_reg(m.reg, osz, offset);
      return;
    }
    case 0x8e: { ModRM m = decode_modrm(); load_segment(m.reg, uint16_t(get_rm(m, 2))); return; }
    case 0x8f: {
      uint32_t v = pop(osz);
      ModRM m = decode_modrm();
      set_rm(m, osz, v);
      return;
    }
    case 0x90: return;
    case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97: {
      uint32_t a = get_reg(EAX, osz);
      set_reg(EAX, osz, get_reg(op & 7, osz));
      set_reg(op & 7, osz, a);
      return;
    }
    case 0x98:  // CWDE / CBW
      if (osz == 4) r[EAX] = uint32_t(int16_t(r[EAX]));
      else set_reg(EAX, 2, uint32_t(int8_t(r[EAX])));
      return;
    case 0x99:  // CDQ / CWD
      if (osz == 4) r[EDX] = (r[EAX] & 0x80000000u) ? 0xffffffffu : 0;
      else set_reg(EDX, 2, (r[EAX] & 0x8000) ? 0xffff : 0);
      return;
    case 0x9a: {  // CALL far ptr
      uint32_t off = osz == 4 ? fetch32() : fetch16();
      uint16_t sel = fetch16();
      push(seg[CS].selector, osz);
      push(eip, osz);
      far_jump(sel, off);
      return;
    }
    case 0x9b: return;  // WAIT
    case 0x9c: flags_now(); push(eflags & 0x00fcffffu, osz); return;  // PUSHFD (VM and RF read as 0)
    case 0x9d: {
      uint32_t v = pop(osz);
      flags_now();
      if (osz == 2) v = (eflags & 0xffff0000u) | v;
      eflags = (v & 0x00247fd5u) | 2;
      return;
    }
    case 0x9e: flags_now(); eflags = (eflags & ~0xd5u) | ((r[EAX] >> 8) & 0xd5) | 2; return;  // SAHF
    case 0x9f: flags_now(); set_reg(4, 1, eflags & 0xff); return;  // LAHF (byte register 4 is AH)
    case 0xa0: case 0xa1: {
      int size = (op & 1) ? osz : 1;
      uint32_t off = addr_size_ == 4 ? fetch32() : fetch16();
      if (off == watch_address) watch_hit();
      set_reg(EAX, size, read_mem(seg_base(DS) + off, size));
      return;
    }
    case 0xa2: case 0xa3: {
      int size = (op & 1) ? osz : 1;
      uint32_t off = addr_size_ == 4 ? fetch32() : fetch16();
      write_mem(seg_base(DS) + off, size, get_reg(EAX, size));
      return;
    }
    case 0xa4: case 0xa5: case 0xa6: case 0xa7: case 0xaa: case 0xab: case 0xac: case 0xad: case 0xae: case 0xaf:
      string_op(op);
      return;
    case 0xa8: alu(4, get_reg(EAX, 1), fetch8(), 1); return;
    case 0xa9: alu(4, get_reg(EAX, osz), osz == 4 ? fetch32() : fetch16(), osz); return;
    case 0xb0: case 0xb1: case 0xb2: case 0xb3: case 0xb4: case 0xb5: case 0xb6: case 0xb7:
      set_reg(op & 7, 1, fetch8());
      return;
    case 0xb8: case 0xb9: case 0xba: case 0xbb: case 0xbc: case 0xbd: case 0xbe: case 0xbf:
      set_reg(op & 7, osz, osz == 4 ? fetch32() : fetch16());
      return;
    case 0xc0: case 0xc1: case 0xd0: case 0xd1: case 0xd2: case 0xd3: {
      int size = (op & 1) ? osz : 1;
      ModRM m = decode_modrm();
      uint32_t count = op <= 0xc1 ? fetch8() : op <= 0xd1 ? 1 : (r[ECX] & 0xff);
      uint32_t v = get_rm(m, size);
      uint32_t res = shift(m.reg, v, count, size);
      if (count & 31) set_rm(m, size, res);
      return;
    }
    case 0xc2: { uint16_t n = fetch16(); eip = pop(osz); r[ESP] += n; return; }
    case 0xc3: eip = pop(osz); return;
    case 0xc4: case 0xc5: {  // LES / LDS
      ModRM m = decode_modrm();
      uint32_t off = read_mem(m.address, osz);
      uint16_t sel = mem.read16(m.address + osz);
      load_segment(op == 0xc4 ? ES : DS, sel);
      set_reg(m.reg, osz, off);
      return;
    }
    case 0xc6: { ModRM m = decode_modrm(); set_rm(m, 1, fetch8()); return; }
    case 0xc7: { ModRM m = decode_modrm(); set_rm(m, osz, osz == 4 ? fetch32() : fetch16()); return; }
    case 0xc8: {  // ENTER
      uint16_t size = fetch16();
      int level = fetch8() & 31;
      push(r[EBP], osz);
      uint32_t frame = r[ESP];
      for (int i = 1; i < level; ++i) { r[EBP] -= osz; push(read_mem(seg[SS].base + r[EBP], osz), osz); }
      if (level > 0) push(frame, osz);
      r[EBP] = frame;
      r[ESP] -= size;
      return;
    }
    case 0xc9: r[ESP] = r[EBP]; set_reg(EBP, osz, pop(osz)); return;  // LEAVE
    case 0xca: case 0xcb: {  // RETF
      uint16_t n = op == 0xca ? fetch16() : 0;
      uint32_t off = pop(osz);
      uint16_t sel = uint16_t(pop(osz));
      far_jump(sel, off);
      r[ESP] += n;
      return;
    }
    case 0xcc: flags_now(); host_.interrupt(*this, 3); return;
    case 0xcd: { uint8_t v = fetch8(); flags_now(); host_.interrupt(*this, v); return; }
    case 0xce: if (flag(OF)) host_.interrupt(*this, 4); return;
    case 0xcf: {  // IRETD
      uint32_t off = pop(osz);
      uint16_t sel = uint16_t(pop(osz));
      uint32_t fl = pop(osz);
      far_jump(sel, off);
      lazy_ = false;
      eflags = (fl & 0x00257fd5u) | 2;
      return;
    }
    case 0xd4: {  // AAM
      uint8_t base = fetch8();
      if (base == 0) raise("AAM divide by zero");
      uint8_t al = uint8_t(r[EAX]);
      set_reg(EAX, 2, uint32_t((al / base) << 8 | (al % base)));
      set_szp(al % base, 1);
      undefined_flags |= CF | OF | AF;
      return;
    }
    case 0xd5: {  // AAD
      uint8_t base = fetch8();
      uint8_t al = uint8_t(r[EAX] + ((r[EAX] >> 8) & 0xff) * base);
      set_reg(EAX, 2, al);
      set_szp(al, 1);
      undefined_flags |= CF | OF | AF;
      return;
    }
    case 0xd6: set_reg(EAX, 1, flag(CF) ? 0xff : 0); return;  // SALC
    case 0xd7: set_reg(EAX, 1, mem.read8(seg_base(DS) + ((addr_size_ == 4 ? r[EBX] : r[EBX] & 0xffff) + (r[EAX] & 0xff)))); return;
    case 0xd8: case 0xd9: case 0xda: case 0xdb: case 0xdc: case 0xdd: case 0xde: case 0xdf:
      execute_fpu(op);
      return;
    case 0xe0: case 0xe1: case 0xe2: {  // LOOPNE / LOOPE / LOOP
      int32_t d = int8_t(fetch8());
      uint32_t c;
      if (addr_size_ == 2) { c = (r[ECX] - 1) & 0xffff; r[ECX] = (r[ECX] & 0xffff0000u) | c; }
      else c = --r[ECX];
      bool go = c != 0 && (op == 0xe2 || (op == 0xe1 ? flag(ZF) : !flag(ZF)));
      if (go) eip += uint32_t(d);
      return;
    }
    case 0xe3: {  // JECXZ
      int32_t d = int8_t(fetch8());
      if ((addr_size_ == 2 ? (r[ECX] & 0xffff) : r[ECX]) == 0) eip += uint32_t(d);
      return;
    }
    case 0xe4: set_reg(EAX, 1, host_.port_in(*this, fetch8(), 1)); return;
    case 0xe5: set_reg(EAX, osz, host_.port_in(*this, fetch8(), osz)); return;
    case 0xe6: { uint8_t p = fetch8(); host_.port_out(*this, p, 1, r[EAX] & 0xff); return; }
    case 0xe7: { uint8_t p = fetch8(); host_.port_out(*this, p, osz, get_reg(EAX, osz)); return; }
    case 0xec: set_reg(EAX, 1, host_.port_in(*this, uint16_t(r[EDX]), 1)); return;
    case 0xed: set_reg(EAX, osz, host_.port_in(*this, uint16_t(r[EDX]), osz)); return;
    case 0xee: host_.port_out(*this, uint16_t(r[EDX]), 1, r[EAX] & 0xff); return;
    case 0xef: host_.port_out(*this, uint16_t(r[EDX]), osz, get_reg(EAX, osz)); return;
    case 0xe8: {
      uint32_t d = osz == 4 ? fetch32() : uint32_t(int16_t(fetch16()));
      push(eip, osz);
      eip += d;
      return;
    }
    case 0xe9: eip += osz == 4 ? fetch32() : uint32_t(int16_t(fetch16())); return;
    case 0xea: {
      uint32_t off = osz == 4 ? fetch32() : fetch16();
      uint16_t sel = fetch16();
      far_jump(sel, off);
      return;
    }
    case 0xeb: { int32_t d = int8_t(fetch8()); eip += uint32_t(d); return; }
    case 0xf4: halted_ = true; exit_ = true; return;
    case 0xf5: set_flag(CF, !flag(CF)); return;
    case 0xf6: case 0xf7: {
      int size = (op & 1) ? osz : 1;
      ModRM m = decode_modrm();
      uint32_t v = get_rm(m, size);
      const uint32_t msk = mask_of(size);
      switch (m.reg) {
        case 0: case 1: alu(4, v, size == 4 ? fetch32() : size == 2 ? fetch16() : fetch8(), size); return;
        case 2: set_rm(m, size, ~v & msk); return;
        case 3: {
          uint32_t res = alu(5, 0, v, size);
          set_rm(m, size, res);
          return;
        }
        case 4: case 5: {  // MUL / IMUL
          uint32_t lo, hi;
          bool overflow;
          uint32_t a = get_reg(EAX, size);
          if (m.reg == 4) {
            uint64_t p = uint64_t(a) * v;
            lo = uint32_t(p) & msk;
            hi = uint32_t(p >> (size * 8)) & msk;
            overflow = hi != 0;
          } else {
            int64_t p = int64_t(sext(a, size)) * sext(v, size);
            lo = uint32_t(p) & msk;
            hi = uint32_t(uint64_t(p) >> (size * 8)) & msk;
            overflow = p != sext(lo, size);
          }
          if (size == 1) set_reg(EAX, 2, hi << 8 | lo);
          else { set_reg(EAX, size, lo); set_reg(EDX, size, hi); }
          set_flag(CF, overflow); set_flag(OF, overflow);
          set_szp(lo, size);
          undefined_flags |= SF | ZF | AF | PF;
          return;
        }
        default: {  // DIV / IDIV
          if (v == 0) raise("divide by zero");
          uint64_t dividend = size == 1 ? (r[EAX] & 0xffff)
                            : size == 2 ? (uint64_t(r[EDX] & 0xffff) << 16 | (r[EAX] & 0xffff))
                                        : (uint64_t(r[EDX]) << 32 | r[EAX]);
          uint64_t q, rem;
          if (m.reg == 6) {
            q = dividend / v;
            rem = dividend % v;
            if (q > msk) raise("divide overflow");
          } else {
            int64_t sd = size == 1 ? int16_t(dividend) : size == 2 ? int32_t(dividend) : int64_t(dividend);
            int64_t sv = sext(v, size);
            if (sv == -1 && sd == INT64_MIN) raise("divide overflow");
            int64_t sq = sd / sv;
            int64_t sr = sd % sv;
            if (sq != sext(uint32_t(sq) & msk, size) || sq > int64_t(msk >> 1) || sq < -int64_t(msk >> 1) - 1)
              raise("divide overflow");
            q = uint64_t(sq) & msk;
            rem = uint64_t(sr) & msk;
          }
          if (size == 1) set_reg(EAX, 2, uint32_t(rem << 8 | q));
          else { set_reg(EAX, size, uint32_t(q)); set_reg(EDX, size, uint32_t(rem)); }
          undefined_flags |= CF | OF | SF | ZF | AF | PF;
          return;
        }
      }
      return;
    }
    case 0xf8: set_flag(CF, false); return;
    case 0xf9: set_flag(CF, true); return;
    case 0xfa: set_flag(IF, false); return;
    case 0xfb: set_flag(IF, true); return;
    case 0xfc: set_flag(DF, false); return;
    case 0xfd: set_flag(DF, true); return;
    case 0xfe: case 0xff: {
      int size = op == 0xfe ? 1 : osz;
      ModRM m = decode_modrm();
      switch (m.reg) {
        case 0: case 1: set_rm(m, size, incdec(m.reg == 1, get_rm(m, size), size)); return;
        case 2: { uint32_t t = get_rm(m, osz); push(eip, osz); eip = t; return; }
        case 3: {
          if (m.is_reg) raise("far call through register");
          uint32_t off = read_mem(m.address, osz);
          uint16_t sel = mem.read16(m.address + osz);
          push(seg[CS].selector, osz);
          push(eip, osz);
          far_jump(sel, off);
          return;
        }
        case 4: eip = get_rm(m, osz); return;
        case 5: {
          if (m.is_reg) raise("far jump through register");
          far_jump(mem.read16(m.address + osz), read_mem(m.address, osz));
          return;
        }
        case 6: push(get_rm(m, osz), osz); return;
        default: break;
      }
      break;
    }
    default: break;
  }
  char buf[48];
  std::snprintf(buf, sizeof buf, "unsupported instruction %02x", op);
  raise(buf);
}

// ---------------------------------------------------------------- two-byte opcodes (0F xx)

void Cpu::execute_0f() {
  const int osz = op_size_;
  uint8_t op = fetch8();
  if (op >= 0x80 && op <= 0x8f) {  // Jcc rel32
    uint32_t d = osz == 4 ? fetch32() : uint32_t(int16_t(fetch16()));
    if (condition(op & 15)) eip += d;
    return;
  }
  if (op >= 0x90 && op <= 0x9f) {  // SETcc
    ModRM m = decode_modrm();
    set_rm(m, 1, condition(op & 15) ? 1 : 0);
    return;
  }
  if (op >= 0xc8 && op <= 0xcf) {  // BSWAP
    uint32_t v = r[op & 7];
    r[op & 7] = (v >> 24) | ((v >> 8) & 0xff00) | ((v << 8) & 0xff0000) | (v << 24);
    return;
  }
  switch (op) {
    case 0xa0: push(seg[FS].selector, osz); return;
    case 0xa1: load_segment(FS, uint16_t(pop(osz))); return;
    case 0xa8: push(seg[GS].selector, osz); return;
    case 0xa9: load_segment(GS, uint16_t(pop(osz))); return;
    case 0xa2:  // CPUID: answer like a plain 486 (the game does not need more)
      r[EAX] = 0; r[EBX] = 0x756e6547; r[EDX] = 0x49656e69; r[ECX] = 0x6c65746e;
      return;
    case 0x02: case 0x03: {  // LAR / LSL: access rights or limit of a descriptor, ZF=1 if valid
      ModRM m = decode_modrm();
      uint16_t sel = uint16_t(get_rm(m, 2));
      uint32_t d = gdt_base + (sel & ~7u);
      bool valid = (sel & ~7u) != 0 && (sel | 7u) <= gdt_limit && (mem.read8(d + 5) & 0x80);
      set_flag(ZF, valid);
      if (valid) {
        uint32_t lo = mem.read32(d), hi = mem.read32(d + 4);
        if (op == 0x02) set_reg(m.reg, osz, hi & 0x00f0ff00u);
        else {
          uint32_t limit = (lo & 0xffff) | (hi & 0x000f0000u);
          if (hi & 0x00800000u) limit = (limit << 12) | 0xfff;
          set_reg(m.reg, osz, limit);
        }
      }
      return;
    }
    case 0xb2: case 0xb4: case 0xb5: {  // LSS / LFS / LGS: load a far pointer
      ModRM m = decode_modrm();
      if (m.is_reg) raise("far pointer load from a register");
      uint32_t off = read_mem(m.address, osz);
      uint16_t sel = mem.read16(m.address + osz);
      load_segment(op == 0xb2 ? SS : op == 0xb4 ? FS : GS, sel);
      set_reg(m.reg, osz, off);
      return;
    }
    case 0x01: {  // group 7: only SMSW (machine status word: protected mode on)
      ModRM m = decode_modrm();
      if (m.reg != 4) raise("unsupported system instruction 0f 01");
      if (m.is_reg) set_reg(m.rm, osz, 0x0011); else mem.write16(m.address, 0x0011);
      return;
    }
    case 0x00: {  // group 6: SLDT (no local descriptor table: 0), VERR / VERW
      ModRM m = decode_modrm();
      if (m.reg == 0) { if (m.is_reg) set_reg(m.rm, osz, 0); else mem.write16(m.address, 0); return; }
      if (m.reg != 4 && m.reg != 5) raise("unsupported system instruction 0f 00");
      uint16_t sel = uint16_t(get_rm(m, 2));
      uint32_t d = gdt_base + (sel & ~7u);
      bool ok = (sel & ~7u) != 0 && (sel | 7u) <= gdt_limit;
      if (ok) {
        uint8_t type = mem.read8(d + 5);
        bool code = type & 8;
        ok = (type & 0x80) && (type & 0x10) && (m.reg == 4 ? (!code || (type & 2)) : (!code && (type & 2)));
      }
      set_flag(ZF, ok);
      return;
    }
    case 0x31: r[EAX] = uint32_t(instructions); r[EDX] = uint32_t(instructions >> 32); return;  // RDTSC
    case 0xa3: case 0xab: case 0xb3: case 0xbb: case 0xba: {  // BT / BTS / BTR / BTC
      ModRM m = decode_modrm();
      int kind;
      int32_t bit;
      if (op == 0xba) { kind = m.reg - 4; bit = fetch8(); if (kind < 0) raise("bad BT group"); }
      else { kind = op == 0xa3 ? 0 : op == 0xab ? 1 : op == 0xb3 ? 2 : 3; bit = int32_t(get_reg(m.reg, osz)); if (osz == 2) bit = int16_t(bit); }
      uint32_t addr = m.address;
      if (m.is_reg) bit &= osz * 8 - 1;
      else if (op != 0xba) { addr += uint32_t((bit >> (osz == 4 ? 5 : 4)) * osz); bit &= osz * 8 - 1; }
      else bit &= osz * 8 - 1;
      uint32_t v = m.is_reg ? get_reg(m.rm, osz) : read_mem(addr, osz);
      set_flag(CF, (v >> bit) & 1);
      if (kind == 1) v |= 1u << bit; else if (kind == 2) v &= ~(1u << bit); else if (kind == 3) v ^= 1u << bit;
      if (kind) { if (m.is_reg) set_reg(m.rm, osz, v); else write_mem(addr, osz, v); }
      undefined_flags |= OF | SF | AF | PF;
      return;
    }
    case 0xa4: case 0xa5: case 0xac: case 0xad: {  // SHLD / SHRD
      ModRM m = decode_modrm();
      uint32_t count = ((op & 1) ? r[ECX] : fetch8()) & 31;
      if (count == 0) return;
      const int bits = osz * 8;
      uint32_t dst = get_rm(m, osz), src = get_reg(m.reg, osz);
      uint64_t res;
      bool cf;
      if (op <= 0xa5) {
        uint64_t both = (uint64_t(dst) << bits) | src;
        res = (both << count) >> bits;
        cf = (dst >> (bits - count)) & 1;
      } else {
        uint64_t both = (uint64_t(src) << bits) | dst;
        res = both >> count;
        cf = (dst >> (count - 1)) & 1;
      }
      uint32_t out = uint32_t(res) & mask_of(osz);
      set_flag(CF, cf);
      set_flag(OF, ((out ^ dst) & sign_of(osz)) != 0);
      set_szp(out, osz);
      set_rm(m, osz, out);
      undefined_flags |= AF | (count != 1 ? OF : 0);
      return;
    }
    case 0xaf: {  // IMUL r, rm
      ModRM m = decode_modrm();
      int64_t p = int64_t(sext(get_reg(m.reg, osz), osz)) * sext(get_rm(m, osz), osz);
      uint32_t res = uint32_t(p) & mask_of(osz);
      set_reg(m.reg, osz, res);
      bool overflow = p != sext(res, osz);
      set_flag(CF, overflow); set_flag(OF, overflow);
      set_szp(res, osz);
      undefined_flags |= SF | ZF | AF | PF;
      return;
    }
    case 0xb6: case 0xb7: case 0xbe: case 0xbf: {  // MOVZX / MOVSX
      ModRM m = decode_modrm();
      int src_size = (op & 1) ? 2 : 1;
      uint32_t v = get_rm(m, src_size);
      if (op >= 0xbe) v = uint32_t(sext(v, src_size));
      set_reg(m.reg, osz, v);
      return;
    }
    case 0xbc: case 0xbd: {  // BSF / BSR
      ModRM m = decode_modrm();
      uint32_t v = get_rm(m, osz);
      set_flag(ZF, v == 0);
      if (v) set_reg(m.reg, osz, op == 0xbc ? uint32_t(std::countr_zero(v)) : uint32_t(31 - std::countl_zero(v)));
      undefined_flags |= CF | OF | SF | AF | PF;
      return;
    }
    case 0xb0: case 0xb1: {  // CMPXCHG
      int size = (op & 1) ? osz : 1;
      ModRM m = decode_modrm();
      uint32_t d = get_rm(m, size);
      alu(7, get_reg(EAX, size), d, size);
      if (flag(ZF)) set_rm(m, size, get_reg(m.reg, size));
      else set_reg(EAX, size, d);
      return;
    }
    case 0xc0: case 0xc1: {  // XADD
      int size = (op & 1) ? osz : 1;
      ModRM m = decode_modrm();
      uint32_t d = get_rm(m, size), s = get_reg(m.reg, size);
      uint32_t sum = alu(0, d, s, size);
      set_reg(m.reg, size, d);
      set_rm(m, size, sum);
      return;
    }
    default: break;
  }
  char buf[48];
  std::snprintf(buf, sizeof buf, "unsupported instruction 0f %02x", op);
  raise(buf);
}

}  // namespace afu::machine
