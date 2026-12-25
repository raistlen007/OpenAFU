// SPDX-License-Identifier: GPL-3.0-or-later
#include "cinematic_player.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "afu/fvf.h"
#include "window_state.h"

namespace afu::platform {

Cinematics::~Cinematics() {
  if (reader_.joinable()) reader_.join();
}

void Cinematics::configure(const std::string& root, std::function<void(const std::string&)> log) {
  root_ = root;
  log_ = std::move(log);
  library_.scan(root);
  ships_.scan(root);
  for (const std::string& m : library_.messages) say(m);
}

std::string Cinematics::summary() const {
  if (library_.by_film.empty()) return "cutscenes: none in " + root_ + "/Cinematics";
  std::string s = "cutscenes: drawn anew:";
  for (const auto& [film, path] : library_.by_film) s += " " + film;
  return s;
}

bool Cinematics::ensure_renderer() {
  if (renderer_) return true;
  if (renderer_failed_) return false;
  auto r = std::make_unique<ModelRenderer>();
  std::string err;
  if (!r->init(err)) {
    renderer_failed_ = true;
    say("the model renderer could not start (" + err + "); the original films play");
    return false;
  }
  renderer_ = std::move(r);
  return true;
}

void Cinematics::expect(const std::string& film, int cap) {
  const std::string path = library_.for_film(film);
  if (path.empty() || renderer_failed_ || reader_.joinable()) return;
  enhance::CinematicScene scene;
  std::vector<std::string> warnings;
  std::string err;
  if (!enhance::read_cinematic(path, scene, warnings, err)) return;  // (play() says why)
  std::set<std::string> files;
  for (const enhance::SceneObject& o : scene.objects) {
    const std::string f = SceneView::model_file(o, ships_);
    if (!f.empty() && !(cap == texture_cap_ && on_card_.count(f))) files.insert(f);
  }
  if (files.empty()) return;
  read_cap_ = cap;
  read_done_ = false;
  reader_ = std::thread([this, files, cap] {
    for (const std::string& f : files) {
      auto a = std::make_unique<enhance::ModelAsset>();
      enhance::LoadOptions lo;
      lo.max_texture_size = cap;
      std::string error;
      const Uint64 t0 = SDL_GetTicks();
      if (!enhance::load_model(f, *a, lo, error)) continue;  // (tried again, with its message, when the film starts)
      say(f + " read in " + std::to_string(SDL_GetTicks() - t0) + " ms");
      std::lock_guard<std::mutex> lock(mutex_);
      read_[f] = std::move(a);
    }
    read_done_ = true;
  });
}

bool Cinematics::load_scene(const std::string& film, const enhance::CinematicScene& scene, int cap, SceneView& view) {
  if (reader_.joinable()) reader_.join();
  if (texture_cap_ != cap) {
    renderer_->unload_all();
    on_card_.clear();
    texture_cap_ = cap;
  }
  enhance::LoadOptions lo;
  lo.max_texture_size = cap;
  std::vector<std::string> notes;
  const bool whole = view.load(*renderer_, scene, ships_, root_, lo, [&](const std::string& file) {
    std::unique_ptr<enhance::ModelAsset> a;
    const auto it = read_.find(file);
    if (it != read_.end() && read_cap_ == cap && !on_card_.count(file)) a = std::move(it->second);
    return a;
  }, notes);
  read_.clear();
  for (const std::string& n : notes) say(n);
  if (!whole) {
    view.unload(*renderer_);
    say(film + ": the original film plays");
    return false;
  }
  for (const enhance::SceneObject& o : scene.objects) {
    const std::string f = SceneView::model_file(o, ships_);
    if (!f.empty()) on_card_.insert(f);
  }
  return true;
}

bool Cinematics::prepare(const std::string& film, const Screen& screen, const Options& options) {
  if (reader_.joinable() && !read_done_) return false;
  if (prepared_ && prepared_film_ == film && texture_cap_ == options.texture_cap) return true;
  const std::string path = library_.for_film(film);
  enhance::CinematicScene scene;
  std::vector<std::string> notes;
  std::string err;
  if (path.empty() || !enhance::read_cinematic(path, scene, notes, err) || !ensure_renderer()) return true;  // (play() says why)
  const Uint64 t0 = SDL_GetTicks();
  drop_prepared();
  auto view = std::make_unique<SceneView>();
  if (!load_scene(film, scene, options.texture_cap, *view)) return true;
  // pictures from the whole film, none of them shown: the driver sets up each shader and texture at its first use
  RenderQuality q;
  q.samples = std::max(1, options.samples);
  for (int k = 0; k < 12; ++k) {
    int w = 0, h = 0, x = 0, y = 0, pw = 0, ph = 0;
    const unsigned target = screen.begin(w, h);
    SceneView::picture_rect(scene.aspect, w, h, x, y, pw, ph);
    view->draw(*renderer_, scene.duration * (k + 0.5) / 12, target, x, h - y - ph, pw, ph, q, options.shadows);
  }
  prepared_ = std::move(view);
  prepared_film_ = film;
  say(film + ": prepared in " + std::to_string(SDL_GetTicks() - t0) + " ms");
  return true;
}

void Cinematics::drop_prepared() {
  if (prepared_) prepared_->unload(*renderer_);
  prepared_.reset();
  prepared_film_.clear();
}

FilmResult Cinematics::play(SDL_Window* window, const std::string& film, const std::vector<std::uint8_t>& bytes, SDL_AudioDeviceID device,
                            const Screen& screen, const Options& options, const FilmOptions& film_options) {
  FilmResult result;
  const std::string path = library_.for_film(film);
  if (path.empty()) return result;
  enhance::CinematicScene scene;
  std::vector<std::string> notes;
  std::string err;
  if (!enhance::read_cinematic(path, scene, notes, err)) {
    say(err + "; the original film plays");
    return result;
  }
  if (!ensure_renderer()) return result;

  // the models and textures, under a black picture
  int w = 0, h = 0;
  screen.begin(w, h);
  screen.end();
  const Uint64 t0 = SDL_GetTicks();
  std::unique_ptr<SceneView> loaded;
  if (prepared_ && prepared_film_ == film && texture_cap_ == options.texture_cap) {
    loaded = std::move(prepared_);
  } else {
    drop_prepared();
    loaded = std::make_unique<SceneView>();
    if (!load_scene(film, scene, options.texture_cap, *loaded)) return result;
  }
  prepared_film_.clear();
  SceneView& view = *loaded;

  // the film's own sound, whole
  SDL_AudioStream* sound = nullptr;
  std::vector<std::uint8_t> samples;
  if (device && scene.audio.source == enhance::SceneAudio::Source::Film) {
    FvfDecoder fvf;
    if (fvf.open(bytes))
      while (fvf.next()) samples.insert(samples.end(), fvf.audio().begin(), fvf.audio().end());
    const std::size_t skip = std::min(samples.size(), std::size_t(std::max(0.0, scene.audio.offset) * 22050));
    samples.erase(samples.begin(), samples.begin() + std::ptrdiff_t(skip));
    const SDL_AudioSpec spec{SDL_AUDIO_U8, 1, 22050};
    sound = SDL_CreateAudioStream(&spec, nullptr);
  }

  RenderQuality q;
  q.samples = std::max(1, options.samples);
  // the first picture is the slow one (the driver sets up the shaders and textures): drawn before the clock starts
  int x = 0, y = 0, pw = 0, ph = 0;
  auto draw = [&](double t) {
    const unsigned target = screen.begin(w, h);
    SceneView::picture_rect(scene.aspect, w, h, x, y, pw, ph);
    view.draw(*renderer_, t, target, x, h - y - ph, pw, ph, q, options.shadows);
    screen.end();
  };
  draw(0);
  say(film + ": ready in " + std::to_string(SDL_GetTicks() - t0) + " ms");

  // tests: AFU_SCENEAT=seconds,... shows only these times, each once (with each_frame after it)
  std::vector<double> only;
  if (const char* at = SDL_getenv("AFU_SCENEAT"))
    for (const char* p = at; *p;) {
      char* end = nullptr;
      only.push_back(std::strtod(p, &end));
      if (end == p) break;
      p = *end ? end + 1 : end;
    }

  int interval = 0;
  SDL_GL_GetSwapInterval(&interval);
  SDL_GL_SetSwapInterval(1);
  if (sound) {
    // bound first: until then the stream has no output format, and SDL refuses its data
    if (!SDL_SetAudioStreamGain(sound, film_options.volume * scene.audio.volume) || !SDL_BindAudioStream(device, sound) ||
        !SDL_PutAudioStreamData(sound, samples.data(), int(samples.size())) || !SDL_FlushAudioStream(sound))
      say(film + ": no sound (" + SDL_GetError() + ")");
  }
  result.played = true;
  const Uint64 start = SDL_GetTicksNS();
  long pictures = 0;
  for (std::size_t k = 0;;) {
    SDL_Event e;
    bool more = true;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) { result.quit = true; more = false; }
      if (e.type == SDL_EVENT_KEY_DOWN) {
        if (e.key.key == SDLK_ESCAPE) { result.skipped = true; more = false; }
        if (e.key.key == SDLK_F11) toggle_borderless(window, e.key.repeat);
      }
    }
    if (film_options.skip_now && film_options.skip_now()) { result.skipped = true; more = false; }
    double t = double(SDL_GetTicksNS() - start) / 1e9;
    if (!only.empty()) {
      if (k == only.size()) break;
      t = only[k++];
    }
    if (!more || t >= scene.duration) break;
    const Uint64 before = SDL_GetTicksNS();
    draw(t);
    ++pictures;
    if (film_options.each_frame) film_options.each_frame();
    // (no waiting for the monitor on this driver, or a hidden window: do not spin)
    if (SDL_GetTicksNS() - before < 2000000) SDL_Delay(2);
  }
  result.ms = (SDL_GetTicksNS() - start) / 1000000;
  if (sound) SDL_DestroyAudioStream(sound);
  SDL_GL_SetSwapInterval(interval);
  view.unload(*renderer_);
  char b[96];
  std::snprintf(b, sizeof b, ": %ld pictures in %.1f s", pictures, double(result.ms) / 1000.0);
  say(film + b);
  return result;
}

}  // namespace afu::platform
