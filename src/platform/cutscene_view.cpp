// SPDX-License-Identifier: GPL-3.0-or-later
// OpenAFU Cutscene Player (developer tool): lists the films that are drawn anew (Enhancements/Cinematics/*.json) and plays
// them with the original film's sound, without starting the game. The original can be shown instead or beside it, at the
// same moment.
//   openafu-cutscenes [film] [--game <folder, CD drive or CD image>] [--enh <Enhancements folder>]
// Game files: --game, else the game= line of openafu.ini beside the program. Without them there is no sound and no original.
// Built with AFU_COMPARE_WITH (compare/compare_scene.h) it also shows another checkout's version: A ours, B the other, C the original.
// Test runs: --shot <file.png> [--time t] [--view new|other|original|both|all] [--size WxH] saves one picture, without the time line (--bar: with it), and exits (no film: the list).
// --lines <n> draws the scene at most n lines high, as the launcher's Scene Resolution does. With --bench instead of --shot a few
// pictures are drawn unseen and the graphics card's time for one is printed.
// --run <from-to> --csv <file> [--steady] draws that part of the film without a break, 60 pictures for each second of it, and writes the
// time of each (--view new or other; --steady: the other version may lower its detail as it does in its game).
// --dump <file.rgb> writes every picture of the original film as raw 320 x 200 RGB, for tools/assets/match_camera.py.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "afu/dos/game_files.h"
#include "afu/enhance/cinematic.h"
#include "afu/enhance/image_io.h"
#include "afu/enhance/model_asset.h"
#include "afu/enhance/ship_config.h"
#include "afu/fvf.h"
#include "afu/maps.h"
#ifdef AFU_COMPARE_NAME
#include "compare/compare_scene.h"
#endif
#include "film_reel.h"
#include "model_renderer.h"
#include "scene_view.h"
#include "window_state.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

extern "C" const unsigned char afu_font_antonio_mv[];
extern "C" const unsigned int afu_font_antonio_mv_size;

namespace fs = std::filesystem;
using namespace afu;
using Vertex = platform::ModelRenderer::Vertex2D;

namespace {

fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string to_utf8(const fs::path& p) { const auto u = p.u8string(); return std::string(u.begin(), u.end()); }
std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

struct Text {  // Antonio, SIL Open Font License
  stbtt_bakedchar chars[96];
  unsigned texture = 0;
  float size = 0;
  static constexpr int kAtlas = 1024;
  bool make(platform::ModelRenderer& r, float px) {
    size = px;
    std::vector<std::uint8_t> bmp(std::size_t(kAtlas) * kAtlas);
    if (stbtt_BakeFontBitmap(afu_font_antonio_mv, 0, px, bmp.data(), kAtlas, kAtlas, 32, 96, chars) <= 0) return false;
    texture = r.texture_r8(bmp.data(), kAtlas, kAtlas);
    return texture != 0;
  }
  void add(std::vector<Vertex>& out, float x, float y, const std::string& s, float r, float g, float b) const {
    y += size * 0.8f;
    for (unsigned char c : s) {
      if (c < 32 || c >= 128) continue;
      stbtt_aligned_quad q;
      stbtt_GetBakedQuad(chars, kAtlas, kAtlas, c - 32, &x, &y, &q, 1);
      const Vertex v[6] = {{q.x0, q.y0, q.s0, q.t0, r, g, b, 1}, {q.x1, q.y0, q.s1, q.t0, r, g, b, 1}, {q.x1, q.y1, q.s1, q.t1, r, g, b, 1},
                           {q.x0, q.y0, q.s0, q.t0, r, g, b, 1}, {q.x1, q.y1, q.s1, q.t1, r, g, b, 1}, {q.x0, q.y1, q.s0, q.t1, r, g, b, 1}};
      out.insert(out.end(), v, v + 6);
    }
  }
  float width(const std::string& s) const {
    float x = 0, y = 0;
    for (unsigned char c : s) {
      if (c < 32 || c >= 128) continue;
      stbtt_aligned_quad q;
      stbtt_GetBakedQuad(chars, kAtlas, kAtlas, c - 32, &x, &y, &q, 1);
    }
    return x;
  }
};

void rect(std::vector<Vertex>& out, float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
  const Vertex v[6] = {{x0, y0, 0, 0, r, g, b, a}, {x1, y0, 1, 0, r, g, b, a}, {x1, y1, 1, 1, r, g, b, a},
                       {x0, y0, 0, 0, r, g, b, a}, {x1, y1, 1, 1, r, g, b, a}, {x0, y1, 0, 1, r, g, b, a}};
  out.insert(out.end(), v, v + 6);
}

struct Film {
  std::string file, scene, title;  // "warpout1.fvf", the scene's path, the holodeck's title
  double seconds = 0;
  bool in_other = false;  // the other version has it too (scene empty: only that one)
};

// The versions, as bits of what is shown.
constexpr unsigned kNew = 1, kOther = 2, kOriginal = 4;
#ifdef AFU_COMPARE_NAME
constexpr const char* kNames[3] = {"A  OURS", "B  " AFU_COMPARE_NAME, "C  ORIGINAL"};
#else
constexpr const char* kNames[3] = {"NEW", "", "ORIGINAL"};
#endif

struct Player {
  SDL_Window* window = nullptr;
  platform::ModelRenderer r;
  Text text, small;
  float ui = 1;
  std::string root;
  enhance::EnhancementLibrary ships;
  std::shared_ptr<dos::GameFiles> game;
  std::vector<Film> films;
  int row = 0;           // in the list
  int now = -1;          // the film that is open (-1: the list)
  std::string message;

  std::unique_ptr<platform::SceneView> view;
  bool other = false;        // there is another version (its renderer runs)
  double new_ms = 0, other_ms = 0;  // to load them
  double other_length = 0;   // of its scene for the open film (0: it has none)
  unsigned show = kNew;
  unsigned all() const { return kNew | kOriginal | (other ? kOther : 0u); }
  double film_seconds = 0;   // of the original
  double length = 0, t = 0;
  bool playing = false, scrubbing = false, muted = false;
  Uint64 last_ns = 0, touched = 0;  // the clock; when the mouse or a key was last used

  std::vector<std::uint8_t> bytes;  // the original film
  platform::FilmReel original;     // for the comparison
  platform::FilmReel in_scene;     // for the scene's shots that show the film (their pictures stop at the cuts)
  int lines = 0;  // RenderQuality::max_lines
  bool bare = false;  // the picture alone, without the time line
  std::vector<std::uint8_t> sound;  // 8 bit, 22050 Hz
  SDL_AudioStream* stream = nullptr;

  void find_films() {
    enhance::CinematicLibrary lib;
    lib.scan(root);
    ships.scan(root);
    std::vector<MovieEntry> titles;
    if (game)
      if (const auto f = game->resource("movie.map"))
        if (auto m = parse_movie_map(*f, false)) titles = std::move(*m);
    films.clear();
    for (const auto& [file, path] : lib.by_film) {
      if (file.size() < 4 || file.substr(file.size() - 4) != ".fvf") continue;  // (the card with the legal text is not a film)
      enhance::CinematicScene s;
      std::vector<std::string> notes;
      std::string err;
      Film f{file, path, file, 0};
      if (enhance::read_cinematic(path, s, notes, err)) f.title = s.name.empty() ? file : s.name, f.seconds = s.duration;
      for (const MovieEntry& m : titles)
        if (lower(m.file) == file) f.title = m.comment;
      films.push_back(f);
    }
#ifdef AFU_COMPARE_NAME
    for (int k = 0, n = other ? compare_scan() : 0; k < n; ++k) {
      const char* title = nullptr;
      Film f;
      f.file = compare_film(k, &title, &f.seconds);
      f.title = title;
      if (f.file.size() < 4 || f.file.substr(f.file.size() - 4) != ".fvf") continue;  // (also pictures of the bridge's viewer)
      bool known = false;
      for (Film& have : films)
        if (have.file == f.file) known = have.in_other = true;
      if (known) continue;
      for (const MovieEntry& m : titles)
        if (lower(m.file) == f.file) f.title = m.comment;
      f.in_other = true;
      films.push_back(f);
    }
    std::sort(films.begin(), films.end(), [](const Film& a, const Film& b) { return a.file < b.file; });
#endif
    if (films.empty()) message = "No scenes in " + root + "/Cinematics";
    else for (const std::string& m : lib.messages) message = m;
  }

  // ---- opening and closing ----
  void load_other(bool models) {
    other_length = 0;
#ifdef AFU_COMPARE_NAME
    if (!other) return;
    other_length = compare_open(films[std::size_t(now)].file.c_str(), models);
    if (const std::string m = compare_message(); !m.empty() && message.empty()) message = std::string(AFU_COMPARE_NAME ": ") + m;
#else
    (void)models;
#endif
  }
  void load(bool models) {
    const Uint64 a = SDL_GetTicksNS();
    load_scene();
    const Uint64 b = SDL_GetTicksNS();
    load_other(models);
    new_ms = double(b - a) / 1e6, other_ms = double(SDL_GetTicksNS() - b) / 1e6;
    length = std::max(view ? view->scene().duration : 0.0, other_length);
    if (length <= 0) length = film_seconds;
    if (length <= 0) length = 1;
  }
  bool load_scene() {
    const std::string path = films[std::size_t(now)].scene;
    enhance::CinematicScene s;
    std::vector<std::string> notes;
    std::string err;
    message.clear();
    if (view) view->unload(r);
    view.reset();
    if (path.empty()) return false;
    if (!enhance::read_cinematic(path, s, notes, err)) { message = err; return false; }
    if (!notes.empty()) message = notes.front();
    notes.clear();
    auto v = std::make_unique<platform::SceneView>();
    const bool whole = v->load(r, s, ships, root, {}, {}, notes);
    if (!notes.empty()) message = notes.front();
    if (!whole && message.empty()) message = "something in the scene is missing";
    if (v->scene().shows_film()) {
      if (in_scene.is_open() || in_scene.open(bytes)) v->set_film(&in_scene);
      else message = "some shots show the original film: they need the game files";
    }
    view = std::move(v);
    return true;
  }

  void open(int k) {
    close();
    now = row = k;
    const Film& f = films[std::size_t(k)];
    SDL_SetWindowTitle(window, ("OpenAFU Cutscene Player - " + f.title).c_str());
    int w, h;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    std::vector<Vertex> bg, fg;
    rect(bg, 0, 0, float(w), float(h), 0, 0, 0, 1);
    text.add(fg, (float(w) - text.width("LOADING")) / 2, float(h) / 2, "LOADING", 1, 0.6f, 0.2f);
    r.draw_2d_at(0, 0, 0, w, h, bg, 0, false);
    r.draw_2d_at(0, 0, 0, w, h, fg, text.texture, false);
    SDL_GL_SwapWindow(window);
    bytes.clear();
    if (game)
      if (auto b = game->resource(f.file)) bytes = std::move(*b);
    film_seconds = 0;
    if (!bytes.empty()) {
      FvfDecoder d;
      if (d.open(bytes)) {
        while (d.next()) sound.insert(sound.end(), d.audio().begin(), d.audio().end());
        film_seconds = d.frame() * d.us_per_frame() / 1e6;
      }
      original.open(bytes);
    }
    load(false);
    t = 0;
    touched = SDL_GetTicks();
    if (show != kOriginal) {  // the first picture is the slow one
      SDL_GetWindowSizeInPixels(window, &w, &h);
      draw(w, h);
      SDL_GL_SwapWindow(window);
    }
    set_playing(true);
  }
  void close() {
    set_playing(false);
    if (view) view->unload(r);
    view.reset();
#ifdef AFU_COMPARE_NAME
    if (other) compare_close();
#endif
    other_length = 0;
    original.close(r);
    in_scene.close(r);
    sound.clear();
    now = -1;
    SDL_SetWindowTitle(window, "OpenAFU Cutscene Player");
  }

  // ---- the clock and the sound ----
  void sync_sound() {
    if (!stream) return;
    SDL_ClearAudioStream(stream);
    if (!playing || scrubbing) { SDL_PauseAudioStreamDevice(stream); return; }
    double offset = 0;
    float volume = 1;
    if (view) {
      if (view->scene().audio.source != enhance::SceneAudio::Source::Film) return;
      offset = view->scene().audio.offset, volume = view->scene().audio.volume;
    }
    const std::size_t at = std::size_t(std::max(0.0, (t + offset) * 22050));
    if (at < sound.size()) {
      SDL_PutAudioStreamData(stream, sound.data() + at, int(sound.size() - at));
      SDL_FlushAudioStream(stream);
    }
    SDL_SetAudioStreamGain(stream, muted ? 0 : volume);
    SDL_ResumeAudioStreamDevice(stream);
  }
  void set_playing(bool on) {
    if (on && t >= length) t = 0;
    playing = on;
    last_ns = SDL_GetTicksNS();
    sync_sound();
  }
  void seek(double to) {
    t = std::clamp(to, 0.0, length);
    last_ns = SDL_GetTicksNS();
    sync_sound();
  }
  void step() {
    const Uint64 n = SDL_GetTicksNS();
    if (now >= 0 && playing && !scrubbing) {
      t += double(n - last_ns) / 1e9;
      if (t >= length) { t = length; set_playing(false); touched = SDL_GetTicks(); }
    }
    last_ns = n;
  }

  // ---- the picture ---- (2D always through draw_2d_at: a scene leaves its own viewport behind)
  static void fit(float x, float y, float w, float h, float out[4]) {  // 16:10: the films' own pixels, which the new cameras follow
    const float pw = std::min(w, h * 1.6f), ph = pw / 1.6f;
    out[0] = x + (w - pw) / 2, out[1] = y + (h - ph) / 2, out[2] = pw, out[3] = ph;
  }
  void draw_original(const float b[4], int w, int h) {
    original.wind_to(int(std::min(t, length - 1e-3) * 1e6 / original.us_per_frame()));
    const unsigned original_picture = original.texture(r);
    if (!original_picture) return;
    std::vector<Vertex> p;
    rect(p, b[0], b[1], b[0] + b[2], b[1] + b[3], 1, 1, 1, 1);
    r.draw_2d_at(0, 0, 0, w, h, p, original_picture, true);
  }
  void draw_new(int x, int y, int pw, int ph, int h) {
    platform::RenderQuality q;
    q.samples = 4;
    q.max_lines = lines;
    // (the last moment, not the end: a scene may be black there)
    view->draw(r, std::min(t, view->scene().duration - 1e-3), 0, x, h - y - ph, pw, ph, q);
  }
  void draw(int w, int h) {
    std::vector<Vertex> bg, fg, tiny;
    rect(bg, 0, 0, float(w), float(h), 0, 0, 0, 1);
    r.draw_2d_at(0, 0, 0, w, h, bg, 0, false);
    if (now < 0) { draw_list(w, h); return; }
    const float W = float(w), H = float(h);
    std::vector<int> panes;
    for (int k = 0; k < 3; ++k)
      if (show & (1u << k)) panes.push_back(k);
    const bool several = panes.size() > 1;
    // three: in a row, or two above one if they are larger so (the time line has its own room below)
    const float strip = several ? small.size * 1.5f : 0, room = several && !bare ? H - 94 * ui : H;
    int cols = int(panes.size()), rows = 1;
    if (cols == 3 && std::min(W / 2, (room / 2 - strip) * 1.6f) > std::min(W / 3, (room - strip) * 1.6f)) cols = rows = 2;
    for (std::size_t i = 0; i < panes.size(); ++i) {
      const int k = panes[i], line = int(i) / cols, in_line = std::min(cols, int(panes.size()) - line * cols);
      const float cw = W / float(cols), ch = room / float(rows);
      const float left = (W - cw * float(in_line)) / 2 + cw * float(int(i) % cols), gap = several ? 2 * ui : 0;
      float a[4];
      fit(left + gap, ch * float(line) + strip, cw - 2 * gap, ch - strip - gap, a);
      std::string missing;
      if (k == 2) {
        if (original.is_open()) draw_original(a, w, h);
        else missing = "no game files";
      } else if (k == 0 && view) {
        int x = int(a[0]), y = int(a[1]), pw = int(a[2]), ph = int(a[3]);
        if (!several) platform::SceneView::picture_rect(view->scene().aspect, w, h, x, y, pw, ph);
        draw_new(x, y, pw, ph, h);
      } else if (k == 1 && other_length > 0) {
#ifdef AFU_COMPARE_NAME
        if (several) compare_draw(t, int(a[0]), int(a[1]), int(a[2]), int(a[3]), h, playing);
        else compare_draw(t, 0, 0, w, h, h, playing);
#endif
      } else missing = "this version has no new scene for the film";
      if (several) small.add(tiny, a[0] + 4 * ui, a[1] - small.size * 1.3f, kNames[k], k == 2 ? 0.6f : 1, k == 2 ? 0.75f : k ? 0.85f : 0.6f, k == 2 ? 1 : k ? 0.4f : 0.2f);
      if (!missing.empty()) small.add(tiny, a[0] + (a[2] - small.width(missing)) / 2, a[1] + a[3] / 2, missing, 0.6f, 0.65f, 0.75f);
    }
    bg.clear();
    if (!bare && (!playing || scrubbing || SDL_GetTicks() - touched < 2500)) {
      const float m = 40 * ui, yb = bar_y(h), bh = 8 * ui;
      rect(bg, 0, yb - 46 * ui, W, H, 0, 0, 0, 0.55f);
      rect(bg, m, yb, W - m, yb + bh, 0.2f, 0.23f, 0.3f, 1);
      rect(bg, m, yb, m + (W - 2 * m) * float(t / length), yb + bh, 1, 0.6f, 0.2f, 1);
      char b[200];
      std::string shown;
      for (const int k : panes) shown += (shown.empty() ? "" : "  |  ") + std::string(kNames[k]);
      std::snprintf(b, sizeof b, "%s   %.1f / %.1f s   %s%s", films[std::size_t(now)].title.c_str(), t, length, shown.c_str(), muted ? "   muted" : "");
      text.add(fg, m, yb - 36 * ui, b, 1, 1, 1);
      small.add(tiny, m, yb + 14 * ui,
                other ? "Space pause   Left/Right 1 s (Shift: one film picture)   1/2/3 or Tab: A/B/C alone   Shift+1/2/3: add or remove   V all   PgUp/PgDn film   M mute   F5 reload   F11 full screen   Esc list"
                      : "Space pause   Left/Right 1 s (Shift: one film picture)   Tab new/original   V side by side   PgUp/PgDn film   M mute   F5 reload   F11 full screen   Esc list",
                0.7f, 0.75f, 0.85f);
    }
    if (!message.empty()) small.add(tiny, 12 * ui, 10 * ui, message, 1, 0.4f, 0.3f);
    r.draw_2d_at(0, 0, 0, w, h, bg, 0, false);
    r.draw_2d_at(0, 0, 0, w, h, fg, text.texture, false);
    r.draw_2d_at(0, 0, 0, w, h, tiny, small.texture, false);
  }
  float bar_y(int h) const { return float(h) - 44 * ui; }
  bool on_bar(float x, float y, int w, int h, double& at) const {
    const float m = 40 * ui;
    at = std::clamp(double((x - m) / (float(w) - 2 * m)), 0.0, 1.0) * length;
    return y > bar_y(h) - 10 * ui && y < bar_y(h) + 18 * ui;
  }

  // ---- the list ----
  float row_height() const { return 34 * ui; }
  float list_top() const { return 90 * ui; }
  int first_row(int h) const {  // so that the chosen row is in the window
    const int fit_rows = std::max(1, int((float(h) - list_top() - 50 * ui) / row_height()));
    return std::max(0, row - fit_rows + 1);
  }
  int row_at(float y, int h) const {
    if (y < list_top()) return -1;
    const int k = first_row(h) + int((y - list_top()) / row_height());
    return k < int(films.size()) ? k : -1;
  }
  void draw_list(int w, int h) {
    std::vector<Vertex> bg, fg, tiny;
    const float m = 40 * ui;
    text.add(fg, m, 30 * ui, "CUTSCENES DRAWN ANEW", 1, 0.6f, 0.2f);
    for (int k = first_row(h); k < int(films.size()); ++k) {
      const float y = list_top() + float(k - first_row(h)) * row_height();
      if (y > float(h) - 50 * ui) break;
      const Film& f = films[std::size_t(k)];
      if (k == row) rect(bg, m - 10 * ui, y, float(w) - m + 10 * ui, y + row_height() - 4 * ui, 0.16f, 0.3f, 0.52f, 1);
      text.add(fg, m, y + 3 * ui, f.title, 1, 1, 1);
      char b[80];
      std::snprintf(b, sizeof b, "%s%s   %.0f s", !other ? "" : f.scene.empty() ? "only B   " : f.in_other ? "A + B   " : "only A   ", f.file.c_str(), f.seconds);
      small.add(tiny, float(w) - m - small.width(b), y + 7 * ui, b, 0.7f, 0.75f, 0.85f);
    }
    std::string foot = "Click or Enter: play   Up/Down: choose   F5: read the folder again   F11: full screen   Esc: quit";
    if (!game) foot += "   (no game files found: no sound, no original)";
    small.add(tiny, m, float(h) - 34 * ui, foot, 0.7f, 0.75f, 0.85f);
    if (!message.empty()) small.add(tiny, m, 64 * ui, message, 1, 0.4f, 0.3f);
    r.draw_2d_at(0, 0, 0, w, h, bg, 0, false);
    r.draw_2d_at(0, 0, 0, w, h, fg, text.texture, false);
    r.draw_2d_at(0, 0, 0, w, h, tiny, small.texture, false);
  }
};

}  // namespace

int main(int argc, char** argv) {
  Player p;
  std::string film, shot, dump, view, picked;
  bool bench = false, bar = false, steady = false;
  double run_from = 0, run_to = 0;
  std::string csv;
  int width = 1280, height = 800;
  double at = 0;
  const char* bp = SDL_GetBasePath();
  const fs::path base = from_utf8(bp ? bp : "");
  std::error_code ec;
  p.root = to_utf8(base / "Enhancements");
#ifdef AFU_SOURCE_ENHANCEMENTS  // the repository's own folder, so that F5 shows a changed scene without a build
  if (fs::is_directory(from_utf8(AFU_SOURCE_ENHANCEMENTS), ec)) p.root = AFU_SOURCE_ENHANCEMENTS;
#endif
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
    if (a == "--shot") shot = next();
    else if (a == "--dump") dump = next();
    else if (a == "--lines") p.lines = std::atoi(next().c_str());
    else if (a == "--bench") bench = true;
    else if (a == "--bar") bar = true;
    else if (a == "--run") { const std::string s = next(); std::sscanf(s.c_str(), "%lf-%lf", &run_from, &run_to); }
    else if (a == "--csv") csv = next();
    else if (a == "--steady") steady = true;
    else if (a == "--time") at = std::atof(next().c_str());
    else if (a == "--view") view = next();
    else if (a == "--size") { const std::string s = next(); std::sscanf(s.c_str(), "%dx%d", &width, &height); }
    else if (a == "--game") picked = next();
    else if (a == "--enh") p.root = next();
    else film = lower(a);
  }
  if (!film.empty() && film.find('.') == std::string::npos) film += ".fvf";
  if (picked.empty())
    if (std::ifstream in(base / "openafu.ini"); in)
      for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.rfind("game=", 0) == 0) picked = line.substr(5);
      }
  if (!picked.empty()) {
    std::string report;
    p.game = dos::GameFiles::detect(from_utf8(picked), report);
    if (!p.game) std::fprintf(stderr, "game files: %s\n", report.c_str());
  }

  if (!dump.empty()) {
    auto b = p.game ? p.game->resource(film) : std::nullopt;
    FvfDecoder d;
    if (!b || !d.open(std::move(*b))) { std::fprintf(stderr, "cannot read %s\n", film.c_str()); return 1; }
    std::ofstream out(from_utf8(dump), std::ios::binary);
    std::vector<char> px(320 * 200 * 3);
    while (d.next()) {
      for (std::size_t k = 0; k < 320 * 200; ++k) {
        const std::uint32_t c = d.rgb()[k];
        px[k * 3] = char(c >> 16), px[k * 3 + 1] = char(c >> 8), px[k * 3 + 2] = char(c);
      }
      out.write(px.data(), std::streamsize(px.size()));
    }
    out.close();
    if (!out) { std::fprintf(stderr, "cannot write %s\n", dump.c_str()); return 1; }
    std::printf("saved %s, %d pictures\n", dump.c_str(), d.frame());
    return 0;
  }

  const bool test = !shot.empty() || bench || run_to > run_from;
  if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  p.window = SDL_CreateWindow("OpenAFU Cutscene Player", width, height,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (test ? SDL_WINDOW_HIDDEN : 0));
  const SDL_GLContext context = p.window ? SDL_GL_CreateContext(p.window) : nullptr;
  std::string err = "This computer's graphics driver cannot do OpenGL 3.3, which the player needs.";
  if (!context || !p.r.init(err)) {
    std::fprintf(stderr, "%s (%s)\n", err.c_str(), SDL_GetError());
    if (!test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU Cutscene Player", err.c_str(), p.window);
    return 1;
  }
  SDL_GL_SetSwapInterval(test ? 0 : 1);
  if (!test && SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    const SDL_AudioSpec spec{SDL_AUDIO_U8, 1, 22050};
    p.stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  }
  p.ui = std::max(1.0f, SDL_GetWindowDisplayScale(p.window));
  p.text.make(p.r, 22 * p.ui);
  p.small.make(p.r, 15 * p.ui);
#ifdef AFU_COMPARE_NAME
  std::string other_root = to_utf8(base / "Enhancements-other");
#ifdef AFU_COMPARE_ENHANCEMENTS  // the other checkout's own folder
  if (fs::is_directory(from_utf8(AFU_COMPARE_ENHANCEMENTS), ec)) other_root = AFU_COMPARE_ENHANCEMENTS;
#endif
  p.other = compare_start(SDL_GL_GetProcAddress, other_root.c_str());
  if (!p.other) std::fprintf(stderr, "%s: %s\n", AFU_COMPARE_NAME, compare_message());
  if (view.empty()) view = "all";
#endif
  p.show = view == "original" ? kOriginal : view == "both" ? kNew | kOriginal : view == "all" ? p.all() : view == "other" && p.other ? kOther : kNew;
  p.find_films();
  if (!film.empty()) {
    int k = 0;
    while (k < int(p.films.size()) && p.films[std::size_t(k)].file != film) ++k;
    if (k < int(p.films.size())) p.open(k);
    else {
      p.message = "There is no new scene for " + film;
      if (test) { std::fprintf(stderr, "%s\n", p.message.c_str()); return 1; }
    }
  }

  if (test) {
    int w, h;
    SDL_GetWindowSizeInPixels(p.window, &w, &h);
    p.playing = false;
    p.bare = !bar;
    p.t = std::clamp(at, 0.0, std::max(p.length, 0.0));
    std::vector<std::uint8_t> px;
    if (run_to > run_from) {
      std::ofstream out(from_utf8(csv));
      double detail = 1, bytes = double(p.r.gpu_bytes());
      const int n = int((run_to - run_from) * 60);
      for (int k = -240; k < n; ++k) {  // (first four seconds that do not count: the card speeds up, the driver gets ready)
        p.t = run_from + double(k < 0 ? (k + 240) * n / 240 : k) / 60;
        p.playing = steady && k >= 0;
        const Uint64 start = SDL_GetTicksNS();
        p.draw(w, h);
        p.r.read_pixels(0, 0, 0, 1, 1, px);
        const double whole = double(SDL_GetTicksNS() - start) / 1e6;
        double gpu = p.r.stats().gpu_ms;
#ifdef AFU_COMPARE_NAME
        if (p.show == kOther) gpu = compare_gpu_ms(&detail, &bytes);
#endif
        if (k >= 0) out << p.t << ',' << whole << ',' << gpu << ',' << detail << '\n';
      }
      std::printf("%dx%d models %.0f MB loaded in %.0f ms\n", w, h, bytes / 1048576, p.show == kOther ? p.other_ms : p.new_ms);
      return 0;
    }
    if (bench) {
      double best = 1e9, whole = 1e9;
      for (int k = 0; k < 7; ++k) {  // (the time comes two pictures later; short breaks keep the card cool)
        const Uint64 start = SDL_GetTicksNS();
        p.draw(w, h);
        p.r.read_pixels(0, 0, 0, 1, 1, px);
        if (k > 2) whole = std::min(whole, double(SDL_GetTicksNS() - start) / 1e6);
        if (k > 2 && p.r.stats().gpu_ms > 0) best = std::min(best, p.r.stats().gpu_ms);
        SDL_Delay(60);
      }
      std::printf("%dx%d, at most %d lines, %.1f s: %.1f ms (all versions shown, until the picture is there: %.1f ms)\n", w, h, p.lines, p.t, best, whole);
      return 0;
    }
    p.draw(w, h);
    const bool ok = p.r.read_pixels(0, 0, 0, w, h, px) && enhance::write_png(shot, px.data(), w, h);
    if (!p.message.empty()) std::printf("%s\n", p.message.c_str());
    std::printf("%s %s, %zu films\n", ok ? "saved" : "could not save", shot.c_str(), p.films.size());
    return ok ? 0 : 1;
  }

  for (bool running = true; running;) {
    int w, h, ww, wh;
    SDL_GetWindowSizeInPixels(p.window, &w, &h);
    SDL_GetWindowSize(p.window, &ww, &wh);
    const float px = float(w) / float(std::max(1, ww));
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      double to;
      if (e.type == SDL_EVENT_QUIT) running = false;
      else if (e.type == SDL_EVENT_MOUSE_MOTION) {
        p.touched = SDL_GetTicks();
        if (p.now < 0) {
          if (const int k = p.row_at(e.motion.y * px, h); k >= 0) p.row = k;
        } else if (p.scrubbing) {
          p.on_bar(e.motion.x * px, 0, w, h, to);
          p.t = to;
        }
      } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        p.touched = SDL_GetTicks();
        if (p.now < 0) {
          if (const int k = p.row_at(e.button.y * px, h); k >= 0) p.open(k);
        } else if (p.on_bar(e.button.x * px, e.button.y * px, w, h, to)) {
          p.scrubbing = true;
          p.seek(to);
        } else p.set_playing(!p.playing);
      } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && p.scrubbing) {
        p.scrubbing = false;
        p.seek(p.t);
      } else if (e.type == SDL_EVENT_KEY_DOWN) {
        p.touched = SDL_GetTicks();
        const SDL_Keycode k = e.key.key;
        const int n = int(p.films.size());
        if (k == SDLK_F11) platform::toggle_borderless(p.window, e.key.repeat);
        else if (p.now < 0) {
          if (k == SDLK_ESCAPE) running = false;
          else if (k == SDLK_UP) p.row = std::max(0, p.row - 1);
          else if (k == SDLK_DOWN) p.row = std::max(0, std::min(n - 1, p.row + 1));
          else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) && n) p.open(p.row);
          else if (k == SDLK_F5) { p.message.clear(); p.find_films(); p.row = std::clamp(p.row, 0, std::max(0, int(p.films.size()) - 1)); }
        } else {
          const double jump = (e.key.mod & SDL_KMOD_SHIFT) ? 1.0 / 15 : 1.0;
          if (k == SDLK_ESCAPE) p.close();
          else if (k == SDLK_SPACE) p.set_playing(!p.playing);
          else if (k == SDLK_LEFT) p.seek(p.t - jump);
          else if (k == SDLK_RIGHT) p.seek(p.t + jump);
          else if (k == SDLK_HOME) p.seek(0);
          else if (k == SDLK_END) p.seek(p.length);
          else if (k == SDLK_TAB) {  // the next version alone
            unsigned next = p.show == kNew ? kOther : p.show == kOther ? kOriginal : kNew;
            if (!(next & p.all())) next = kOriginal;
            p.show = next;
          } else if (k == SDLK_V) p.show = p.show == p.all() ? kNew : p.all();
          else if (p.other && e.key.scancode >= SDL_SCANCODE_1 && e.key.scancode <= SDL_SCANCODE_3) {
            const unsigned one = 1u << (e.key.scancode - SDL_SCANCODE_1);
            if (!(e.key.mod & SDL_KMOD_SHIFT)) p.show = one;
            else if (p.show != one) p.show ^= one;
          }
          else if (k == SDLK_M) { p.muted = !p.muted; p.sync_sound(); }
          else if (k == SDLK_PAGEDOWN) p.open((p.now + 1) % n);
          else if (k == SDLK_PAGEUP) p.open((p.now + n - 1) % n);
          else if (k == SDLK_F5) {  // Shift: the models too
            if (e.key.mod & SDL_KMOD_SHIFT) {
              if (p.view) p.view->unload(p.r);
              p.view.reset();
              p.r.unload_all();
              p.ships = {};
              p.ships.scan(p.root);
            }
            p.load((e.key.mod & SDL_KMOD_SHIFT) != 0);
            p.seek(p.t);
          }
        }
      }
    }
    p.step();
    SDL_GetWindowSizeInPixels(p.window, &w, &h);
    const Uint64 before = SDL_GetTicksNS();
    if (w > 0 && h > 0) p.draw(w, h);
    SDL_GL_SwapWindow(p.window);
    if (SDL_GetTicksNS() - before < 2000000) SDL_Delay(4);  // (no waiting for the monitor: do not spin)
  }
  p.close();
#ifdef AFU_COMPARE_NAME
  compare_stop();
#endif
  p.r.unload_all();
  if (p.stream) SDL_DestroyAudioStream(p.stream);
  SDL_GL_DestroyContext(context);
  SDL_DestroyWindow(p.window);
  SDL_Quit();
  return 0;
}
