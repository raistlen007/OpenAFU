// SPDX-License-Identifier: GPL-3.0-or-later
// OpenAFU's window: runs the original game program from the player's own copy of the game
// (see docs/engine/machine.md) and shows it in a normal, resizable window.
// F11 or Alt+Enter switches to borderless fullscreen and back (never exclusive fullscreen).
// F12 saves a snapshot of the running game (save/snapshot.state) for finding problems; one
// is also saved when the window is closed (save/last.state).
//
// OpenAFU is portable: everything it writes stays next to the program.
//   openafu.ini   "game=<folder, CD drive or CD image>" (asked for on the first start; hold Shift
//                 while starting to choose again), and options: "skip_title=0" makes the title
//                 card wait as in the original (by default any key or click ends it and the
//                 Spectrum HoloByte logo follows), "cpu=<instructions per ms>" fixes the
//                 emulated processor speed (default: adapts), "hires3d=0" leaves the space
//                 combat's 3D to the game (original resolution) instead of the graphics card.
//                 Developers can instead give
//                 "program=<STTNG.OVL>" and "data=<folder>" lines.
//   save/         the game's own settings file (sttng.ini) and saved games. The original
//                 game files are never changed.
//   openafu.log   what happened: where the game was found, speed, and why the game stopped. The
//                 log of the run before is kept as openafu-previous.log.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cstdlib>
#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "afu/dos/dos_machine.h"
#include "afu/dos/scene3d.h"
#include "afu/dos/shadow.h"
#include "gl_view.h"

namespace fs = std::filesystem;

namespace {

constexpr int kW = afu::dos::DosMachine::kWidth, kH = afu::dos::DosMachine::kHeight;
constexpr double kSoundAhead = 150.0;  // ms of sound kept queued while the game makes sound
// Emulated processor speed in instructions per game millisecond. The game was made for a
// 486 DX2-66 (roughly 25-30 million instructions a second). By default ("cpu=auto") the speed
// adapts: while the game is busy (3D combat, redrawing) and the host has time to spare it is
// raised, up to kCpuMax, and lowered as soon as the host needs more than about half of real time.
// Waiting loops cost nothing (they are skipped), so a fast emulated processor only shows where
// the game has real work. "cpu=<number>" fixes the speed instead.
uint32_t g_instructions_per_ms = 30000;
bool g_cpu_auto = true;
bool g_skip_title = true;  // any key or click ends the title card (openafu.ini skip_title=0: only Esc, as originally)
// Native functions: "native=shadow|replace|off" for all, "native.<name>=..." for one (see shadow.h).
std::map<std::string, afu::dos::Shadow::Mode> g_native_modes;
int g_hires3d = -1;        // space combat 3D: -1 as sharp as the window, 0 original, n times the original resolution
constexpr double kCpuMin = 30000, kCpuMax = 400000;

// UTF-8 text <-> paths (folder names may contain any characters).
fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string to_utf8(const fs::path& p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }

fs::path program_folder() {
  const char* p = SDL_GetBasePath();  // owned by SDL
  return p ? from_utf8(p) : fs::current_path();
}

std::ofstream g_log;
std::mutex g_log_mutex;
void log_line(const std::string& s) {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  if (g_log) { g_log << s << std::endl; }
  SDL_Log("%s", s.c_str());
}

// Collect the game folder and its subfolders (two levels), and find STTNG.OVL among them.

// PC keyboard scan codes (set 1) for SDL keys. 0x100 marks keys sent with an 0xE0 prefix.
int scancode_for(SDL_Scancode s) {
  if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) {
    static const uint8_t letters[26] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                        0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
    return letters[s - SDL_SCANCODE_A];
  }
  if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_0) return 0x02 + (s - SDL_SCANCODE_1);
  if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F10) return 0x3b + (s - SDL_SCANCODE_F1);
  switch (s) {
    case SDL_SCANCODE_ESCAPE: return 0x01;
    case SDL_SCANCODE_MINUS: return 0x0c;
    case SDL_SCANCODE_EQUALS: return 0x0d;
    case SDL_SCANCODE_BACKSPACE: return 0x0e;
    case SDL_SCANCODE_TAB: return 0x0f;
    case SDL_SCANCODE_LEFTBRACKET: return 0x1a;
    case SDL_SCANCODE_RIGHTBRACKET: return 0x1b;
    case SDL_SCANCODE_RETURN: return 0x1c;
    case SDL_SCANCODE_LCTRL: return 0x1d;
    case SDL_SCANCODE_SEMICOLON: return 0x27;
    case SDL_SCANCODE_APOSTROPHE: return 0x28;
    case SDL_SCANCODE_GRAVE: return 0x29;
    case SDL_SCANCODE_LSHIFT: return 0x2a;
    case SDL_SCANCODE_BACKSLASH: return 0x2b;
    case SDL_SCANCODE_COMMA: return 0x33;
    case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_SLASH: return 0x35;
    case SDL_SCANCODE_RSHIFT: return 0x36;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
    case SDL_SCANCODE_LALT: return 0x38;
    case SDL_SCANCODE_SPACE: return 0x39;
    case SDL_SCANCODE_CAPSLOCK: return 0x3a;
    case SDL_SCANCODE_KP_7: return 0x47;
    case SDL_SCANCODE_KP_8: return 0x48;
    case SDL_SCANCODE_KP_9: return 0x49;
    case SDL_SCANCODE_KP_MINUS: return 0x4a;
    case SDL_SCANCODE_KP_4: return 0x4b;
    case SDL_SCANCODE_KP_5: return 0x4c;
    case SDL_SCANCODE_KP_6: return 0x4d;
    case SDL_SCANCODE_KP_PLUS: return 0x4e;
    case SDL_SCANCODE_KP_1: return 0x4f;
    case SDL_SCANCODE_KP_2: return 0x50;
    case SDL_SCANCODE_KP_3: return 0x51;
    case SDL_SCANCODE_KP_0: return 0x52;
    case SDL_SCANCODE_KP_PERIOD: return 0x53;
    case SDL_SCANCODE_F12: return 0x58;
    case SDL_SCANCODE_UP: return 0x148;
    case SDL_SCANCODE_DOWN: return 0x150;
    case SDL_SCANCODE_LEFT: return 0x14b;
    case SDL_SCANCODE_RIGHT: return 0x14d;
    case SDL_SCANCODE_HOME: return 0x147;
    case SDL_SCANCODE_END: return 0x14f;
    case SDL_SCANCODE_PAGEUP: return 0x149;
    case SDL_SCANCODE_PAGEDOWN: return 0x151;
    case SDL_SCANCODE_INSERT: return 0x152;
    case SDL_SCANCODE_DELETE: return 0x153;
    case SDL_SCANCODE_RCTRL: return 0x11d;
    case SDL_SCANCODE_RALT: return 0x138;
    case SDL_SCANCODE_KP_ENTER: return 0x11c;
    case SDL_SCANCODE_KP_DIVIDE: return 0x135;
    default: return 0;
  }
}

struct FolderChoice { bool done = false; std::string path; };

void SDLCALL folder_chosen(void* user, const char* const* list, int) {
  auto* c = static_cast<FolderChoice*>(user);
  if (list && list[0]) c->path = list[0];
  c->done = true;
}

void fail(SDL_Window* w, const std::string& msg) {
  log_line("error: " + msg);
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU", msg.c_str(), w);
}

}  // namespace

// Is Shift held down right now? SDL only knows keys pressed while its window has the focus, and
// the player presses Shift before OpenAFU's window exists, so ask the system directly.
bool shift_held() {
#ifdef _WIN32
  return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
#else
  SDL_PumpEvents();
  return (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
#endif
}

int main(int, char**) {
  const bool shift_at_start = shift_held();  // "choose the game again"
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  // The picture is drawn with OpenGL (gl_view.h: the space combat's 3D on the graphics card, with
  // smoothed edges); if the graphics driver cannot, with SDL's own renderer.
#ifndef AFU_VERSION
#define AFU_VERSION "development"
#endif
  const char* title = "OpenAFU " AFU_VERSION " - Star Trek: The Next Generation, A Final Unity";
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
  SDL_Window* window = SDL_CreateWindow(title, kW * 2, kH * 2, SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL);
  if (!window) {  // no smoothing then
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
    window = SDL_CreateWindow(title, kW * 2, kH * 2, SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL);
  }
  if (!window) window = SDL_CreateWindow(title, kW * 2, kH * 2, SDL_WINDOW_RESIZABLE);
  afu::platform::GlView glview;
  std::string gl_problem;
  const bool use_gl = window && !std::getenv("AFU_NO_GL") && glview.init(window);
  if (!use_gl) gl_problem = glview.error();
  if (use_gl) SDL_GL_SetSwapInterval(1);
  SDL_Renderer* renderer = window && !use_gl ? SDL_CreateRenderer(window, nullptr) : nullptr;
  if (!window || (!use_gl && !renderer)) {
    SDL_Log("window failed: %s", SDL_GetError());
    SDL_Quit();
    return 1;
  }
  SDL_Texture* texture = nullptr;
  if (renderer) {
    SDL_SetRenderLogicalPresentation(renderer, kW, kH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(renderer, 1);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, kW, kH);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
  }

  const fs::path base = program_folder();
  {
    std::error_code ec;  // keep the previous run's log
    fs::rename(base / "openafu.log", base / "openafu-previous.log", ec);
  }
  g_log.open(base / "openafu.log");
  log_line("OpenAFU " AFU_VERSION);
  const fs::path ini = base / "openafu.ini";
  // openafu.ini: "game=<what the player picked>", options, and for developers "program=" + "data=".
  std::vector<std::string> ini_lines;
  fs::path picked, program;
  std::vector<fs::path> folders;
  {
    std::ifstream in(ini);
    std::string line;
    while (std::getline(in, line)) {
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
      ini_lines.push_back(line);
      if (line.rfind("game=", 0) == 0) picked = from_utf8(line.substr(5));
      else if (line.rfind("program=", 0) == 0) program = from_utf8(line.substr(8));
      else if (line.rfind("data=", 0) == 0) folders.push_back(from_utf8(line.substr(5)));
      else if (line.rfind("cpu=", 0) == 0 && line.rfind("cpu=auto", 0) != 0) {
        g_instructions_per_ms = uint32_t(std::clamp(std::atoi(line.c_str() + 4), 5000, 500000));
        g_cpu_auto = false;
      } else if (line == "skip_title=1") g_skip_title = true;
      else if (line == "skip_title=0") g_skip_title = false;
      else if (line.rfind("native", 0) == 0 && line.find('=') != std::string::npos) {
        const size_t eq = line.find('=');
        const std::string key = line.substr(0, eq), v = line.substr(eq + 1);
        const auto mode = v == "replace" ? afu::dos::Shadow::Mode::Replace
                          : v == "shadow" ? afu::dos::Shadow::Mode::Shadow : afu::dos::Shadow::Mode::Off;
        if (key == "native") g_native_modes["*"] = mode;
        else if (key.rfind("native.", 0) == 0) g_native_modes[key.substr(7)] = mode;
      } else if (line.rfind("hires3d=", 0) == 0) {
        const std::string v = line.substr(8);
        g_hires3d = v == "auto" ? -1 : std::clamp(std::atoi(v.c_str()), 0, 6);
        if (g_hires3d == 1) g_hires3d = 0;
      }
    }
  }
  std::shared_ptr<afu::dos::GameFiles> game;
  std::string report;
  std::error_code ec;
  if (!program.empty() && fs::is_regular_file(program, ec) && !folders.empty()) {
    game = afu::dos::GameFiles::from_folders(program, folders);
  } else {
    // Holding Shift while OpenAFU starts asks for the game again.
    const bool ask = shift_at_start || shift_held();
    if (!picked.empty() && !ask) game = afu::dos::GameFiles::detect(picked, report);
    if (!game && !picked.empty() && !ask) fail(window, "OpenAFU could not use the game copy it used before (" + to_utf8(picked) + "): " + report);
    while (!game) {
      const SDL_MessageBoxButtonData buttons[] = {
          {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Choose folder..."},
          {0, 2, "Choose CD image..."},
          {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit"}};
      const SDL_MessageBoxData box = {
          SDL_MESSAGEBOX_INFORMATION, window, "OpenAFU - where is your game?",
          "OpenAFU plays your own copy of Star Trek: The Next Generation - A Final Unity "
          "(GOG, Steam or the original CD). Nothing is installed or changed.\n\n"
          "Choose the folder where the game is installed, your CD drive, or a CD image file "
          "(.cue, .iso, .bin, GOG's .gog).",
          3, buttons, nullptr};
      int which = 0;
      if (!SDL_ShowMessageBox(&box, &which) || which == 0) { SDL_Quit(); return 0; }
      FolderChoice choice;
      if (which == 1) {
        SDL_ShowOpenFolderDialog(folder_chosen, &choice, window, nullptr, false);
      } else {
        static const SDL_DialogFileFilter filters[] = {{"CD images", "cue;iso;bin;img;gog;inst;dat"}, {"All files", "*"}};
        SDL_ShowOpenFileDialog(folder_chosen, &choice, window, filters, 2, nullptr, false);
      }
      while (!choice.done) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) if (e.type == SDL_EVENT_QUIT) { SDL_Quit(); return 0; }
        SDL_Delay(10);
      }
      if (choice.path.empty()) continue;
      picked = from_utf8(choice.path);
      game = afu::dos::GameFiles::detect(picked, report);
      if (!game) { fail(window, "The game was not found there: " + report); continue; }
      // Remember it, keeping the other settings.
      std::vector<std::string> out_lines{"game=" + to_utf8(picked)};
      for (const auto& l : ini_lines) if (l.rfind("game=", 0) != 0) out_lines.push_back(l);
      std::ofstream out(ini);
      for (const auto& l : out_lines) out << l << "\n";
      SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "OpenAFU",
                               ("Found your game: " + report + "\n\nOpenAFU remembers this. Hold Shift while starting OpenAFU to choose again.").c_str(), window);
    }
  }
  log_line("game: " + game->description());
  {  // which build of the game program this is (1.01a: 2008455 bytes)
    const auto prog = game->program();
    uint32_t h = 2166136261u;
    for (uint8_t b : prog) h = (h ^ b) * 16777619u;
    char buf[96];
    std::snprintf(buf, sizeof buf, "game program STTNG.OVL: %zu bytes, fingerprint %08x", prog.size(), h);
    log_line(buf);
  }
  log_line(use_gl ? "drawing: OpenGL (space combat 3D on the graphics card)"
                  : "drawing: SDL renderer (OpenGL not available: " + gl_problem + ")");

  afu::dos::Config cfg;
  cfg.game = game;
  cfg.skip_title = g_skip_title;
  cfg.log = [](const std::string& line) { log_line(line); };
  cfg.write_folder = base / "save";
  afu::dos::DosMachine machine(cfg);
  try {
    machine.boot();
  } catch (const std::exception& e) {
    fail(window, std::string("The game could not be started: ") + e.what());
    SDL_Quit();
    return 1;
  }
  {
    char buf[96];
    if (machine.game_clock()) std::snprintf(buf, sizeof buf, "game clock at %08x (waiting loops are skipped)", machine.game_clock());
    else std::snprintf(buf, sizeof buf, "game clock not found: waiting loops run in full");
    log_line(buf);
  }
  // Space combat: the game's 3D views drawn natively at the window's resolution (scene3d.h).
  // Native code standing in for the original's functions, checked against it (shadow.h).
  afu::dos::Shadow shadow(machine);
  if (!g_native_modes.empty()) {
    if (machine.game_clock() == afu::dos::DosMachine::kProgramShift + 0x159554) {  // English 1.01a only
      shadow.set_log([](const std::string& line) { log_line(line); });
      afu::dos::add_natives(shadow, g_native_modes);
    } else {
      log_line("native functions: off (they are written for the English 1.01a program)");
    }
  }
  afu::dos::Scene3D scene(machine.memory(), afu::dos::DosMachine::kProgramShift);
  if (g_hires3d != 0 && !scene.attach(machine.cpu(), true)) {
    log_line("space combat 3D: left to the game (this game version is not the one OpenAFU knows)");
    g_hires3d = 0;
  }
  SDL_Texture* layer_texture = nullptr;
  int layer_w = 0, layer_h = 0;
  std::vector<uint32_t> layer, padded;
  afu::dos::GpuFrame gpu_frame;
  std::vector<uint8_t> indices;
  uint32_t palette[256];
  SDL_HideCursor();  // the game draws its own pointer

  // Watchdog: if the main loop stops for 5 seconds, write down where the machine is and save
  // its state (save/hang.state) so the problem can be reproduced. Only once per hang.
  std::atomic<uint64_t> heartbeat{SDL_GetTicks()};
  std::atomic<bool> quitting{false};
  std::thread watchdog([&] {
    bool reported = false;
    while (!quitting) {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
      const uint64_t age = SDL_GetTicks() - heartbeat.load();
      if (age < 5000) { reported = false; continue; }
      if (reported) continue;
      reported = true;
      const auto& c = machine.cpu();
      const auto lc = machine.last_call();
      char buf[256];
      std::snprintf(buf, sizeof buf,
                    "HANG: no progress for %.1f s; eip %08x, %llu instructions, eax %08x ecx %08x esi %08x edi %08x; "
                    "last call int %02x ax=%04x at %08x; game time %.1f s",
                    age / 1000.0, c.eip, (unsigned long long)c.instructions, c.r[0], c.r[1], c.r[6], c.r[7],
                    lc.vector, lc.ax, lc.eip, machine.game_time_ms() / 1000.0);
      log_line(buf);
      try {
        machine.save_state(cfg.write_folder / "hang.state");
        log_line("saved the machine state to save/hang.state");
      } catch (const std::exception& e) {
        log_line(std::string("could not save the state: ") + e.what());
      }
    }
  });

  // Sound: the emulated Sound Blaster's output goes to the default playback device. SDL
  // converts from the card's current rate. If audio cannot be opened the game runs silently.
  SDL_AudioSpec audio_spec{SDL_AUDIO_S16, 2, 22050};
  SDL_AudioStream* audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &audio_spec, nullptr, nullptr);
  if (audio) SDL_ResumeAudioStreamDevice(audio);
  else log_line(std::string("no sound: ") + SDL_GetError());
  std::vector<int16_t> sound;
  double last_sound_ms = -1e9;  // game time when the game last produced sound
  int underruns = 0, slow_frames = 0, dropped = 0;  // counted for the log, to find sound problems
  std::vector<uint32_t> rgb(kW * kH);
  int tex_w = kW, tex_h = kH;
  bool running = true, fullscreen = false;
  int buttons = 0;
  float mx = kW / 2, my = kH / 2;
  uint64_t last = SDL_GetTicks(), report_time = last, report_instr = 0;
  double game_target = 0;

  // A snapshot for finding problems: where the game is, and the whole machine.
  auto snapshot = [&](const char* name, const char* why) {
    const auto& c = machine.cpu();
    const auto lc = machine.last_call();
    char buf[256];
    std::snprintf(buf, sizeof buf, "%s: eip %08x, eax %08x ecx %08x esi %08x edi %08x; last call int %02x ax=%04x at %08x; game time %.1f s",
                  why, c.eip, c.r[0], c.r[1], c.r[6], c.r[7], lc.vector, lc.ax, lc.eip, machine.game_time_ms() / 1000.0);
    log_line(buf);
    try {
      machine.save_state(cfg.write_folder / name);
      log_line(std::string("saved the machine state to save/") + name);
    } catch (const std::exception& e) {
      log_line(std::string("could not save the state: ") + e.what());
    }
  };

  uint64_t last_dropped_irqs = 0;
  while (running) {
    heartbeat = SDL_GetTicks();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
        case SDL_EVENT_QUIT:
          if (!machine.finished()) snapshot("last.state", "window closed");
          running = false;
          break;
        case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
          const bool down = e.type == SDL_EVENT_KEY_DOWN;
          const bool toggle = e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT));
          if (e.key.scancode == SDL_SCANCODE_F12) {
            if (down && !e.key.repeat) {
              snapshot("snapshot.state", "F12 snapshot");
              // What the sound side is doing right now (for "a line was silent" reports).
              log_line("F12: " + machine.describe_sound());
              std::string gs = machine.describe_game_sounds();
              while (!gs.empty() && gs.back() == '\n') gs.pop_back();
              if (!gs.empty()) log_line(gs);
            }
            break;
          }
          if (toggle) {
            if (down && !e.key.repeat) {
              fullscreen = !fullscreen;
              SDL_SetWindowFullscreenMode(window, nullptr);  // desktop mode = borderless
              SDL_SetWindowFullscreen(window, fullscreen);
            }
            break;
          }
          int sc = scancode_for(e.key.scancode);
          if (!sc) break;
          if (sc & 0x100) machine.key(0xe0);
          machine.key(uint8_t((sc & 0xff) | (down ? 0 : 0x80)));
          break;
        }
        case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
          if (renderer) SDL_ConvertEventToRenderCoordinates(renderer, &e);
          else if (e.type == SDL_EVENT_MOUSE_MOTION) glview.to_game(e.motion.x, e.motion.y, e.motion.x, e.motion.y);
          else glview.to_game(e.button.x, e.button.y, e.button.x, e.button.y);
          if (e.type == SDL_EVENT_MOUSE_MOTION) { mx = e.motion.x; my = e.motion.y; }
          else {
            mx = e.button.x; my = e.button.y;
            const int bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 0;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) buttons |= bit; else buttons &= ~bit;
          }
          machine.mouse(int(mx), int(my), buttons);
          break;
        }
        default: break;
      }
    }

    // How far to run the game. While the game is making sound, the sound card sets the pace:
    // run just enough to keep about kSoundAhead ms of sound queued, so playback never runs dry or
    // needs correcting (correcting clicks). Otherwise follow the real-time clock.
    // Never spend more than 30 ms of real time per picture.
    const uint64_t now = SDL_GetTicks();
    const double elapsed = double(std::min<uint64_t>(now - last, 100));
    last = now;
    const bool audio_paced = audio && machine.game_time_ms() - last_sound_ms < 500.0;
    if (audio_paced) {
      const double queued_ms = SDL_GetAudioStreamQueued(audio) / (audio_spec.freq * 4.0) * 1000.0;
      if (queued_ms < 10.0) ++underruns;  // less than 10 ms left: about to run dry
      game_target = machine.game_time_ms() + std::clamp(kSoundAhead - queued_ms, 0.0, 50.0);
    } else {
      game_target = std::max(game_target, machine.game_time_ms()) + elapsed;
    }
    const uint64_t frame_start = SDL_GetTicksNS();
    const double frame_game_start = machine.game_time_ms();
    const uint64_t frame_instr_start = machine.cpu().instructions;
    while (machine.game_time_ms() < game_target && !machine.finished()) {
      try {
        machine.run(1.0, g_instructions_per_ms);
        shadow.tick();
      } catch (const std::exception& e) {
        fail(window, std::string("OpenAFU stopped because of an internal error: ") + e.what());
        running = false;
        break;
      }
      heartbeat = SDL_GetTicks();
      if (SDL_GetTicksNS() - frame_start > 30'000'000) { game_target = machine.game_time_ms(); ++slow_frames; break; }
    }
    // Adapt the emulated processor speed (see g_cpu_auto).
    if (g_cpu_auto) {
      const double game_ms = machine.game_time_ms() - frame_game_start;
      if (game_ms >= 1.0) {
        const double host_ms = double(SDL_GetTicksNS() - frame_start) / 1e6;
        const double load = host_ms / game_ms;  // host time per game millisecond
        const double used = double(machine.cpu().instructions - frame_instr_start) / (game_ms * g_instructions_per_ms);
        double ipms = g_instructions_per_ms;
        if (load > 0.6) ipms *= 0.8;                      // the host is getting busy: back off quickly
        else if (used > 0.8 && load < 0.35) ipms *= 1.1;  // the game wants more and there is room
        g_instructions_per_ms = uint32_t(std::clamp(ipms, kCpuMin, kCpuMax));
      }
    }
    if (now - report_time >= 10000) {
      const double secs = double(now - report_time) / 1000.0;
      char buf[160];
      std::snprintf(buf, sizeof buf, "speed: %.1f M instructions/s, game time %.1f s, timer %.1f Hz; sound nearly ran dry %d times, %d slow frames, %d dropped; emulated CPU %u k/ms",
                    double(machine.cpu().instructions - report_instr) / secs / 1e6, machine.game_time_ms() / 1000.0,
                    1193182.0 / machine.timer_divisor(), underruns, slow_frames, dropped, g_instructions_per_ms / 1000);
      underruns = slow_frames = dropped = 0;
      log_line(buf);
      if (machine.sb_irqs_dropped() != last_dropped_irqs) {
        last_dropped_irqs = machine.sb_irqs_dropped();
        log_line("sound card: " + std::to_string(last_dropped_irqs) + " stale interrupts taken back so far");
      }
      report_time = now;
      report_instr = machine.cpu().instructions;
    }
    if (machine.finished()) {
      log_line("stopped: " + machine.stop_reason());
      // A normal quit (exit code 0) closes quietly, whatever the game printed on the way out.
      if (machine.stop_reason().rfind("the game ended (exit code 0)", 0) != 0) fail(window, machine.stop_reason());
      running = false;
    }

    {
      int rate = audio_spec.freq;
      sound.clear();
      machine.audio(sound, rate);
      if (audio && !sound.empty()) {
        if (rate != audio_spec.freq) {
          audio_spec.freq = rate;
          SDL_SetAudioStreamFormat(audio, &audio_spec, nullptr);
        }
        // Safety limit only: with sound-card pacing the queue stays near 100 ms.
        if (SDL_GetAudioStreamQueued(audio) < rate * 4)
          SDL_PutAudioStreamData(audio, sound.data(), int(sound.size() * sizeof(int16_t)));
        else
          ++dropped;
        last_sound_ms = machine.game_time_ms();
      }
    }
    int fw = kW, fh = kH;
    machine.frame(rgb, fw, fh, &indices, palette);
    if (use_gl) {
      const bool three_d = g_hires3d != 0 && scene.active() && fw == kW && fh == kH && indices.size() == size_t(kW) * kH &&
                           scene.build_gpu(scene.last_frame(), indices.data(), gpu_frame);
      glview.present(rgb.data(), fw, fh, three_d ? &gpu_frame : nullptr, palette);
      continue;
    }
    if (fw != tex_w || fh != tex_h) {  // the films can use another video mode
      SDL_DestroyTexture(texture);
      texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, fw, fh);
      SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
      tex_w = fw;
      tex_h = fh;
    }
    SDL_UpdateTexture(texture, nullptr, rgb.data(), fw * 4);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, nullptr, nullptr);
    if (g_hires3d != 0 && scene.active() && fw == kW && fh == kH && indices.size() == size_t(kW) * kH) {
      int scale = g_hires3d;
      if (scale < 0) {  // as many times the original as the window is high
        int ow = 0, oh = 0;
        SDL_GetRenderOutputSize(renderer, &ow, &oh);
        scale = std::clamp((std::min(ow * kH, oh * kW) / kW + kH - 1) / kH, 2, 6);
      }
      int rect[4];
      if (scene.render_layer(scene.last_frame(), scale, indices.data(), palette, layer, rect)) {
        const int w = rect[2] * scale, h = rect[3] * scale;
        // One see-through column and row more, so smoothing at the edges never picks up old pixels.
        padded.assign(size_t(w + 1) * size_t(h + 1), 0);
        for (int y = 0; y < h; ++y)
          std::copy_n(layer.data() + size_t(y) * size_t(w), w, padded.data() + size_t(y) * size_t(w + 1));
        if (!layer_texture || w + 1 > layer_w || h + 1 > layer_h) {
          if (layer_texture) SDL_DestroyTexture(layer_texture);
          layer_w = std::max(w + 1, layer_w);
          layer_h = std::max(h + 1, layer_h);
          layer_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, layer_w, layer_h);
          SDL_SetTextureBlendMode(layer_texture, SDL_BLENDMODE_BLEND);
          SDL_SetTextureScaleMode(layer_texture, SDL_SCALEMODE_LINEAR);
        }
        const SDL_Rect area{0, 0, w + 1, h + 1};
        SDL_UpdateTexture(layer_texture, &area, padded.data(), (w + 1) * 4);
        const SDL_FRect from{0, 0, float(w), float(h)};
        const SDL_FRect to{float(rect[0]), float(rect[1]), float(rect[2]), float(rect[3])};
        SDL_RenderTexture(renderer, layer_texture, &from, &to);
      }
    }
    SDL_RenderPresent(renderer);
  }
  quitting = true;
  watchdog.join();
  {
    std::string r = shadow.report();
    while (!r.empty() && r.back() == '\n') r.pop_back();
    if (!r.empty()) log_line(r);
  }
  if (audio) SDL_DestroyAudioStream(audio);
  if (layer_texture) SDL_DestroyTexture(layer_texture);
  if (texture) SDL_DestroyTexture(texture);
  if (renderer) SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
