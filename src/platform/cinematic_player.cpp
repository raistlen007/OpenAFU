// SPDX-License-Identifier: GPL-3.0-or-later
// The standing pictures (the logo and the notice) are by Scavanger.
#include "cinematic_player.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "afu/fvf.h"
#include "window_state.h"

namespace afu::platform {

using enhance::kFilmFrame;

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
  if (path.empty() || renderer_failed_) return;
  if (reader_.joinable()) {
    if (!read_done_) return;
    reader_.join();
  }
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
    drop_prepared();
    renderer_->unload_all();
    on_card_.clear();
    for (auto& [name, v] : viewers_) v->unload(*renderer_);
    viewers_.clear();
    viewers_tried_.clear();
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
  if (prepared_.count(film) && texture_cap_ == options.texture_cap) return true;
  const std::string path = library_.for_film(film);
  enhance::CinematicScene scene;
  std::vector<std::string> notes;
  std::string err;
  if (path.empty() || !enhance::read_cinematic(path, scene, notes, err) || !ensure_renderer()) return true;  // (play() says why)
  const Uint64 t0 = SDL_GetTicks();
  auto view = std::make_unique<SceneView>();
  if (!load_scene(film, scene, options.texture_cap, *view)) return true;
  // pictures from the whole film, none of them shown: the driver sets up each shader and texture at its first use
  RenderQuality q;
  q.samples = std::max(1, options.samples);
  q.max_lines = options.max_lines;
  for (int k = 0; k < 12; ++k) {
    const double t = scene.duration * (k + 0.5) / 12;
    if (scene.shows_film(t)) continue;
    int w = 0, h = 0, x = 0, y = 0, pw = 0, ph = 0;
    const unsigned target = screen.begin(w, h);
    SceneView::picture_rect(scene.aspect, w, h, x, y, pw, ph);
    view->draw(*renderer_, t, target, x, h - y - ph, pw, ph, q, options.shadows);
  }
  prepared_[film] = std::move(view);
  say(film + ": prepared in " + std::to_string(SDL_GetTicks() - t0) + " ms");
  return true;
}

bool Cinematics::still(const std::string& name, double t, const Screen& screen, const Options& options) {
  if (still_name_ != name) {
    end_still();
    still_name_ = name;
    const std::string path = library_.for_film(name);
    enhance::CinematicScene scene;
    std::vector<std::string> notes;
    std::string err;
    if (path.empty()) return false;
    if (!enhance::read_cinematic(path, scene, notes, err)) {
      say(err + "; the original picture is shown");
      return false;
    }
    if (!ensure_renderer()) return false;
    auto view = std::make_unique<SceneView>();
    // (letters and backdrops only: models would have to wait for the reading thread)
    view->load(*renderer_, scene, ships_, root_, {}, {}, notes);
    for (const std::string& n : notes) say(n);
    if (!notes.empty()) {
      view->unload(*renderer_);
      say(name + ": the original picture is shown");
      return false;
    }
    still_ = std::move(view);
    say(name + ": drawn anew");
  }
  if (!still_) return false;
  RenderQuality q;
  q.samples = std::max(1, options.samples);
  q.max_lines = options.max_lines;
  int w = 0, h = 0, x = 0, y = 0, pw = 0, ph = 0;
  const unsigned target = screen.begin(w, h);
  SceneView::picture_rect(still_->scene().aspect, w, h, x, y, pw, ph);
  still_->draw(*renderer_, t, target, x, h - y - ph, pw, ph, q, false);
  if (options.pixels) pixels_.apply(target, h, x, h - y - ph, pw, ph, PixelGrid::screen(w, h));
  screen.end();
  return true;
}

void Cinematics::end_still() {
  if (still_) still_->unload(*renderer_);
  still_.reset();
  still_name_.clear();
}

void Cinematics::drop_prepared() {
  for (auto& [film, view] : prepared_) view->unload(*renderer_);
  prepared_.clear();
}

bool Cinematics::viewer_ready(const std::string& picture, const Options& options) {
  if (texture_cap_ == options.texture_cap && viewers_.count(picture)) return true;
  if (viewers_failed_.count(picture)) return false;
  const std::string path = library_.for_film(picture);
  if (path.empty()) return false;
  if (reader_.joinable() && !read_done_) return false;
  if (viewers_tried_.insert(picture).second) {  // first the models, on the thread
    expect(picture, options.texture_cap);
    if (reader_.joinable()) return false;
  }
  enhance::CinematicScene scene;
  std::vector<std::string> notes;
  std::string err;
  const Uint64 t0 = SDL_GetTicks();
  auto view = std::make_unique<SceneView>();
  if (!enhance::read_cinematic(path, scene, notes, err)) say(err + "; the original picture shows");
  else if (ensure_renderer() && load_scene(picture, scene, options.texture_cap, *view)) {
    viewers_[picture] = std::move(view);
    say(picture + ": ready in " + std::to_string(SDL_GetTicks() - t0) + " ms");
    return true;
  }
  viewers_failed_.insert(picture);
  return false;
}

void Cinematics::draw_viewer(const std::string& picture, unsigned target_fbo, int w, int h, const Options& options,
                             const enhance::StarTravel& travel) {
  const auto it = viewers_.find(picture);
  if (it == viewers_.end()) return;
  RenderQuality q;
  q.samples = std::max(1, options.samples);
  q.max_lines = options.max_lines;
  double t = double(SDL_GetTicksNS()) / 1e9;
  if (static const char* at = SDL_getenv("AFU_VIEWERAT"); at) t = std::atof(at);  // (tests: this moment)
  it->second->draw(*renderer_, std::fmod(t, std::max(0.1, it->second->scene().duration)), target_fbo, 0, 0, w, h, q, options.shadows, -1, &travel);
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
  FilmReel reel;  // the film's own pictures, if some shots show them
  if (scene.shows_film() && !reel.open(bytes)) {
    say(film + ": its pictures cannot be read for the new scene; the original film plays");
    return result;
  }

  // the models and textures, under a black picture
  int w = 0, h = 0;
  screen.begin(w, h);
  screen.end();
  const Uint64 t0 = SDL_GetTicks();
  std::unique_ptr<SceneView> loaded;
  if (const auto it = prepared_.find(film); it != prepared_.end() && texture_cap_ == options.texture_cap) {
    loaded = std::move(it->second);
    prepared_.erase(it);
  } else {
    drop_prepared();
    loaded = std::make_unique<SceneView>();
    if (!load_scene(film, scene, options.texture_cap, *loaded)) return result;
  }
  SceneView& view = *loaded;
  if (reel.is_open()) view.set_film(&reel);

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
  q.max_lines = options.max_lines;
  q.steady = true;
  if (const char* k = SDL_getenv("AFU_SLOWCARD")) q.slower = float(std::atof(k));  // (tests)
  // the first picture is the slow one (the driver sets up the shaders and textures): drawn before the clock starts
  int x = 0, y = 0, pw = 0, ph = 0;
  unsigned overlay = 0;  // the subtitle that shows now (a texture; 0: none)
  auto draw = [&](double t) {
    const unsigned target = screen.begin(w, h);
    SceneView::picture_rect(scene.aspect, w, h, x, y, pw, ph);
    view.draw(*renderer_, t, target, x, h - y - ph, pw, ph, q, options.shadows);
    if (options.pixels) pixels_.apply(target, h, x, h - y - ph, pw, ph, PixelGrid::screen(w, h));
    if (overlay) {  // over the largest 4:3 screen in the middle of the window: where and as large as on the film
      const float sw = std::min(float(w), float(h) * 4 / 3), sh = sw * 3 / 4;
      const float x0 = (float(w) - sw) / 2, y0 = (float(h) - sh) / 2, x1 = x0 + sw, y1 = y0 + sh;
      auto v = [](float px, float py, float u, float s) { return ModelRenderer::Vertex2D{px, py, u, s, 1, 1, 1, 1}; };
      renderer_->draw_2d_at(target, 0, 0, w, h,
                            {v(x0, y0, 0, 0), v(x1, y0, 1, 0), v(x0, y1, 0, 1), v(x1, y0, 1, 0), v(x1, y1, 1, 1), v(x0, y1, 0, 1)}, overlay, true);
    }
    screen.end();
  };
  // the passages in which the original film's own picture shows: its pictures are made one after the other all along,
  // since each is built from the last
  FvfDecoder pictures;
  bool have_pictures = !scene.film.empty() && pictures.open(bytes);
  auto show_film = [&](double t) {
    const int wanted = std::min(int(t / kFilmFrame + 1e-6) + 1, pictures.frame_count());
    if (pictures.frame() > wanted) have_pictures = pictures.open(bytes);  // (tests jump back)
    while (have_pictures && pictures.frame() < wanted && pictures.next()) {}
  };
  auto show = [&](double t) {
    if (film_options.overlay && film_options.overlay_changed && film_options.overlay_changed(std::uint64_t(t * 1000))) {
      if (overlay) renderer_->delete_texture(overlay);
      std::vector<std::uint8_t> rgba;
      int ow = 0, oh = 0;
      overlay = film_options.overlay(rgba, ow, oh) ? renderer_->texture_rgba(rgba.data(), ow, oh, false, true, false) : 0;
    }
    if (have_pictures) show_film(t);
    if (have_pictures && scene.shows_film(t)) {
      const std::uint32_t* rgb = pictures.rgb().data();
      int fw = 320, fh = 200;
      if (film_options.draw_over) film_options.draw_over(rgb, fw, fh);
      screen.film(rgb, fw, fh);
    }
    else draw(t);
  };
  show(0);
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
  long shown = 0;
  float coarsest = 1;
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
    show(t);
    ++shown;
    coarsest = std::min(coarsest, renderer_->stats().layer_scale);
    if (film_options.each_frame) film_options.each_frame();
    // (no waiting for the monitor on this driver, or a hidden window: do not spin)
    if (SDL_GetTicksNS() - before < 2000000) SDL_Delay(2);
  }
  result.ms = (SDL_GetTicksNS() - start) / 1000000;
  if (sound) SDL_DestroyAudioStream(sound);
  SDL_GL_SetSwapInterval(interval);
  if (overlay) renderer_->delete_texture(overlay);
  view.set_film(nullptr);
  reel.close(*renderer_);
  view.unload(*renderer_);
  char b[96];
  std::snprintf(b, sizeof b, ": %ld pictures in %.1f s", shown, double(result.ms) / 1000.0);
  std::string coarse;
  if (coarsest < 1) coarse = "; painted skies down to " + std::to_string(int(coarsest * 100 + 0.5f)) + "% of their rows to keep up";
  say(film + b + coarse);
  return result;
}

}  // namespace afu::platform
