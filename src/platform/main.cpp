// SPDX-License-Identifier: GPL-3.0-or-later
// OpenAFU's window: runs the original game program from the player's own copy of the game
// (see docs/engine/machine.md) and shows it in a normal, resizable window.
// F11 or Alt+Enter switches to borderless fullscreen and back (never exclusive fullscreen).
//
// Where the game is: the folder chosen the first time (saved in openafu.ini next to the
// program, in the user's settings folder). OpenAFU looks for STTNG.OVL in that folder and
// its subfolders, and reads game files from all of them. It never changes them: the settings
// file and saved games go to the user's settings folder.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "afu/dos/dos_machine.h"

namespace fs = std::filesystem;

namespace {

constexpr int kW = afu::dos::DosMachine::kWidth, kH = afu::dos::DosMachine::kHeight;
constexpr uint32_t kInstructionsPerMs = 60000;  // a fast Pentium; the game waits on its timer anyway

// UTF-8 text <-> paths (folder names may contain any characters).
fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string to_utf8(const fs::path& p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }

fs::path settings_folder() {
  char* p = SDL_GetPrefPath("OpenAFU", "OpenAFU");
  fs::path f = p ? from_utf8(p) : fs::current_path();
  SDL_free(p);
  return f;
}

// Collect the game folder and its subfolders (two levels), and find STTNG.OVL among them.
bool find_game(const fs::path& root, fs::path& program, std::vector<fs::path>& folders) {
  folders.clear();
  program.clear();
  std::error_code ec;
  std::vector<fs::path> all{root};
  for (auto it = fs::recursive_directory_iterator(root, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (ec) break;
    if (it.depth() >= 2) it.disable_recursion_pending();
    if (it->is_directory(ec)) all.push_back(it->path());
  }
  for (const auto& d : all) {
    for (const auto& e : fs::directory_iterator(d, ec)) {
      std::string n = e.path().filename().string();
      for (auto& ch : n) ch = char(std::toupper(static_cast<unsigned char>(ch)));
      if (n == "STTNG.OVL" && program.empty()) program = e.path();
    }
  }
  folders = all;
  return !program.empty();
}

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
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU", msg.c_str(), w);
}

}  // namespace

int main(int, char**) {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  SDL_Window* window = SDL_CreateWindow("OpenAFU - Star Trek: The Next Generation, A Final Unity", kW * 2, kH * 2, SDL_WINDOW_RESIZABLE);
  SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
  if (!renderer) {
    SDL_Log("window failed: %s", SDL_GetError());
    SDL_Quit();
    return 1;
  }
  SDL_SetRenderLogicalPresentation(renderer, kW, kH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_SetRenderVSync(renderer, 1);
  SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, kW, kH);
  SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

  // Find the game: remembered folder, else ask once.
  const fs::path settings = settings_folder();
  const fs::path ini = settings / "openafu.ini";
  fs::path game_root;
  {
    std::ifstream in(ini);
    std::string line;
    while (std::getline(in, line)) if (line.rfind("game=", 0) == 0) game_root = from_utf8(line.substr(5));
  }
  fs::path program;
  std::vector<fs::path> folders;
  while (game_root.empty() || !find_game(game_root, program, folders)) {
    if (!game_root.empty()) fail(window, "STTNG.OVL was not found in that folder or its subfolders. Please choose the folder of your copy of the game.");
    FolderChoice choice;
    SDL_ShowOpenFolderDialog(folder_chosen, &choice, window, nullptr, false);
    while (!choice.done) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) if (e.type == SDL_EVENT_QUIT) { SDL_Quit(); return 0; }
      SDL_Delay(10);
    }
    if (choice.path.empty()) { SDL_Quit(); return 0; }
    game_root = from_utf8(choice.path);
  }
  {
    std::ofstream out(ini);
    out << "game=" << to_utf8(game_root) << "\n";
  }

  afu::dos::Config cfg;
  cfg.program = program;
  cfg.data_folders = folders;
  cfg.write_folder = settings / "game";
  afu::dos::DosMachine machine(cfg);
  try {
    machine.boot();
  } catch (const std::exception& e) {
    fail(window, std::string("The game could not be started: ") + e.what());
    SDL_Quit();
    return 1;
  }
  SDL_HideCursor();  // the game draws its own pointer

  std::vector<uint8_t> pixels;
  std::array<uint32_t, 256> palette{};
  std::vector<uint32_t> rgb(kW * kH);
  bool running = true, fullscreen = false;
  int buttons = 0;
  float mx = kW / 2, my = kH / 2;
  uint64_t last = SDL_GetTicks();

  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
          const bool down = e.type == SDL_EVENT_KEY_DOWN;
          const bool toggle = e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT));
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
          SDL_ConvertEventToRenderCoordinates(renderer, &e);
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

    const uint64_t now = SDL_GetTicks();
    const double elapsed = double(std::min<uint64_t>(now - last, 100));
    last = now;
    machine.run(elapsed, kInstructionsPerMs);
    if (machine.finished()) {
      if (machine.stop_reason().rfind("the game ended", 0) != 0) fail(window, machine.stop_reason());
      running = false;
    }

    machine.frame(pixels, palette);
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = palette[pixels[i]];
    SDL_UpdateTexture(texture, nullptr, rgb.data(), kW * 4);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, nullptr, nullptr);
    SDL_RenderPresent(renderer);
  }
  SDL_DestroyTexture(texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
