// SPDX-License-Identifier: GPL-3.0-or-later
// Original films replaced by real-time scenes (Enhancements/Cinematics/*.json; stage 7 of
// docs/agent-notes/enhanced-models-architecture.md). The game decides as before which film plays and when;
// only its picture is new. The film's own sound plays with it. Anything missing or broken: play() says so
// and the caller plays the film.
#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "afu/enhance/cinematic.h"
#include "afu/enhance/ship_config.h"
#include "film_player.h"
#include "scene_view.h"

namespace afu::platform {

class Cinematics {
 public:
  ~Cinematics();
  // root: the Enhancements folder. log: one line per event worth noting (also called from the loading thread).
  void configure(const std::string& root, std::function<void(const std::string&)> log);
  std::string summary() const;
  bool has(const std::string& film) const { return !library_.for_film(film).empty(); }
  // Starts reading the models of the scene that replaces this film on a thread of its own, so that the film
  // begins without a wait. Nothing to do if they are on the card or something is being read already.
  void expect(const std::string& film, int texture_cap);

  struct Screen {
    std::function<unsigned(int& w, int& h)> begin;  // binds and clears the picture to draw into (w x h pixels)
    std::function<void()> end;                      // shows it
  };
  struct Options {
    int texture_cap = 0;
    int samples = 4;
    bool shadows = true;
  };
  // Puts the expected film's scene on the card and draws a few pictures of it without showing them, so that play()
  // starts at once. Takes a moment: for a time when the picture stands still. False: still being read, ask again.
  bool prepare(const std::string& film, const Screen& screen, const Options& options);
  // Plays the scene that replaces `film` (its bytes: for the sound), as play_film does. result.played is false
  // if it could not start: the caller plays the film.
  FilmResult play(SDL_Window* window, const std::string& film, const std::vector<std::uint8_t>& bytes, SDL_AudioDeviceID device,
                  const Screen& screen, const Options& options, const FilmOptions& film_options);

 private:
  bool ensure_renderer();
  // The scene's models, textures and shaders onto the card. False if something is missing (said in the log).
  bool load_scene(const std::string& film, const enhance::CinematicScene& scene, int texture_cap, SceneView& view);
  void drop_prepared();
  void say(const std::string& t) const { if (log_) log_("cutscenes: " + t); }

  std::string root_;
  std::function<void(const std::string&)> log_;
  enhance::CinematicLibrary library_;
  enhance::EnhancementLibrary ships_;
  std::unique_ptr<ModelRenderer> renderer_;
  bool renderer_failed_ = false;
  int texture_cap_ = 0;
  std::set<std::string> on_card_;  // model files

  std::unique_ptr<SceneView> prepared_;  // by prepare(), until its film plays
  std::string prepared_film_;

  std::thread reader_;
  std::atomic<bool> read_done_{false};
  std::mutex mutex_;
  std::map<std::string, std::unique_ptr<enhance::ModelAsset>> read_;  // by file, for read_cap_
  int read_cap_ = 0;
};

}  // namespace afu::platform
