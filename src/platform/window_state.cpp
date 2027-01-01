// SPDX-License-Identifier: GPL-3.0-or-later
#include "window_state.h"

#include "log_file.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#endif

namespace afu::platform {
namespace {
constexpr const char* kBounds = "openafu.desktop.restore";
struct Restore {
  SDL_Rect rect{};
  bool maximized = false;
  int visible_width = 0;
};
Restore* saved(SDL_Window* w) {
  return static_cast<Restore*>(SDL_GetPointerProperty(SDL_GetWindowProperties(w), kBounds, nullptr));
}

#ifdef _WIN32
HWND native_window(SDL_Window* w) {
  return static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(w), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}

// A maximized window has to be restored before it can lose its frame.
// Skip that intermediate desktop animation only for this window during F11.
struct PauseTransitions {
  HWND hwnd;
  BOOL previous = FALSE;
  explicit PauseTransitions(HWND window) : hwnd(window) {
    const BOOL disable = TRUE;
    if (hwnd && SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &previous, sizeof previous)))
      DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &disable, sizeof disable);
    else hwnd = nullptr;
  }
  ~PauseTransitions() {
    if (hwnd) DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &previous, sizeof previous);
  }
};

// A monitor-sized WGL swap can trigger driver-controlled exclusive presentation
// even for an ordinary window (libsdl-org/SDL#12791). Keep the drawable one
// column wider. The window region excludes that column from painting and input
// on adjacent monitors. Windows owns the region after SetWindowRgn succeeds.
bool clip_gl_desktop(HWND hwnd, const SDL_Rect& bounds, Restore& restore) {
  HRGN clip = CreateRectRgn(0, 0, bounds.w, bounds.h);
  if (!clip) return false;
  if (!SetWindowRgn(hwnd, clip, FALSE)) {
    DeleteObject(clip);
    return false;
  }
  restore.visible_width = bounds.w;
  return true;
}
#endif

void leave_desktop(SDL_Window* w) {
  if (auto* restore = saved(w)) {
    const auto& r = restore->rect;
    SDL_SetWindowSize(w,r.w,r.h);
#ifdef _WIN32
    if (restore->visible_width) {
      SetWindowRgn(native_window(w), nullptr, TRUE);
      restore->visible_width = 0;
    }
#endif
    SDL_SetWindowResizable(w,true);
    SDL_SetWindowBordered(w,true);
    SDL_SetWindowPosition(w,r.x,r.y);
    SDL_SyncWindow(w);
    if (restore->maximized) SDL_MaximizeWindow(w);
    SDL_SyncWindow(w);
    SDL_ClearProperty(SDL_GetWindowProperties(w),kBounds);
  }
}
}  // namespace

int visible_width(SDL_Window* window, int pixel_width) {
  const auto* restore = saved(window);
  if (restore && restore->visible_width) return std::min(pixel_width, restore->visible_width);
  return pixel_width;
}

void toggle_borderless(SDL_Window* w, bool repeat) {
  if (!w || repeat) return;
#ifdef _WIN32
  HWND hwnd = native_window(w);
  PauseTransitions pause(hwnd);
#endif
  if (saved(w)) return leave_desktop(w);
  if (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) {
    SDL_SetWindowFullscreen(w,false);
    SDL_SyncWindow(w);
    return;
  }
#ifdef __APPLE__
  // The system's own full screen: the menu bar and the Dock stay in front of a borderless window.
  SDL_SetWindowFullscreenMode(w,nullptr);
  SDL_SetWindowFullscreen(w,true);
  SDL_SyncWindow(w);
  return;
#endif
  SDL_Rect bounds{};
  if (!SDL_GetDisplayBounds(SDL_GetDisplayForWindow(w), &bounds)) return;
  auto* restore = new Restore;
  restore->maximized = (SDL_GetWindowFlags(w) & SDL_WINDOW_MAXIMIZED) != 0;
  if (restore->maximized) { SDL_RestoreWindow(w); SDL_SyncWindow(w); }
  auto& r = restore->rect;
  SDL_GetWindowPosition(w,&r.x,&r.y);
  SDL_GetWindowSize(w,&r.w,&r.h);
  if (!SDL_SetPointerPropertyWithCleanup(SDL_GetWindowProperties(w),kBounds,restore,
      [](void*, void* ptr) { delete static_cast<Restore*>(ptr); },nullptr)) return;
#ifdef _WIN32
  // SDL's default Windows borderless style still includes WS_CAPTION.
  if (hwnd) SDL_SetHint("SDL_BORDERLESS_WINDOWED_STYLE", "0");
#endif
  bool ready = SDL_SetWindowResizable(w,false) && SDL_SetWindowBordered(w,false) &&
               (SDL_GetWindowFlags(w) & SDL_WINDOW_BORDERLESS);
#ifdef _WIN32
  if (ready && hwnd && (SDL_GetWindowFlags(w) & SDL_WINDOW_OPENGL)) {
    ready = clip_gl_desktop(hwnd,bounds,*restore);
    ++bounds.w;
  }
#endif
  if (!ready || !SDL_SetWindowPosition(w,bounds.x,bounds.y) || !SDL_SetWindowSize(w,bounds.w,bounds.h)) {
    leave_desktop(w);
#ifdef _WIN32
    if (hwnd) {
      SDL_Log("Unable to fit borderless desktop window, restored previous size");
      return;
    }
#endif
    // Backends without window decoration controls (including SDL's dummy driver).
    SDL_SetWindowFullscreenMode(w,nullptr);
    SDL_SetWindowFullscreen(w,true);
  }
  SDL_SyncWindow(w);
}

WindowState WindowState::parse(const std::string& value) {
  WindowState state;
  const char* end = value.data() + value.size();
  const auto w = std::from_chars(value.data(), end, state.width);
  if (w.ec != std::errc{} || w.ptr == end || *w.ptr != 'x') return {};
  const auto h = std::from_chars(w.ptr + 1, end, state.height);
  if (h.ec != std::errc{} || h.ptr == end || *h.ptr != ',' || state.width <= 0 || state.height <= 0) return {};
  const std::string mode(h.ptr + 1, end);
  if (mode == "fullscreen") state.mode = Mode::Fullscreen;
  else if (mode == "maximized") state.mode = Mode::Maximized;
  else if (mode != "windowed") return {};
  return state;
}

std::string WindowState::value() const {
  const char* name = mode == Mode::Fullscreen ? "fullscreen" : mode == Mode::Maximized ? "maximized" : "windowed";
  return std::to_string(width) + "x" + std::to_string(height) + "," + name;
}

void WindowState::fit(int available_w, int available_h) {
  if (available_w <= 0 || available_h <= 0) return;
  // A monitor may have been disconnected. Shrink oversized windows proportionally.
  const double scale = std::min({1., double(available_w) / std::max(width, 1), double(available_h) / std::max(height, 1)});
  width = std::clamp(int(std::round(width * scale)), std::min(640, available_w), available_w);
  height = std::clamp(int(std::round(height * scale)), std::min(360, available_h), available_h);
}

void WindowState::capture() {
  const auto flags = SDL_GetWindowFlags(window_);
  if (flags & SDL_WINDOW_MINIMIZED) return;
  if (saved(window_) || (flags & SDL_WINDOW_FULLSCREEN)) mode = Mode::Fullscreen;
  else if (flags & SDL_WINDOW_MAXIMIZED) mode = Mode::Maximized;
  else {
    int w = 0, h = 0;
    if (SDL_GetWindowSize(window_, &w, &h) && w > 0 && h > 0) {
      width = w;
      height = h;
      mode = Mode::Windowed;
    }
  }
}

// Observe the window even in the film, credits and combat event loops. Never
// replace the windowed dimensions with the fullscreen or maximized resolution.
bool SDLCALL WindowState::watch(void* data, SDL_Event* event) {
  if (event->type == SDL_EVENT_WINDOW_RESIZED || event->type == SDL_EVENT_WINDOW_MAXIMIZED ||
      event->type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN) {
    auto& state = *static_cast<WindowState*>(data);
    if (SDL_IsMainThread() && event->window.windowID == SDL_GetWindowID(state.window_)) state.capture();
  }
  return true;
}

void WindowState::start(SDL_Window* window, bool launcher, const WindowState* previous) {
  if (!window) return;
  window_ = window;
  SDL_Rect bounds{}, usable{};
  const auto display = SDL_GetDisplayForWindow(window);
  SDL_GetDisplayUsableBounds(display, &usable);
  if (!width && previous) {
    width = previous->width;
    height = previous->height;
    mode = previous->mode;
  }
  if (!width) {
    SDL_GetWindowSize(window, &width, &height);
    if (launcher && SDL_GetDisplayBounds(display, &bounds) && bounds.h > 0 && usable.w > 0 && usable.h > 0) {
      const float aspect = std::clamp(float(bounds.w) / bounds.h, 4.f / 3, 32.f / 9);
      height = std::min({960, int(.86f * usable.h), int(.9f * usable.w / aspect)});
      width = int(std::round(height * aspect));
    }
  }
  int top = 0, left = 0, bottom = 0, right = 0;
  SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
  fit(usable.w - left - right, usable.h - top - bottom);
  if (const char* size = SDL_getenv("AFU_WINDOW_SIZE")) {
    const auto forced = parse(std::string(size) + ",windowed");
    if (forced.width) {
      width = forced.width;
      height = forced.height;
      mode = Mode::Windowed;
    }
  }
  if (!previous || previous->value() != value()) {
    leave_desktop(window);
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) {
      SDL_SetWindowFullscreen(window, false);
      SDL_SyncWindow(window);
    }
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) {
      SDL_RestoreWindow(window);
      SDL_SyncWindow(window);
    }
    SDL_SetWindowSize(window, width, height);
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    SDL_SyncWindow(window);
    if (mode == Mode::Maximized) SDL_MaximizeWindow(window);
    if (mode == Mode::Fullscreen) toggle_borderless(window);
    SDL_SyncWindow(window);
  }
  SDL_AddEventWatch(watch, this);
}

void WindowState::finish(const std::filesystem::path& ini, const std::string& key) {
  if (!window_) return;
  SDL_RemoveEventWatch(watch, this);
  capture();
  window_ = nullptr;
  if (SDL_getenv("AFU_WINDOW_SIZE") || SDL_getenv("AFU_HIDE_WINDOW") || SDL_getenv("AFU_SWEEP") || !width) return;

  // Re-read on exit so launcher and F1 changes made during play survive.
  std::vector<std::string> lines;
  const std::string setting = key + "=" + value();
  bool found = false;
  std::ifstream input(ini);
  if (!input && std::filesystem::exists(ini)) return;
  for (std::string line; std::getline(input, line);) {
    if (line.starts_with(key + "=")) {
      if (line == setting) return;
      line = setting;
      found = true;
    }
    lines.push_back(line);
  }
  if (input.bad()) return;
  input.close();
  if (!found) lines.push_back(setting);
  std::string text;
  for (const auto& line : lines) text += line + '\n';
  write_settings(ini, text);
}

}  // namespace afu::platform
