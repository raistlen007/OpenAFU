// SPDX-License-Identifier: GPL-3.0-or-later
// Plays an FVF film in the window (lib/movie.cpp 0x1a1c6): the picture fills the 640x480 screen as
// the 320x200 film did on the original's monitor, the sound plays alongside, Esc skips it.
#pragma once
#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <vector>

namespace afu {

struct FilmResult {
  bool played = false;    // the file was found and started
  bool skipped = false;   // Esc
  bool quit = false;      // the window was closed meanwhile
  std::uint64_t ms = 0;   // how long it ran
};

struct FilmOptions {
  float volume = 1.0f;                     // the sound's level (0..1)
  std::function<bool(std::uint64_t ms)> overlay_changed;  // subtitles: whether what is drawn over the picture is new now
  // subtitles over a scene made anew: the picture to lay over the film's 4:3 screen now (RGBA); false: nothing
  std::function<bool(std::vector<std::uint8_t>& rgba, int& width, int& height)> overlay;
  // subtitles in the passages of such a scene that show the film's own picture: draws them into it, as on the film
  std::function<void(const std::uint32_t*& rgb, int& width, int& height)> draw_over;
  std::function<void()> each_frame;        // tests: called after each shown picture
  std::function<bool()> skip_now;          // tests: true skips (as Esc)
};

// Shows one whole picture (0x00RRGGBB, width x height) filling the 4:3 screen.
using ShowPicture = std::function<void(const std::uint32_t* rgb, int width, int height)>;

// Blocks until the film ends, is skipped or the window closes (the original's loop does the same).
FilmResult play_film(SDL_Window* window, const ShowPicture& show, SDL_AudioDeviceID device, std::vector<std::uint8_t> file,
                     const FilmOptions& options = {});

}  // namespace afu
