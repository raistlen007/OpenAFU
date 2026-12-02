// SPDX-License-Identifier: GPL-3.0-or-later
// The PC around the original game program: DOS file access, the DOS/4G and DPMI services,
// the VESA video BIOS, the mouse driver, the timer and the keyboard. Only what the game
// actually uses is provided, and everything ends up in plain host objects: files in
// folders, a 640x480 picture with a palette, mouse and key events.
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "afu/dos/game_files.h"
#include "afu/dos/le_loader.h"
#include "afu/dos/sound_blaster.h"
#include "afu/machine/cpu.h"

namespace afu::dos {

struct Config {
  std::shared_ptr<GameFiles> game;                   // the player's copy of the game (see game_files.h)
  std::filesystem::path program;                     // without `game`: STTNG.OVL ...
  std::vector<std::filesystem::path> data_folders;   // ... and folders searched in order for game files
  std::filesystem::path write_folder;                // sttng.ini, saved games
  bool log_calls = false;                            // print every DOS/DPMI/BIOS call
  bool log_files = false;                            // print every file the game opens
  bool skip_title = false;                           // any key or click ends the "A Final Unity" title card
  std::function<void(const std::string&)> log;       // diagnostics (voice lines that do not play, ...)
  bool log_all_voices = false;                       // also every voice that plays normally
};

class DosMachine : public machine::Host {
 public:
  explicit DosMachine(Config config);

  // Load the program and prepare the machine. Throws std::runtime_error on failure.
  void boot();

  // Run the game for `milliseconds` of game time, executing `instructions_per_ms`
  // instructions per millisecond and delivering timer interrupts on time.
  void run(double milliseconds, uint32_t instructions_per_ms);

  // Skip emulating the game's waiting loops (on by default; off for exact timing studies).
  void set_skip_waiting(bool on) { skip_waiting_ = on; }
  // Where the game keeps its clock (found in the program); 0 when not found, then nothing is skipped.
  uint32_t game_clock() const { return game_clock_; }
  // Sound card interrupts taken back before delivery (see SoundBlaster::take_lowered).
  uint64_t sb_irqs_dropped() const { return sb_irqs_dropped_; }
  // The sound card and the interrupt controller, in words (diagnostics).
  std::string describe_sound() const;
  // The game's own list of sounds (lib\sounds.cpp: name, state, mixing slot) and its free slots;
  // only for the English 1.01a program, whose addresses are known. Empty otherwise.
  std::string describe_game_sounds() const;
  int open_resources() const;  // files the game's resource manager has open (of 30), -1 if unknown

  bool finished() const { return !stop_reason_.empty(); }
  const std::string& stop_reason() const { return stop_reason_; }

  // Picture in the current video mode as 0xFFRRGGBB pixels. The game runs in 640x480 with
  // 256 colours; its films may switch to a high-colour mode (15, 16 or 24 bits per pixel).
  static constexpr int kWidth = 640, kHeight = 480;
  static constexpr uint32_t kProgramShift = 0x7ff0000;  // where the game program is loaded (see dos_machine.cpp)
  void frame(std::vector<uint32_t>& rgb, int& width, int& height);
  // Same, also giving the colour indices and the palette (0xAARRGGBB) when the mode has 256 colours.
  void frame(std::vector<uint32_t>& rgb, int& width, int& height, std::vector<uint8_t>* indices, uint32_t* palette);

  // Sound played since the last call: stereo 16-bit samples at `rate` per second.
  void audio(std::vector<int16_t>& stereo, int& rate) { sb_.drain(stereo, rate); }

  // Input. Mouse position in 640x480 pixels; buttons: bit0 left, bit1 right.
  void mouse(int x, int y, int buttons);
  // PC keyboard scan code (set 1); add 0x80 for key release. Extended keys: send 0xE0 first.
  void key(uint8_t scancode);

  // Text the game printed (its banner and its error messages).
  const std::string& console_text() const { return console_; }
  // Timer: current PIT divisor and timer interrupts delivered so far.
  uint32_t timer_divisor() const { return pit_divisor_; }
  uint64_t timer_ticks() const { return ticks_delivered_; }
  double game_time_ms() const { return time_ms_; }

  // Save or restore the whole machine (memory, processor and PC state) to a file.
  // load_state() is used instead of boot(). Throws std::runtime_error on a bad file.
  void save_state(const std::filesystem::path& file) const;
  void load_state(const std::filesystem::path& file);

  // For diagnosing hangs: the last DOS/BIOS call the game made (vector, AX, EIP).
  struct LastCall { uint8_t vector = 0; uint16_t ax = 0; uint32_t eip = 0; };
  LastCall last_call() const { return last_call_; }

  machine::Cpu& cpu() { return cpu_; }
  const std::array<std::array<uint8_t, 3>, 256>& palette() const { return palette_; }
  machine::Memory& memory() { return mem_; }
  // Counts every contact of the game with the world outside its memory: DOS and BIOS calls,
  // hardware ports, interrupts delivered (timer, keyboard, mouse, sound card). Native code is
  // only compared with the original over a call during which this did not change.
  uint64_t outside_events() const { return outside_events_; }

  // machine::Host
  void interrupt(machine::Cpu& cpu, uint8_t vector) override;
  uint32_t port_in(machine::Cpu& cpu, uint16_t port, int bytes) override;
  void port_out(machine::Cpu& cpu, uint16_t port, int bytes, uint32_t value) override;

 private:
  void int21(machine::Cpu& c);
  void int31(machine::Cpu& c);
  void int10(machine::Cpu& c);
  void int33(machine::Cpu& c);
  void real_mode_int(machine::Cpu& c, uint32_t regs);
  void stop(const std::string& why);

  std::string read_string(uint32_t address) const;
  std::filesystem::path find_file(const std::string& dos_name) const;
  void install_title_skip();
  void skip_title_now();
  std::filesystem::path write_path(const std::string& dos_name) const;
  uint16_t new_selector(uint32_t base, uint32_t limit);
  void set_carry(bool on);
  // An interrupt or callback handler: selector and offset (the sound driver has its own code segment).
  struct FarPtr { uint32_t offset = 0; uint16_t selector = 0x08; };
  FarPtr vector_handler(int n) const;
  void bank_switch(uint32_t bank);
  void reload_segments();
  bool deliver(FarPtr handler);
  bool call_mouse_handler(uint32_t events);

  Config config_;
  machine::Memory mem_;
  machine::Cpu cpu_;
  LoadedProgram program_;
  std::string stop_reason_;
  std::string console_;
  LastCall last_call_;
  bool skip_waiting_ = true;
  uint32_t game_clock_ = 0;
  uint64_t sb_irqs_dropped_ = 0;
  uint64_t outside_events_ = 0;
  // Voice lines followed through the game's sound list (English 1.01a only).
  struct VoiceSeen { double first_ms = 0, playing_ms = -1, last_ms = 0; bool reported = false; };
  std::map<std::string, VoiceSeen> voices_;
  double next_voice_check_ms_ = 0;
  void watch_voices();
  uint32_t find_game_clock();
  // Sound Blaster 16 at 220h, IRQ 5, DMA 1 for 8- and 16-bit sound (what the game's sttng.ini names)
  SoundBlaster sb_{mem_, 0x220, 5, 1, 1};
  bool sb_irq_pending_ = false;
  uint8_t pic_mask_ = 0xb8;  // interrupt controller mask (port 21h): BIOS default, timer/keyboard/cascade on
  uint64_t ticks_delivered_ = 0;

  // DOS
  struct OpenFile { std::unique_ptr<File> f; std::string where; bool write = false; };  // where: "game:<name>" or "disk:<path>"
  std::map<int, OpenFile> files_;
  bool title_shown_ = false, title_skip_ = false;  // see install_title_skip
  uint32_t dta_ = 0;
  std::vector<std::pair<std::string, int64_t>> find_results_;  // name, size
  // DPMI / memory
  std::map<uint32_t, uint32_t> blocks_;  // allocated DPMI blocks: address -> size
  std::map<uint32_t, uint32_t> free_;    // free heap ranges: address -> size
  uint32_t heap_alloc(uint32_t size);
  bool heap_free(uint32_t address);
  uint32_t dos_mem_next_ = 0x4000;
  int next_descriptor_ = 3;
  std::map<int, FarPtr> vectors_;  // interrupt handlers set by the game: n via DOS, 0x100+n via DPMI
  // Video
  uint32_t bank_ = 0;
  uint8_t dac_index_ = 0, dac_component_ = 0, dac_read_index_ = 0, dac_read_component_ = 0;
  std::array<std::array<uint8_t, 3>, 256> palette_{};
  bool retrace_ = false;
  int dac_bits_ = 6;
  int mode_ = 0x101;  // current video mode (VESA number, or 0x13 / 0x03 for the old BIOS modes)
  void set_mode(int mode);
  // Mouse
  int mouse_x_ = 320 * 8, mouse_y_ = 240 * 8, mouse_buttons_ = 0;
  int mouse_max_x_ = 639, mouse_max_y_ = 479;
  FarPtr mouse_handler_;
  uint32_t mouse_mask_ = 0;
  int press_count_[2] = {}, release_count_[2] = {};
  int press_x_[2] = {}, press_y_[2] = {}, release_x_[2] = {}, release_y_[2] = {};
  std::deque<uint32_t> mouse_events_;
  // Timer (PIT channel 0) and keyboard
  uint32_t pit_divisor_ = 65536;
  bool pit_low_byte_next_ = true;
  uint16_t pit_latch_ = 0;
  double time_ms_ = 0, next_tick_ms_ = 0;
  bool timer_pending_ = false;
  std::deque<uint8_t> keys_;
  uint8_t key_port_ = 0;
  bool key_pending_ = false;
};

}  // namespace afu::dos
