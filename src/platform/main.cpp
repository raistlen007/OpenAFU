// SPDX-License-Identifier: GPL-3.0-or-later
#include <SDL3/SDL.h>

#include "afu/game.h"

int main() {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    SDL_Log("SDL_Init failed: %s", SDL_GetError());
    return 1;
  }
  // The original game draws 640x480; the window is resizable and can go borderless.
  SDL_Window* window = SDL_CreateWindow("OpenAFU", 640, 480, SDL_WINDOW_RESIZABLE);
  if (!window) {
    SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
    SDL_Quit();
    return 1;
  }
  afu::Game game;
  bool running = true;
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) running = false;
    }
    game.tick();
    SDL_Delay(16);
  }
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
