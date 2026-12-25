// SPDX-License-Identifier: GPL-3.0-or-later
// OpenAFU Model Viewer (developer tool): shows an external ship model (.glb), a ship folder
// (ship.json with its emission controls and LOD rules) or a real-time cinematic scene, with the same
// renderer the game uses (model_renderer.*), without starting the game.
//  - Open a file: drag it onto the window or onto openafu-modelview.exe, or press O.
//  - Mouse: left drag turns, right or middle drag moves, wheel zooms; Shift + left drag moves the light.
//  - H shows every key on screen.
// Test runs: --shot <file.png> [--size WxH] [--frames n] [--time t] [--view n] [--lod n] [--wire] [--attach]
//            [--test-ship] renders, saves the picture and exits.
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
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "afu/enhance/asset_check.h"
#include "afu/enhance/cinematic.h"
#include "afu/enhance/image_io.h"
#include "afu/enhance/model_asset.h"
#include "afu/enhance/ship_config.h"
#include "afu/enhance/test_ship.h"
#include "model_renderer.h"
#include "scene_view.h"
#include "window_state.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

extern "C" const unsigned char afu_font_antonio_mv[];
extern "C" const unsigned int afu_font_antonio_mv_size;

namespace fs = std::filesystem;
using namespace afu;
using enhance::Mat4;
using enhance::Quat;
using enhance::Vec3;

namespace {

constexpr float kDeg = 3.14159265358979f / 180.0f;

std::string u8(const fs::path& p) {
  const auto s = p.u8string();
  return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}

// ---- on-screen text (Antonio, SIL OFL) ----
struct Text {
  stbtt_bakedchar chars[96];
  unsigned texture = 0;
  float size = 18;
  int atlas = 512;
  bool make(platform::ModelRenderer& r, float px) {
    size = px;
    atlas = px > 26 ? 1024 : 512;
    std::vector<std::uint8_t> bmp(std::size_t(atlas) * atlas);
    if (stbtt_BakeFontBitmap(afu_font_antonio_mv, 0, px, bmp.data(), atlas, atlas, 32, 96, chars) <= 0) return false;
    if (texture) r.delete_texture(texture);
    texture = r.texture_r8(bmp.data(), atlas, atlas);
    return texture != 0;
  }
  float width(const std::string& s) const {
    float x = 0, y = 0;
    for (unsigned char c : s) {
      if (c < 32 || c >= 128) continue;
      stbtt_aligned_quad q;
      stbtt_GetBakedQuad(chars, atlas, atlas, c - 32, &x, &y, &q, 1);
    }
    return x;
  }
  void add(std::vector<platform::ModelRenderer::Vertex2D>& out, float x, float y, const std::string& s, float r, float g, float b, float a = 1) const {
    for (int pass = 0; pass < 2; ++pass) {  // a dark shadow, then the text
      float cx = x + (pass ? 0 : 1.5f), cy = y + size * 0.8f + (pass ? 0 : 1.5f);
      const float cr = pass ? r : 0, cg = pass ? g : 0, cb = pass ? b : 0, ca = pass ? a : a * 0.8f;
      for (unsigned char c : s) {
        if (c < 32 || c >= 128) continue;
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(chars, atlas, atlas, c - 32, &cx, &cy, &q, 1);
        const platform::ModelRenderer::Vertex2D v[6] = {{q.x0, q.y0, q.s0, q.t0, cr, cg, cb, ca}, {q.x1, q.y0, q.s1, q.t0, cr, cg, cb, ca},
                                                        {q.x1, q.y1, q.s1, q.t1, cr, cg, cb, ca}, {q.x0, q.y0, q.s0, q.t0, cr, cg, cb, ca},
                                                        {q.x1, q.y1, q.s1, q.t1, cr, cg, cb, ca}, {q.x0, q.y1, q.s0, q.t1, cr, cg, cb, ca}};
        out.insert(out.end(), v, v + 6);
      }
    }
  }
};

void rect(std::vector<platform::ModelRenderer::Vertex2D>& out, float x0, float y0, float x1, float y1, float r, float g, float b, float a) {
  const platform::ModelRenderer::Vertex2D v[6] = {{x0, y0, 0, 0, r, g, b, a}, {x1, y0, 0, 0, r, g, b, a}, {x1, y1, 0, 0, r, g, b, a},
                                                  {x0, y0, 0, 0, r, g, b, a}, {x1, y1, 0, 0, r, g, b, a}, {x0, y1, 0, 0, r, g, b, a}};
  out.insert(out.end(), v, v + 6);
}

struct Options {
  std::string open, shot, enh;
  int width = 1600, height = 900, frames = 3, view = 0, lod = -1;
  double time = -1;
  bool wire = false, attach = false, test_ship = false, bounds = false;
  float yaw = 35, pitch = 18;
};

// A loaded model in model mode, or one object of a scene.
struct Loaded {
  int handle = -1;
  enhance::ShipConfig config;
  bool has_config = false;
  std::string variant;
};

struct Viewer {
  SDL_Window* window = nullptr;
  SDL_GLContext context = nullptr;
  platform::ModelRenderer r;
  platform::RenderQuality q;
  Text text, small;
  float ui_scale = 1;
  Options opt;
  // what is shown
  enum class Mode { Empty, Model, Scene } mode = Mode::Empty;
  std::string title, path, message;
  std::vector<std::string> report;   // the asset check's lines (H shows them... first lines on screen)
  Loaded model;
  std::string ship_folder;
  int texture_cap = 0;               // 0 full, 2048, 1024
  platform::SceneView scene;
  enhance::EnhancementLibrary library;
  double scene_time = 0;
  bool playing = true;
  std::vector<std::string> event_log;
  // camera (model mode)
  Vec3 target;
  float yaw = 35, pitch = 18, distance = 1000, radius = 300;
  Vec3 pan;
  // light
  float light_az = -40, light_el = 28, light_intensity = 4;
  bool shadows = true;
  bool animate = true;
  int anim = -1;
  double clock = 0;                   // seconds since start (emission patterns, animation)
  bool help = false;
  int lod = -1;
  bool dragging = false, panning = false, lighting = false, scrubbing = false;
  // timing
  double fps = 0, frame_ms = 0;
  Uint64 last = 0;
  int frames_counted = 0;
  double fps_accum = 0;

  void set_message(const std::string& m) { message = m; std::fprintf(stderr, "%s\n", m.c_str()); }

  void clear() {
    scene.unload(r);
    r.unload_all();
    model = Loaded{};
    mode = Mode::Empty;
    report.clear();
    event_log.clear();
  }

  void frame_model() {
    const enhance::ModelAsset* a = r.asset(model.handle);
    if (!a) return;
    target = (a->min + a->max) * 0.5f;
    radius = std::max(1.0f, enhance::length(a->max - a->min) * 0.5f);
    distance = radius * 2.6f;
    pan = {};
  }

  enhance::LoadOptions load_options() const {
    enhance::LoadOptions o;
    o.max_texture_size = texture_cap;
    return o;
  }

  void check_report(const std::string& p) {
    enhance::CheckReport rep;
    enhance::check_path(p, rep);
    report.clear();
    for (const auto& l : rep.lines)
      if (l.level != enhance::CheckLine::Level::Info) report.push_back((l.level == enhance::CheckLine::Level::Error ? "ERROR: " : "warning: ") + l.text);
    std::fputs(rep.text().c_str(), stdout);
  }

  bool open_model(const std::string& glb, const enhance::ShipConfig* cfg, const std::string& variant) {
    std::string err;
    const int h = r.load(glb, load_options(), err);
    if (h < 0) { set_message(err); return false; }
    model.handle = h;
    model.has_config = cfg != nullptr;
    if (cfg) model.config = *cfg;
    model.variant = variant;
    mode = Mode::Model;
    anim = -1;
    const enhance::ModelAsset* a = r.asset(h);
    if (cfg) {
      const auto it = cfg->animations.find("idle");
      if (it != cfg->animations.end() && !it->second.empty())
        for (std::size_t k = 0; k < a->animations.size(); ++k)
          if (a->animations[k].name == it->second[0]) anim = int(k);
    }
    if (anim < 0 && !a->animations.empty()) anim = 0;
    frame_model();
    return true;
  }

  bool open_scene(const std::string& p) {
    std::vector<std::string> warn;
    std::string err;
    enhance::CinematicScene sc;
    if (!enhance::read_cinematic(p, sc, warn, err)) { set_message(err); return false; }
    const fs::path root = fs::path(enhance::utf8_path(p)).parent_path().parent_path();
    const std::string from = opt.enh.empty() ? u8(root) : opt.enh;
    library.scan(from);
    std::vector<std::string> problems;
    scene.load(r, sc, library, from, load_options(), {}, problems);
    for (const std::string& t : problems) set_message(t);
    mode = Mode::Scene;
    scene_time = opt.time >= 0 ? opt.time : 0;
    playing = opt.shot.empty();
    for (const std::string& w : warn) report.push_back("warning: " + w);
    return true;
  }

  void open(const std::string& p) {
    clear();
    path = p;
    std::error_code ec;
    const fs::path fp = enhance::utf8_path(p);
    const std::string ext = enhance::lower(fp.extension().string());
    title = u8(fp.filename());
    bool ok = false;
    if (fs::is_directory(fp, ec) || enhance::lower(u8(fp.filename())) == "ship.json") {
      const fs::path cfg = fs::is_directory(fp, ec) ? fp / "ship.json" : fp;
      enhance::ShipConfig s;
      std::vector<std::string> warn;
      std::string err;
      if (!enhance::read_ship_config(u8(cfg), s, warn, err)) set_message(err);
      else {
        ship_folder = u8(cfg.parent_path());
        const std::string v = s.variant_path("cinematic").empty() ? "tactical" : "cinematic";
        ok = open_model(s.variant_path(v), &s, v);
        title = s.name + " (" + v + ")";
      }
      check_report(u8(cfg));
    } else if (ext == ".glb" || ext == ".gltf") {
      ship_folder.clear();
      ok = open_model(p, nullptr, "");
      check_report(p);
    } else if (ext == ".json") {
      ok = open_scene(p);
      title = scene.scene().name;
      check_report(p);
    } else set_message("Not a .glb, ship folder, ship.json or scene .json: " + p);
    if (ok) message.clear();
    if (window) SDL_SetWindowTitle(window, ("OpenAFU Model Viewer - " + title).c_str());
  }

  void open_test_ship() {
    clear();
    auto a = std::make_unique<enhance::ModelAsset>();
    std::string err;
    enhance::TestShipOptions o;
    o.detail = 96;
    o.texture_size = 1024;
    const auto glb = enhance::make_test_ship_glb(o);
    if (!enhance::load_model_memory(glb, "built-in test ship", *a, load_options(), err)) { set_message(err); return; }
    model.handle = r.upload(std::move(a), "test-ship");
    Json j;
    std::string e;
    std::vector<std::string> warn;
    if (Json::parse(enhance::test_ship_config_json(), j, e)) enhance::parse_ship_config(j, "", model.config, warn, e);
    model.has_config = true;
    mode = Mode::Model;
    anim = 0;
    title = "built-in test ship";
    path.clear();
    frame_model();
    if (window) SDL_SetWindowTitle(window, "OpenAFU Model Viewer - built-in test ship");
  }
  using Json = enhance::Json;

  void switch_variant() {
    if (ship_folder.empty() || !model.has_config) return;
    const std::string other = model.variant == "cinematic" ? "tactical" : "cinematic";
    const std::string p = model.config.variant_path(other);
    if (p.empty()) { set_message("this ship has no " + other + " model"); return; }
    enhance::ShipConfig cfg = model.config;
    const float y = yaw, pi = pitch, d = distance;
    clear();
    open_model(p, &cfg, other);
    yaw = y, pitch = pi, distance = d;
    title = cfg.name + " (" + other + ")";
    SDL_SetWindowTitle(window, ("OpenAFU Model Viewer - " + title).c_str());
  }

  void reload() {
    const std::string p = path;
    const float y = yaw, pi = pitch, d = distance;
    const Vec3 t = target, pn = pan;
    if (p.empty()) open_test_ship();
    else open(p);
    yaw = y, pitch = pi, distance = d, target = t, pan = pn;
  }

  Vec3 light_dir() const {  // the way the light travels
    const Vec3 to{std::cos(light_el * kDeg) * std::sin(light_az * kDeg), std::sin(light_el * kDeg), std::cos(light_el * kDeg) * std::cos(light_az * kDeg)};
    return -to;
  }

  void render(int ww, int wh, bool with_ui) {
    int px, py, pw, ph;
    px = 0, py = 0, pw = ww, ph = wh;
    if (mode == Mode::Scene) platform::SceneView::picture_rect(scene.scene().aspect, ww, wh, px, py, pw, ph);
    platform::RenderCamera cam;
    platform::RenderEnvironment env;
    std::vector<platform::RenderLight> lights;
    cam.width = pw;
    cam.height = ph;
    r.debug.view = opt.view;
    if (mode == Mode::Scene) {
      scene.draw(r, scene_time, 0, px, wh - py - ph, pw, ph, q, shadows, lod);
      if (with_ui) ui(ww, wh, px, py, pw, ph);
      return;
    } else {
      const float cy = std::cos(pitch * kDeg), sy = std::sin(pitch * kDeg);
      const Vec3 focus = target + pan;
      cam.eye = focus + Vec3{cy * std::sin(yaw * kDeg), sy, cy * std::cos(yaw * kDeg)} * distance;
      cam.fov_y = 35 * kDeg;
      cam.view = Mat4::look_at(cam.eye, focus, {0, 1, 0});
      cam.projection = Mat4::perspective(cam.fov_y, float(pw) / float(ph), std::max(0.05f, distance * 0.002f), distance * 20 + radius * 20);
      env.star_count = 5000;
      env.star_seed = 3;
      platform::RenderLight sun;
      sun.direction = light_dir();
      sun.colour[0] = light_intensity, sun.colour[1] = light_intensity * 0.97f, sun.colour[2] = light_intensity * 0.92f;
      sun.shadows = shadows;
      lights.push_back(sun);
      r.begin(cam, env, lights);
      if (model.handle >= 0) {
        platform::ModelRenderer::Instance in;
        in.model = model.handle;
        in.config = model.has_config ? &model.config : nullptr;
        in.time = clock;
        in.animation = animate ? anim : -1;
        const enhance::ModelAsset* a = r.asset(model.handle);
        if (a && anim >= 0 && anim < int(a->animations.size())) in.animation_time = float(std::fmod(clock, std::max(1e-3, double(a->animations[std::size_t(anim)].duration))));
        in.lod = lod;
        if (model.has_config) {
          const auto it = model.config.variants.find(model.variant.empty() ? "tactical" : model.variant);
          if (it != model.config.variants.end()) in.lod_rules = &it->second.lods;
        }
        r.add(in);
      }
    }
    r.render_hdr(0, px, wh - py - ph, pw, ph, q);
    if (with_ui) ui(ww, wh, px, py, pw, ph);
  }

  void ui(int ww, int wh, int px, int py, int pw, int ph) {
    (void)px; (void)pw;
    std::vector<platform::ModelRenderer::Vertex2D> bg, fg;
    const float s = ui_scale, lh = text.size * 1.25f, m = 10 * s;
    std::vector<std::pair<std::string, int>> lines;  // text, colour (0 white, 1 grey, 2 amber, 3 red)
    char b[256];
    if (mode == Mode::Empty) lines.push_back({"Drop a .glb, a ship folder or a scene .json here, or press O to open one (T: built-in test ship)", 0});
    lines.push_back({title.empty() ? std::string("OpenAFU Model Viewer") : title, 2});
    const auto& st = r.stats();
    const enhance::ModelAsset* a = r.asset(mode == Mode::Model ? model.handle : (scene.first_model()));
    std::snprintf(b, sizeof b, "%.0f fps   %.2f ms frame   GPU %s   %zu triangles drawn   %zu draw calls   %zu culled", fps, frame_ms,
                  st.gpu_ms >= 0 ? (std::to_string(st.gpu_ms).substr(0, 5) + " ms").c_str() : "n/a", st.triangles, st.draw_calls, st.culled);
    lines.push_back({b, 0});
    if (a) {
      std::snprintf(b, sizeof b, "LOD %d%s of %zu   model %zu triangles   %zu materials   %zu textures   graphics memory %.0f MB", st.lod_used,
                    lod < 0 ? " (auto)" : " (fixed)", a->lods.size(), a->stats.triangles, a->materials.size(), a->images.size(), double(r.gpu_bytes()) / 1048576.0);
      lines.push_back({b, 1});
      const Vec3 sz = a->max - a->min;
      std::snprintf(b, sizeof b, "size %.1f x %.1f x %.1f m (wide, high, long)   %zu attachment points   %zu emission groups   textures %s", sz.x, sz.y, sz.z,
                    a->attachments.size(), a->emission_groups.size(), texture_cap ? (std::to_string(texture_cap) + " max").c_str() : "full size");
      lines.push_back({b, 1});
    }
    static const char* views[] = {"lit", "base colour", "normals", "roughness", "metallic", "occlusion", "emission", "LOD colours"};
    static const char* tones[] = {"ACES", "Reinhard", "Neutral", "clamp"};
    std::snprintf(b, sizeof b, "view %s   light %.0f/%.0f deg x%.1f   shadows %s   bloom %s %.2f   emission %s x%.2f   exposure %.2f   tone %s   MSAA %dx",
                  views[std::clamp(opt.view, 0, 7)], light_az, light_el, light_intensity, shadows ? "on" : "off", q.bloom ? "on" : "off", q.bloom_strength,
                  q.emission ? "on" : "off", q.emission_scale, q.exposure, tones[int(q.tone_map)], q.samples);
    lines.push_back({b, 1});
    if (mode == Mode::Scene) {
      std::snprintf(b, sizeof b, "scene %.2f / %.2f s %s   (Space play/pause, R restart, arrows scrub, click the bar)", scene_time, scene.scene().duration, playing ? "playing" : "paused");
      lines.push_back({b, 0});
      for (std::size_t k = event_log.size() > 3 ? event_log.size() - 3 : 0; k < event_log.size(); ++k) lines.push_back({event_log[k], 2});
    }
    if (!message.empty()) lines.push_back({message, 3});
    for (std::size_t k = 0; k < report.size() && k < (help ? 0u : 4u); ++k) lines.push_back({report[k], report[k].rfind("ERROR", 0) == 0 ? 3 : 2});
    if (report.size() > 4 && !help) lines.push_back({"(" + std::to_string(report.size() - 4) + " more in the console / afu-asset-check)", 1});
    if (help) {
      static const char* keys[] = {
          "Mouse: left drag turn, right/middle drag move, wheel zoom, Shift + left drag light direction",
          "O open file   T built-in test ship   F frame model   V tactical/cinematic model (ship folders)   F5 reload   Q texture size (full / 2K / 1K)",
          "1 2 3 4 fixed LOD   A automatic LOD   W wireframe   P attachment points   B bounds   M view (lit, base, normals, ...)   N animation",
          "S shadows   G bloom   [ ] bloom strength   E emission   , . emission strength   L K light   - = exposure   Y tone mapping   X screenshot",
          "Space play / pause   R restart   Left / Right scrub 1 s (Shift 0.1 s)   Home / End   F11 full screen   H this help   Esc quit"};
      for (const char* k : keys) lines.push_back({k, 0});
    } else lines.push_back({"H: keys", 1});
    float maxw = 0;
    for (auto& l : lines) maxw = std::max(maxw, text.width(l.first));
    rect(bg, m * 0.5f, m * 0.5f, std::min(float(ww) - m * 0.5f, m * 1.5f + maxw), m + lh * float(lines.size()), 0, 0, 0, 0.45f);
    float y = m;
    for (auto& l : lines) {
      const float c[4][3] = {{1, 1, 1}, {0.75f, 0.78f, 0.85f}, {1, 0.7f, 0.3f}, {1, 0.35f, 0.3f}};
      text.add(fg, m, y, l.first, c[l.second][0], c[l.second][1], c[l.second][2]);
      y += lh;
    }
    if (mode == Mode::Scene) {  // the timeline bar
      const float x0 = 40 * s, x1 = float(ww) - 40 * s, yb = float(wh) - 34 * s, h = 10 * s;
      rect(bg, x0, yb, x1, yb + h, 0.15f, 0.17f, 0.22f, 0.8f);
      const float f = float(std::clamp(scene_time / scene.scene().duration, 0.0, 1.0));
      rect(bg, x0, yb, x0 + (x1 - x0) * f, yb + h, 1, 0.6f, 0.2f, 0.9f);
      for (const auto& ev : scene.scene().events) {
        const float ex = x0 + (x1 - x0) * float(ev.t / scene.scene().duration);
        rect(bg, ex - 1.5f * s, yb - 4 * s, ex + 1.5f * s, yb + h + 4 * s, 0.6f, 0.8f, 1, 0.9f);
      }
    }
    (void)py; (void)ph;
    r.draw_2d(bg, 0, false, ww, wh);
    r.draw_2d(fg, text.texture, false, ww, wh);
  }

  bool on_timeline(float x, float y, int ww, int wh, double& t) const {
    if (mode != Mode::Scene) return false;
    const float s = ui_scale, x0 = 40 * s, x1 = float(ww) - 40 * s, yb = float(wh) - 34 * s;
    if (y < yb - 10 * s || y > yb + 20 * s || x < x0 - 10 * s || x > x1 + 10 * s) return false;
    t = std::clamp(double((x - x0) / (x1 - x0)), 0.0, 1.0) * scene.scene().duration;
    return true;
  }

  void screenshot(int ww, int wh) {
    render(ww, wh, false);
    std::vector<std::uint8_t> px;
    int x, y, w, h;
    platform::SceneView::picture_rect(scene.scene().aspect, ww, wh, x, y, w, h);
    if (!r.read_pixels(0, x, wh - y - h, w, h, px)) return;
    std::string file = opt.shot;
    if (file.empty()) {
      const char* base = SDL_GetBasePath();
      const fs::path dir = fs::path(enhance::utf8_path(base ? base : "")) / "Screenshots";
      std::error_code ec;
      fs::create_directories(dir, ec);
      const std::time_t now = std::time(nullptr);
      char stamp[32];
      std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
      file = u8(dir / ("modelview-" + std::string(stamp) + ".png"));
    }
    if (enhance::write_png(file, px.data(), w, h)) set_message("screenshot saved: " + file);
    else set_message("could not save " + file);
  }
};

void SDLCALL on_open(void* user, const char* const* files, int) {
  if (!files || !files[0]) return;
  SDL_Event e{};
  e.type = SDL_EVENT_USER;
  e.user.data1 = SDL_strdup(files[0]);
  e.user.data2 = user;
  SDL_PushEvent(&e);
}

}  // namespace

int main(int argc, char** argv) {
  Viewer v;
  Options& o = v.opt;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
    if (a == "--shot") o.shot = next();
    else if (a == "--size") { const std::string s = next(); std::sscanf(s.c_str(), "%dx%d", &o.width, &o.height); }
    else if (a == "--frames") o.frames = std::max(1, std::atoi(next().c_str()));
    else if (a == "--time") o.time = std::atof(next().c_str());
    else if (a == "--view") o.view = std::atoi(next().c_str());
    else if (a == "--lod") o.lod = std::atoi(next().c_str());
    else if (a == "--yaw") o.yaw = float(std::atof(next().c_str()));
    else if (a == "--pitch") o.pitch = float(std::atof(next().c_str()));
    else if (a == "--wire") o.wire = true;
    else if (a == "--attach") o.attach = true;
    else if (a == "--bounds") o.bounds = true;
    else if (a == "--test-ship") o.test_ship = true;
    else if (a == "--enh") o.enh = next();
    else o.open = a;
  }
  if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  const bool test = !o.shot.empty();
  v.window = SDL_CreateWindow("OpenAFU Model Viewer", o.width, o.height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                                                         (test ? SDL_WINDOW_HIDDEN : 0));
  if (!v.window) { std::fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
  v.context = SDL_GL_CreateContext(v.window);
  if (!v.context) {
    std::fprintf(stderr, "OpenGL 3.3: %s\n", SDL_GetError());
    if (!test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU Model Viewer", "This computer's graphics driver cannot do OpenGL 3.3, which the viewer needs.", v.window);
    return 1;
  }
  SDL_GL_SetSwapInterval(test ? 0 : 1);
  std::string err;
  if (!v.r.init(err)) {
    std::fprintf(stderr, "renderer: %s\n", err.c_str());
    if (!test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU Model Viewer", err.c_str(), v.window);
    return 1;
  }
  v.ui_scale = std::max(1.0f, SDL_GetWindowDisplayScale(v.window));
  v.text.make(v.r, 17 * v.ui_scale);
  v.yaw = o.yaw, v.pitch = o.pitch;
  v.r.debug.wireframe = o.wire;
  v.r.debug.attachments = o.attach;
  v.r.debug.bounds = o.bounds;
  v.lod = o.lod;
  if (o.test_ship) v.open_test_ship();
  else if (!o.open.empty()) v.open(o.open);
  else {  // the first ship of the Enhancements folder beside the program, else the built-in test ship
    const char* bp = SDL_GetBasePath();
    enhance::EnhancementLibrary lib;
    lib.scan(std::string(bp ? bp : "") + "Enhancements");
    if (!lib.ships.empty()) v.open(lib.ships.front().folder);
    else {
      v.open_test_ship();
      v.message = "Built-in test ship shown. Drop your .glb, ship folder or scene .json onto this window, or press O.";
    }
  }
  if (o.time >= 0) v.clock = o.time, v.scene_time = o.time;
  v.yaw = o.yaw, v.pitch = o.pitch;

  if (test) {
    int ww, wh;
    SDL_GetWindowSizeInPixels(v.window, &ww, &wh);
    for (int k = 0; k < o.frames; ++k) { v.render(ww, wh, false); SDL_GL_SwapWindow(v.window); }
    v.screenshot(ww, wh);
    std::printf("%s\n", v.message.c_str());
    const auto& st = v.r.stats();
    std::printf("triangles %zu, draw calls %zu, culled %zu, LOD %d, graphics memory %.1f MB\n", st.triangles, st.draw_calls, st.culled, st.lod_used,
                double(v.r.gpu_bytes()) / 1048576.0);
    v.r.unload_all();
    SDL_GL_DestroyContext(v.context);
    SDL_DestroyWindow(v.window);
    SDL_Quit();
    return 0;
  }

  static const SDL_DialogFileFilter filters[] = {{"Models, ship descriptions and scenes", "glb;gltf;json"}, {"All files", "*"}};
  bool running = true;
  v.last = SDL_GetPerformanceCounter();
  while (running) {
    int ww, wh;
    SDL_GetWindowSizeInPixels(v.window, &ww, &wh);
    float wx = 0, wy = 0;
    const float pscale = float(ww) / std::max(1.0f, [&] { int w2, h2; SDL_GetWindowSize(v.window, &w2, &h2); return float(w2); }());
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      const SDL_Keymod mods = SDL_GetModState();
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_DROP_FILE: if (e.drop.data) v.open(e.drop.data); break;
        case SDL_EVENT_USER:
          if (e.user.data1) { v.open(static_cast<char*>(e.user.data1)); SDL_free(e.user.data1); }
          break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
          double t;
          wx = e.button.x * pscale, wy = e.button.y * pscale;
          if (e.button.button == SDL_BUTTON_LEFT && v.on_timeline(wx, wy, ww, wh, t)) { v.scene_time = t; v.scrubbing = true; break; }
          if (e.button.button == SDL_BUTTON_LEFT) ((mods & SDL_KMOD_SHIFT) ? v.lighting : v.dragging) = true;
          else v.panning = true;
          break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: v.dragging = v.panning = v.lighting = v.scrubbing = false; break;
        case SDL_EVENT_MOUSE_MOTION: {
          const float dx = e.motion.xrel, dy = e.motion.yrel;
          double t;
          if (v.scrubbing && v.on_timeline(e.motion.x * pscale, float(wh) - 34 * v.ui_scale, ww, wh, t)) v.scene_time = t;
          if (v.dragging) { v.yaw -= dx * 0.35f; v.pitch = std::clamp(v.pitch + dy * 0.35f, -89.0f, 89.0f); }
          if (v.lighting) { v.light_az -= dx * 0.4f; v.light_el = std::clamp(v.light_el + dy * 0.4f, -89.0f, 89.0f); }
          if (v.panning) {
            const float k = v.distance * 0.0015f;
            const Vec3 right{std::cos(v.yaw * kDeg), 0, -std::sin(v.yaw * kDeg)};
            v.pan = v.pan - right * (dx * k) + Vec3{0, 1, 0} * (dy * k);
          }
          break;
        }
        case SDL_EVENT_MOUSE_WHEEL: v.distance *= std::pow(0.88f, e.wheel.y); v.distance = std::clamp(v.distance, v.radius * 0.05f, v.radius * 200); break;
        case SDL_EVENT_KEY_DOWN: {
          const SDL_Keycode k = e.key.key;
          const bool shift = mods & SDL_KMOD_SHIFT;
          if (k == SDLK_ESCAPE) running = false;
          else if (k == SDLK_F11) platform::toggle_borderless(v.window, e.key.repeat);
          else if (k == SDLK_H) v.help = !v.help;
          else if (k == SDLK_O) SDL_ShowOpenFileDialog(on_open, &v, v.window, filters, 2, nullptr, false);
          else if (k == SDLK_T) v.open_test_ship();
          else if (k == SDLK_F) v.frame_model();
          else if (k == SDLK_F5) v.reload();
          else if (k == SDLK_V) v.switch_variant();
          else if (k == SDLK_Q) { v.texture_cap = v.texture_cap == 0 ? 2048 : v.texture_cap == 2048 ? 1024 : 0; v.reload(); }
          else if (k >= SDLK_1 && k <= SDLK_4) v.lod = int(k - SDLK_1);
          else if (k == SDLK_A) v.lod = -1;
          else if (k == SDLK_W) v.r.debug.wireframe = !v.r.debug.wireframe;
          else if (k == SDLK_P) v.r.debug.attachments = !v.r.debug.attachments;
          else if (k == SDLK_B) v.r.debug.bounds = !v.r.debug.bounds;
          else if (k == SDLK_M) v.opt.view = (v.opt.view + (shift ? 7 : 1)) % 8;
          else if (k == SDLK_N) v.animate = !v.animate;
          else if (k == SDLK_S) v.shadows = !v.shadows;
          else if (k == SDLK_G) v.q.bloom = !v.q.bloom;
          else if (k == SDLK_LEFTBRACKET) v.q.bloom_strength = std::max(0.0f, v.q.bloom_strength - 0.1f);
          else if (k == SDLK_RIGHTBRACKET) v.q.bloom_strength += 0.1f;
          else if (k == SDLK_E) v.q.emission = !v.q.emission;
          else if (k == SDLK_COMMA) v.q.emission_scale = std::max(0.0f, v.q.emission_scale - 0.1f);
          else if (k == SDLK_PERIOD) v.q.emission_scale += 0.1f;
          else if (k == SDLK_L) v.light_intensity += 0.5f;
          else if (k == SDLK_K) v.light_intensity = std::max(0.0f, v.light_intensity - 0.5f);
          else if (k == SDLK_MINUS) v.q.exposure = std::max(0.05f, v.q.exposure / 1.15f);
          else if (k == SDLK_EQUALS) v.q.exposure *= 1.15f;
          else if (k == SDLK_Y) v.q.tone_map = platform::RenderQuality::ToneMap((int(v.q.tone_map) + 1) % 4);
          else if (k == SDLK_X) v.screenshot(ww, wh);
          else if (k == SDLK_SPACE) v.playing = !v.playing;
          else if (k == SDLK_R) { v.scene_time = 0; v.event_log.clear(); }
          else if (k == SDLK_LEFT) v.scene_time = std::max(0.0, v.scene_time - (shift ? 0.1 : 1.0));
          else if (k == SDLK_RIGHT) v.scene_time = std::min(v.scene.scene().duration, v.scene_time + (shift ? 0.1 : 1.0));
          else if (k == SDLK_HOME) v.scene_time = 0;
          else if (k == SDLK_END) v.scene_time = v.scene.scene().duration;
          break;
        }
        default: break;
      }
    }
    const Uint64 now = SDL_GetPerformanceCounter();
    const double dt = double(now - v.last) / double(SDL_GetPerformanceFrequency());
    v.last = now;
    v.clock += dt;
    if (v.mode == Viewer::Mode::Scene && v.playing) {
      const double before = v.scene_time;
      v.scene_time += dt;
      std::vector<const enhance::SceneEvent*> ev;
      enhance::events_between(v.scene.scene(), before, v.scene_time, ev);
      for (const auto* x : ev) {
        char b[160];
        std::snprintf(b, sizeof b, "%.2f s  event %s %s", x->t, x->type.c_str(), x->params.str("name").c_str());
        v.event_log.push_back(b);
      }
      if (v.scene_time >= v.scene.scene().duration) { v.scene_time = v.scene.scene().duration; v.playing = false; }
    }
    const auto t0 = std::chrono::steady_clock::now();
    v.render(ww, wh, true);
    SDL_GL_SwapWindow(v.window);
    v.frame_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    v.fps_accum += dt;
    if (++v.frames_counted >= 20) { v.fps = v.frames_counted / std::max(1e-6, v.fps_accum); v.frames_counted = 0; v.fps_accum = 0; }
  }
  v.clear();
  SDL_GL_DestroyContext(v.context);
  SDL_DestroyWindow(v.window);
  SDL_Quit();
  return 0;
}
