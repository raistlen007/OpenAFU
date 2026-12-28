// SPDX-License-Identifier: GPL-3.0-or-later
// Built against the OTHER checkout's headers and sources: see compare_scene.h. In a folder of its own, because a quoted
// #include looks beside the file first and would find this checkout's headers.
#include "compare_scene.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "afu/enhance/cinematic.h"
#include "afu/enhance/ship_config.h"
#include "model_renderer.h"
#include "scene_view.h"

using namespace afu;

namespace {
CompareGl get_gl = nullptr;
struct Other {
  std::string root, message;
  platform::ModelRenderer r;
  enhance::EnhancementLibrary ships;
  enhance::CinematicLibrary library;
  std::vector<std::pair<std::string, std::string>> films;  // file, scene
  std::string title;
  std::unique_ptr<platform::SceneView> view;
};
std::unique_ptr<Other> o;
template <class Quality>
void set_steady(Quality& q, bool on) {  // (not every checkout has it)
  if constexpr (requires { q.steady; }) q.steady = on;
}
template <class Stats>
double sky_detail(const Stats& s) {
  if constexpr (requires { s.layer_scale; }) return double(s.layer_scale);
  else return 1;
}
}  // namespace

// The renderer's only call to SDL. The program has SDL built in, and a second copy here would know no window.
extern "C" SDL_FunctionPointer SDLCALL SDL_GL_GetProcAddress(const char* name) { return get_gl(name); }

bool compare_start(CompareGl gl, const char* enhancements) {
  get_gl = gl;
  o = std::make_unique<Other>();
  o->root = enhancements;
  return o->r.init(o->message);
}
void compare_stop() {
  if (!o) return;
  compare_close();
  o->r.unload_all();
  o.reset();
}
const char* compare_message() { return o ? o->message.c_str() : ""; }

int compare_scan() {
  o->ships = {};
  o->ships.scan(o->root);
  o->library = {};
  o->library.scan(o->root);
  o->films.assign(o->library.by_film.begin(), o->library.by_film.end());
  return int(o->films.size());
}
const char* compare_film(int k, const char** title, double* seconds) {
  const auto& [file, path] = o->films[std::size_t(k)];
  enhance::CinematicScene s;
  std::vector<std::string> notes;
  std::string err;
  const bool ok = enhance::read_cinematic(path, s, notes, err);
  o->title = ok && !s.name.empty() ? s.name : file;
  *title = o->title.c_str();
  *seconds = ok ? s.duration : 0;
  return file.c_str();
}

double compare_open(const char* film, bool models) {
  compare_close();
  o->message.clear();
  if (models) {
    o->r.unload_all();
    compare_scan();
  }
  const std::string path = o->library.for_film(film);
  if (path.empty()) return 0;
  enhance::CinematicScene s;
  std::vector<std::string> notes;
  if (!enhance::read_cinematic(path, s, notes, o->message)) return 0;
  notes.clear();
  auto v = std::make_unique<platform::SceneView>();
  if (!v->load(o->r, s, o->ships, o->root, {}, {}, notes)) o->message = "something in the scene is missing";
  if (!notes.empty()) o->message = notes.front();
  o->view = std::move(v);
  return s.duration;
}
void compare_close() {
  if (o && o->view) o->view->unload(o->r);
  if (o) o->view.reset();
}

double compare_gpu_ms(double* detail, double* model_bytes) {
  *detail = sky_detail(o->r.stats());
  *model_bytes = double(o->r.gpu_bytes());
  return o->r.stats().gpu_ms;
}

void compare_draw(double t, int x, int y, int w, int h, int window_h, bool playing) {
  if (!o || !o->view) return;
  const enhance::CinematicScene& s = o->view->scene();
  int px, py, pw, ph;
  platform::SceneView::picture_rect(s.aspect, w, h, px, py, pw, ph);
  platform::RenderQuality q;
  q.samples = 4;
  set_steady(q, playing);  // as its game does; a still picture in full detail
  o->view->draw(o->r, std::clamp(t, 0.0, std::max(0.0, s.duration - 1e-3)), 0, x + px, window_h - (y + py) - ph, pw, ph, q);
}
