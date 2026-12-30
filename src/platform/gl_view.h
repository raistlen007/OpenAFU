// SPDX-License-Identifier: GPL-3.0-or-later
// The window's picture drawn with OpenGL 3.3: the game's screen as it is, and the space combat's
// 3D (afu::dos::GpuFrame) drawn by the graphics card at the window's full resolution, with a depth
// buffer, anti-aliased edges and the game's own textures, lighting table and palette (the shader
// does the same table lookups as the original span fillers).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <array>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <vector>

#include "afu/dos/scene3d.h"
#include "afu/sprite/layers.h"
#include "afu/space/gpu_capture.h"
#include "tactical_models.h"
#include "undither.h"

namespace afu::astro {
struct ChartScene;
struct PlanetScene;
}

namespace afu::platform {

// How the native combat's 3D (afu::space::CapturedFrame) is drawn.
struct SceneOptions {
  bool snap = false;         // corners on whole game pixels as the original rounds them (else exact)
  bool perspective = false;  // texture, light and fog interpolated with perspective (else across the screen, as the original)
  int samples = 4;           // anti-aliasing samples per pixel (1: none)
  bool full_resolution = true;  // at the window's resolution (else at 640 x 480, enlarged)
  // full colour: textures, light and haze worked out in true colour instead of through the 256-colour tables
  bool true_colour = false;
  bool smooth_textures = false;  // (true colour) bilinear between texels, mipmaps and trilinear between them
  bool anisotropic = false;      // (true colour) sharp textures on surfaces seen at a slant
  bool smooth_lighting = false;  // (true colour) light and haze as they are, not in 33 / 17 steps
  bool clean_cutouts = false;    // (true colour, anti-aliasing) soft edges on see-through texture parts
  // the stars drawn by the card: placed between pixels, as fine round dots (snap: whole pixels, squares)
  bool sharp_stars = false;
  bool glow = false;  // bright parts (phasers, torpedoes, explosions) glow softly
  // phasers, torpedoes and shield hits drawn anew (gl_view.cpp, draw_effects) in place of the original's
  bool weapon_effects = false;
  // (true colour) hull textures replaced by pictures in this folder, named by the texture's number
  // (<16 hex digits>.bmp); with an "originals" folder in it, each texture seen is saved there
  std::string texture_folder;
  // external ship models drawn in place of the original ships they replace (null: none)
  TacticalModels* models = nullptr;
  TacticalModels::Options model_options;
};

// How the star maps (astrogation's galaxy and sector charts, afu::astro::ChartScene) are drawn.
struct ChartOptions {
  bool snap = false;         // as the original: whole pixels, one pixel wide, pictures unsmoothed (the check)
  int samples = 4;
  bool full_resolution = true;
  bool smooth_lines = true;  // (not snap) lines and dots anti-aliased, as thick as a game pixel at any size
  bool filtered = true;      // (not snap) pictures smoothed (bilinear, mipmaps) where they are, not on whole pixels
  bool depth_fade = false;   // (not snap) far lines, dots and pictures fade towards the background
  // the planet (not snap): lit by its star, with relief, with a glowing rim of air (where it has air)
  bool planet_light = false, planet_relief = false, planet_air = false;
};
class GlView {
 public:
  // Makes an OpenGL context for the window (created with SDL_WINDOW_OPENGL). False, with a
  // reason in error(), when the graphics driver cannot (the caller then uses SDL's renderer).
  bool init(SDL_Window* window);
  ~GlView();
  const std::string& error() const { return error_; }
  // The driver's OpenGL version text (after init).
  const unsigned char* version() const;
  // panel (with from): the whole of `from` (tw x th) goes into that rectangle of the window (x, y from the
  // top left, w, h) instead of the scenes' own rectangles (combat drawn straight into a station's panel).
  // viewer (with Layers::viewer): draws the main viewer's scene into the whole of a framebuffer (w x h); it shows
  // inside the viewer's frame, under the interface.
  using ViewerDraw = std::function<void(unsigned fbo, int w, int h)>;
  void present_layers(const sprite::Layers& layers, const uint32_t* palette, unsigned from = 0, int tw = 0, int th = 0,
                      const int* panel = nullptr, const ViewerDraw& viewer = {});

  // Draws one picture and shows it. rgb: the game's screen (0xAARRGGBB, width x height, stretched
  // to 4:3); frame: the 3D to draw over it, or null; palette: the game's colours.
  void present(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256]);
  // The same picture into an image of out_w x out_h pixels (for tests).
  bool capture(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256],
               int out_w, int out_h, std::vector<uint32_t>& out);

  // Space combat with its 3D drawn by the graphics card: rgb is the game's classic picture (640 x 480,
  // with the pointer), scene what lay under the 3D, the 3D itself and what was drawn over it.
  void present_scene(const uint32_t* rgb, const space::CapturedFrame& scene, const uint32_t palette[256],
                     const SceneOptions& options, const sprite::Layers* station = nullptr);
  // The same into an image of out_w x out_h pixels (for tests).
  bool capture_scene(const uint32_t* rgb, const space::CapturedFrame& scene, const uint32_t palette[256],
                     const SceneOptions& options, int out_w, int out_h, std::vector<uint32_t>& out);

  // Astrogation with its galaxy or sector chart drawn by the graphics card: rgb is the game's classic
  // picture; over lists the chart window's pixels to show as rgb has them (drawn over the chart).
  void present_chart(const uint32_t* rgb, const astro::ChartScene& chart, const std::vector<uint32_t>& over,
                     const uint32_t palette[256], const ChartOptions& options, const sprite::Layers* station = nullptr);
  bool capture_chart(const uint32_t* rgb, const astro::ChartScene& chart, const std::vector<uint32_t>& over,
                     const uint32_t palette[256], const ChartOptions& options, int out_w, int out_h,
                     std::vector<uint32_t>& out);
  // Astrogation's system view with its turning planet drawn by the graphics card as a sphere (options:
  // snap, samples, full_resolution and filtered, as for the charts).
  void present_planet(const uint32_t* rgb, const astro::PlanetScene& planet, const std::vector<uint32_t>& over,
                      const uint32_t palette[256], const ChartOptions& options, const sprite::Layers* station = nullptr);
  bool capture_planet(const uint32_t* rgb, const astro::PlanetScene& planet, const std::vector<uint32_t>& over,
                      const uint32_t palette[256], const ChartOptions& options, int out_w, int out_h,
                      std::vector<uint32_t>& out);
  // Window coordinates (as in mouse events) to the game's 640 x 480 screen.
  void to_game(float wx, float wy, float& gx, float& gy) const;
  // A picture shown over every picture from now on (0xAARRGGBB, width x height, see-through where
  // alpha is low), stretched over the 4:3 area: OpenAFU's own menus. Null: none.
  void set_overlay(const uint32_t* argb, int width, int height);
  // upscaling: 0 off, 1 Lanczos, 2 xBR, 3 smooth, for the 2D pictures. crt: 0 off, 1 soft, 2 strong, over the
  // finished picture (OpenAFU's own menus stay clear of it).
  void set_filters(int upscaling, int crt);
  void finish_cleaning() { if (cleaner_) cleaner_->finish(); }  // (smooth) waits for all that was asked for
  // The new transporter's light in steps of the game's own pixels.
  void set_pixel_effects(bool on) { pixel_effects_ = on; }
  // A picture drawn by someone else over the whole window (the cutscenes made anew): the framebuffer to draw
  // into, bound and black, and its size; end_picture shows it (through the CRT screen, if that is on).
  unsigned begin_picture(int& w, int& h);
  void end_picture();
  // Tests: the next picture shown is also kept (0x00RRGGBB, as the window shows it, top row first).
  void keep_next() { keep_next_ = true; }
  bool kept(std::vector<uint32_t>& out, int& width, int& height);

 private:
  int upscaling_ = 0, crt_ = 0;  // (upscaling_: the shaders' filter; smooth uses Lanczos where nothing is cleaned)
  // Smooth: the room and the side panels (or the ship's console) cleaned, with their textures.
  struct Cleaned {
    undither::Cleaner::Picture picture;
    unsigned texture = 0;
    int w = 0, h = 0;
  };
  void upload(Cleaned& c);
  std::unique_ptr<undither::Cleaner> cleaner_;
  Cleaned clean_room_, clean_side_[2];
  struct CleanSprite { unsigned texture = 0; uint64_t used = 0; };
  std::unordered_map<uint64_t, CleanSprite> clean_sprites_;
  uint64_t frame_ = 0;
  bool pixel_effects_ = false;
  unsigned crt_prog_ = 0, frame_fb_ = 0, frame_tex_ = 0;
  int frame_w_ = 0, frame_h_ = 0;
  // Where the window's w x h picture is drawn: the window (0), or a texture the CRT screen is made from.
  unsigned frame_target(int w, int h);
  // The picture drawn into frame_target() to the window; the 4:3 area's rows start at y (from below), h high.
  void finish_frame(int y, int h);
  void draw_overlay(int x, int y, int w, int h);  // into the window's 4:3 area (OpenGL's y, from below)
  std::vector<uint32_t> overlay_;
  int overlay_w_ = 0, overlay_h_ = 0, overlay_tex_w_ = 0, overlay_tex_h_ = 0;
  bool overlay_new_ = false, keep_next_ = false;
  std::vector<uint32_t> kept_;
  int kept_w_ = 0, kept_h_ = 0;
  unsigned overlay_tex_ = 0, panel_prog_ = 0;
  void draw(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256],
            int vx, int vy, int vw, int vh, int total_w, int total_h);
  bool place(uint64_t key, int width, int height, const uint8_t* pixels, int& x, int& y);
  void draw_scene(const uint32_t* rgb, const space::CapturedFrame& scene, const uint32_t palette[256],
                  const SceneOptions& options, int w, int h);
  void draw_chart(const uint32_t* rgb, const astro::ChartScene& chart, const std::vector<uint32_t>& over,
                  const uint32_t palette[256], const ChartOptions& options, int w, int h);
  // The off-screen picture the scene is drawn into (made again when its size or samples change).
  bool target(int w, int h, int samples, bool glow = false);
  // shows the off-screen picture (tw x th) in the window, and the same read back
  void show_target(int tw, int th, const sprite::Layers* station, const uint32_t* palette);
  bool read_target(int w, int h, std::vector<uint32_t>& out);
  // A picture of palette indices as a true-colour texture with mipmaps (`transparent`: the see-through
  // index, or -1), cached by `key` (with the colours' key).
  unsigned picture_texture(uint64_t key, const uint8_t* pixels, int w, int h, int transparent, uint64_t palette_key,
                           const uint32_t palette[256]);
  void draw_planet(const uint32_t* rgb, const astro::PlanetScene& planet, const std::vector<uint32_t>& over,
                   const uint32_t palette[256], const ChartOptions& options, int w, int h);
  // draws the classic screen and returns the window's pixels per game pixel
  void draw_screen(const uint32_t* rgb, int w, int h);
  // the quad with the screen or over program and the upscaling chosen; over_rgb_ over the picture so far
  void draw_upscaled(unsigned program);
  void draw_over();
  // solid squares over game pixels (over / leftover), drawn with the chart program (upscaled: draw_over)
  void draw_pixels(const uint32_t* rgb, const std::vector<uint32_t>& pixels);
  unsigned planet_prog_ = 0;
  void glow(const space::CapturedFrame& f, int w, int h);
  unsigned blur_prog_ = 0, glow_prog_ = 0, glow_fb_[2] = {}, glow_tex_[2] = {};
  int glow_w_ = 0, glow_h_ = 0;
  unsigned chart_prog_ = 0, chart_vao_ = 0, chart_vbo_ = 0;
  uint64_t palette_key_ = 0;  // the chart's colours (for its pictures' textures)
  struct ChartVertex {
    float x, y;         // game pixels
    float r, g, b, fade;
    float lx, ly;       // the point's place from the line's start or the dot's middle (window pixels)
    float u, v;         // texture
    float mode, p0, p1; // 0 solid, 1 line (p0 half width, p1 length), 2 dot (p0 radius), 3 ring (p0 radius, p1 width), 4 texture
  };
  struct ChartRun {
    int first, count;
    unsigned texture;
    bool filtered;
  };
  std::vector<ChartVertex> chart_vertices_;
  std::vector<ChartRun> chart_runs_;

  SDL_Window* window_ = nullptr;
  SDL_GLContext context_ = nullptr;
  std::string error_;
  unsigned layers_prog_ = 0, layers_tex_[4] = {};
  unsigned preview_tex_ = 0;
  unsigned sprite_tex_ = 0;
  int side_width_ = 0, side_height_ = 0;
  int ui_width_ = 0;
  unsigned screen_prog_ = 0, scene_prog_ = 0;
  unsigned screen_tex_ = 0, atlas_ = 0, shade_tex_ = 0, palette_tex_ = 0, hidden_tex_ = 0;
  unsigned vao_ = 0, vbo_ = 0, quad_vao_ = 0;
  int screen_w_ = 0, screen_h_ = 0;
  // Texture atlas (palette indices): shelves of textures, emptied when full.
  static constexpr int kAtlas = 2048;
  std::map<uint64_t, std::pair<int, int>> placed_;
  int shelf_x_ = 0, shelf_y_ = 0, shelf_h_ = 0;
  struct GlVertex {
    float x, y, depth, light, u, v;
    float ax, ay, aw, ah;  // the texture's place in the atlas
    float alpha;
    int32_t mode, colour;
  };
  std::vector<GlVertex> vertices_;

  // The native combat's 3D.
  unsigned scene3_prog_[2] = {}, over_prog_ = 0;  // [0] across the screen, [1] with perspective
  unsigned fog_tex_ = 0, under_tex_ = 0, over_tex_ = 0;
  unsigned scene3_vao_ = 0, scene3_vbo_ = 0;
  unsigned star_prog_ = 0, star_vao_ = 0, star_vbo_ = 0;
  struct StarVertex {
    float x, y;     // game pixels
    float lx, ly;   // -1..1 across the dot
    float r, g, b;  // colour
  };
  std::vector<StarVertex> star_vertices_;
  // true-colour textures, by their pixels, the colours and whether texel 0 is see-through
  struct CachedTexture {
    unsigned id = 0;
    int width = 0, height = 0;
    long used = 0;
  };
  std::unordered_map<uint64_t, CachedTexture> textures_;
  long frame_no_ = 0;
  float max_anisotropy_ = 0;
  unsigned texture_for(const space::CapturedTexture& t, bool cutout, uint64_t palette_key, const uint32_t palette[256]);
  unsigned replaced_texture(const space::CapturedTexture& t, bool cutout, uint64_t palette_key, const uint32_t palette[256]);
  std::string texture_folder_;
  struct Replacement {
    int width = 0, height = 0;
    bool alpha = false;
    std::vector<uint32_t> pixels;  // ARGB (none: no picture for this texture)
  };
  std::unordered_map<uint64_t, Replacement> replacements_;
  std::unordered_map<uint64_t, double> replacement_brightness_;
  std::unordered_set<uint64_t> saved_originals_;
  unsigned target_fb_ = 0, target_rb_[2] = {}, resolve_fb_ = 0, resolve_rb_ = 0;
  // (combat with new ship models) a second picture: the models' light before tone mapping, for their glow
  bool target_glow_ = false;
  // Where combat's 640 x 480 picture lies in the target being drawn (draw_scene): target pixel = o + game
  // pixel x s (from the top left). Normally the whole target; for a station's panel the scene's own
  // rectangle (src, game pixels) at the panel's scale, and the views inside it drawn over the whole panel.
  struct SceneMap {
    bool panel = false;
    double ox = 0, oy = 0, sx = 1, sy = 1;
    int src[4] = {0, 0, 640, 480};  // x0, y0, x1, y1
    int layer[4] = {0, 0, 640, 480};  // (panel) where the 2D layers show: the scene's views, inside src
    float ax = 1, ay = 1, bx = 0, by = 0;  // clip space: game's -> target's (x' = ax x + bx w)
  };
  SceneMap scene_map_;
  // New weapon effects (SceneOptions::weapon_effects): drawn from the original's effect objects (phaser.3dv,
  // photon.3dv, shield_N.3dv), whose own polygons are then left out. Pictures only: what they show, where
  // and while what is there is the original's; only how a beam, a torpedo or a shield hit looks is new.
  struct FxVertex {
    float clip[4];     // clip space
    float near_z;      // 1 / z (the depth, as the scene's polygons)
    float uv[2];       // beam/trail: across -1..1, along 0..1; glow: -1..1; shield: (n · v, -)
    float colour[4];   // rgb, strength
    float p[4];        // per mode (see kFxFs)
    float q[4];
    float mode;        // 0 beam, 1 glow, 2 trail, 3 shield
  };
  enum FxKind { kFxNone = 0, kFxPhaser, kFxTorpedo, kFxShield };
  struct FxBeam { double first_ms = 0, last_ms = 0; };
  struct FxShieldHit {
    uint32_t ship = 0;          // the ship's object (CapturedObject::address)
    float dir[3] = {0, 0, 1};   // the hit, on the ship's shield as a unit sphere (its own axes)
    float colour[3] = {0.5f, 0.7f, 1.0f};
    float saturation = -1;      // the colour kept: the most saturated of the shield picture's frames so far
    double start_ms = 0, last_ms = 0;
  };
  // the main viewer's scene, and the viewer's opening as a mask
  unsigned viewer_prog_ = 0, viewer_fb_ = 0, viewer_tex_ = 0, viewer_mask_ = 0;
  int viewer_w_ = 0, viewer_h_ = 0;
  const void* viewer_opening_ = nullptr;
  unsigned viewer_version_ = 0;
  unsigned fx_prog_ = 0, fx_vao_ = 0, fx_vbo_ = 0;
  std::vector<FxVertex> fx_vertices_;
  std::vector<std::pair<int, int>> fx_ranges_;  // per view: first, count
  std::map<uint32_t, FxBeam> fx_beams_;
  std::map<uint32_t, FxShieldHit> fx_shields_;
  std::map<uint64_t, std::array<float, 3>> fx_colours_;
  static FxKind fx_kind(const std::string& model);
  std::array<float, 3> fx_colour(const space::CapturedTexture& t, const uint32_t palette[256]);
  // Builds this frame's effects (fx_vertices_, fx_ranges_); hidden: the objects whose polygons they replace.
  void build_effects(const space::CapturedFrame& f, const uint32_t palette[256], const SceneOptions& o,
                     const std::vector<char>& replaced, std::vector<char>& hidden, int w, float offx, float offy);
  void draw_effects(const space::CapturedFrame& f, int w, int h);
  // A view's rectangle in the target (OpenGL scissor: x, y from below, w, h); empty when outside the panel.
  void scene_view_box(const space::CapturedView& v, int w, int h, int box[4]) const;
  void scene_layer_viewport(int h) const;
  void scene_layer_clip(unsigned program, bool on) const;
  unsigned glow_rb_ = 0, glow_src_fb_ = 0, glow_src_tex_ = 0;
  int target_w_ = 0, target_h_ = 0, target_samples_ = 0;
  struct SceneVertex {
    float px, py, pz, pw;          // clip space
    float u, v, light, fog;        // texel, light row and fog row (whole numbers at the corners)
    float ax, ay, aw, ah;          // the texture's place in the atlas
    float alpha;
    float inv_z;                   // 1 / z (the depth)
    float nx, ny, nz;              // the corner's normal (per-pixel light)
    int32_t flags, colour;         // 1 texture, 2 light, 4 fog, 8 texel 0 see-through, 16 per-pixel light; the one colour
  };
  struct SceneRun {
    int first, count, view;
    bool depth, blend;
    int lights;        // the lights for per-pixel light (-1: none)
    unsigned texture;  // true colour: the polygons' texture
    bool cutout;       // texel 0 see-through (soft edges by coverage)
  };
  std::vector<SceneVertex> scene_vertices_;
  std::vector<SceneRun> runs_;
  std::vector<uint32_t> under_rgb_, over_rgb_;
};

}  // namespace afu::platform
