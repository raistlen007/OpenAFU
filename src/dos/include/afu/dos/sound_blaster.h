// SPDX-License-Identifier: GPL-3.0-or-later
// A Sound Blaster 16 and the PC's DMA controller, as far as a DOS game's sound driver
// uses them: DSP reset and version, 8- and 16-bit DMA playback (single and auto-init),
// sample rate / time constant, the mixer's IRQ/DMA registers, and the end-of-block
// interrupt. The game's own driver (HMI SOS) runs unchanged and mixes its sounds into the
// DMA buffer; this class plays that buffer.
//
// References: Creative "Sound Blaster Series Hardware Programming Guide"; Intel 8237A data sheet.
#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "afu/machine/memory.h"

namespace afu::dos {

class SoundBlaster {
 public:
  SoundBlaster(machine::Memory& mem, uint16_t base, int irq, int dma8, int dma16);

  // I/O ports. handles() says whether a port belongs to the card or the DMA controller.
  bool handles(uint16_t port) const;
  uint8_t in(uint16_t port);
  void out(uint16_t port, uint8_t value);

  // Play `ms` milliseconds: read the DMA buffer and queue the samples.
  void advance(double ms);

  // End-of-block interrupt: true once per interrupt; the game acknowledges it on the card.
  bool take_irq();
  // True once after the card stopped asking for an interrupt (the driver acknowledged it, or reset
  // the card) - an interrupt not yet delivered must then be dropped, as the PIC does when the line
  // goes low (DOSBox: PIC_DeActivateIRQ).
  bool take_lowered();
  // One line about what the card is doing, for diagnostics.
  std::string describe() const;
  int irq() const { return irq_; }

  // Samples played so far (stereo, 16-bit), and their rate. Empties the queue.
  void drain(std::vector<int16_t>& stereo, int& rate);

  // The card's state as bytes, for the machine's state files.
  std::string state() const;
  void set_state(const std::string& bytes);

 private:
  struct DmaChannel {
    uint16_t base_addr = 0, base_count = 0, addr = 0, count = 0;
    uint8_t page = 0, mode = 0;
    bool masked = true;
  };
  DmaChannel& channel(int n) { return dma_[n]; }
  // Read one unit (byte or 16-bit word) from a DMA channel. Returns false if masked.
  bool dma_read(int ch, bool wide, uint32_t& value);

  void dsp_write(uint8_t v);
  void dsp_command();
  void start_dma(bool wide, bool autoinit, bool stereo, bool sign, uint32_t length);
  void block_done();

  machine::Memory& mem_;
  const uint16_t base_;
  const int irq_, dma8_, dma16_;

  // DSP
  std::deque<uint8_t> out_queue_;  // bytes the game reads from the data port
  std::vector<uint8_t> cmd_;       // command being collected
  bool reset_high_ = false;
  uint8_t test_reg_ = 0;
  // playback
  bool playing_ = false, paused_ = false, wide_ = false, autoinit_ = false, stereo_ = false, signed_ = false;
  bool speaker_ = false;
  uint32_t block_length_ = 0;  // in units (bytes or words), from the command or DSP 48h
  uint32_t left_in_block_ = 0;
  uint32_t dsp48_length_ = 0;
  int rate_ = 22050;
  double frames_due_ = 0;
  // interrupts
  bool irq_pending_ = false;
  bool lowered_ = false;
  uint8_t irq_status_ = 0;  // mixer register 82h: bit 0 8-bit, bit 1 16-bit
  // mixer
  uint8_t mixer_index_ = 0;
  std::array<uint8_t, 256> mixer_{};
  // DMA controller
  std::array<DmaChannel, 8> dma_{};
  bool flipflop_lo_ = true, flipflop_hi_ = true;
  // output
  std::vector<int16_t> output_;
};

}  // namespace afu::dos
