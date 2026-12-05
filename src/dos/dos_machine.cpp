// SPDX-License-Identifier: GPL-3.0-or-later
// References: Ralf Brown's Interrupt List (DOS INT 21h, mouse INT 33h, video INT 10h),
// the DPMI 0.9 specification (INT 31h), VESA BIOS Extension 2.0 (INT 10h AX=4Fxx).
#include "afu/dos/dos_machine.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>
#include <fstream>
#include <stdexcept>
#include <unordered_map>

namespace afu::dos {

using namespace machine;
namespace fs = std::filesystem;

namespace {

// Guest memory layout. The game's own addresses (code at 0x10000, data at 0xF0000)
// overlap the VGA window at 0xA0000, so the program is moved up by kShift.
constexpr uint32_t kShift = 0x7ff0000;
constexpr uint32_t kLowMemory = 0xa0000;      // conventional memory: vector table, BIOS data, DOS blocks
constexpr uint32_t kWindow = 0xa0000;         // the 64 KB VGA/VESA window
constexpr uint32_t kIretStub = 0x3000;        // "IRETD": the original handler of every interrupt
constexpr uint32_t kMouseReturn = 0x3010;     // "POPAD; IRETD": return path of the mouse callback
constexpr uint32_t kExitAddress = 0x700000;   // the program returns here when main() returns
constexpr uint32_t kGdt = 0x710000;           // descriptor table (selectors 08 code, 10 data, then DPMI's)
constexpr uint32_t kHeap = 0x1000000;         // DPMI memory blocks are handed out from here
constexpr uint32_t kHeapSize = 0x3000000;
constexpr uint32_t kVideoMemory = 0x4100000;  // "physical" video memory as seen through DPMI 0800h
constexpr uint32_t kFrame = kVideoMemory + 0x100000;  // the 640x480 picture (linear frame buffer)
constexpr uint32_t kLfbPhysical = 0xe0000000;  // what VESA reports as the frame buffer address
// The game's clock, counted up by its timer interrupt (0x159554 in the English 1.01a, 0x158adc in the
// German release). Found in the loaded program by its timer handler: PUSHAD; PUSH DS; MOV DS,CS:[..];
// ADD DWORD [clock],4; INC DWORD [clock+4].
constexpr uint32_t kWaitingReads = 8;         // clock reads within one tick that mean "waiting"
constexpr uint32_t kWaitingGap = 20000;       // ... with at most this many instructions between reads

constexpr uint32_t kCF = CF;

// The VESA modes OpenAFU offers. The game uses 101h (640x480, 256 colours); its films can
// use the high-colour modes, chosen by the "Video=" line of sttng.ini.
struct VideoMode { int number, width, height, bits; };
constexpr VideoMode kModes[] = {
    {0x100, 640, 400, 8},  {0x101, 640, 480, 8},  {0x103, 800, 600, 8},  {0x105, 1024, 768, 8},
    {0x10d, 320, 200, 15}, {0x10e, 320, 200, 16}, {0x10f, 320, 200, 24},
    {0x110, 640, 480, 15}, {0x111, 640, 480, 16}, {0x112, 640, 480, 24},
};
const VideoMode* find_mode(int number) {
  for (const auto& m : kModes) if (m.number == number) return &m;
  return nullptr;
}
int bytes_per_pixel(int bits) { return (bits + 7) / 8; }

std::string utf8(const fs::path& p) {
  auto u = p.u8string();
  return std::string(u.begin(), u.end());
}

std::string lower(std::string s) {
  for (auto& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
  return s;
}

// DOS wildcard match ("*.FON", "O_05????.BST"), case-insensitive.
bool wildcard(const std::string& pat, const std::string& name) {
  std::string p = lower(pat), n = lower(name);
  if (p == "*.*") return true;
  size_t i = 0, j = 0, star = std::string::npos, mark = 0;
  while (j < n.size()) {
    if (i < p.size() && (p[i] == '?' || p[i] == n[j])) { ++i; ++j; }
    else if (i < p.size() && p[i] == '*') { star = i++; mark = j; }
    else if (star != std::string::npos) { i = star + 1; j = ++mark; }
    else return false;
  }
  while (i < p.size() && p[i] == '*') ++i;
  return i == p.size();
}

// Directory listings are cached: the game folder has thousands of files.
// The write folder changes while the game runs, so it is listed again each time (`fresh`).
const std::unordered_map<std::string, fs::path>& listing(const fs::path& dir, bool fresh = false) {
  static std::map<fs::path, std::unordered_map<std::string, fs::path>> cache;
  auto it = cache.find(dir);
  if (it != cache.end() && !fresh) return it->second;
  auto& m = cache[dir];
  m.clear();
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) m[lower(e.path().filename().string())] = e.path();
  return m;
}

}  // namespace

DosMachine::DosMachine(Config config) : config_(std::move(config)), cpu_(mem_, *this) {
  free_[kHeap + 0x100000] = kHeapSize - 0x100000;
  if (!config_.game) config_.game = GameFiles::from_folders(config_.program, config_.data_folders);
}

// ---------------------------------------------------------------- start-up

void DosMachine::boot() {
  std::vector<uint8_t> file = config_.game->program();
  if (file.empty()) throw std::runtime_error("cannot read the game program STTNG.OVL");

  mem_.map(0, kLowMemory);
  mem_.map(kExitAddress, 0x1000);
  mem_.map(kGdt, 0x1000);
  mem_.map(kHeap, kHeapSize);
  mem_.map(0x4000000, 0x1000000);  // DOS memory blocks above 1 MB and the video memory
  bank_switch(0);
  program_ = load_le(file, mem_, kShift);

  mem_.write8(kIretStub, 0xcf);
  const uint8_t mouse_return[] = {0x61, 0xcf};  // POPAD; IRETD
  mem_.write(kMouseReturn, mouse_return, sizeof mouse_return);

  // Flat code and data descriptors (base 0, 4 GB).
  const uint8_t code[8] = {0xff, 0xff, 0, 0, 0, 0x9b, 0xcf, 0};
  const uint8_t data[8] = {0xff, 0xff, 0, 0, 0, 0x93, 0xcf, 0};
  mem_.write(kGdt + 8, code, 8);
  mem_.write(kGdt + 16, data, 8);
  cpu_.gdt_base = kGdt;
  cpu_.gdt_limit = 0xfff;
  for (int s : {ES, SS, DS, FS, GS}) cpu_.load_segment(s, 0x10);
  cpu_.load_segment(CS, 0x08);
  mem_.write16(0x2c, 0x10);  // environment selector in the program segment prefix

  cpu_.r[ESP] = program_.stack_top - 4;
  mem_.write32(cpu_.r[ESP], kExitAddress);
  cpu_.r[EAX] = 0;
  cpu_.eip = program_.entry;
  cpu_.watch_address = find_game_clock();
  if (config_.skip_title) install_title_skip();
  cpu_.watch_max_gap = kWaitingGap;
  fs::create_directories(config_.write_folder);

  // Without a settings file the game writes its own defaults, which turn sound and movies
  // off (normally the original SETUP.EXE would have written the file). Start with what
  // OpenAFU provides: a Sound Blaster 16 at 220h/IRQ 5/DMA 1, films in 320x200 15-bit colour
  // (LO15: the film fills the screen, as on the original; the HI modes show it in a small box).
  const fs::path ini = config_.write_folder / "sttng.ini";
  std::error_code ec;
  if (!fs::exists(ini, ec)) {
    std::ofstream out(ini, std::ios::binary);
    out << "; Star Trek: The Next Generation, IBM Version.\r\n"
           "Audio=SB16\r\nPort=0x220\r\nIRQ=0x5\r\nDMA=0x1\r\nVideo=LO15\r\nSound=ON\r\nMusic=ON\r\n"
           "Voices=ON\r\nMovies=ON\r\nAdvice=0x0\r\nVolMusic=0x7fff\r\nVolSound=0x7fff\r\nDialogs=ON\r\n"
           "Scale=ON\r\nDPixel=OFF\r\nPath=.\r\nCD=.\r\nUniVESA=OFF\r\n";
  }
}

std::string DosMachine::describe_sound() const {
  return sb_.describe() + "; interrupt " + (sb_irq_pending_ ? "waiting for the game" : "none waiting") +
         ((pic_mask_ & (1 << sb_.irq())) ? ", masked" : "") + ((cpu_.eflags & machine::IF) ? "" : ", CPU interrupts off");
}

// About every 50 ms: which voice files (.VAC) are in the game's sound list, and in which state.
// A voice that leaves the list without ever playing, waits to start for over half a second, or plays
// for under 0.3 s is reported through config_.log.
void DosMachine::watch_voices() {
  if (!config_.log || game_clock_ != kShift + 0x159554) return;
  std::map<std::string, uint8_t> now;
  try {
    uint32_t node = mem_.read32(kShift + 0x18ee78);
    for (int n = 0; node && n < 64; ++n) {
      const uint32_t obj = mem_.read32(node);
      char name[16] = {};
      for (int k = 0; k < 15; ++k) name[k] = char(mem_.read8(obj + 0x78 + uint32_t(k)));
      std::string nm = name;
      for (char& ch : nm) ch = char(std::tolower(static_cast<unsigned char>(ch)));
      if (nm.size() > 4 && nm.compare(nm.size() - 4, 4, ".vac") == 0) now[nm] = mem_.read8(obj + 0x5c);
      node = mem_.read32(node + 8);
    }
  } catch (const machine::PageFault&) {
    return;
  }
  char b[200];
  for (const auto& [name, state] : now) {
    auto [it, added] = voices_.try_emplace(name);
    VoiceSeen& v = it->second;
    if (added) v.first_ms = time_ms_;
    v.last_ms = time_ms_;
    if (state == 2 && v.playing_ms < 0) v.playing_ms = time_ms_;
    if (state == 3 && v.playing_ms < 0 && !v.reported && time_ms_ - v.first_ms > 500) {
      std::snprintf(b, sizeof b, "voice %s: waiting to start for %.1f s (%d mixing slots free, %d of 30 resource files open)",
                    name.c_str(), (time_ms_ - v.first_ms) / 1000.0, int32_t(mem_.read32(kShift + 0x20ef28)), open_resources());
      config_.log(b + std::string("; ") + describe_sound());
      v.reported = true;
    }
  }
  for (auto it = voices_.begin(); it != voices_.end();) {
    if (now.count(it->first)) { ++it; continue; }
    const VoiceSeen& v = it->second;
    if (v.playing_ms < 0) {
      std::snprintf(b, sizeof b, "voice %s: left the sound list without playing (seen for %.1f s, %d mixing slots free, %d of 30 resource files open)",
                    it->first.c_str(), (v.last_ms - v.first_ms) / 1000.0, int32_t(mem_.read32(kShift + 0x20ef28)), open_resources());
      config_.log(b + std::string("; ") + describe_sound());
    } else if (config_.log_all_voices) {
      std::snprintf(b, sizeof b, "voice %s: waited %.2f s, played %.2f s", it->first.c_str(), (v.playing_ms - v.first_ms) / 1000.0,
                    (v.last_ms - v.playing_ms) / 1000.0);
      config_.log(b);
    }
    if (v.playing_ms >= 0 && v.last_ms - v.playing_ms < 300) {
      std::snprintf(b, sizeof b, "voice %s: played for only %.2f s", it->first.c_str(), (v.last_ms - v.playing_ms) / 1000.0);
      config_.log(b + std::string("; ") + describe_sound());
    }
    it = voices_.erase(it);
  }
}

// The game's resource manager (lib\dounzip.cpp, object at 0x18aafc) has 30 slots for open files.
int DosMachine::open_resources() const {
  if (game_clock_ != kShift + 0x159554) return -1;
  int used = 0;
  try {
    for (uint32_t k = 0; k < 30; ++k) used += mem_.read32(kShift + 0x18aafc + 0x40a8 + 0x18 * k) != 0;
  } catch (const machine::PageFault&) {
    return -1;
  }
  return used;
}

std::string DosMachine::describe_game_sounds() const {
  if (game_clock_ != kShift + 0x159554) return "";  // not the English 1.01a: addresses unknown
  std::string out;
  char b[160];
  try {
    std::snprintf(b, sizeof b, "game sounds: %s, %d mixing slots free, %d of 30 resource files open\n",
                  mem_.read8(kShift + 0x189558) ? "on" : "off", int32_t(mem_.read32(kShift + 0x20ef28)), open_resources());
    out += b;
    // States: 1 loaded, 3 waiting to start, 2 playing, 4/6 and 5 the same for looping sounds, 7 direct.
    uint32_t node = mem_.read32(kShift + 0x18ee78);
    for (int n = 0; node && n < 64; ++n) {
      const uint32_t obj = mem_.read32(node);
      char name[16] = {};
      for (int k = 0; k < 15; ++k) name[k] = char(mem_.read8(obj + 0x78 + uint32_t(k)));
      std::snprintf(b, sizeof b, "  %-14s state %u, slot %d\n", name, mem_.read8(obj + 0x5c), int32_t(mem_.read32(obj)));
      out += b;
      node = mem_.read32(node + 8);
    }
  } catch (const machine::PageFault&) {
    out += "  (list not readable)\n";
  }
  return out;
}

uint32_t DosMachine::find_game_clock() {
  const uint32_t from = kShift + 0x10000, to = kShift + 0xf0000;
  std::vector<uint8_t> code(to - from, 0);
  for (uint32_t a = from; a < to; a += 0x1000) {  // pages that are not there stay zero
    try {
      mem_.read(a, &code[a - from], 0x1000);
    } catch (const machine::PageFault&) {
    }
  }
  auto le32 = [&](size_t i) { return uint32_t(code[i]) | uint32_t(code[i + 1]) << 8 | uint32_t(code[i + 2]) << 16 | uint32_t(code[i + 3]) << 24; };
  static const uint8_t head[] = {0x60, 0x1e, 0x66, 0x2e, 0x8e, 0x1d};
  game_clock_ = 0;
  for (size_t i = 0; i + 24 < code.size(); ++i) {
    if (std::memcmp(&code[i], head, sizeof head) != 0) continue;
    if (code[i + 10] != 0x83 || code[i + 11] != 0x05 || code[i + 16] != 0x04 || code[i + 17] != 0xff || code[i + 18] != 0x05) continue;
    const uint32_t clock = le32(i + 12);
    if (le32(i + 19) != clock + 4) continue;
    game_clock_ = clock;
    break;
  }
  // Not found (a game version not seen yet): never treat anything as waiting.
  return game_clock_ ? game_clock_ : 0xfffffff0u;
}

void DosMachine::stop(const std::string& why) {
  if (stop_reason_.empty()) {
    stop_reason_ = why;
    // Add the game's last message (for example "Fatal error. Could not find resource file").
    std::string text = console_;
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
    auto nl = text.find_last_of('\n');
    std::string last = nl == std::string::npos ? text : text.substr(nl + 1);
    if (!last.empty() && last.find("Copyright") == std::string::npos) stop_reason_ += ". Game message: " + last;
  }
  cpu_.request_stop();
}

// ---------------------------------------------------------------- main loop

bool DosMachine::deliver(FarPtr handler) {
  if (!handler.offset) return true;  // nobody listens: the interrupt is simply lost
  if (!cpu_.external_interrupt(handler.offset, handler.selector)) return false;
  ++outside_events_;
  cpu_.watch_hits = 0;  // an interrupt handler has work to do: stop skipping
  return true;
}

DosMachine::FarPtr DosMachine::vector_handler(int n) const {
  auto it = vectors_.find(n);
  if (it != vectors_.end()) return it->second;
  it = vectors_.find(0x100 + n);
  return it != vectors_.end() ? it->second : FarPtr{0, 0x08};
}

void DosMachine::run(double milliseconds, uint32_t instructions_per_ms) {
  const double end = time_ms_ + milliseconds;
  while (time_ms_ < end && stop_reason_.empty()) {
    const double tick_ms = pit_divisor_ / 1193.182;
    if (time_ms_ >= next_tick_ms_) {
      timer_pending_ = true;
      next_tick_ms_ += tick_ms;
      if (next_tick_ms_ < time_ms_) next_tick_ms_ = time_ms_ + tick_ms;
    }
    if (timer_pending_ && deliver(vector_handler(8))) { timer_pending_ = false; ++ticks_delivered_; cpu_.watch_hits = 0; }
    if (!key_pending_ && !keys_.empty()) { key_port_ = keys_.front(); keys_.pop_front(); key_pending_ = true; }
    if (key_pending_ && deliver(vector_handler(9))) key_pending_ = false;
    if (!mouse_events_.empty() && call_mouse_handler(mouse_events_.front())) mouse_events_.pop_front();
    if (sb_irq_pending_ && !(pic_mask_ & (1 << sb_.irq())) && deliver(vector_handler(8 + sb_.irq()))) sb_irq_pending_ = false;

    // The game runs this millisecond in four parts, and the sound card plays a quarter
    // millisecond after each: on a real card playback moves on while the driver keeps
    // writing just ahead of it, so the card must not play ahead of what the driver wrote.
    // Waiting: once the game has read its clock several times since the last timer tick, in
    // a tight loop (few instructions between the reads), it is only waiting for the next tick, so the rest of this millisecond is skipped.
    // Game behaviour is the same (the clock cannot change before the tick); only the time
    // spent emulating the waiting loop is saved.
    Stop s = Stop::Budget;
    for (int part = 0; part < 4 && s == Stop::Budget; ++part) {
      // Only while interrupts are on: with them off (the game briefly turns them off, e.g. around a
      // screen update) no tick can arrive to end the skipping, and the game would freeze for good.
      const bool waiting = skip_waiting_ && cpu_.watch_hits >= kWaitingReads && (cpu_.eflags & machine::IF);
      if (!waiting) s = cpu_.run(instructions_per_ms / 4);
      // The card stopped asking (acknowledged or reset) before the interrupt was delivered: drop it,
      // or the driver gets a stale "block finished" for the next sound it starts.
      if (sb_.take_lowered() && sb_irq_pending_) { sb_irq_pending_ = false; ++sb_irqs_dropped_; }
      sb_.advance(0.25);
      if (sb_.take_irq()) sb_irq_pending_ = true;
    }
    if (time_ms_ >= next_voice_check_ms_) { next_voice_check_ms_ = time_ms_ + 50; watch_voices(); }
    if (s == Stop::Fault) stop("the game stopped: " + cpu_.fault);
    if (cpu_.eip == kExitAddress) stop("the game ended");
    time_ms_ += 1.0;
  }
}

// ---------------------------------------------------------------- picture and input

void DosMachine::frame(std::vector<uint32_t>& rgb, int& width, int& height) {
  frame(rgb, width, height, nullptr, nullptr);
}

void DosMachine::frame(std::vector<uint32_t>& rgb, int& width, int& height, std::vector<uint8_t>* indices,
                       uint32_t* palette) {
  if (indices) indices->clear();
  const bool mode13 = mode_ == 0x13;
  const VideoMode* vm = find_mode(mode_);
  VideoMode m = mode13 ? VideoMode{0x13, 320, 200, 8} : vm ? *vm : VideoMode{0x101, 640, 480, 8};
  width = m.width;
  height = m.height;
  const int bpp = bytes_per_pixel(m.bits);
  std::vector<uint8_t> src(size_t(m.width) * m.height * bpp);
  mem_.read(kFrame, src.data(), src.size());  // in mode 13h the window shows the start of the frame buffer too
  rgb.resize(size_t(m.width) * m.height);
  auto expand5 = [](uint32_t v) { return (v << 3) | (v >> 2); };
  auto expand6 = [](uint32_t v) { return (v << 2) | (v >> 4); };
  if (m.bits == 8) {
    uint32_t pal[256];
    for (int i = 0; i < 256; ++i) {
      auto c = [&](int k) { uint32_t v = palette_[i][k]; return dac_bits_ == 8 ? v : expand6(v & 63); };
      pal[i] = 0xff000000u | c(0) << 16 | c(1) << 8 | c(2);
    }
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = pal[src[i]];
    if (indices) *indices = std::move(src);
    if (palette) std::copy(pal, pal + 256, palette);
  } else if (m.bits == 15 || m.bits == 16) {
    for (size_t i = 0; i < rgb.size(); ++i) {
      uint32_t v = src[2 * i] | src[2 * i + 1] << 8;
      uint32_t r, g, b;
      if (m.bits == 15) { r = expand5((v >> 10) & 31); g = expand5((v >> 5) & 31); }
      else { r = expand5((v >> 11) & 31); g = expand6((v >> 5) & 63); }
      b = expand5(v & 31);
      rgb[i] = 0xff000000u | r << 16 | g << 8 | b;
    }
  } else {
    for (size_t i = 0; i < rgb.size(); ++i)
      rgb[i] = 0xff000000u | uint32_t(src[3 * i + 2]) << 16 | uint32_t(src[3 * i + 1]) << 8 | src[3 * i];
  }
}

// Switch video mode. Like a real video card, a mode switch clears the picture unless
// bit 15 of the mode number asks to keep it.
void DosMachine::set_mode(int mode) {
  const bool keep = (mode & 0x8000) != 0;
  mode &= 0x1ff;
  if (mode != 0x13 && mode != 0x03 && !find_mode(mode)) return;
  mode_ = mode;
  if (!keep) {
    std::vector<uint8_t> zero(0x10000, 0);
    for (uint32_t off = 0; off < 0x200000; off += 0x10000) mem_.write(kFrame + off, zero.data(), zero.size());
  }
  bank_switch(0);
}

void DosMachine::mouse(int x, int y, int buttons) {
  x = std::clamp(x, 0, kWidth - 1);
  y = std::clamp(y, 0, kHeight - 1);
  // The game sets the driver's range to 8 units per pixel (0..5112 x 0..3832).
  const int mx = x * (mouse_max_x_ + 1) / kWidth, my = y * (mouse_max_y_ + 1) / kHeight;
  uint32_t events = 0;
  if (title_shown_) {  // see install_title_skip: a click ends the title card and is not passed on
    if (buttons & ~mouse_buttons_ & 3) skip_title_now();
    mouse_x_ = mx;
    mouse_y_ = my;
    mouse_buttons_ = buttons;
    return;
  }
  if (mx != mouse_x_ || my != mouse_y_) events |= 1;
  for (int b = 0; b < 2; ++b) {
    const int m = 1 << b;
    if ((buttons & m) && !(mouse_buttons_ & m)) { ++press_count_[b]; press_x_[b] = mx; press_y_[b] = my; events |= b ? 8 : 2; }
    if (!(buttons & m) && (mouse_buttons_ & m)) { ++release_count_[b]; release_x_[b] = mx; release_y_[b] = my; events |= b ? 16 : 4; }
  }
  mouse_x_ = mx;
  mouse_y_ = my;
  mouse_buttons_ = buttons;
  if (events) {
    if (!mouse_events_.empty() && events == 1 && mouse_events_.back() == 1) return;  // merge plain moves
    mouse_events_.push_back(events);
  }
}

// Call the game's mouse handler as the mouse driver does: AX = events, BX = buttons,
// CX/DX = position. It returns with RETF; the return stub restores all registers.
bool DosMachine::call_mouse_handler(uint32_t events) {
  if (!mouse_handler_.offset || !(mouse_mask_ & events)) return true;
  if (!(cpu_.eflags & IF)) return false;
  ++outside_events_;
  Cpu& c = cpu_;
  // Stack, top first: the far return to the stub, the registers for POPAD, then EIP/CS/EFLAGS
  // for the stub's IRETD (the game may have been interrupted in another code segment).
  const uint32_t saved[13] = {kMouseReturn, 0x08, c.r[EDI], c.r[ESI], c.r[EBP], c.r[ESP], c.r[EBX], c.r[EDX],
                              c.r[ECX], c.r[EAX], c.eip, c.seg[CS].selector, c.eflags};
  for (int i = 12; i >= 0; --i) c.push32(saved[i]);
  c.r[EAX] = events;
  c.r[EBX] = uint32_t(mouse_buttons_);
  c.r[ECX] = uint32_t(mouse_x_);
  c.r[EDX] = uint32_t(mouse_y_);
  c.r[ESI] = c.r[EDI] = 0;
  c.eflags &= ~IF;
  c.watch_hits = 0;
  c.load_segment(CS, mouse_handler_.selector);
  c.eip = mouse_handler_.offset;
  return true;
}

void DosMachine::key(uint8_t scancode) {
  if (title_shown_) {  // see install_title_skip: a key press ends the title card and is not passed on
    if (!(scancode & 0x80) && scancode != 0xe0) skip_title_now();
    return;
  }
  keys_.push_back(scancode);
}

// ---------------------------------------------------------------- helpers

std::string DosMachine::read_string(uint32_t address) const {
  std::string s;
  const uint32_t base = cpu_.seg[DS].base;
  for (int i = 0; i < 300; ++i) {
    char ch = char(mem_.read8(base + address + uint32_t(i)));
    if (!ch) break;
    s += ch;
  }
  return s;
}

// Where a file the game creates goes: the same relative path (".\\savegame\\savegame.0"),
// in lower case, inside the write folder. Parent folders are created as needed.
fs::path DosMachine::write_path(const std::string& dos_name) const {
  std::string n = dos_name;
  std::replace(n.begin(), n.end(), '\\', '/');
  if (n.size() > 1 && n[1] == ':') n = n.substr(2);
  fs::path p = config_.write_folder;
  size_t start = 0;
  while (start <= n.size()) {
    size_t slash = n.find('/', start);
    std::string part = n.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
    start = slash == std::string::npos ? n.size() + 1 : slash + 1;
    if (part.empty() || part == ".") continue;
    if (part == "..") { if (p != config_.write_folder) p = p.parent_path(); continue; }
    p /= lower(part);
  }
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  return p;
}

// Find a file the game names in the write folder (its own settings and saved games).
fs::path DosMachine::find_file(const std::string& dos_name) const {
  std::string n = dos_name;
  std::replace(n.begin(), n.end(), '\\', '/');
  if (n.size() > 1 && n[1] == ':') n = n.substr(2);
  while (n.rfind("./", 0) == 0) n = n.substr(2);
  while (!n.empty() && n[0] == '/') n = n.substr(1);
  std::vector<fs::path> folders{config_.write_folder};
  for (const auto& folder : folders) {
    fs::path cur = folder;
    bool ok = true;
    size_t start = 0;
    while (ok && start <= n.size()) {
      size_t slash = n.find('/', start);
      std::string part = n.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
      start = slash == std::string::npos ? n.size() + 1 : slash + 1;
      if (part.empty() || part == ".") continue;
      const auto& l = listing(cur, folder == config_.write_folder);
      auto it = l.find(lower(part));
      if (it == l.end()) ok = false; else cur = it->second;
    }
    std::error_code ec;
    if (ok && fs::is_regular_file(cur, ec)) return cur;
  }
  return {};
}

// The opening card (legaleze.spr, main/sttng.cpp 0x13c99) has two frames: the "A Final Unity"
// title card with the legal notice (frame 0), then the animated Spectrum HoloByte logo (frame 1).
// Both are paced by the background loading of the game's resources (0x21880), and only Esc ends
// them (and only during the logo). With this option any key or mouse click during the title card
// ends the title card at once and the logo follows as usual: the picture goes black, the card's
// redraw callback (0x13c73) returns at once while the game finishes its first loading (0x21cf0),
// and the wait before the logo (loop head 0x13f3f) goes straight to the logo (0x13f5b). The key or
// click is not passed on, so it does not also end the logo. Keys during the logo behave as in the
// original. Only done when the bytes there are the ones expected (version 1.01a).
void DosMachine::install_title_skip() {
  struct Check { uint32_t at; std::vector<uint8_t> bytes; };
  const Check checks[] = {{0x13f10, {0xb8}},                                          // mov eax, <address>: card drawn
                          {0x13f3f, {0x83, 0xbd, 0x38, 0xff, 0xff, 0xff, 0x0a}},   // cmp [ebp-0xc8], 10
                          {0x13f5b, {0x6a, 0x01, 0x8b, 0x45}},                     // push 1: start the logo (frame 1)
                          {0x13c73, {0x53, 0x56, 0x57, 0x55, 0x89, 0xe5}}};        // the card's redraw callback
  for (const auto& ch : checks)
    for (size_t k = 0; k < ch.bytes.size(); ++k)
      if (mem_.read8(kShift + ch.at + uint32_t(k)) != ch.bytes[k]) return;
  cpu_.add_probe(kShift + 0x13f10, [this](Cpu&) { title_shown_ = true; });
  cpu_.add_probe(kShift + 0x13c73, [this](Cpu& c) { if (title_skip_) c.eip = c.pop32(); });
  // A probe that moves eip runs the instruction there without that address's own probe, so the
  // bookkeeping of 0x13f5b is done here too.
  cpu_.add_probe(kShift + 0x13f3f, [this](Cpu& c) {
    if (!title_skip_) return;
    title_shown_ = title_skip_ = false;
    c.eip = kShift + 0x13f5b;
  });
  cpu_.add_probe(kShift + 0x13f5b, [this](Cpu&) { title_shown_ = title_skip_ = false; });  // the logo starts
}

// The player ended the title card. The game may still be loading (0x21cf0) before the logo can
// start, so the picture goes black at once to show the press was taken.
void DosMachine::skip_title_now() {
  if (title_skip_) return;
  title_skip_ = true;
  std::vector<uint8_t> zero(0x10000, 0);
  for (uint32_t off = 0; off < 0x100000; off += 0x10000) mem_.write(kFrame + off, zero.data(), zero.size());
}

void DosMachine::set_carry(bool on) { cpu_.eflags = on ? (cpu_.eflags | kCF) : (cpu_.eflags & ~kCF); }

uint16_t DosMachine::new_selector(uint32_t base, uint32_t limit) {
  const int k = next_descriptor_++;
  const uint8_t d[8] = {uint8_t(limit), uint8_t(limit >> 8), uint8_t(base), uint8_t(base >> 8), uint8_t(base >> 16),
                        0x93, uint8_t(0xc0 | ((limit >> 16) & 15)), uint8_t(base >> 24)};
  mem_.write(kGdt + 8 * k, d, 8);
  return uint16_t(k * 8);
}

// DPMI memory blocks: first fit in the heap area, page aligned, freed blocks are reused.
uint32_t DosMachine::heap_alloc(uint32_t size) {
  size = (std::max<uint32_t>(size, 1) + 0xfff) & ~0xfffu;
  for (auto it = free_.begin(); it != free_.end(); ++it) {
    if (it->second < size) continue;
    const uint32_t at = it->first, left = it->second - size;
    free_.erase(it);
    if (left) free_[at + size] = left;
    blocks_[at] = size;
    std::vector<uint8_t> zero(size, 0);  // DPMI does not promise zeroed memory, but stale data helps nobody
    mem_.write(at, zero.data(), zero.size());
    return at;
  }
  return 0;
}

bool DosMachine::heap_free(uint32_t at) {
  auto it = blocks_.find(at);
  if (it == blocks_.end()) return false;
  uint32_t start = at, size = it->second;
  blocks_.erase(it);
  auto next = free_.find(start + size);
  if (next != free_.end()) { size += next->second; free_.erase(next); }
  auto prev = free_.lower_bound(start);
  if (prev != free_.begin()) {
    --prev;
    if (prev->first + prev->second == start) { start = prev->first; size += prev->second; free_.erase(prev); }
  }
  free_[start] = size;
  return true;
}

// After a descriptor changes, segment registers that use it must see the new base.
void DosMachine::reload_segments() {
  for (int s = 0; s < 6; ++s) cpu_.load_segment(s, cpu_.seg[s].selector);
}

// The 64 KB window at A0000h shows one 64 KB bank of the frame buffer. It is the same
// memory (an alias), so drawing through the window and through the linear frame buffer
// always agree, as on a real video card.
void DosMachine::bank_switch(uint32_t bank) {
  bank_ = bank & 0x3f;  // the frame buffer area holds 64 banks (4 MB)
  mem_.alias(kWindow, kFrame + bank_ * 0x10000, 0x10000);
}

// ---------------------------------------------------------------- interrupts

void DosMachine::interrupt(Cpu& c, uint8_t vector) {
  ++outside_events_;
  const uint32_t ax = c.r[EAX];
  last_call_ = {vector, uint16_t(ax), c.eip};
  if (config_.log_calls && !(vector == 0x21 && ((ax >> 8) & 0xff) == 0x2c) && vector != 0x33)
    std::fprintf(stderr, "int %02x ax=%04x bx=%08x cx=%08x dx=%08x eip=%08x\n", vector, ax & 0xffff, c.r[EBX], c.r[ECX], c.r[EDX], c.eip);
  switch (vector) {
    case 0x21: int21(c); return;
    case 0x31: int31(c); return;
    case 0x10: int10(c); return;
    case 0x33: int33(c); return;
    case 0x16: case 0x2f: case 0x4b: case 0x08: return;  // keyboard BIOS, multiplex, VDS, timer: nothing to do
    default: {
      char buf[96];
      std::snprintf(buf, sizeof buf, "unhandled interrupt %02x (ax=%04x) at %08x", vector, ax & 0xffff, c.eip);
      stop(buf);
    }
  }
}

void DosMachine::int21(Cpu& c) {
  const uint32_t ax = c.r[EAX], bx = c.r[EBX], cx = c.r[ECX], dx = c.r[EDX];
  const int ah = (ax >> 8) & 0xff, al = ax & 0xff;
  const uint32_t ds = c.seg[DS].base;
  auto free_handle = [&] { int h = 5; while (files_.count(h)) ++h; return h; };

  if ((ax & 0xffff) == 0xff00) { c.r[EAX] = 1; return; }  // "is this DOS/4G?" yes
  if ((ax & 0xffff) == 0x4400) { c.r[EDX] = bx < 3 ? 0x80 : 0; set_carry(false); return; }  // device info
  switch (ah) {
    case 0x30: c.r[EAX] = 5; return;  // DOS version 5.0
    case 0x35: {  // get vector -> ES:EBX
      FarPtr v = vectors_.count(al) ? vectors_[al] : FarPtr{kIretStub, 0x08};
      c.r[EBX] = v.offset;
      c.load_segment(ES, v.selector);
      return;
    }
    case 0x25: vectors_[al] = {dx, c.seg[DS].selector}; return;  // set vector DS:EDX
    case 0x3c: {  // create
      fs::path p = write_path(read_string(dx));
      std::FILE* f = open_file(p, "w+b");
      if (!f) { c.r[EAX] = 5; set_carry(true); return; }
      int h = free_handle();
      files_[h] = {std::make_unique<DiskFile>(f), "disk:" + utf8(p), true};
      c.r[EAX] = uint32_t(h);
      set_carry(false);
      return;
    }
    case 0x41: {  // delete (only ever in the write folder)
      std::error_code ec;
      fs::remove(write_path(read_string(dx)), ec);
      set_carry(false);
      return;
    }
    case 0x3d: {  // open: saved files in the write folder first, then the game's own files
      const std::string name = read_string(dx);
      const bool write = (al & 3) != 0;
      std::unique_ptr<File> f;
      std::string where;
      fs::path saved = find_file(name);
      if (saved.empty() && write && config_.game->exists(name)) {
        // Never change the original game files: the game writes to a copy in the write folder.
        if (auto src = config_.game->open(name)) {
          std::vector<uint8_t> all(size_t(src->size()));
          all.resize(src->read(all.data(), all.size()));
          saved = write_path(name);
          if (std::FILE* out = open_file(saved, "wb")) { std::fwrite(all.data(), 1, all.size(), out); std::fclose(out); }
        }
      }
      if (!saved.empty()) {
        if (std::FILE* fp = open_file(saved, write ? "r+b" : "rb")) { f = std::make_unique<DiskFile>(fp); where = "disk:" + utf8(saved); }
      } else if ((f = config_.game->open(name))) {
        where = "game:" + name;
      }
      if (config_.log_files) std::fprintf(stderr, "%9.0f open %s%s\n", time_ms_, name.c_str(), f ? "" : " (not found)");
      if (!f) { c.r[EAX] = 2; set_carry(true); return; }
      int h = free_handle();
      files_[h] = {std::move(f), where, write};
      c.r[EAX] = uint32_t(h);
      set_carry(false);
      return;
    }
    case 0x3e: {
      auto it = files_.find(int(bx & 0xffff));
      if (it != files_.end()) files_.erase(it);
      set_carry(false);
      return;
    }
    case 0x3f: {  // read ECX bytes to DS:EDX
      auto it = files_.find(int(bx & 0xffff));
      if (it == files_.end()) { c.r[EAX] = 6; set_carry(true); return; }
      std::vector<uint8_t> buf(cx);
      size_t n = it->second.f->read(buf.data(), cx);
      mem_.write(ds + dx, buf.data(), n);
      c.r[EAX] = uint32_t(n);
      set_carry(false);
      return;
    }
    case 0x40: {  // write
      std::vector<uint8_t> buf(cx);
      mem_.read(ds + dx, buf.data(), cx);
      if (bx == 1 || bx == 2) { console_.append(buf.begin(), buf.end()); std::fwrite(buf.data(), 1, cx, stdout); }
      else if (auto it = files_.find(int(bx & 0xffff)); it != files_.end()) it->second.f->write(buf.data(), cx);
      c.r[EAX] = cx;
      set_carry(false);
      return;
    }
    case 0x42: {  // seek: CX:DX offset, AL origin; result in DX:AX
      auto it = files_.find(int(bx & 0xffff));
      if (it == files_.end()) { c.r[EAX] = 6; set_carry(true); return; }
      int32_t off = int32_t(((cx & 0xffff) << 16) | (dx & 0xffff));
      File& fl = *it->second.f;
      fl.seek(std::max<int64_t>(0, (al == 0 ? 0 : al == 1 ? fl.tell() : fl.size()) + off));
      uint32_t pos = uint32_t(fl.tell());
      c.r[EAX] = pos & 0xffff;
      c.r[EDX] = pos >> 16;
      set_carry(false);
      return;
    }
    case 0x4c: stop("the game ended (exit code " + std::to_string(al) + ")"); return;
    case 0x39: {  // make directory (in the write folder)
      std::error_code ec;
      fs::create_directories(write_path(read_string(dx) + "/x").parent_path(), ec);
      set_carry(false);
      return;
    }
    case 0x3a: set_carry(false); return;  // remove directory: keep it
    case 0x3b: set_carry(false); return;  // change directory: the game always uses relative names from its folder
    case 0x19: c.r[EAX] = 2; return;  // current drive C:
    case 0x47: mem_.write8(ds + c.r[ESI], 0); set_carry(false); return;  // current directory: root
    case 0x1a: dta_ = dx; set_carry(false); return;
    case 0x4e: case 0x4f: {  // find first / next
      if (ah == 0x4e) {
        std::string pat = read_string(dx);
        std::replace(pat.begin(), pat.end(), '\\', '/');
        std::string dir, mask = pat;
        if (auto sl = pat.rfind('/'); sl != std::string::npos) { dir = pat.substr(0, sl); mask = pat.substr(sl + 1); }
        find_results_.clear();
        for (const auto& [n, size] : config_.game->list(dir)) if (wildcard(mask, n)) find_results_.emplace_back(n, size);
        std::sort(find_results_.begin(), find_results_.end());
      }
      if (find_results_.empty()) { c.r[EAX] = 18; set_carry(true); return; }
      auto [found_name, found_size] = find_results_.front();
      find_results_.erase(find_results_.begin());
      std::string name = found_name;
      for (auto& ch : name) ch = char(std::toupper(static_cast<unsigned char>(ch)));
      name.resize(std::min<size_t>(name.size(), 12));
      uint32_t size = uint32_t(found_size);
      uint8_t rec[1 + 4 + 4 + 13] = {0x20};
      std::memcpy(rec + 5, &size, 4);
      std::memcpy(rec + 9, name.c_str(), name.size() + 1);
      mem_.write(ds + dta_ + 0x15, rec, 9 + name.size() + 1);
      set_carry(false);
      return;
    }
    case 0x2c: {  // time: the game's own clock follows game time, not the wall clock
      double t = time_ms_ / 1000.0 + 12 * 3600;
      int s = int(t);
      c.r[ECX] = uint32_t(((s / 3600) % 24) << 8 | ((s / 60) % 60));
      c.r[EDX] = uint32_t((s % 60) << 8 | int((t - s) * 100));
      return;
    }
    case 0x2a: case 0x0e: set_carry(false); return;
    case 0x4a: set_carry(false); return;
    case 0x48: c.r[EAX] = 0; set_carry(true); return;  // no DOS memory through INT 21h
    default: break;
  }
  char buf[96];
  std::snprintf(buf, sizeof buf, "unhandled DOS call AH=%02x at %08x", ah, c.eip);
  stop(buf);
}

void DosMachine::int31(Cpu& c) {
  const uint32_t a = c.r[EAX] & 0xffff, bx = c.r[EBX], cx = c.r[ECX];
  switch (a) {
    case 0x0400: c.r[EAX] = 0x0500; c.r[EBX] = 0x0101; c.r[ECX] = 0x0400; c.r[EDX] = 0x0f00; set_carry(false); return;
    // Descriptors live in the GDT at kGdt (the CPU reads segment bases from there).
    case 0x0000: {  // allocate CX descriptors (consecutive); first selector in AX
      const int n = std::max<int>(1, int(cx & 0xffff));
      if (next_descriptor_ + n > 512) { c.r[EAX] = 0x8011; set_carry(true); return; }
      uint16_t first = 0;
      for (int i = 0; i < n; ++i) { uint16_t sel = new_selector(0, 0); if (i == 0) first = sel; }
      c.r[EAX] = (c.r[EAX] & 0xffff0000u) | first;
      set_carry(false);
      return;
    }
    case 0x0003: c.r[EAX] = (c.r[EAX] & 0xffff0000u) | 8; set_carry(false); return;  // selector increment
    case 0x0006: {  // get segment base -> CX:DX
      const uint32_t d = kGdt + (bx & 0xfff8);
      const uint32_t base = mem_.read8(d + 2) | mem_.read8(d + 3) << 8 | mem_.read8(d + 4) << 16 | uint32_t(mem_.read8(d + 7)) << 24;
      c.r[ECX] = base >> 16; c.r[EDX] = base & 0xffff;
      set_carry(false);
      return;
    }
    case 0x0007: {  // set segment base CX:DX
      const uint32_t d = kGdt + (bx & 0xfff8), base = ((cx & 0xffff) << 16) | (c.r[EDX] & 0xffff);
      mem_.write8(d + 2, uint8_t(base)); mem_.write8(d + 3, uint8_t(base >> 8));
      mem_.write8(d + 4, uint8_t(base >> 16)); mem_.write8(d + 7, uint8_t(base >> 24));
      reload_segments();
      set_carry(false);
      return;
    }
    case 0x0008: {  // set segment limit CX:DX (page granular above 1 MB)
      const uint32_t d = kGdt + (bx & 0xfff8);
      uint32_t limit = ((cx & 0xffff) << 16) | (c.r[EDX] & 0xffff);
      uint8_t flags = mem_.read8(d + 6) & 0x70;
      if (limit > 0xfffff) { limit >>= 12; flags |= 0x80; }
      mem_.write8(d, uint8_t(limit)); mem_.write8(d + 1, uint8_t(limit >> 8));
      mem_.write8(d + 6, uint8_t(flags | ((limit >> 16) & 15)));
      set_carry(false);
      return;
    }
    case 0x0009: {  // set access rights: CL = type byte, CH bits 4-7 = granularity/size flags
      const uint32_t d = kGdt + (bx & 0xfff8);
      mem_.write8(d + 5, uint8_t(cx));
      mem_.write8(d + 6, uint8_t((mem_.read8(d + 6) & 0x0f) | ((cx >> 8) & 0xf0)));
      set_carry(false);
      return;
    }
    case 0x000a: {  // create a data alias of a (code) descriptor
      uint8_t desc[8];
      mem_.read(kGdt + (bx & 0xfff8), desc, 8);
      desc[5] = 0x93;
      uint16_t sel = new_selector(0, 0);
      mem_.write(kGdt + sel, desc, 8);
      c.r[EAX] = (c.r[EAX] & 0xffff0000u) | sel;
      set_carry(false);
      return;
    }
    case 0x000b: {  // copy a descriptor to ES:EDI
      uint8_t desc[8];
      mem_.read(kGdt + (bx & 0xfff8), desc, 8);
      mem_.write(c.seg[ES].base + c.r[EDI], desc, 8);
      set_carry(false);
      return;
    }
    case 0x000c: {  // set a descriptor from ES:EDI
      uint8_t desc[8];
      mem_.read(c.seg[ES].base + c.r[EDI], desc, 8);
      mem_.write(kGdt + (bx & 0xfff8), desc, 8);
      reload_segments();
      set_carry(false);
      return;
    }
    case 0x0101: case 0x0001: case 0x000d: set_carry(false); return;
    case 0x0900: case 0x0901: case 0x0902: c.r[EAX] = 0x0901; return;  // interrupt state: "were enabled"
    case 0x0600: case 0x0601: case 0x0602: case 0x0603:
    case 0x0201: case 0x0203: case 0x0301:
      set_carry(false);
      return;
    case 0x0204: {  // get protected-mode vector -> CX:EDX
      FarPtr v = vectors_.count(0x100 + (bx & 0xff)) ? vectors_[0x100 + (bx & 0xff)] : FarPtr{kIretStub, 0x08};
      c.r[ECX] = v.selector; c.r[EDX] = v.offset;
      set_carry(false);
      return;
    }
    case 0x0205: vectors_[0x100 + (bx & 0xff)] = {c.r[EDX], uint16_t(cx)}; set_carry(false); return;  // CX:EDX
    case 0x0200: c.r[ECX] = 0; c.r[EDX] = 0; set_carry(false); return;
    case 0x0501: {  // allocate memory block BX:CX bytes -> address BX:CX, handle SI:DI
      uint32_t size = ((bx & 0xffff) << 16) | (cx & 0xffff);
      uint32_t at = heap_alloc(size);
      if (!at) { c.r[EAX] = (c.r[EAX] & 0xffff0000u) | 0x8013; set_carry(true); return; }
      c.r[EBX] = at >> 16; c.r[ECX] = at & 0xffff; c.r[ESI] = at >> 16; c.r[EDI] = at & 0xffff;
      set_carry(false);
      return;
    }
    case 0x0502: {  // free memory block SI:DI
      const uint32_t handle = ((c.r[ESI] & 0xffff) << 16) | (c.r[EDI] & 0xffff);
      if (!heap_free(handle)) { c.r[EAX] = (c.r[EAX] & 0xffff0000u) | 0x8023; set_carry(true); return; }
      set_carry(false);
      return;
    }
    case 0x0503: {  // resize memory block SI:DI to BX:CX bytes (may move)
      const uint32_t handle = ((c.r[ESI] & 0xffff) << 16) | (c.r[EDI] & 0xffff);
      const uint32_t size = ((bx & 0xffff) << 16) | (cx & 0xffff);
      auto it = blocks_.find(handle);
      if (it == blocks_.end()) { c.r[EAX] = (c.r[EAX] & 0xffff0000u) | 0x8023; set_carry(true); return; }
      uint32_t at = heap_alloc(size);
      if (!at) { c.r[EAX] = (c.r[EAX] & 0xffff0000u) | 0x8013; set_carry(true); return; }
      std::vector<uint8_t> buf(std::min(size, it->second));
      mem_.read(handle, buf.data(), buf.size());
      mem_.write(at, buf.data(), buf.size());
      heap_free(handle);
      c.r[EBX] = at >> 16; c.r[ECX] = at & 0xffff; c.r[ESI] = at >> 16; c.r[EDI] = at & 0xffff;
      set_carry(false);
      return;
    }
    case 0x0500: {  // free memory information (48-byte structure at ES:EDI)
      uint32_t largest = 0, total = 0;
      for (const auto& [a, n] : free_) { largest = std::max(largest, n); total += n; }
      uint32_t info[12];
      for (auto& v : info) v = 0xffffffffu;
      info[0] = largest; info[1] = largest / 4096; info[2] = largest / 4096;
      info[4] = total / 4096; info[5] = kHeapSize / 4096; info[6] = total / 4096; info[8] = 0;
      mem_.write(c.seg[ES].base + c.r[EDI], info, sizeof info);
      set_carry(false);
      return;
    }
    case 0x0002: {  // selector for a real-mode segment (BX)
      const uint32_t base = (bx & 0xffff) << 4;
      c.r[EAX] = (c.r[EAX] & 0xffff0000u) | new_selector(base, 0xffff);
      set_carry(false);
      return;
    }
    case 0x0702: case 0x0703: case 0x0801: case 0x0004: case 0x0005:  // paging hints, unmap, (un)lock selector
      set_carry(false);
      return;
    case 0x0800: {  // map physical memory (the video frame buffer)
      uint32_t phys = ((bx & 0xffff) << 16) | (cx & 0xffff);
      uint32_t lin = phys < 0x1000000 ? kVideoMemory + phys : kFrame;
      c.r[EBX] = lin >> 16; c.r[ECX] = lin & 0xffff;
      set_carry(false);
      return;
    }
    case 0x0100: {  // allocate DOS memory: real-mode segment in AX, selector in DX
      uint32_t para = bx & 0xffff;
      uint32_t at = dos_mem_next_;
      dos_mem_next_ += (para * 16 + 0xff) & ~0xffu;
      c.r[EAX] = at >> 4;
      c.r[EDX] = new_selector(at, para * 16 - 1);
      set_carry(false);
      return;
    }
    case 0x0300: real_mode_int(c, c.seg[ES].base + c.r[EDI]); return;
    default: break;
  }
  char buf[96];
  std::snprintf(buf, sizeof buf, "unhandled DPMI call %04x at %08x", a, c.eip);
  stop(buf);
}

// DPMI 0300h: the game asks for a real-mode interrupt; registers are in a structure.
// Only the VESA calls are needed.
void DosMachine::real_mode_int(Cpu& c, uint32_t regs) {
  const uint32_t rax = mem_.read32(regs + 0x1c), rcx = mem_.read32(regs + 0x18), rdi = mem_.read32(regs + 0x00);
  const uint32_t res = mem_.read16(regs + 0x22);
  const uint32_t buffer = (res << 4) + (rdi & 0xffff);
  const int vec = c.r[EBX] & 0xff;
  bool ok = true;
  if (vec == 0x10 && (rax & 0xffff) == 0x4f00) {  // VBE controller information
    uint8_t blk[256] = {'V', 'E', 'S', 'A', 0x00, 0x02};
    blk[10] = 1;  // capabilities
    const uint32_t list = buffer + 0x80;
    const uint16_t list_off = uint16_t(((rdi & 0xffff) + 0x80) & 0xf), list_seg = uint16_t(list >> 4);
    std::memcpy(blk + 14, &list_off, 2);
    std::memcpy(blk + 16, &list_seg, 2);
    blk[18] = 64;  // 64 x 64 KB of video memory
    mem_.write(buffer, blk, sizeof blk);
    std::vector<uint16_t> modes;
    for (const auto& m : kModes) modes.push_back(uint16_t(m.number));
    modes.push_back(0xffff);
    mem_.write(list, modes.data(), modes.size() * 2);
    mem_.write32(regs + 0x1c, (rax & 0xffff0000u) | 0x4f);
  } else if (vec == 0x10 && (rax & 0xffff) == 0x4f01) {  // VBE mode information
    const VideoMode* vm = find_mode(int(rcx & 0x1ff));
    uint32_t v = 0x14f;
    if (vm) {
      const int bpp = bytes_per_pixel(vm->bits);
      uint8_t blk[256] = {};
      auto put16 = [&](int o, uint16_t x) { std::memcpy(blk + o, &x, 2); };
      put16(0, 0x9b);                // mode attributes: supported, colour, graphics, (bit 7: linear buffer)
      blk[2] = 7; blk[3] = 7;        // window A/B attributes
      put16(4, 64); put16(6, 64);    // granularity and size in KB
      put16(8, 0xa000);              // window A segment
      put16(14, 0xa000);             // (window function pointer segment)
      put16(16, uint16_t(vm->width * bpp));  // bytes per scan line
      put16(18, uint16_t(vm->width)); put16(20, uint16_t(vm->height));
      blk[22] = 8; blk[23] = 16;     // character cell
      blk[24] = 1;                   // planes
      blk[25] = uint8_t(vm->bits);
      blk[26] = 1;                   // banks
      blk[27] = vm->bits == 8 ? 4 : 6;  // memory model: packed pixel or direct colour
      blk[28] = 0; blk[29] = 1;      // bank size, image pages
      if (vm->bits == 15) { blk[31] = 5; blk[32] = 10; blk[33] = 5; blk[34] = 5; blk[35] = 5; blk[36] = 0; }
      if (vm->bits == 16) { blk[31] = 5; blk[32] = 11; blk[33] = 6; blk[34] = 5; blk[35] = 5; blk[36] = 0; }
      if (vm->bits == 24) { blk[31] = 8; blk[32] = 16; blk[33] = 8; blk[34] = 8; blk[35] = 8; blk[36] = 0; }
      const uint32_t lfb = kLfbPhysical;
      std::memcpy(blk + 0x28, &lfb, 4);
      mem_.write(buffer, blk, sizeof blk);
      v = 0x4f;
    }
    mem_.write32(regs + 0x1c, (rax & 0xffff0000u) | v);
  } else if (vec == 0x10 && (rax & 0xffff) == 0x4f02) {  // set VBE mode (number in BX)
    set_mode(int(mem_.read32(regs + 0x10) & 0xffff));
    mem_.write32(regs + 0x1c, (rax & 0xffff0000u) | 0x4f);
  } else if (vec == 0x10 && ((rax >> 8) & 0xff) == 0) {  // set an old BIOS mode (13h graphics, 03h text)
    set_mode(int(rax & 0x7f) | int(rax & 0x80) << 8);
  } else {
    ok = false;
  }
  if (ok) { mem_.write16(regs + 0x20, 0); set_carry(false); return; }
  char buf[96];
  std::snprintf(buf, sizeof buf, "unhandled real-mode interrupt %02x ax=%04x", vec, rax & 0xffff);
  stop(buf);
}

void DosMachine::int10(Cpu& c) {
  const uint32_t ax = c.r[EAX] & 0xffff, bx = c.r[EBX], dx = c.r[EDX];
  if (ax == 0x4f05) {
    if (((bx >> 8) & 0xff) == 0) bank_switch(dx & 0xffff);
    else c.r[EDX] = (dx & 0xffff0000u) | bank_;
  }
  if (ax == 0x4f02) set_mode(int(bx & 0xffff));
  if (ax == 0x4f08) {  // DAC palette width: 6 bits (VGA) or 8 bits per colour component
    if ((bx & 0xff) == 0) dac_bits_ = ((bx >> 8) & 0xff) >= 8 ? 8 : 6;
    c.r[EBX] = (bx & 0xffff00ffu) | uint32_t(dac_bits_) << 8;
  }
  switch (ax) {
    case 0x4f02: case 0x4f05: case 0x4f06: case 0x4f07: case 0x4f08: case 0x4f09: case 0x4f0a:
      c.r[EAX] = 0x4f;
      return;
    default: break;
  }
  switch (ax >> 8) {
    case 0x0f: c.r[EAX] = 0x5003; return;  // current mode: 80-column text
    case 0x00: set_mode(int(c.r[EAX] & 0x7f) | int(c.r[EAX] & 0x80) << 8); return;
    case 0x01: case 0x02: return;
    default: break;
  }
  char buf[96];
  std::snprintf(buf, sizeof buf, "unhandled video BIOS call %04x at %08x", ax, c.eip);
  stop(buf);
}

void DosMachine::int33(Cpu& c) {
  const uint32_t ax = c.r[EAX] & 0xffff, bx = c.r[EBX] & 0xffff, cx = c.r[ECX] & 0xffff, dx = c.r[EDX] & 0xffff;
  switch (ax) {
    case 0x00: c.r[EAX] = 0xffff; c.r[EBX] = 2; return;  // driver present, two buttons
    case 0x03: c.r[EBX] = uint32_t(mouse_buttons_); c.r[ECX] = uint32_t(mouse_x_); c.r[EDX] = uint32_t(mouse_y_); return;
    case 0x04: mouse_x_ = int(cx); mouse_y_ = int(dx); return;
    case 0x05: case 0x06: {  // button press / release information
      const int b = bx & 1;
      const bool press = ax == 0x05;
      c.r[EAX] = uint32_t(mouse_buttons_);
      c.r[EBX] = uint32_t(press ? press_count_[b] : release_count_[b]);
      c.r[ECX] = uint32_t(press ? press_x_[b] : release_x_[b]);
      c.r[EDX] = uint32_t(press ? press_y_[b] : release_y_[b]);
      (press ? press_count_[b] : release_count_[b]) = 0;
      return;
    }
    case 0x07: mouse_max_x_ = int(dx); return;
    case 0x08: mouse_max_y_ = int(dx); return;
    case 0x0c: mouse_handler_ = {c.r[EDX], c.seg[ES].selector}; mouse_mask_ = cx; return;  // ES:EDX
    default: return;  // show/hide cursor, sensitivity, driver info: nothing to do
  }
}

// ---------------------------------------------------------------- ports

uint32_t DosMachine::port_in(Cpu& c, uint16_t port, int) {
  ++outside_events_;
  if (config_.log_calls && port != 0x3da && port != 0x3c9 && port != 0x60)
    std::fprintf(stderr, "in  %03x eip=%08x\n", port, c.eip);
  if (sb_.handles(port)) return sb_.in(port);
  switch (port) {
    case 0x21: return pic_mask_;
    case 0x3da: retrace_ = !retrace_; return retrace_ ? 8 : 0;  // vertical retrace, toggling
    case 0x60: return key_port_;
    case 0x3c9: {
      uint8_t v = palette_[dac_read_index_][dac_read_component_];
      if (++dac_read_component_ == 3) { dac_read_component_ = 0; ++dac_read_index_; }
      return v;
    }
    default: return 0;
  }
}

void DosMachine::port_out(Cpu& c, uint16_t port, int, uint32_t value) {
  ++outside_events_;
  if (config_.log_calls && port != 0x3c8 && port != 0x3c9)
    std::fprintf(stderr, "out %03x %02x eip=%08x\n", port, value & 0xff, c.eip);
  if (sb_.handles(port)) { sb_.out(port, uint8_t(value)); return; }
  switch (port) {
    case 0x21: pic_mask_ = uint8_t(value); return;
    case 0x3c8: dac_index_ = uint8_t(value); dac_component_ = 0; return;
    case 0x3c7: dac_read_index_ = uint8_t(value); dac_read_component_ = 0; return;
    case 0x3c9:
      palette_[dac_index_][dac_component_] = uint8_t(dac_bits_ == 8 ? value : value & 63);
      if (++dac_component_ == 3) { dac_component_ = 0; ++dac_index_; }
      return;
    case 0x43: pit_low_byte_next_ = true; return;  // PIT mode: the next two writes to 40h are the divisor
    case 0x40:
      if (pit_low_byte_next_) { pit_latch_ = uint16_t(value & 0xff); pit_low_byte_next_ = false; }
      else { pit_latch_ |= uint16_t((value & 0xff) << 8); pit_divisor_ = pit_latch_ ? pit_latch_ : 65536; pit_low_byte_next_ = true; }
      return;
    default: return;  // interrupt controller acknowledgements, speaker: nothing to do
  }
}

// ---------------------------------------------------------------- saving and restoring

namespace {
struct Writer {
  std::ofstream& o;
  template <typename T> void put(const T& v) { o.write(reinterpret_cast<const char*>(&v), sizeof v); }
  void str(const std::string& s) { put(uint32_t(s.size())); o.write(s.data(), std::streamsize(s.size())); }
};
struct Reader {
  std::ifstream& i;
  template <typename T> T get() { T v{}; i.read(reinterpret_cast<char*>(&v), sizeof v); if (!i) throw std::runtime_error("state file is damaged"); return v; }
  std::string str() { uint32_t n = get<uint32_t>(); std::string s(n, '\0'); i.read(s.data(), n); return s; }
};
constexpr uint32_t kStateMagic = 0x34534641;     // "AFS4": AFS3 + files from the game copy (see game_files.h)
constexpr uint32_t kStateMagic3 = 0x33534641;    // "AFS3": AFS2 + sound card and interrupt mask
constexpr uint32_t kStateMagicOld = 0x32534641;  // "AFS2" (no sound card: loads silent)
}  // namespace

void DosMachine::save_state(const fs::path& file) const {
  std::ofstream o(file, std::ios::binary);
  Writer w{o};
  w.put(kStateMagic);
  // memory: runs of pages, zero pages are not stored
  std::vector<std::pair<uint32_t, const uint8_t*>> pages;
  mem_.for_each_page([&](uint32_t a, const uint8_t* p) {
    if (a < kWindow || a >= kWindow + 0x10000) pages.emplace_back(a, p);  // the window is re-made on load
  });
  w.put(uint32_t(pages.size()));
  for (auto& [a, p] : pages) {
    bool data = false;
    for (uint32_t k = 0; k < Memory::kPageSize && !data; ++k) data = p[k] != 0;
    w.put(a); w.put(uint8_t(data));
    if (data) o.write(reinterpret_cast<const char*>(p), Memory::kPageSize);
  }
  // processor
  const Cpu& c = cpu_;
  for (uint32_t v : c.r) w.put(v);
  w.put(c.eip); w.put(c.eflags); w.put(c.gdt_base); w.put(c.gdt_limit); w.put(c.instructions);
  for (const auto& sg : c.seg) { w.put(sg.selector); w.put(sg.base); }
  for (double v : c.fpu.st_regs) w.put(v);
  w.put(c.fpu.control); w.put(c.fpu.status); w.put(c.fpu.empty); w.put(int32_t(c.fpu.top));
  // DOS
  w.put(uint32_t(files_.size()));
  for (const auto& [h, f] : files_) { w.put(int32_t(h)); w.str(f.where); w.put(uint8_t(f.write)); w.put(int64_t(f.f->tell())); }
  w.put(dta_);
  w.put(uint32_t(find_results_.size()));
  for (const auto& [n, size] : find_results_) { w.str(n); w.put(size); }
  // DPMI
  w.put(uint32_t(blocks_.size())); for (auto [a, n] : blocks_) { w.put(a); w.put(n); }
  w.put(uint32_t(free_.size())); for (auto [a, n] : free_) { w.put(a); w.put(n); }
  w.put(dos_mem_next_); w.put(int32_t(next_descriptor_));
  w.put(uint32_t(vectors_.size())); for (auto [n, h] : vectors_) { w.put(int32_t(n)); w.put(h.offset); w.put(h.selector); }
  // video
  w.put(bank_); w.put(dac_index_); w.put(dac_component_); w.put(dac_read_index_); w.put(dac_read_component_);
  w.put(palette_); w.put(uint8_t(retrace_)); w.put(int32_t(dac_bits_)); w.put(int32_t(mode_));
  // mouse
  w.put(int32_t(mouse_x_)); w.put(int32_t(mouse_y_)); w.put(int32_t(mouse_buttons_));
  w.put(int32_t(mouse_max_x_)); w.put(int32_t(mouse_max_y_)); w.put(mouse_handler_.offset); w.put(mouse_handler_.selector); w.put(mouse_mask_);
  // timer, keyboard, console
  w.put(pit_divisor_); w.put(uint8_t(pit_low_byte_next_)); w.put(pit_latch_);
  w.put(time_ms_); w.put(next_tick_ms_); w.put(uint8_t(timer_pending_)); w.put(ticks_delivered_);
  w.put(key_port_); w.put(uint8_t(key_pending_));
  w.str(console_);
  w.str(sb_.state()); w.put(uint8_t(sb_irq_pending_)); w.put(pic_mask_);
}

void DosMachine::load_state(const fs::path& file) {
  std::ifstream i(file, std::ios::binary);
  if (!i) throw std::runtime_error("cannot open " + file.string());
  Reader r{i};
  const uint32_t magic = r.get<uint32_t>();
  if (magic != kStateMagic && magic != kStateMagic3 && magic != kStateMagicOld) throw std::runtime_error("not an OpenAFU state file");
  const uint32_t pages = r.get<uint32_t>();
  std::vector<uint8_t> buf(Memory::kPageSize);
  for (uint32_t k = 0; k < pages; ++k) {
    uint32_t a = r.get<uint32_t>();
    mem_.map(a, Memory::kPageSize);
    if (r.get<uint8_t>()) { i.read(reinterpret_cast<char*>(buf.data()), Memory::kPageSize); mem_.write(a, buf.data(), buf.size()); }
    else { std::fill(buf.begin(), buf.end(), 0); mem_.write(a, buf.data(), buf.size()); }
  }
  Cpu& c = cpu_;
  for (uint32_t& v : c.r) v = r.get<uint32_t>();
  c.eip = r.get<uint32_t>(); c.eflags = r.get<uint32_t>(); c.gdt_base = r.get<uint32_t>(); c.gdt_limit = r.get<uint32_t>();
  c.instructions = r.get<uint64_t>();
  for (auto& sg : c.seg) { sg.selector = r.get<uint16_t>(); sg.base = r.get<uint32_t>(); }
  for (double& v : c.fpu.st_regs) v = r.get<double>();
  c.fpu.control = r.get<uint16_t>(); c.fpu.status = r.get<uint16_t>(); c.fpu.empty = r.get<uint8_t>(); c.fpu.top = r.get<int32_t>();
  files_.clear();
  for (uint32_t n = r.get<uint32_t>(); n; --n) {
    int h = r.get<int32_t>();
    std::string p = r.str();
    bool write = r.get<uint8_t>();
    int64_t pos = r.get<int64_t>();
    std::unique_ptr<File> f;
    if (p.rfind("game:", 0) == 0) f = config_.game->open(p.substr(5));
    else {
      const std::string d = p.rfind("disk:", 0) == 0 ? p.substr(5) : p;  // AFS2/3 kept plain paths
      if (std::FILE* fp = open_file(fs::path(std::u8string(d.begin(), d.end())), write ? "r+b" : "rb")) f = std::make_unique<DiskFile>(fp);
    }
    if (f) {
      f->seek(pos);
      files_[h] = {std::move(f), p, write};
    }
  }
  dta_ = r.get<uint32_t>();
  find_results_.clear();
  for (uint32_t n = r.get<uint32_t>(); n; --n) {
    std::string p = r.str();
    int64_t size = magic == kStateMagic ? r.get<int64_t>() : 0;
    if (magic != kStateMagic) p = utf8(fs::path(std::u8string(p.begin(), p.end())).filename());
    find_results_.emplace_back(p, size);
  }
  blocks_.clear(); for (uint32_t n = r.get<uint32_t>(); n; --n) { uint32_t a = r.get<uint32_t>(); blocks_[a] = r.get<uint32_t>(); }
  free_.clear(); for (uint32_t n = r.get<uint32_t>(); n; --n) { uint32_t a = r.get<uint32_t>(); free_[a] = r.get<uint32_t>(); }
  dos_mem_next_ = r.get<uint32_t>(); next_descriptor_ = r.get<int32_t>();
  vectors_.clear(); for (uint32_t n = r.get<uint32_t>(); n; --n) { int v = r.get<int32_t>(); FarPtr f; f.offset = r.get<uint32_t>(); f.selector = r.get<uint16_t>(); vectors_[v] = f; }
  bank_ = r.get<uint32_t>(); dac_index_ = r.get<uint8_t>(); dac_component_ = r.get<uint8_t>();
  dac_read_index_ = r.get<uint8_t>(); dac_read_component_ = r.get<uint8_t>();
  palette_ = r.get<decltype(palette_)>(); retrace_ = r.get<uint8_t>(); dac_bits_ = r.get<int32_t>(); mode_ = r.get<int32_t>();
  mouse_x_ = r.get<int32_t>(); mouse_y_ = r.get<int32_t>(); mouse_buttons_ = r.get<int32_t>();
  mouse_max_x_ = r.get<int32_t>(); mouse_max_y_ = r.get<int32_t>(); mouse_handler_.offset = r.get<uint32_t>(); mouse_handler_.selector = r.get<uint16_t>(); mouse_mask_ = r.get<uint32_t>();
  pit_divisor_ = r.get<uint32_t>(); pit_low_byte_next_ = r.get<uint8_t>(); pit_latch_ = r.get<uint16_t>();
  time_ms_ = r.get<double>(); next_tick_ms_ = r.get<double>(); timer_pending_ = r.get<uint8_t>(); ticks_delivered_ = r.get<uint64_t>();
  key_port_ = r.get<uint8_t>(); key_pending_ = r.get<uint8_t>();
  console_ = r.str();
  if (magic != kStateMagicOld) {
    sb_.set_state(r.str());
    sb_irq_pending_ = r.get<uint8_t>() != 0;
    pic_mask_ = r.get<uint8_t>();
  }
  bank_switch(bank_);  // the window is an alias of the frame buffer, not separate memory
  cpu_.watch_address = find_game_clock();
  cpu_.watch_max_gap = kWaitingGap;
  mouse_events_.clear();
  keys_.clear();
  fs::create_directories(config_.write_folder);
}

}  // namespace afu::dos
