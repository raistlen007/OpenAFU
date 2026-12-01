// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/dos/sound_blaster.h"

#include <cstdio>

#include <cstring>

namespace afu::dos {

namespace {
// 8237 page register port for each DMA channel.
constexpr uint16_t kPagePort[8] = {0x87, 0x83, 0x81, 0x82, 0x8f, 0x8b, 0x89, 0x8a};
}  // namespace

SoundBlaster::SoundBlaster(machine::Memory& mem, uint16_t base, int irq, int dma8, int dma16)
    : mem_(mem), base_(base), irq_(irq), dma8_(dma8), dma16_(dma16) {
  mixer_.fill(0);
}

bool SoundBlaster::handles(uint16_t port) const {
  if (port >= base_ && port < base_ + 0x10) return true;
  if (port <= 0x0f || (port >= 0xc0 && port <= 0xdf)) return true;  // DMA controllers
  for (uint16_t p : kPagePort) if (port == p) return true;
  return false;
}

// ---------------------------------------------------------------- DMA controller

bool SoundBlaster::dma_read(int ch, bool, uint32_t& value) {
  DmaChannel& c = dma_[ch];
  if (c.masked) return false;
  if (ch >= 4) {
    const uint32_t phys = (uint32_t(c.page & 0xfe) << 16) | (uint32_t(c.addr) << 1);
    value = mem_.read16(phys);
  } else {
    const uint32_t phys = (uint32_t(c.page) << 16) | c.addr;
    value = mem_.read8(phys);
  }
  c.addr = uint16_t((c.mode & 0x20) ? c.addr - 1 : c.addr + 1);
  if (c.count-- == 0) {  // terminal count
    if (c.mode & 0x10) { c.addr = c.base_addr; c.count = c.base_count; }  // auto-initialise
    else c.masked = true;
  }
  return true;
}

// ---------------------------------------------------------------- ports

uint8_t SoundBlaster::in(uint16_t port) {
  if (port >= base_ && port < base_ + 0x10) {
    switch (port - base_) {
      case 0x5:  // mixer data
        switch (mixer_index_) {
          case 0x80: return irq_ == 2 ? 1 : irq_ == 5 ? 2 : irq_ == 7 ? 4 : irq_ == 10 ? 8 : 0;
          case 0x81: return uint8_t((1 << dma8_) | (dma16_ >= 5 ? 1 << dma16_ : 0));
          case 0x82: return irq_status_;
          default: return mixer_[mixer_index_];
        }
      case 0xa: {  // DSP read data
        if (out_queue_.empty()) return 0xff;
        uint8_t v = out_queue_.front();
        out_queue_.pop_front();
        return v;
      }
      case 0xc: return 0x7f;  // DSP write status: always ready
      case 0xe:  // read status, acks 8-bit IRQ
        irq_status_ &= ~1u;
        if (irq_status_ == 0) { irq_pending_ = false; lowered_ = true; }
        return uint8_t(out_queue_.empty() ? 0x7f : 0xff);
      case 0xf:  // acks 16-bit IRQ
        irq_status_ &= ~2u;
        if (irq_status_ == 0) { irq_pending_ = false; lowered_ = true; }
        return 0xff;
      default: return 0xff;
    }
  }
  // DMA controller
  auto read_word = [&](uint16_t v, bool& lo) { uint8_t r = lo ? uint8_t(v) : uint8_t(v >> 8); lo = !lo; return r; };
  if (port <= 0x07) {
    DmaChannel& c = dma_[port >> 1];
    return read_word((port & 1) ? c.count : c.addr, flipflop_lo_);
  }
  if (port >= 0xc0 && port <= 0xce && (port & 1) == 0) {
    DmaChannel& c = dma_[4 + ((port - 0xc0) >> 2)];
    return read_word(((port - 0xc0) & 2) ? c.count : c.addr, flipflop_hi_);
  }
  return 0;
}

void SoundBlaster::out(uint16_t port, uint8_t v) {
  if (port >= base_ && port < base_ + 0x10) {
    switch (port - base_) {
      case 0x4: mixer_index_ = v; return;
      case 0x5:
        if (mixer_index_ == 0) mixer_.fill(0);
        else mixer_[mixer_index_] = v;
        return;
      case 0x6:  // DSP reset: write 1, then 0; the DSP answers AAh
        if (v & 1) reset_high_ = true;
        else if (reset_high_) {
          reset_high_ = false;
          out_queue_.clear();
          out_queue_.push_back(0xaa);
          cmd_.clear();
          playing_ = false;
          paused_ = false;
          autoinit_ = false;
          irq_status_ = 0;
          irq_pending_ = false;  // a reset also takes back an interrupt request
          lowered_ = true;
        }
        return;
      case 0xc: dsp_write(v); return;
      default: return;
    }
  }
  // DMA controller
  auto write_word = [&](uint16_t& a, uint16_t& b, bool& lo) {
    if (lo) { a = uint16_t((a & 0xff00) | v); } else { a = uint16_t((a & 0x00ff) | (v << 8)); }
    b = a;
    lo = !lo;
  };
  if (port <= 0x07) {
    DmaChannel& c = dma_[port >> 1];
    if (port & 1) write_word(c.base_count, c.count, flipflop_lo_);
    else write_word(c.base_addr, c.addr, flipflop_lo_);
    return;
  }
  if (port >= 0xc0 && port <= 0xce && (port & 1) == 0) {
    DmaChannel& c = dma_[4 + ((port - 0xc0) >> 2)];
    if ((port - 0xc0) & 2) write_word(c.base_count, c.count, flipflop_hi_);
    else write_word(c.base_addr, c.addr, flipflop_hi_);
    return;
  }
  for (int ch = 0; ch < 8; ++ch) if (port == kPagePort[ch]) { dma_[ch].page = v; return; }
  const bool hi = port >= 0xd0;
  const int first = hi ? 4 : 0;
  switch (hi ? (port - 0xd0) / 2 : port - 0x08) {
    case 2: dma_[first + (v & 3)].masked = (v & 4) != 0; return;  // single channel mask
    case 3: dma_[first + (v & 3)].mode = v; return;             // mode
    case 4: (hi ? flipflop_hi_ : flipflop_lo_) = true; return;  // clear flip-flop
    case 5:                                                     // master clear
      (hi ? flipflop_hi_ : flipflop_lo_) = true;
      for (int k = 0; k < 4; ++k) dma_[first + k].masked = true;
      return;
    case 6: for (int k = 0; k < 4; ++k) dma_[first + k].masked = false; return;  // clear all masks
    case 7: for (int k = 0; k < 4; ++k) dma_[first + k].masked = (v >> k) & 1; return;
    default: return;
  }
}

// ---------------------------------------------------------------- DSP commands

namespace {
int argument_count(uint8_t cmd) {
  if (cmd >= 0xb0 && cmd <= 0xcf) return 3;
  switch (cmd) {
    case 0x10: case 0x40: case 0xe0: case 0xe4: case 0x38: return 1;
    case 0x14: case 0x16: case 0x17: case 0x24: case 0x41: case 0x42: case 0x48: case 0x74: case 0x75:
    case 0x76: case 0x77: case 0x80: return 2;
    default: return 0;
  }
}
}  // namespace

void SoundBlaster::dsp_write(uint8_t v) {
  cmd_.push_back(v);
  if (int(cmd_.size()) > argument_count(cmd_[0])) {
    dsp_command();
    cmd_.clear();
  }
}

void SoundBlaster::dsp_command() {
  const uint8_t c = cmd_[0];
  auto arg = [&](int i) { return uint32_t(cmd_[size_t(i) + 1]); };
  if (c >= 0xb0 && c <= 0xcf) {  // SB16 DMA: B = 16 bit, C = 8 bit; bit 2 auto-init; mode bit 5 stereo, bit 4 signed
    start_dma(c < 0xc0, (c & 4) != 0, (arg(0) & 0x20) != 0, (arg(0) & 0x10) != 0, (arg(1) | arg(2) << 8) + 1);
    return;
  }
  switch (c) {
    case 0x14: case 0x16: case 0x17: case 0x74: case 0x75: case 0x76: case 0x77:  // single-cycle 8-bit (ADPCM treated as PCM)
      start_dma(false, false, (mixer_[0x0e] & 2) != 0, false, (arg(0) | arg(1) << 8) + 1);
      return;
    case 0x91: start_dma(false, false, (mixer_[0x0e] & 2) != 0, false, dsp48_length_); return;
    case 0x1c: case 0x90: start_dma(false, true, (mixer_[0x0e] & 2) != 0, false, dsp48_length_); return;
    case 0x40: {  // time constant: 256 - 1,000,000 / (rate x channels)
      const int tc = int(arg(0));
      const int hz = 1000000 / (256 - tc);
      rate_ = (mixer_[0x0e] & 2) ? hz / 2 : hz;
      return;
    }
    case 0x41: case 0x42: rate_ = int(arg(0) << 8 | arg(1)); if (rate_ < 4000) rate_ = 4000; return;
    case 0x48: dsp48_length_ = (arg(0) | arg(1) << 8) + 1; return;
    case 0x80: irq_status_ |= 1; irq_pending_ = true; return;  // silence block: just the interrupt
    case 0xd0: case 0xd5: paused_ = true; return;
    case 0xd4: case 0xd6: paused_ = false; return;
    case 0xd9: case 0xda: autoinit_ = false; return;  // stop after the current block
    case 0xd1: speaker_ = true; return;
    case 0xd3: speaker_ = false; return;
    case 0xd8: out_queue_.push_back(speaker_ ? 0xff : 0x00); return;
    case 0xe0: out_queue_.push_back(uint8_t(~arg(0))); return;
    case 0xe1: out_queue_.push_back(4); out_queue_.push_back(5); return;  // DSP version 4.05 (Sound Blaster 16)
    case 0xe3: {
      const char* text = "COPYRIGHT (C) CREATIVE TECHNOLOGY LTD, 1992.";
      for (const char* p = text; *p; ++p) out_queue_.push_back(uint8_t(*p));
      out_queue_.push_back(0);
      return;
    }
    case 0xe4: test_reg_ = uint8_t(arg(0)); return;
    case 0xe8: out_queue_.push_back(test_reg_); return;
    case 0xf2: irq_status_ |= 1; irq_pending_ = true; return;  // force an 8-bit interrupt (IRQ detection)
    case 0xf3: irq_status_ |= 2; irq_pending_ = true; return;  // force a 16-bit interrupt
    case 0x20: out_queue_.push_back(0x80); return;             // direct input: silence
    default: return;                                            // direct output, MIDI, ...: ignored
  }
}

void SoundBlaster::start_dma(bool wide, bool autoinit, bool stereo, bool sign, uint32_t length) {
  wide_ = wide;
  autoinit_ = autoinit;
  stereo_ = stereo;
  signed_ = sign;
  block_length_ = length;
  left_in_block_ = length;
  playing_ = true;
  paused_ = false;
  frames_due_ = 0;
}

void SoundBlaster::block_done() {
  irq_status_ |= wide_ ? 2 : 1;
  irq_pending_ = true;
  if (autoinit_) left_in_block_ = block_length_;
  else playing_ = false;
}

// ---------------------------------------------------------------- playback

void SoundBlaster::advance(double ms) {
  if (!playing_ || paused_) return;
  frames_due_ += rate_ * ms / 1000.0;
  const int channels = stereo_ ? 2 : 1;
  const int ch = wide_ ? dma16_ : dma8_;
  while (frames_due_ >= 1.0 && playing_) {
    int16_t s[2] = {0, 0};
    for (int k = 0; k < channels; ++k) {
      uint32_t v;
      if (wide_ && ch < 4) {
        // 16-bit sound through an 8-bit DMA channel (an SB16 allows this): two byte transfers
        uint32_t lo, hi;
        if (!dma_read(ch, false, lo) || !dma_read(ch, false, hi)) { frames_due_ = 0; return; }
        v = lo | hi << 8;
      } else if (!dma_read(ch, false, v)) { frames_due_ = 0; return; }  // DMA channel masked: the card waits
      if (wide_) s[k] = signed_ ? int16_t(v) : int16_t(int32_t(v) - 32768);
      else s[k] = int16_t(signed_ ? int8_t(v) * 256 : (int(v) - 128) * 256);
    }
    if (channels == 1) s[1] = s[0];
    output_.push_back(s[0]);
    output_.push_back(s[1]);
    frames_due_ -= 1.0;
    const uint32_t units = uint32_t(channels);
    if (left_in_block_ <= units) block_done();
    else left_in_block_ -= units;
  }
}

std::string SoundBlaster::describe() const {
  char b[200];
  std::snprintf(b, sizeof b, "card: %s%s%s, %s, %d Hz, %u of %u left in block, irq status %u%s", playing_ ? "playing" : "idle",
                paused_ ? " (paused)" : "", autoinit_ ? " auto-init" : "", wide_ ? "16-bit" : "8-bit", rate_,
                unsigned(left_in_block_), unsigned(block_length_), unsigned(irq_status_), irq_pending_ ? ", interrupt raised" : "");
  return b;
}

bool SoundBlaster::take_lowered() {
  bool l = lowered_;
  lowered_ = false;
  return l;
}

bool SoundBlaster::take_irq() {
  bool p = irq_pending_;
  irq_pending_ = false;
  return p;
}

void SoundBlaster::drain(std::vector<int16_t>& stereo, int& rate) {
  stereo.insert(stereo.end(), output_.begin(), output_.end());
  output_.clear();
  rate = rate_;
}

// ---------------------------------------------------------------- state

namespace {
template <typename T> void put(std::string& s, const T& v) { s.append(reinterpret_cast<const char*>(&v), sizeof v); }
template <typename T> void get(const std::string& s, size_t& at, T& v) {
  if (at + sizeof v > s.size()) return;
  std::memcpy(&v, s.data() + at, sizeof v);
  at += sizeof v;
}
}  // namespace

std::string SoundBlaster::state() const {
  std::string s;
  put(s, uint32_t(out_queue_.size())); for (uint8_t b : out_queue_) put(s, b);
  put(s, uint32_t(cmd_.size())); for (uint8_t b : cmd_) put(s, b);
  put(s, reset_high_); put(s, test_reg_);
  put(s, playing_); put(s, paused_); put(s, wide_); put(s, autoinit_); put(s, stereo_); put(s, signed_); put(s, speaker_);
  put(s, block_length_); put(s, left_in_block_); put(s, dsp48_length_); put(s, rate_); put(s, frames_due_);
  put(s, irq_pending_); put(s, irq_status_); put(s, mixer_index_); put(s, mixer_);
  put(s, dma_); put(s, flipflop_lo_); put(s, flipflop_hi_);
  return s;
}

void SoundBlaster::set_state(const std::string& s) {
  size_t at = 0;
  uint32_t n = 0;
  get(s, at, n); out_queue_.clear(); for (; n; --n) { uint8_t b = 0; get(s, at, b); out_queue_.push_back(b); }
  get(s, at, n); cmd_.clear(); for (; n; --n) { uint8_t b = 0; get(s, at, b); cmd_.push_back(b); }
  get(s, at, reset_high_); get(s, at, test_reg_);
  get(s, at, playing_); get(s, at, paused_); get(s, at, wide_); get(s, at, autoinit_); get(s, at, stereo_); get(s, at, signed_); get(s, at, speaker_);
  get(s, at, block_length_); get(s, at, left_in_block_); get(s, at, dsp48_length_); get(s, at, rate_); get(s, at, frames_due_);
  get(s, at, irq_pending_); get(s, at, irq_status_); get(s, at, mixer_index_); get(s, at, mixer_);
  get(s, at, dma_); get(s, at, flipflop_lo_); get(s, at, flipflop_hi_);
  output_.clear();
}

}  // namespace afu::dos
