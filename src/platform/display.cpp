// SPDX-License-Identifier: GPL-3.0-or-later
// See display.h.
#include "display.h"

#include "log_file.h"
#include "app_paths.h"
#include "cinematic_player.h"
#include "loading_screen.h"
#include "tactical_models.h"

#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

#include "afu/astro/astro.h"
#include "afu/space/gpu_capture.h"
#include "gl_view.h"
#include "window_state.h"

namespace afu::platform {

namespace {

bool starts_with(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

std::string value_of(const std::string& line, const char* key) {
  std::string v = line.substr(std::strlen(key));
  while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back();
  for (char& c : v) c = char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
  return v;
}

// The attributes of the OpenGL context enhanced drawing asks for.
void ask_for_gl33() {
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
}

}  // namespace

namespace {
const char* const kSettingKeys[] = {"graphics=",    "resolution=",     "antialiasing=",  "subpixel=",
                                    "perspective=", "truecolour=",     "smoothtextures=", "anisotropic=", "spritescaling=", "tngtransporter=", "pixeleffects=", "pixel3d=", "transportersounds=",
                                    "smoothlighting=", "cleancutouts=", "sharpstars=", "starmaps=",
                                    "smoothlines=", "filteredpictures=", "depthfade=", "wheelzoom=", "smoothturning=",
                                    "planets=", "smoothsurface=", "smoothspin=", "glow=", "newtextures=",
                                    "planetlight=", "planetrelief=", "planetair=", "shipmodels=", "weaponeffects=", "newcutscenes=", "sceneresolution=", "modeltextures=", "newstars=", "smoothframes=", "widecanvas=", "sidecontrols=", "hidepanels=", "expandedchoices=",
                                    "upscaling=", "crt=", "extraslots=", "remembercrew=", "rememberitems=", "smoothloops=", "launchermotion=", "launchersound=", "updatecheck=", "settings="};
// The values of upscaling= and crt=, by the settings' numbers.
const char* const kUpscaling[] = {"off", "lanczos", "xbr"};
const char* const kCrt[] = {"off", "soft", "strong"};
int choice(const std::string& value, const char* const (&names)[3]) {
  for (int i = 0; i < 3; ++i)
    if (value == names[i]) return i;
  return 0;
}
}  // namespace

bool GraphicsSettings::read_line(const std::string& line) {
  auto on = [&](const char* key) {
    const std::string v = value_of(line, key);
    return v != "off" && v != "no" && v != "0";
  };
  if (starts_with(line, "settings=")) current_file_ = value_of(line, "settings=") == "2";
  else if (starts_with(line, "graphics=")) enhanced = value_of(line, "graphics=") != "classic";
  else if (starts_with(line, "resolution=")) full_resolution = value_of(line, "resolution=") != "game";
  else if (starts_with(line, "antialiasing=")) {
    const std::string v = value_of(line, "antialiasing=");
    antialiasing = v == "8" ? 8 : (v == "off" || v == "0" || v == "1") ? 0 : 4;
  } else if (starts_with(line, "subpixel=")) subpixel = on("subpixel=");
  else if (starts_with(line, "perspective=")) perspective = on("perspective=");
  else if (starts_with(line, "truecolour=")) true_colour = on("truecolour=");
  else if (starts_with(line, "smoothtextures=")) smooth_textures = on("smoothtextures=");
  else if (starts_with(line, "anisotropic=")) anisotropic = on("anisotropic=");
  else if (starts_with(line, "smoothlighting=")) smooth_lighting = on("smoothlighting=");
  else if (starts_with(line, "cleancutouts=")) clean_cutouts = on("cleancutouts=");
  else if (starts_with(line, "sharpstars=")) sharp_stars = on("sharpstars=");
  else if (starts_with(line, "starmaps=")) star_maps = on("starmaps=");
  else if (starts_with(line, "smoothlines=")) smooth_lines = on("smoothlines=");
  else if (starts_with(line, "filteredpictures=")) filtered_pictures = on("filteredpictures=");
  else if (starts_with(line, "depthfade=")) depth_fade = on("depthfade=");
  else if (starts_with(line, "upscaling=")) upscaling = choice(value_of(line, "upscaling="), kUpscaling);
  else if (starts_with(line, "crt=")) crt = choice(value_of(line, "crt="), kCrt);
  else if (starts_with(line, "widecanvas=")) wide_canvas = on("widecanvas=");
  else if (starts_with(line, "pixeleffects=")) pixel_effects = on("pixeleffects=");
  else if (starts_with(line, "pixel3d=")) pixel_3d = on("pixel3d=");
  else if (starts_with(line, "transportersounds=")) transporter_sounds = on("transportersounds=");
  else if (starts_with(line, "tngtransporter=")) tng_transporter = on("tngtransporter=");
  else if (starts_with(line, "spritescaling=")) sprite_scaling = on("spritescaling=");
  else if (starts_with(line, "sidecontrols=")) side_controls = on("sidecontrols=");
  else if (starts_with(line, "hidepanels=")) hide_panels = on("hidepanels=");
  else if (starts_with(line, "launchermotion=")) launcher_motion = on("launchermotion=");
  else if (starts_with(line, "launchersound=")) launcher_sound = on("launchersound=");
  else if (starts_with(line, "updatecheck=")) update_check = on("updatecheck=");
  else if (starts_with(line, "expandedchoices=")) expanded_choices = on("expandedchoices=");
  else if (starts_with(line, "extraslots=")) extra_slots = on("extraslots=");
  else if (starts_with(line, "remembercrew=")) remember_crew = on("remembercrew=");
  else if (starts_with(line, "rememberitems=")) remember_items = on("rememberitems=");
  else if (starts_with(line, "smoothloops=")) smooth_loops = on("smoothloops=");
  else if (starts_with(line, "wheelzoom=")) wheel_zoom = on("wheelzoom=");
  else if (starts_with(line, "smoothturning=")) smooth_turning = on("smoothturning=");
  else if (starts_with(line, "planets=")) planets = on("planets=");
  else if (starts_with(line, "smoothsurface=")) smooth_surface = on("smoothsurface=");
  else if (starts_with(line, "smoothspin=")) smooth_spin = on("smoothspin=");
  else if (starts_with(line, "glow=")) glow = on("glow=");
  else if (starts_with(line, "newtextures=")) new_textures = on("newtextures=");
  else if (starts_with(line, "planetlight=")) planet_light = on("planetlight=");
  else if (starts_with(line, "planetrelief=")) planet_relief = on("planetrelief=");
  else if (starts_with(line, "planetair=")) planet_air = on("planetair=");
  else if (starts_with(line, "shipmodels=")) ship_models = on("shipmodels=");
  else if (starts_with(line, "newcutscenes=")) new_cutscenes = on("newcutscenes=");
  else if (starts_with(line, "sceneresolution=")) {
    const std::string v = value_of(line, "sceneresolution=");
    scene_lines = v == "1440" ? 1440 : v == "1080" ? 1080 : v == "720" ? 720 : 0;
  } else if (starts_with(line, "weaponeffects=")) weapon_effects = on("weaponeffects=");
  else if (starts_with(line, "newstars=")) new_stars = on("newstars=");
  else if (starts_with(line, "smoothframes=")) smooth_frames = on("smoothframes=");
  else if (starts_with(line, "modeltextures=")) {
    const std::string v = value_of(line, "modeltextures=");
    model_textures = v == "2048" || v == "2k" ? 2048 : v == "1024" || v == "1k" ? 1024 : 0;
  } else return false;
  return true;
}

void GraphicsSettings::after_reading() {
  if (current_file_) return;
  const GraphicsSettings d;
  depth_fade = d.depth_fade;
  glow = d.glow;
  new_textures = d.new_textures;
  planet_light = d.planet_light;
  planet_relief = d.planet_relief;
  planet_air = d.planet_air;
}

void GraphicsSettings::reset_enhancements() {
  GraphicsSettings defaults;
  defaults.enhanced = enhanced;
  defaults.launcher_motion = launcher_motion;
  defaults.launcher_sound = launcher_sound;
  defaults.update_check = update_check;
  *this = defaults;
}

std::vector<std::string> GraphicsSettings::lines() const {
  const GraphicsSettings d;
  std::vector<std::string> out = {std::string("graphics=") + (enhanced ? "enhanced" : "classic"), "settings=2"};
  auto onoff = [&](const char* key, bool v, bool def) {
    if (v != def) out.push_back(std::string(key) + (v ? "on" : "off"));
  };
  if (full_resolution != d.full_resolution) out.push_back(std::string("resolution=") + (full_resolution ? "full" : "game"));
  if (antialiasing != d.antialiasing)
    out.push_back("antialiasing=" + (antialiasing ? std::to_string(antialiasing) : std::string("off")));
  if (upscaling != d.upscaling) out.push_back(std::string("upscaling=") + kUpscaling[upscaling]);
  if (crt != d.crt) out.push_back(std::string("crt=") + kCrt[crt]);
  onoff("subpixel=", subpixel, d.subpixel);
  onoff("perspective=", perspective, d.perspective);
  onoff("truecolour=", true_colour, d.true_colour);
  onoff("smoothtextures=", smooth_textures, d.smooth_textures);
  onoff("anisotropic=", anisotropic, d.anisotropic);
  onoff("smoothlighting=", smooth_lighting, d.smooth_lighting);
  onoff("cleancutouts=", clean_cutouts, d.clean_cutouts);
  onoff("sharpstars=", sharp_stars, d.sharp_stars);
  onoff("starmaps=", star_maps, d.star_maps);
  onoff("smoothlines=", smooth_lines, d.smooth_lines);
  onoff("filteredpictures=", filtered_pictures, d.filtered_pictures);
  onoff("depthfade=", depth_fade, d.depth_fade);
  onoff("widecanvas=", wide_canvas, d.wide_canvas);
  onoff("tngtransporter=", tng_transporter, d.tng_transporter);
  onoff("pixeleffects=", pixel_effects, d.pixel_effects);
  onoff("pixel3d=", pixel_3d, d.pixel_3d);
  onoff("transportersounds=", transporter_sounds, d.transporter_sounds);
  onoff("spritescaling=", sprite_scaling, d.sprite_scaling);
  onoff("sidecontrols=", side_controls, d.side_controls);
  onoff("hidepanels=", hide_panels, d.hide_panels);
  onoff("launchermotion=", launcher_motion, d.launcher_motion);
  onoff("launchersound=", launcher_sound, d.launcher_sound);
  onoff("updatecheck=", update_check, d.update_check);
  onoff("expandedchoices=", expanded_choices, d.expanded_choices);
  onoff("extraslots=", extra_slots, d.extra_slots);
  onoff("remembercrew=", remember_crew, d.remember_crew);
  onoff("rememberitems=", remember_items, d.remember_items);
  onoff("smoothloops=", smooth_loops, d.smooth_loops);
  onoff("wheelzoom=", wheel_zoom, d.wheel_zoom);
  onoff("smoothturning=", smooth_turning, d.smooth_turning);
  onoff("planets=", planets, d.planets);
  onoff("smoothsurface=", smooth_surface, d.smooth_surface);
  onoff("smoothspin=", smooth_spin, d.smooth_spin);
  onoff("glow=", glow, d.glow);
  onoff("newtextures=", new_textures, d.new_textures);
  onoff("planetlight=", planet_light, d.planet_light);
  onoff("planetrelief=", planet_relief, d.planet_relief);
  onoff("planetair=", planet_air, d.planet_air);
  onoff("shipmodels=", ship_models, d.ship_models);
  onoff("weaponeffects=", weapon_effects, d.weapon_effects);
  onoff("newcutscenes=", new_cutscenes, d.new_cutscenes);
  onoff("newstars=", new_stars, d.new_stars);
  onoff("smoothframes=", smooth_frames, d.smooth_frames);
  if (scene_lines != d.scene_lines) out.push_back("sceneresolution=" + (scene_lines ? std::to_string(scene_lines) : std::string("full")));
  if (model_textures != d.model_textures)
    out.push_back("modeltextures=" + (model_textures ? std::to_string(model_textures) : std::string("full")));
  return out;
}

bool GraphicsSettings::is_setting(const std::string& line) {
  for (const char* k : kSettingKeys)
    if (starts_with(line, k)) return true;
  return false;
}

Display::Display() = default;

namespace {
// What draws the pictures: the first thing to know about any report of a wrong one. (A context is current.)
void log_graphics(const char* what) {
  using GetString = const unsigned char*(SDLCALL*)(unsigned);
  const auto get = reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
  const auto text = [&](unsigned name) {
    const auto* t = get ? get(name) : nullptr;
    return std::string(t ? reinterpret_cast<const char*>(t) : "?");
  };
  log_line(std::string(what) + text(0x1F00) + ", " + text(0x1F01) + ", OpenGL " + text(0x1F02) + ", GLSL " + text(0x8B8C));
}

void log_screen(SDL_Window* window) {
  const SDL_DisplayID id = SDL_GetDisplayForWindow(window);
  const SDL_DisplayMode* m = id ? SDL_GetDesktopDisplayMode(id) : nullptr;
  const char* driver = SDL_GetCurrentVideoDriver();
  char t[200];
  std::snprintf(t, sizeof t, "screen: %s, %d x %d at %.0f Hz, scale %.2f, %d screen(s)", driver ? driver : "?", m ? m->w : 0, m ? m->h : 0,
                m ? double(m->refresh_rate) : 0.0, double(SDL_GetWindowDisplayScale(window)), [] { int n = 0; SDL_free(SDL_GetDisplays(&n)); return n; }());
  log_line(t);
}
}  // namespace

bool Display::open(const std::string& title) {
  if (window_) return true;
  // The window is made able to carry OpenGL (its pixel format cannot change later on Windows), with no
  // anti-aliasing of its own: enhanced drawing renders its 3D into buffers of its own.
  Uint32 extra = SDL_getenv("AFU_HIDE_WINDOW") ? SDL_WINDOW_HIDDEN : 0;  // tests: no window on the screen
#ifdef __APPLE__
  extra |= SDL_WINDOW_HIGH_PIXEL_DENSITY;  // all of a Retina screen's pixels, not a quarter of them enlarged
#endif
  SDL_GL_ResetAttributes();
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  if (!SDL_getenv("AFU_NO_GL")) {
    window_ = SDL_CreateWindow(title.c_str(), 1280, 960, SDL_WINDOW_RESIZABLE | SDL_WINDOW_OPENGL | extra);
    gl_window_ = window_ != nullptr;
    if (!window_) {
      gl_problem_ = std::string("no OpenGL window: ") + SDL_GetError();
      log_line("graphics: " + gl_problem_);
    }
  } else {
    gl_problem_ = "AFU_NO_GL is set";
  }
  if (!window_) window_ = SDL_CreateWindow(title.c_str(), 1280, 960, SDL_WINDOW_RESIZABLE | extra);
  if (!window_) return false;
  log_screen(window_);

  // Can this computer do OpenGL 3.3? (A context is made and put away again; the game's own comes in start().)
  if (gl_window_) {
    ask_for_gl33();
    log_line("graphics: asking for OpenGL 3.3");  // (a driver that crashes does it here or soon after)
    if (SDL_GLContext c = SDL_GL_CreateContext(window_)) {
      gl_ok_ = true;
      log_graphics("graphics: ");
      SDL_GL_MakeCurrent(window_, nullptr);
      SDL_GL_DestroyContext(c);
    } else {
      gl_problem_ = std::string("no OpenGL 3.3: ") + SDL_GetError();
      log_line("graphics: " + gl_problem_);
    }
  }
  // The launcher's renderer: on an OpenGL window, SDL's OpenGL renderer (one drawing API per window).
  if (gl_window_) {
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    renderer_ = SDL_CreateRenderer(window_, "opengl");
    if (!renderer_) log_line(std::string("graphics: SDL's OpenGL renderer could not start: ") + SDL_GetError());
  }
  if (!renderer_) renderer_ = SDL_CreateRenderer(window_, nullptr);
  if (!renderer_) {
    log_line(std::string("graphics: no SDL renderer could start: ") + SDL_GetError());
    return false;
  }
  SDL_SetRenderLogicalPresentation(renderer_, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_HideCursor();  // the game draws its own pointer
  return true;
}

void Display::start(bool enhanced) {
  if (started_) return;
  started_ = true;
  if (enhanced && gl_ok_) {
    // The launcher's SDL renderer goes; the game's own OpenGL context takes the window.
    for (auto& [size, t] : textures_) SDL_DestroyTexture(t);
    textures_.clear();
    SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
    ask_for_gl33();
    auto view = std::make_unique<GlView>();
    if (view->init(window_)) {
      gl_ = std::move(view);
      SDL_GL_SetSwapInterval(0);  // as the classic renderer: no waiting for the monitor unless asked
      const char* version = reinterpret_cast<const char*>(gl_->version());
      description_ = std::string("enhanced (OpenGL ") + (version ? version : "?") + ")";
      return;
    }
    gl_problem_ = view->error();
    log_line("graphics: the enhanced drawing could not start: " + gl_problem_);
    view.reset();
    renderer_ = SDL_CreateRenderer(window_, "opengl");
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, nullptr);
    if (renderer_) SDL_SetRenderLogicalPresentation(renderer_, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    else log_line(std::string("graphics: no SDL renderer could start: ") + SDL_GetError());
  }
  if (enhanced) description_ = "classic (enhanced was chosen, but " + gl_problem_ + ")";
  else description_ = "classic";
  if (renderer_) {
    const char* name = SDL_GetRendererName(renderer_);
    description_ += std::string(", SDL renderer ") + (name ? name : "?");
  }
}

SDL_Texture* Display::texture_for(int width, int height) {
  auto& t = textures_[{width, height}];
  if (!t) {
    t = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
    if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
  }
  return t;
}

void Display::present(const std::uint32_t* rgb, int width, int height, bool in_layout) {
  if (!started_) start(GraphicsSettings{}.enhanced);
  last_.assign(rgb, rgb + std::size_t(width) * std::size_t(height));
  last_w_ = width;
  last_h_ = height;
  if (gl_) {
    if (check_report_) check(rgb, width, height);
    static const std::uint32_t no_palette[256] = {};
    gl_->present(rgb, width, height, nullptr, no_palette, in_layout);
    return;
  }
  if (!renderer_) return;
  // classic: exactly as before (the picture fills the 640 x 480 logical screen, nearest pixels, letterboxed)
  SDL_Texture* texture = texture_for(width, height);
  SDL_UpdateTexture(texture, nullptr, rgb, width * 4);
  SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
  SDL_RenderClear(renderer_);
  SDL_RenderTexture(renderer_, texture, nullptr, nullptr);
  if (!texture || !SDL_RenderPresent(renderer_)) log_once(std::string("graphics: the picture could not be shown: ") + SDL_GetError());
}

sprite::Layout Display::layout() const {
  int w = 0, h = 0;
  drawable_size(window_, w, h);
  const bool wide = gl_ && settings_.wide_canvas, compact = wide && settings_.side_controls;
  if (gl_) gl_->set_compact(compact);
  return sprite::Layout::fit(w, h, wide, compact);
}

namespace {
// Independent integer reference for AFU_GLCHECK. Blend over the next visible
// object, never over the colour associated with the transparent index.
std::uint32_t check_sprite(const sprite::Picture& image, const sprite::SpriteProjection& box,
                           int x, int y, const std::uint32_t* palette, std::uint32_t under) {
  using I = std::int64_t;
  struct Range { I start, end, pitch; };
  auto range = [](const sprite::SpriteAxis& axis, int pixel) {
    I start = I(pixel-axis.first)*axis.step + axis.offset;
    const bool magnify = axis.pitch >= axis.step;
    if (magnify) start += axis.step/2;
    return Range{start,start+(magnify ? 1 : axis.step),axis.pitch};
  };
  const auto u = range(box.x,x), v = range(box.y,y);
  const I total = (u.end-u.start)*(v.end-v.start);
  I remaining = total, sum[3]{};
  for (I j = std::max<I>(0,v.start/v.pitch); j < image.height && j*v.pitch < v.end; ++j) {
    const I dy = std::min(v.end,(j+1)*v.pitch)-std::max(v.start,j*v.pitch);
    for (I i = std::max<I>(0,u.start/u.pitch); i < image.width && i*u.pitch < u.end; ++i) {
      const auto index = image.pixels[j*image.width+i];
      if (index == 13) continue;
      const I weight = dy*(std::min(u.end,(i+1)*u.pitch)-std::max(u.start,i*u.pitch));
      remaining -= weight;
      for (int k=0;k<3;++k) sum[k] += weight*((palette[index]>>(k*8))&255);
    }
  }
  // The window's eight-bit blend unit quantizes the premultiplied source
  // and coverage separately before adding the destination contribution.
  const I inverse_alpha = (remaining*255+total/2)/total;
  std::uint32_t result = 0;
  for (int k=0;k<3;++k) {
    const I value = (sum[k]+total/2)/total + (inverse_alpha*((under>>(k*8))&255)+127)/255;
    result |= std::uint32_t(std::min<I>(value,255)) << (k*8);
  }
  return result;
}
}  // namespace

void Display::present_layers(const sprite::Layers& layers, const std::uint32_t* palette, const std::uint32_t* rgb) {
  last_.assign(rgb, rgb + 640 * 480);
  last_w_ = 640;
  last_h_ = 480;
  if (check_report_ || !save_next_.empty()) gl_->keep_next();
  GlView::ViewerDraw viewer;
  if (layers.viewer && !check_report_ && prepare_viewer(layers.viewer.picture))
    viewer = [&](unsigned fbo, int vw, int vh) {
      Cinematics::Options o;
      o.texture_cap = settings_.model_textures;
      o.samples = settings_.antialiasing;
      cinematics_->draw_viewer(layers.viewer.picture, fbo, vw, vh, o, star_travel_);
    };
  gl_->present_layers(layers, palette, 0, 0, 0, nullptr, viewer);
  if (!check_report_) { save_kept(); return; }

  // Test the actual GPU output including side areas and letterboxing.
  std::vector<std::uint32_t> pixels;
  int w = 0, h = 0;
  if (!gl_->kept(pixels, w, h)) return;
  if (!save_next_.empty()) save_capture(pixels, w, h);
  const auto view = layout();
  std::vector<sprite::SpriteProjection> boxes;
  for (const auto& s : layers.scaled) boxes.emplace_back(s,view,layers.away,layers.ship);
  const int room_left = layers.away ? layers.away.left : view.x;
  long bad = 0;
  for (int y = 0; y < h; ++y) {
    const int sy = int(std::floor(view.game_y(float(y) + .5f)));
    for (int x = 0; x < w; ++x) {
      const int sx = int(std::floor(view.game_x(float(x) + .5f)));
      std::uint32_t expected = 0;
      int cell = -1;
      bool filtered = false;
      if (layers.ship) {
        const auto pt = layers.ship.pixel(x,y-view.y);
        if (pt.x >= 0) expected = palette[layers.sides.pixels[pt.y * layers.sides.width + pt.x]];
        const auto& thumb = layers.preview;
        const int tx = x-thumb.x, ty = y-view.y-thumb.y;
        if (tx >= 0 && tx < thumb.w && ty >= 0 && ty < thumb.h) expected = thumb.pixels[ty*thumb.w+tx];
      } else if (layers.away) {
        const auto pt = layers.away.pixel(x, y - view.y);
        if (pt.area == sprite::AwayView::Area::Side)
          expected = palette[layers.sides.pixels[pt.y * layers.sides.width + pt.x]];
        if (pt.area == sprite::AwayView::Area::Room) cell = pt.y * 640 + pt.x;
      } else if (sprite::Layout::room(sx, sy)) {
        if (boxes.empty()) expected = rgb[sy * 640 + sx];
        else cell = sy * 640 + sx;
      }
      // The reference only models palette sprites. Keep checking scenery
      // and the UI outside the procedural beam's projected rectangle.
      bool procedural = false;
      if (layers.ship) {
        for (std::size_t i=0; i<boxes.size(); ++i) {
          const auto& b = boxes[i];
          const int px = x-layers.ship.left, py = y-view.y-layers.ship.top;
          if (layers.scaled[i].beam && px>=b.x.first && px<b.x.end && py>=b.y.first && py<b.y.end)
            procedural = true;
        }
      }
      if (cell >= 0) {
        const int actor = layers.actors[cell];
        expected = palette[actor ? (actor-1)&255 : layers.background[cell]];
        const int px = x-room_left, py = y-view.y;
        for (std::size_t i = actor ? (actor-1)/256 : 0; i < boxes.size(); ++i) {
          const auto& b = boxes[i];
          if (px < b.x.first || px >= b.x.end || py < b.y.first || py >= b.y.end) continue;
          if (layers.scaled[i].beam) { procedural = true; break; }
          expected = check_sprite(layers.scaled[i].image,b,px,py,palette,expected);
          filtered |= b.x.pitch < b.x.step || b.y.pitch < b.y.step;
        }
      }
      if (sy >= 0 && sy < 480 && sx >= -layers.pad && sx < 640 + layers.pad) {
        const auto v = layers.ui[std::size_t(sy * layers.width() + sx + layers.pad)];
        if (v) { expected = palette[v - 1]; filtered = false; procedural = false; }
      }
      if (procedural) continue;
      const auto actual = pixels[std::size_t(y) * w + x];
      if (!((actual ^ expected) & 0xffffff)) continue;
      // Fixed-function alpha blending may round once per channel.
      auto diff = [&](int shift) { return std::abs(int((actual>>shift)&255)-int((expected>>shift)&255)); };
      if (!filtered || std::max({diff(0),diff(8),diff(16)}) > 1) {
        if (!check_bad_frames_ && bad < 5)
          std::fprintf(stderr, "glcheck: (%d,%d) got %06x expected %06x, filtered=%d\n",
                       x,y,actual&0xffffff,expected&0xffffff,int(filtered));
        ++bad;
      }
    }
  }
  ++checked_;
  if (bad) { ++check_bad_frames_; check_bad_pixels_ += bad; }
  if (checked_ % 600 == 0) report_check();
}

// ---- combat between the game's steps (smooth_frames)

namespace {
// Rotations as the original keeps them: 3 x 3, row vectors (p · R). As quaternions to blend them.
void quat_of(const float* R, double q[4]) {  // of M = R^T (column vectors)
  auto M = [&](int r, int c) { return double(R[c * 3 + r]); };
  const double t = M(0, 0) + M(1, 1) + M(2, 2);
  if (t > 0) {
    const double s = std::sqrt(t + 1.0) * 2;
    q[3] = 0.25 * s, q[0] = (M(2, 1) - M(1, 2)) / s, q[1] = (M(0, 2) - M(2, 0)) / s, q[2] = (M(1, 0) - M(0, 1)) / s;
  } else if (M(0, 0) > M(1, 1) && M(0, 0) > M(2, 2)) {
    const double s = std::sqrt(1.0 + M(0, 0) - M(1, 1) - M(2, 2)) * 2;
    q[3] = (M(2, 1) - M(1, 2)) / s, q[0] = 0.25 * s, q[1] = (M(0, 1) + M(1, 0)) / s, q[2] = (M(0, 2) + M(2, 0)) / s;
  } else if (M(1, 1) > M(2, 2)) {
    const double s = std::sqrt(1.0 + M(1, 1) - M(0, 0) - M(2, 2)) * 2;
    q[3] = (M(0, 2) - M(2, 0)) / s, q[0] = (M(0, 1) + M(1, 0)) / s, q[1] = 0.25 * s, q[2] = (M(1, 2) + M(2, 1)) / s;
  } else {
    const double s = std::sqrt(1.0 + M(2, 2) - M(0, 0) - M(1, 1)) * 2;
    q[3] = (M(1, 0) - M(0, 1)) / s, q[0] = (M(0, 2) + M(2, 0)) / s, q[1] = (M(1, 2) + M(2, 1)) / s, q[2] = 0.25 * s;
  }
}
void rot_of(const double q[4], float* R) {
  const double x = q[0], y = q[1], z = q[2], w = q[3];
  const double M[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                          {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                          {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) R[c * 3 + r] = float(M[r][c]);
}
// The angle between two rotations (degrees).
double turn_between(const float* A, const float* B) {
  double a[4], b[4];
  quat_of(A, a), quat_of(B, b);
  const double d = std::fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]);
  return 2 * std::acos(std::min(1.0, d)) * 57.29577951;
}
void blend_rot(const float* A, const float* B, double t, float* out) {
  double a[4], b[4], q[4];
  quat_of(A, a), quat_of(B, b);
  double d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
  if (d < 0) { for (double& v : b) v = -v; d = -d; }
  if (d > 0.9995) {
    for (int k = 0; k < 4; ++k) q[k] = a[k] + (b[k] - a[k]) * t;
  } else {
    const double th = std::acos(d), s = std::sin(th), wa = std::sin((1 - t) * th) / s, wb = std::sin(t * th) / s;
    for (int k = 0; k < 4; ++k) q[k] = a[k] * wa + b[k] * wb;
  }
  const double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
  for (double& v : q) v /= n;
  rot_of(q, out);
}
}  // namespace

struct Display::Smooth {
  afu::space::CapturedFrame frame;  // the last game step's picture, as captured
  afu::space::CapturedFrame shown;  // the one drawn: corners, objects and cameras moved part of the way back
  struct Place { float r[9]; float o[3]; };
  std::unordered_map<std::uint32_t, Place> before;  // each object (by address) in the step before
  std::vector<afu::space::CapturedView> views_before;
  std::vector<std::uint32_t> rgb;
  std::uint32_t palette[256] = {};
  const sprite::Layers* station = nullptr;
  bool have = false;
  bool cut = false;  // the last step changed the shot (no blending into it)
  long cuts = 0;

  void take(const afu::space::CapturedFrame& f, const std::uint32_t* pixels, const std::uint32_t* pal, const sprite::Layers* st) {
    before.clear();
    views_before.clear();
    if (have) {  // where everything was in the step now ending
      for (const auto& o : frame.objects) {
        Place p;
        std::copy(o.rotation, o.rotation + 9, p.r);
        std::copy(o.origin, o.origin + 3, p.o);
        before[o.address] = p;
      }
      views_before = frame.views;
    }
    frame = f;
    cut = false;
    if (views_before.size() == f.views.size())
      for (std::size_t i = 0; i < f.views.size(); ++i) {
        const auto &a = views_before[i], &b = f.views[i];
        const double moved = std::hypot(b.camera_at[0] - a.camera_at[0], b.camera_at[1] - a.camera_at[1], b.camera_at[2] - a.camera_at[2]);
        if (turn_between(a.camera, b.camera) > 25.0 || moved > 3000.0) cut = true;
      }
    if (cut) ++cuts;
    shown = f;
    rgb.assign(pixels, pixels + 640 * 480);
    std::copy(pal, pal + 256, palette);
    station = st;
    have = true;
  }

  // alpha 0: the step before; 1: the last step.
  void build(double alpha) {
    const double back = 1.0 - alpha;  // how far back from the last step
    shown.corners = frame.corners;
    shown.objects = frame.objects;
    shown.views = frame.views;
    if (back <= 0 || cut || views_before.size() != frame.views.size()) return;  // (a camera cut: no blending)
    for (std::size_t i = 0; i < frame.views.size(); ++i) {
      auto& v = shown.views[i];
      const auto &a = views_before[i], &b = frame.views[i];
      blend_rot(a.camera, b.camera, alpha, v.camera);
      for (int k = 0; k < 3; ++k) v.camera_at[k] = float(a.camera_at[k] + (b.camera_at[k] - a.camera_at[k]) * alpha);
    }
    // each object part of the way from where it was (objects that are new stay where they are)
    std::vector<char> moved_obj(frame.objects.size(), 0);
    for (std::size_t i = 0; i < frame.objects.size(); ++i) {
      const auto& o = frame.objects[i];
      const auto it = before.find(o.address);
      if (it == before.end()) continue;
      const Place& p = it->second;
      const double far = std::hypot(o.origin[0], o.origin[1], o.origin[2]);
      const double jump = std::hypot(o.origin[0] - p.o[0], o.origin[1] - p.o[1], o.origin[2] - p.o[2]);
      if (turn_between(p.r, o.rotation) > 30.0 || jump > std::max(400.0, far * 0.5)) continue;
      auto& s = shown.objects[i];
      blend_rot(p.r, o.rotation, alpha, s.rotation);
      for (int k = 0; k < 3; ++k) s.origin[k] = float(p.o[k] + (o.origin[k] - p.o[k]) * alpha);
      moved_obj[i] = 1;
    }
    // the polygons: an object's with its object, the rest as fixed in the world while the camera moves
    std::vector<char> done(frame.corners.size(), 0);
    for (const auto& poly : frame.polygons) {
      if (poly.view < 0 || std::size_t(poly.view) >= frame.views.size()) continue;
      for (std::int32_t k = 0; k < poly.count; ++k) {
        const std::size_t ci = std::size_t(poly.first + k);
        if (ci >= frame.corners.size() || done[ci]) continue;
        done[ci] = 1;
        const auto& c = frame.corners[ci];
        auto& d = shown.corners[ci];
        const double v[3] = {c.x, c.y, c.z};
        double out[3];
        if (poly.object >= 0 && std::size_t(poly.object) < frame.objects.size()) {
          if (!moved_obj[std::size_t(poly.object)]) continue;
          const auto& o = frame.objects[std::size_t(poly.object)];
          const auto& s = shown.objects[std::size_t(poly.object)];
          double p[3];  // model space: (c - o) · R^T
          for (int j = 0; j < 3; ++j) p[j] = (v[0] - o.origin[0]) * o.rotation[j * 3] + (v[1] - o.origin[1]) * o.rotation[j * 3 + 1] + (v[2] - o.origin[2]) * o.rotation[j * 3 + 2];
          for (int i = 0; i < 3; ++i) out[i] = p[0] * s.rotation[i] + p[1] * s.rotation[3 + i] + p[2] * s.rotation[6 + i] + s.origin[i];
        } else {
          const auto& vb = frame.views[std::size_t(poly.view)];
          const auto& vs = shown.views[std::size_t(poly.view)];
          double w[3];  // the world: v · C^T + camera place
          for (int j = 0; j < 3; ++j) w[j] = v[0] * vb.camera[j * 3] + v[1] * vb.camera[j * 3 + 1] + v[2] * vb.camera[j * 3 + 2] + vb.camera_at[j];
          const double r[3] = {w[0] - vs.camera_at[0], w[1] - vs.camera_at[1], w[2] - vs.camera_at[2]};
          for (int i = 0; i < 3; ++i) out[i] = r[0] * vs.camera[i] + r[1] * vs.camera[3 + i] + r[2] * vs.camera[6 + i];
        }
        if (out[2] < 1.0) continue;  // (would come too near: keep it as it was)
        d.x = float(out[0]), d.y = float(out[1]), d.z = float(out[2]);
      }
    }
  }
};

Display::~Display() { close(); }

void Display::present_combat(const std::uint32_t* rgb, const afu::space::CapturedFrame* scene,
                             const std::uint32_t* palette, const sprite::Layers* station) {
  if (gl_ && !save_next_.empty()) gl_->keep_next();
  if (!gl_ || !scene || scene->under.size() != 640 * 480) {
    if (smooth_) smooth_->have = false;
    if (gl_ && station) return present_layers(*station,palette,rgb);
    present(rgb, 640, 480);
    save_kept();
    return;
  }
  last_.assign(rgb, rgb + 640 * 480);
  last_w_ = 640;
  last_h_ = 480;
  if (check_report_) check_scene(rgb, *scene, palette);
  if (settings_.smooth_frames && !check_report_ && save_next_.empty()) {
    if (!smooth_) smooth_ = std::make_unique<Smooth>();
    smooth_->take(*scene, rgb, palette, station);
    // tests: AFU_SMOOTHDUMP=prefix saves steps AFU_SMOOTHAT=n,m.. at alpha 0, .25, .5, .75 and 1
    // (prefix_n_a000.bmp ..; step n's a100 should match step n+1's a000)
    static const char* sdump = SDL_getenv("AFU_SMOOTHDUMP");
    static long smooth_steps = 0;
    ++smooth_steps;
    if (sdump) {
      static const std::vector<long> at = [] {
        std::vector<long> v;
        const char* e = SDL_getenv("AFU_SMOOTHAT");
        for (const char* q = e ? e : ""; *q;) { char* end; v.push_back(std::strtol(q, &end, 10)); q = *end ? end + 1 : end; }
        return v;
      }();
      if (std::find(at.begin(), at.end(), smooth_steps) != at.end() || std::find(at.begin(), at.end(), smooth_steps - 1) != at.end()) {
        const SceneOptions shown = scene_options();
        const int bw = shown.full_resolution ? 1280 : 640, bh = shown.full_resolution ? 960 : 480;
        for (int k = 0; k <= 4; ++k) {
          smooth_->build(k / 4.0);
          std::vector<std::uint32_t> big;
          if (!gl_->capture_scene(rgb, smooth_->shown, palette, shown, bw, bh, big)) continue;
          char name[32];
          std::snprintf(name, sizeof name, "_%ld_a%03d.bmp", smooth_steps, k * 25);
          if (SDL_Surface* sf = SDL_CreateSurfaceFrom(bw, bh, SDL_PIXELFORMAT_XRGB8888, big.data(), bw * 4)) {
            SDL_SaveBMP(sf, (std::string(sdump) + name).c_str());
            SDL_DestroySurface(sf);
          }
        }
        smooth_->build(1.0);
        double worst = 0;
        for (std::size_t i = 0; i < scene->corners.size(); ++i)
          worst = std::max({worst, double(std::fabs(smooth_->shown.corners[i].x - scene->corners[i].x)),
                            double(std::fabs(smooth_->shown.corners[i].y - scene->corners[i].y)),
                            double(std::fabs(smooth_->shown.corners[i].z - scene->corners[i].z))});
        std::fprintf(stderr, "smooth step %ld: %zu objects, %zu matched, cut %d, alpha 1 off by %.4f\n", smooth_steps,
                     scene->objects.size(), smooth_->before.size(), int(smooth_->cut), worst);
      }
    }
    smooth_->build(0.0);
    gl_->present_scene(rgb, smooth_->shown, palette, scene_options(), station);
    return;
  }
  if (smooth_) smooth_->have = false;
  gl_->present_scene(rgb, *scene, palette, scene_options(),station);
  save_kept();
}

long Display::combat_cuts() const { return smooth_ ? smooth_->cuts : 0; }

bool Display::smooth_combat() const { return gl_ && settings_.smooth_frames && smooth_ && smooth_->have; }

void Display::present_combat_between(double alpha) {
  if (!smooth_combat()) return;
  Smooth& S = *smooth_;
  S.build(std::clamp(alpha, 0.0, 1.0));
  gl_->present_scene(S.rgb.data(), S.shown, S.palette, scene_options(), S.station);
}

void Display::save_kept() {
  if (save_next_.empty() || !gl_) return;
  std::vector<std::uint32_t> px;
  int w = 0, h = 0;
  if (gl_->kept(px, w, h)) save_capture(px, w, h);
}

void Display::save_capture(std::vector<std::uint32_t>& px, int w, int h) {
  if (SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XRGB8888, px.data(), w * 4)) {
    SDL_SaveBMP(s, save_next_.c_str());
    SDL_DestroySurface(s);
  }
  save_next_.clear();
}

void Display::present_chart(const std::uint32_t* rgb, const afu::astro::ChartScene& chart,
                            const std::vector<std::uint32_t>& over, const std::uint32_t* palette, const sprite::Layers* station) {
  if (!gl_ || !settings_.star_maps || !chart.valid) {
    if (gl_ && station) return present_layers(*station,palette,rgb);
    present(rgb, 640, 480);
    return;
  }
  last_.assign(rgb, rgb + 640 * 480);
  last_w_ = 640;
  last_h_ = 480;
  if (check_report_) check_chart(rgb, chart, over, palette);
  if (!save_next_.empty()) gl_->keep_next();
  gl_->present_chart(rgb, chart, over, palette, chart_options(),station);
  save_kept();
}

void Display::present_planet(const std::uint32_t* rgb, const afu::astro::PlanetScene& planet,
                             const std::vector<std::uint32_t>& over, const std::uint32_t* palette, const sprite::Layers* station) {
  if (!gl_ || !settings_.planets || !planet.valid) {
    if (gl_ && station) return present_layers(*station,palette,rgb);
    present(rgb, 640, 480);
    return;
  }
  last_.assign(rgb, rgb + 640 * 480);
  last_w_ = 640;
  last_h_ = 480;
  if (check_report_) check_planet(rgb, planet, over, palette);
  ChartOptions o = chart_options();
  o.filtered = settings_.smooth_surface;
  o.planet_light = settings_.planet_light;
  o.planet_relief = settings_.planet_relief;
  o.planet_air = settings_.planet_air;
  if (!save_next_.empty()) gl_->keep_next();
  gl_->present_planet(rgb, planet, over, palette, o,station);
  save_kept();
}

// The sphere drawn by the card as the original (whole pixels, its rounding, no smoothing, the whole-column
// turn) at 640 x 480 against the classic picture in the planet's window. Pixels where the original's
// picture has colour 13 are left out: the original does not draw those (0x32b99), so the screen keeps
// what an earlier turn left there (trails); the card draws the planet's own colour.
void Display::check_planet(const std::uint32_t* rgb, const afu::astro::PlanetScene& planet,
                           const std::vector<std::uint32_t>& over, const std::uint32_t* palette) {
  ChartOptions o;
  o.snap = true;
  o.samples = 1;
  o.full_resolution = false;
  std::vector<std::uint32_t> out;
  if (!planet.picture || !gl_->capture_planet(rgb, planet, over, palette, o, 640, 480, out)) {
    check_report_("glcheckplanet: the off-screen picture could not be made");
    return;
  }
  long bad = 0;
  for (int y = 0; y < 120; ++y)
    for (int x = 0; x < 120; ++x) {
      const std::size_t i = std::size_t(planet.y0 + y) * 640 + std::size_t(planet.x0 + x);
      const double dx = x - 59.5, dy = y - 59.5;
      if (dx * dx + dy * dy > 3600.0) continue;
      ++planet_pixels_;
      if (planet.picture->image.size() == 120 * 120 && planet.picture->image[std::size_t(y * 120 + x)] == 13) {
        ++planet_trails_;
        continue;
      }
      if ((out[i] ^ rgb[i]) & 0xffffff) ++bad;
    }
  ++planet_checked_;
  planet_bad_ += bad;
  planet_bad_max_ = std::max(planet_bad_max_, bad);
  static const char* dump = SDL_getenv("AFU_GLCHECKDUMP");
  static const long dump_every = [] {
    const char* e = SDL_getenv("AFU_GLCHECKMAPEVERY");
    return e ? std::max(1L, std::atol(e)) : 60L;
  }();
  if (dump && planet_checked_ % dump_every == 1) {
    auto save = [&](const std::vector<std::uint32_t>& px, int w, int h, const char* what) {
      if (SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XRGB8888, const_cast<std::uint32_t*>(px.data()), w * 4)) {
        SDL_SaveBMP(s, (std::string(dump) + "_planet" + std::to_string(planet_checked_) + "_" + what + ".bmp").c_str());
        SDL_DestroySurface(s);
      }
    };
    std::vector<std::uint32_t> classic(rgb, rgb + out.size());
    save(classic, 640, 480, "classic");
    save(out, 640, 480, "gpu");
    ChartOptions shown = chart_options();
    shown.filtered = settings_.smooth_surface;
    shown.planet_light = settings_.planet_light;
    shown.planet_relief = settings_.planet_relief;
    shown.planet_air = settings_.planet_air;
    std::vector<std::uint32_t> big;
    const int bw = shown.full_resolution ? 1280 : 640, bh = shown.full_resolution ? 960 : 480;
    if (gl_->capture_planet(rgb, planet, over, palette, shown, bw, bh, big)) save(big, bw, bh, "enhanced");
  }
  if (planet_checked_ % 100 == 0) report_check();
}

void Display::set_overlay(const std::uint32_t* argb, int width, int height) {
  if (gl_) gl_->set_overlay(argb, width, height);
}

ChartOptions Display::chart_options() const {
  ChartOptions o;
  o.full_resolution = settings_.full_resolution;
  o.samples = std::max(1, settings_.antialiasing);
  o.smooth_lines = settings_.smooth_lines;
  o.filtered = settings_.filtered_pictures;
  o.depth_fade = settings_.depth_fade;
  return o;
}

// The chart checked two ways: its kept parts drawn again by the original's own drawing must give the
// classic chart (what they do not give is shown as it is, and counted here); and the card's drawing as
// the original (whole pixels, one pixel wide, pictures unsmoothed, 640 x 480) compared with the classic
// picture in the chart's window: lines' pixels cannot all match the original's line drawing, so this
// counts how many differ, and how many noticeably (as the 3D's check).
void Display::check_chart(const std::uint32_t* rgb, const afu::astro::ChartScene& chart,
                          const std::vector<std::uint32_t>& over, const std::uint32_t* palette) {
  ChartOptions o;
  o.snap = true;
  o.samples = 1;
  o.full_resolution = false;
  std::vector<std::uint32_t> out;
  if (!gl_->capture_chart(rgb, chart, over, palette, o, 640, 480, out)) {
    check_report_("glcheckmap: the off-screen picture could not be made");
    return;
  }
  auto nearby = [](const std::uint32_t* p, int x, int y, std::uint32_t c) {
    for (int j = -1; j <= 1; ++j)
      for (int i = -1; i <= 1; ++i) {
        const int xx = x + i, yy = y + j;
        if (xx >= 0 && xx < 640 && yy >= 0 && yy < 480 && !((p[yy * 640 + xx] ^ c) & 0xffffff)) return true;
      }
    return false;
  };
  long bad = 0, noticed = 0, kept = 0;
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 640; ++x) {
      const std::size_t i = std::size_t(y) * 640 + std::size_t(x);
      if ((out[i] ^ rgb[i]) & 0xffffff) {
        ++bad;
        if (!nearby(rgb, x, y, out[i]) && !nearby(out.data(), x, y, rgb[i])) ++noticed;
      }
      if (x >= chart.x0 && x <= chart.x1 && y >= chart.y0 && y <= chart.y1 && chart.drawn[i] != 0x80) ++kept;
    }
  ++chart_checked_;
  const long left = long(chart.leftover.size());
  chart_left_ += left;
  chart_left_max_ = std::max(chart_left_max_, left);
  chart_bad_ += bad;
  chart_noticed_ += noticed;
  chart_pixels_ += kept;
  chart_bad_max_ = std::max(chart_bad_max_, bad);
  static const char* dump = SDL_getenv("AFU_GLCHECKDUMP");
  static const long dump_every = [] {
    const char* e = SDL_getenv("AFU_GLCHECKMAPEVERY");
    return e ? std::max(1L, std::atol(e)) : 60L;
  }();
  if (dump && chart_checked_ % dump_every == 1) {
    auto save = [&](const std::vector<std::uint32_t>& px, int w, int h, const char* what) {
      if (SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XRGB8888, const_cast<std::uint32_t*>(px.data()), w * 4)) {
        SDL_SaveBMP(s, (std::string(dump) + "_map" + std::to_string(chart_checked_) + "_" + what + ".bmp").c_str());
        SDL_DestroySurface(s);
      }
    };
    std::vector<std::uint32_t> classic(rgb, rgb + out.size()), diff(out.size());
    for (std::size_t i = 0; i < out.size(); ++i) diff[i] = ((out[i] ^ rgb[i]) & 0xffffff) ? 0xff0000u : (rgb[i] & 0x3f3f3fu);
    for (std::uint32_t i : chart.leftover) diff[i] = 0xffff00u;
    save(classic, 640, 480, "classic");
    save(out, 640, 480, "gpu");
    save(diff, 640, 480, "diff");
    std::vector<std::uint32_t> big;
    const ChartOptions shown = chart_options();
    const int bw = shown.full_resolution ? 1280 : 640, bh = shown.full_resolution ? 960 : 480;
    if (gl_->capture_chart(rgb, chart, over, palette, shown, bw, bh, big)) save(big, bw, bh, "enhanced");
  }
  if (chart_checked_ % 100 == 0) report_check();
}

// The 3D drawn by the graphics card as the original draws it (whole-pixel corners, interpolation across
// the screen, no anti-aliasing, 640 x 480) and compared with the classic picture: the polygons' edges and
// rounding cannot match pixel for pixel, so this counts how many differ (AFU_GLCHECKDUMP=prefix also
// saves frames N of AFU_GLCHECKAT: prefix_N_classic.bmp, _gpu.bmp, _diff.bmp, _enhanced.bmp, _polygons.txt).
void Display::check_scene(const std::uint32_t* rgb, const afu::space::CapturedFrame& scene,
                          const std::uint32_t* palette) {
  SceneOptions o;
  o.snap = true;
  o.perspective = false;
  o.samples = 1;
  o.sharp_stars = true;  // (on whole pixels as squares: the stars' path checked too)
  std::vector<std::uint32_t> out;
  if (!gl_->capture_scene(rgb, scene, palette, o, 640, 480, out)) {
    check_report_("glcheck3d: the off-screen picture could not be made");
    return;
  }
  // noticeable: a differing pixel whose colour is nowhere among the other picture's 3 x 3 pixels around
  // it, either way (not just an edge or a texel half a pixel along)
  auto nearby = [](const std::uint32_t* p, int x, int y, std::uint32_t c) {
    for (int j = -1; j <= 1; ++j)
      for (int i = -1; i <= 1; ++i) {
        const int xx = x + i, yy = y + j;
        if (xx >= 0 && xx < 640 && yy >= 0 && yy < 480 && !((p[yy * 640 + xx] ^ c) & 0xffffff)) return true;
      }
    return false;
  };
  long bad = 0, mine = 0, noticed = 0;
  for (std::size_t i = 0; i < out.size(); ++i) {
    mine += scene.mine[i];
    if (!((out[i] ^ rgb[i]) & 0xffffff)) continue;
    ++bad;
    const int x = int(i % 640), y = int(i / 640);
    if (!nearby(rgb, x, y, out[i]) && !nearby(out.data(), x, y, rgb[i])) ++noticed;
  }
  // Full colour with no smoothing: the same shapes as the graphics card's 256-colour picture just made,
  // each colour as the 256-colour tables round it, so a pixel more than the rounding away (largest
  // step in the tables: about 40) is counted, and noticeably when no pixel around it is that close.
  SceneOptions tc = o;
  tc.true_colour = true;
  std::vector<std::uint32_t> full;
  if (gl_->capture_scene(rgb, scene, palette, tc, 640, 480, full)) {
    auto distance = [](std::uint32_t a, std::uint32_t b) {
      int d = 0;
      for (int s = 0; s < 24; s += 8) d = std::max(d, std::abs(int((a >> s) & 255) - int((b >> s) & 255)));
      return d;
    };
    constexpr int kRounding = 40;
    for (std::size_t i = 0; i < full.size(); ++i) {
      if (distance(full[i], out[i]) <= kRounding) continue;
      ++colour_off_;
      const int x = int(i % 640), y = int(i / 640);
      bool close = false;
      for (int j = -1; j <= 1 && !close; ++j)
        for (int k = -1; k <= 1 && !close; ++k) {
          const int xx = x + k, yy = y + j;
          close = xx >= 0 && xx < 640 && yy >= 0 && yy < 480 && distance(full[i], out[yy * 640 + xx]) <= kRounding;
        }
      if (!close) ++colour_noticed_;
    }
  }
  // Per-pixel light starts from each corner's normal and the lights: worked out again for the
  // corners, the light must be the one the original worked out (emit.cpp light_level).
  for (const auto& p : scene.polygons) {
    if (p.lights < 0 || std::size_t(p.lights) >= scene.lights.size()) continue;
    const auto& l = scene.lights[std::size_t(p.lights)];
    for (int k = 0; k < p.count; ++k) {
      const auto& c = scene.corners[std::size_t(p.first + k)];
      if (!c.has_normal) continue;
      std::int32_t v = 0x10000;
      if (l.count > 0) {
        float sum = l.ambient;
        for (int i = 0; i < l.count; ++i) {
          const float* d = l.direction[i];
          const float dot = float((double(d[1]) * double(c.ny) + double(d[0]) * double(c.nx)) + double(d[2]) * double(c.nz));
          if (dot > 0.0f) sum = float(double(sum) + double(dot));
        }
        const double t = std::trunc(double(sum) * 65536.0);
        v = t > 0x20000 ? 0x20000 : std::int32_t(t);
      }
      ++lit_corners_;
      if (v != c.light) ++lit_wrong_;
    }
  }
  ++scene_checked_;
  scene_pixels_ += mine;
  scene_bad_ += bad;
  scene_noticed_ += noticed;
  scene_max_ = std::max(scene_max_, bad);
  static const char* dump = SDL_getenv("AFU_GLCHECKDUMP");
  static const std::vector<long> dump_at = [] {  // AFU_GLCHECKAT="n,n,...": which frames (20, 60 and 120)
    std::vector<long> v;
    const char* e = SDL_getenv("AFU_GLCHECKAT");
    for (const char* p = e ? e : "20,60,120"; *p;) {
      v.push_back(std::atol(p));
      while (*p && *p != ',') ++p;
      if (*p) ++p;
    }
    return v;
  }();
  if (dump && std::find(dump_at.begin(), dump_at.end(), scene_checked_) != dump_at.end()) {
    auto save = [&](const std::vector<std::uint32_t>& px, int w, int h, const char* what) {
      if (SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XRGB8888, const_cast<std::uint32_t*>(px.data()), w * 4)) {
        SDL_SaveBMP(s, (std::string(dump) + "_" + std::to_string(scene_checked_) + "_" + what + ".bmp").c_str());
        SDL_DestroySurface(s);
      }
    };
    std::vector<std::uint32_t> classic(rgb, rgb + out.size()), diff(out.size());
    for (std::size_t i = 0; i < out.size(); ++i)
      diff[i] = ((out[i] ^ rgb[i]) & 0xffffff) ? 0xff0000u : (scene.mine[i] ? 0x404040u : (scene.over[i] ? 0x002040u : 0u));
    if (std::FILE* t = std::fopen((std::string(dump) + "_" + std::to_string(scene_checked_) + "_polygons.txt").c_str(), "w")) {
      for (const auto& v : scene.views)
        std::fprintf(t, "view depth %g kx %g ky %g c %d,%d o %d,%d clip %d..%d %d..%d\n", v.depth_scale, v.kx, v.ky, v.cx, v.cy, v.ox, v.oy, v.x0,
                     v.x1, v.y0, v.y1);
      for (const auto& p : scene.polygons) {
        std::fprintf(t, "poly view %d kind %d chosen %d depth %d tex %d(%d) shade %d fog %d skip %d transl %d (%#x) colour %d from_view %d:",
                     p.view, p.kind, p.chosen, p.depth, p.tex, p.texture, p.shade, p.fog, p.zero_skip, p.translucent,
                     unsigned(p.translucency), p.colour, p.from_view);
        for (int k = 0; k < p.count; ++k) {
          const auto& c = scene.corners[std::size_t(p.first + k)];
          std::fprintf(t, " (%.1f %.1f %.1f l%d f%d u%d v%d)", c.x, c.y, c.z, c.light >> 12, c.fog >> 12, c.u >> 16, c.v >> 16);
        }
        std::fprintf(t, "\n");
      }
      std::fclose(t);
    }
    if (std::FILE* raw = std::fopen((std::string(dump) + "_" + std::to_string(scene_checked_) + "_raw.bin").c_str(), "wb")) {
      // palette (256 x 4), light table (33 x 256), fog table (17 x 256), then each texture: w, h, pixels
      std::fwrite(palette, 4, 256, raw);
      std::fwrite(scene.shade.data(), 1, scene.shade.size(), raw);
      std::fwrite(scene.fog.data(), 1, scene.fog.size(), raw);
      for (const auto& t : scene.textures) {
        std::fwrite(&t.width, 4, 1, raw);
        std::fwrite(&t.height, 4, 1, raw);
        std::fwrite(t.pixels.data(), 1, t.pixels.size(), raw);
      }
      std::fclose(raw);
    }
    for (std::size_t k = 0; k < scene.textures.size(); ++k) {
      const auto& t = scene.textures[k];
      std::vector<std::uint32_t> px(t.pixels.size());
      for (std::size_t i = 0; i < px.size(); ++i) px[i] = palette[t.pixels[i]];
      save(px, t.width, t.height, ("tex" + std::to_string(k)).c_str());
    }
    save(classic, 640, 480, "classic");
    if (!full.empty()) save(full, 640, 480, "fullcolour");
    save(out, 640, 480, "gpu");
    save(diff, 640, 480, "diff");
    std::vector<std::uint32_t> big;
    // as the window shows it with the chosen settings, at 1280 x 960
    SceneOptions shown = scene_options();
    const int bw = shown.full_resolution ? 1280 : 640, bh = shown.full_resolution ? 960 : 480;
    if (gl_->capture_scene(rgb, scene, palette, shown, bw, bh, big)) save(big, bw, bh, "enhanced");
  }
  if (scene_checked_ % 100 == 0) report_check();
}

SceneOptions Display::scene_options() const {
  SceneOptions o;
  o.full_resolution = settings_.full_resolution;
  o.samples = std::max(1, settings_.antialiasing);
  o.snap = !settings_.subpixel;
  o.perspective = settings_.perspective;
  o.true_colour = settings_.true_colour;
  o.smooth_textures = settings_.true_colour && settings_.smooth_textures;
  o.anisotropic = o.smooth_textures && settings_.anisotropic;
  o.smooth_lighting = settings_.true_colour && settings_.smooth_lighting;
  o.clean_cutouts = settings_.true_colour && settings_.clean_cutouts;
  o.sharp_stars = settings_.sharp_stars;
  o.glow = settings_.glow;
  o.weapon_effects = settings_.weapon_effects;
  const bool ships = settings_.ship_models && models_ && models_->any();
  if (models_ && (ships || settings_.new_stars)) {
    o.models = models_.get();
    o.model_options.ships = ships;
    o.model_options.stars = settings_.new_stars;
    o.model_options.texture_cap = settings_.model_textures;
    o.model_options.samples = o.samples;
  }
  if (settings_.true_colour && settings_.new_textures) {  // the textures folder among the player's files
    const auto folder = (user_folder() / "textures").u8string();
    o.texture_folder = std::string(folder.begin(), folder.end());
  }
  return o;
}

SDL_Surface* Display::read_pixels() {
  if (!gl_) return renderer_ ? SDL_RenderReadPixels(renderer_, nullptr) : nullptr;
  if (last_.empty()) return nullptr;
  std::vector<std::uint32_t> out;
  static const std::uint32_t no_palette[256] = {};
  if (!gl_->capture(last_.data(), last_w_, last_h_, nullptr, no_palette, 640, 480, out)) return nullptr;
  SDL_Surface* s = SDL_CreateSurface(640, 480, SDL_PIXELFORMAT_XRGB8888);
  if (s)
    for (int y = 0; y < 480; ++y)
      std::memcpy(static_cast<std::uint8_t*>(s->pixels) + std::size_t(y) * std::size_t(s->pitch), &out[std::size_t(y) * 640], 640 * 4);
  return s;
}

void Display::to_game(float wx, float wy, float& gx, float& gy) const {
  if (gl_) {
    gl_->to_game(wx, wy, gx, gy);
    return;
  }
  gx = wx, gy = wy;
  if (renderer_) SDL_RenderCoordinatesFromWindow(renderer_, wx, wy, &gx, &gy);
}

void Display::convert_event(SDL_Event& e) const {
  if (!gl_) {
    if (renderer_) SDL_ConvertEventToRenderCoordinates(renderer_, &e);
    return;
  }
  switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION:
      gl_->to_game(e.motion.x, e.motion.y, e.motion.x, e.motion.y);
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
      gl_->to_game(e.button.x, e.button.y, e.button.x, e.button.y);
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      gl_->to_game(e.wheel.mouse_x, e.wheel.mouse_y, e.wheel.mouse_x, e.wheel.mouse_y);
      break;
    default:
      break;
  }
}

void Display::set_vsync(bool on) {
  if (gl_) SDL_GL_SetSwapInterval(on ? 1 : 0);
  else if (renderer_) SDL_SetRenderVSync(renderer_, on ? 1 : 0);
}

void Display::set_settings(const GraphicsSettings& s) {
  settings_ = s;
  set_filters();
}

// The check compares with the classic picture pixel by pixel, so it runs without the filters.
void Display::set_filters() {
  if (gl_) gl_->set_filters(check_report_ ? 0 : settings_.upscaling, check_report_ ? 0 : settings_.crt);
  if (gl_) gl_->set_pixel_effects(settings_.pixel_effects);
  if (gl_) gl_->set_pixel_3d(settings_.pixel_3d && !check_report_);
}

void Display::set_check(std::function<void(const std::string&)> report) {
  check_report_ = std::move(report);
  set_filters();
}

void Display::check(const std::uint32_t* rgb, int width, int height) {
  std::vector<std::uint32_t> out;
  static const std::uint32_t no_palette[256] = {};
  if (!gl_->capture(rgb, width, height, nullptr, no_palette, width, height, out)) {
    check_report_("glcheck: the off-screen picture could not be made");
    return;
  }
  long bad = 0;
  for (std::size_t i = 0; i < out.size(); ++i)
    if ((out[i] ^ rgb[i]) & 0xffffff) ++bad;
  ++checked_;
  if (bad) {
    ++check_bad_frames_;
    check_bad_pixels_ += bad;
  }
  if (checked_ % 600 == 0) report_check();
}

void Display::report_check() {
  if (check_report_ && scene_checked_)
    check_report_("glcheck3d: " + std::to_string(scene_checked_) + " frames with 3D; per frame " +
                  std::to_string(scene_pixels_ / scene_checked_) + " 3D pixels, " +
                  std::to_string(scene_bad_ / scene_checked_) + " differ from classic (most " +
                  std::to_string(scene_max_) + "), " + std::to_string(scene_noticed_ / scene_checked_) +
                  " noticeably; full colour: " + std::to_string(colour_off_ / scene_checked_) +
                  " beyond the 256 colours' rounding of the same shapes, " + std::to_string(colour_noticed_ / scene_checked_) +
                  " noticeably; per-pixel light: " + std::to_string(lit_wrong_) + " of " + std::to_string(lit_corners_) +
                  " corners not as the original");
  if (check_report_ && chart_checked_)
    check_report_("glcheckmap: " + std::to_string(chart_checked_) + " charts; drawn again from their kept parts: " +
                  std::to_string(chart_left_) + " pixels not given (most " + std::to_string(chart_left_max_) +
                  " in one); by the card as the original: per chart " + std::to_string(chart_pixels_ / chart_checked_) +
                  " chart pixels, " + std::to_string(chart_bad_ / chart_checked_) + " differ (most " +
                  std::to_string(chart_bad_max_) + "), " + std::to_string(chart_noticed_ / chart_checked_) + " noticeably");
  if (check_report_ && planet_checked_)
    check_report_("glcheckplanet: " + std::to_string(planet_checked_) + " pictures; by the card as the original: " +
                  std::to_string(planet_bad_) + " of " + std::to_string(planet_pixels_) + " disc pixels differ (most " +
                  std::to_string(planet_bad_max_) + " in one); " + std::to_string(planet_trails_) +
                  " left out as the original's trails");
  if (!check_report_ || !checked_) return;
  check_report_("glcheck: " + std::to_string(checked_) + " pictures compared, " + std::to_string(check_bad_frames_) +
                " differ (" + std::to_string(check_bad_pixels_) + " pixels)");
}

void Display::configure_models(const std::string& root, std::function<void(const std::string&)> log) {
  if (!gl_) return;
  models_ = std::make_unique<TacticalModels>();
  models_->configure(root, log);
  cinematics_ = std::make_unique<Cinematics>();
  cinematics_->configure(root, std::move(log));
  if (settings_.ship_models) models_->start_preload(settings_.model_textures);  // (read while the game begins)
}

void Display::tow_scout(bool on) {
  if (models_) models_->tow(on);
}

void Display::prepare_models(const char* detail) {
  if (!gl_ || !models_) return;
  const SceneOptions so = scene_options();
  if (!so.models || !models_->needs_loading(so.model_options)) return;
  if (so.model_options.ships) {  // a picture while the models go onto the card (the sky alone is quick)
    const std::vector<std::uint32_t> pic = loading_picture(1280, 960, "LOADING SHIP MODELS", detail);
    if (!pic.empty()) present(pic.data(), 1280, 960);
  }
  models_->load_now(so.model_options);
}

std::string Display::models_summary() const {
  return models_ ? models_->summary() + "\n" + cinematics_->summary() : std::string("ship models: off (classic drawing)");
}

void Display::expect_film(const std::string& film) {
  if (gl_ && cinematics_ && settings_.new_cutscenes) cinematics_->expect(film, settings_.model_textures);
}

bool Display::show_still(const std::string& name, double t) {
  if (!gl_ || !cinematics_ || !settings_.new_cutscenes || !cinematics_->has(name)) return false;
  Cinematics::Options o;
  o.texture_cap = settings_.model_textures;
  o.max_lines = settings_.scene_lines;
  o.pixels = settings_.pixel_3d;
  return cinematics_->still(name, t, {[this](int& w, int& h) { return gl_->begin_picture(w, h); }, [this] {
    if (!save_next_.empty()) gl_->keep_next();
    gl_->end_picture();
    save_kept();
  }, {}}, o);
}

void Display::end_still() {
  if (cinematics_) cinematics_->end_still();
}

bool Display::prepare_film(const std::string& film) {
  if (!gl_ || !cinematics_ || !settings_.new_cutscenes || !cinematics_->has(film)) return true;
  Cinematics::Options o;
  o.texture_cap = settings_.model_textures;
  o.max_lines = settings_.scene_lines;
  o.pixels = settings_.pixel_3d;
  o.samples = settings_.antialiasing;
  return cinematics_->prepare(film, {[this](int& w, int& h) { return gl_->begin_picture(w, h); }, [] {}, {}}, o);
}

bool Display::prepare_viewer(const std::string& picture) {
  if (!gl_ || !cinematics_ || !settings_.new_cutscenes || !cinematics_->has(picture)) return false;
  Cinematics::Options o;
  o.texture_cap = settings_.model_textures;
  return cinematics_->viewer_ready(picture, o);
}

bool Display::viewer_sky_only(const std::string& picture) const { return cinematics_ && cinematics_->only_sky(picture); }

FilmResult Display::play_cinematic(const std::string& film, const std::vector<std::uint8_t>& bytes, SDL_AudioDeviceID device,
                                   const FilmOptions& options) {
  if (!gl_ || !cinematics_ || !settings_.new_cutscenes || !cinematics_->has(film)) return {};
  Cinematics::Options o;
  o.texture_cap = settings_.model_textures;
  o.max_lines = settings_.scene_lines;
  o.pixels = settings_.pixel_3d;
  o.samples = settings_.antialiasing;
  const char* shots = SDL_getenv("AFU_SCENESHOTS");  // tests: every picture as prefix_<n>.bmp (the first two come before the clock starts)
  int shown = 0;
  const Cinematics::Screen screen{[this](int& w, int& h) { return gl_->begin_picture(w, h); }, [&] {
    if (shots) save_next_ = std::string(shots) + "_" + std::to_string(shown++) + ".bmp";
    if (!save_next_.empty()) gl_->keep_next();
    gl_->end_picture();
    save_kept();
  }, [&](const std::uint32_t* rgb, int fw, int fh) {
    if (shots) save_next_ = std::string(shots) + "_" + std::to_string(shown++) + ".bmp";
    if (!save_next_.empty()) gl_->keep_next();
    present(rgb, fw, fh);
    save_kept();
  }};
  return cinematics_->play(window_, film, bytes, device, screen, o, options);
}

void Display::close() {
  report_check();
  checked_ = 0;
  cinematics_.reset();
  models_.reset();
  gl_.reset();
  for (auto& [size, t] : textures_) SDL_DestroyTexture(t);
  textures_.clear();
  if (renderer_) SDL_DestroyRenderer(renderer_);
  renderer_ = nullptr;
  if (window_) SDL_DestroyWindow(window_);
  window_ = nullptr;
}

}  // namespace afu::platform
