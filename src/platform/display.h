// SPDX-License-Identifier: GPL-3.0-or-later
// The game's window and how its pictures reach it (docs/agent-notes/3d-rendering-plan.md, stage 1).
//  - Classic: SDL's renderer shows the game's 640 x 480 picture enlarged by whole pixels, as it always has.
//  - Enhanced: OpenGL 3.3 (GlView) shows the same picture; the graphics-card 3D of the later stages is
//    drawn into it at the window's full resolution. Without OpenGL 3.3 the display falls back to classic.
// Enhanced drawing changes pictures only: never the game's logic, timing or saves.
#pragma once

#include <SDL3/SDL.h>
#include "afu/sprite/layers.h"
#include "afu/enhance/cinematic.h"
#include "film_player.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace afu::space {
struct CapturedFrame;
}
namespace afu::astro {
struct ChartScene;
struct PlanetScene;
}

namespace afu::platform {

class GlView;
class TacticalModels;
class Cinematics;

// The drawing settings (openafu.ini; chosen in the launcher's ENHANCEMENTS page). The techniques only
// matter with enhanced drawing.
struct GraphicsSettings {
  bool launcher_motion = true;
  bool launcher_sound = true;
  bool update_check = true;     // updatecheck=on | off: the launcher asks GitHub whether a newer release is out
  bool enhanced = true;         // graphics=enhanced | classic
  bool full_resolution = true;  // resolution=full | game: 3D drawn at the window's resolution (else 640 x 480)
  int antialiasing = 4;         // antialiasing=off | 4 | 8: samples per pixel at the 3D's edges
  bool subpixel = true;         // subpixel=on | off: corners where they really are (else on whole game pixels)
  bool perspective = true;      // perspective=on | off: textures, light and haze follow the perspective
  bool true_colour = true;      // truecolour=on | off: the 3D's colours in full colour (else the 256-colour tables)
  bool smooth_textures = true;  // smoothtextures=on | off: (full colour) bilinear, mipmaps, trilinear
  bool anisotropic = true;      // anisotropic=on | off: (smooth textures) sharp on slanted surfaces
  bool smooth_lighting = true;  // smoothlighting=on | off: (full colour) light and haze without steps
  bool clean_cutouts = true;    // cleancutouts=on | off: (full colour, smooth edges) soft see-through edges
  bool sharp_stars = true;      // sharpstars=on | off: combat's stars as fine dots placed between pixels
  bool star_maps = true;        // starmaps=on | off: astrogation's galaxy and sector charts drawn by the card
  bool smooth_lines = true;     // smoothlines=on | off: (star maps) lines and dots smooth and where they really are
  bool filtered_pictures = true;  // filteredpictures=on | off: (star maps) the charts' pictures smoothed
  bool depth_fade = true;       // depthfade=on | off: (star maps) far parts of the charts fade
  int upscaling = 0;            // upscaling=off | lanczos | xbr: the 2D pictures enlarged smoothly (kUpscaling)
  int crt = 0;                  // crt=off | soft | strong: the finished picture as on a tube monitor (kCrt)
  bool wide_canvas = true;
  bool sprite_scaling = true;
  bool tng_transporter = true;
  bool pixel_effects = false;   // pixeleffects=on | off: the new transporter's light in the game's own 640 x 480 pixels
  bool pixel_3d = false;        // pixel3d=on | off: all 3D (combat, films, viewscreen, star maps) in the game's own 640 x 480 pixels
  bool transporter_sounds = true;  // transportersounds=on | off: beaming out and in sound as in the TV series (the original has the two swapped)
  bool side_controls = true;
  bool hide_panels = false;     // hidepanels=on | off: (side controls) away missions' side panels show only while in use
  bool expanded_choices = true;
  bool extra_slots = true;
  bool remember_crew = true;
  bool remember_items = true;
  bool smooth_loops = true;     // smoothloops=on | off: repeating background sounds blend over their seam, no click
  bool wheel_zoom = true;       // wheelzoom=on | off: (star maps) the mouse wheel brings the charts nearer
  bool smooth_turning = true;   // smoothturning=on | off: (star maps) the charts turn in parts of a degree
  bool planets = true;          // planets=on | off: astrogation's turning planet drawn by the card as a sphere
  bool smooth_surface = true;   // smoothsurface=on | off: (planets) the surface smoothed, no sparkle at the rim
  bool smooth_spin = true;      // smoothspin=on | off: (planets) the planet turns smoothly between the map's columns
  // polish not in the original
  bool glow = true;             // glow=on | off: combat's phasers, torpedoes and explosions glow softly
  bool new_textures = true;     // newtextures=on | off: (full colour) hull textures from the textures folder
  bool planet_light = true;     // planetlight=on | off: (planets) a day and a night side, lit by the star
  bool planet_relief = true;    // planetrelief=on | off: (planet light) the surface's heights catch the light
  bool planet_air = true;       // planetair=on | off: (planets) a glowing rim on worlds with air
  // external models (the Enhancements folder; docs/agent-notes/enhanced-models-architecture.md)
  bool weapon_effects = true;   // weaponeffects=on | off: combat's phasers, torpedoes and shield hits drawn anew
  bool ship_models = true;      // shipmodels=on | off: combat's ships drawn with their new models, where one exists
  bool new_cutscenes = true;    // newcutscenes=on | off: films made anew as real-time scenes, where one exists
  int scene_lines = 0;          // sceneresolution=full | 1440 | 1080 | 720: the new cutscenes drawn this many lines high at most (0: no limit)
  int model_textures = 0;       // modeltextures=full | 2048 | 1024: the new models' largest texture side (0: full)
  bool new_stars = true;        // newstars=on | off: combat's stars made by the engine (a whole sky that turns with the view)
  bool smooth_frames = true;    // smoothframes=on | off: combat drawn at the screen's rate, gliding between the game's 20 steps a second
  // The transporter is opt-in. Other techniques default to on. openafu.ini keeps only the settings that
  // differ from these defaults (with "settings=2"), so a technique nobody touched follows the defaults.

  // Reads the setting lines it knows (others are left alone); true if the line was one of them.
  bool read_line(const std::string& line);
  // After reading a file without "settings=2" (written by OpenAFU 0.1.2 or older, which wrote every
  // setting, the ones nobody chose included): those that were off by default then are put to their
  // default.
  void after_reading();
  // Reset game enhancements without changing renderer or launcher preferences.
  void reset_enhancements();
  // The lines to write to openafu.ini: graphics=, settings=2, and each setting that is not its default.
  std::vector<std::string> lines() const;
  // Whether a line of openafu.ini is one of these settings (replaced when the settings are written).
  static bool is_setting(const std::string& line);

  bool current_file_ = false;  // (while reading) the file has settings=2
};

class Display {
 public:
  Display();
  ~Display();

  // Makes the window (once) and an SDL renderer for the launcher. OpenGL 3.3 is tried out first;
  // gl_available() says whether enhanced drawing is possible on this computer.
  bool open(const std::string& title);
  SDL_Window* window() const { return window_; }
  // The SDL renderer the launcher draws with (valid until start()).
  SDL_Renderer* launcher_renderer() const { return renderer_; }
  bool gl_available() const { return gl_ok_; }
  const std::string& gl_problem() const { return gl_problem_; }

  // After the launcher: sets up the game's drawing. Enhanced falls back to classic when OpenGL fails.
  void start(bool enhanced);
  bool started() const { return started_; }
  bool enhanced() const { return gl_ != nullptr; }
  // For the log: which drawing is in use, and why classic if enhanced was asked for.
  const std::string& description() const { return description_; }

  // Shows a whole picture (0x00RRGGBB, width x height), filling the 4:3 screen: the game's 640 x 480 or
  // a film's 320 x 200.
  void present(const std::uint32_t* rgb, int width, int height, bool in_layout = false);  // (see GlView::present)
  sprite::Layout layout() const;
  void present_layers(const sprite::Layers& layers, const std::uint32_t* palette, const std::uint32_t* rgb);
  // Shows a space combat frame (640 x 480 with the pointer); with enhanced drawing and a scene (the
  // frame's recorded 3D, drawn with `palette`), the 3D is drawn by the graphics card.
  void present_combat(const std::uint32_t* rgb, const afu::space::CapturedFrame* scene, const std::uint32_t* palette, const sprite::Layers* station = nullptr);
  // Shows astrogation (640 x 480 with the pointer); with enhanced drawing, star maps on and a chart
  // kept (chart.valid), the chart is drawn by the graphics card. over: the chart window's pixels drawn
  // after the chart (shown as rgb has them); palette: the colours rgb was made with.
  void present_chart(const std::uint32_t* rgb, const afu::astro::ChartScene& chart, const std::vector<std::uint32_t>& over,
                     const std::uint32_t* palette, const sprite::Layers* station = nullptr);
  // Whether astrogation's charts are drawn by the graphics card (the game then keeps them).
  bool star_maps() const { return gl_ && settings_.star_maps; }
  // Shows astrogation's system view with its planet drawn by the graphics card as a sphere.
  void present_planet(const std::uint32_t* rgb, const afu::astro::PlanetScene& planet, const std::vector<std::uint32_t>& over,
                      const std::uint32_t* palette, const sprite::Layers* station = nullptr);
  bool planets() const { return gl_ && settings_.planets; }
  const GraphicsSettings& settings() const { return settings_; }
  // The last picture as the window shows it (tests' film pictures); null if there is none.
  SDL_Surface* read_pixels();
  // Window coordinates (as in mouse events) to the game's 640 x 480 screen, and the same for an event.
  void to_game(float wx, float wy, float& gx, float& gy) const;
  void convert_event(SDL_Event& e) const;
  void set_vsync(bool on);
  // The techniques enhanced drawing uses (from the launcher).
  void set_settings(const GraphicsSettings& s);
  // A picture shown over everything from now on (enhanced drawing only): OpenAFU's F1 menu in combat.
  // 0xAARRGGBB, width x height, stretched over the 4:3 picture; null: none.
  void set_overlay(const std::uint32_t* argb, int width, int height);
  // Tests (enhanced): the next picture shown saved as a BMP file, at the window's size.
  void save_next(const std::string& file) { save_next_ = file; }
  void close();
  // External ship models from this Enhancements folder (enhanced drawing only); log gets one line per event.
  void configure_models(const std::string& enhancements_root, std::function<void(const std::string&)> log);
  std::string models_summary() const;
  // Films made anew (the same folder's Cinematics): expect_film() reads what a film's scene needs ahead of time;
  // play_cinematic() plays the scene instead of the film. Not played: there is none, or it is switched off or
  // broken, and the film should play.
  void expect_film(const std::string& film);
  // Gets the expected film's scene ready to start at once (a moment's work, nothing shown). False: ask again soon.
  bool prepare_film(const std::string& film);
  // The bridge viewer's picture made anew: starts getting its scene ready (call it every frame). True: ready, and
  // present_layers shows the scene where Layers::viewer names the picture.
  bool prepare_viewer(const std::string& picture);
  // A standing picture made anew (Cinematics::still), shown at once; false: show the original.
  bool show_still(const std::string& name, double t);
  void end_still();
  // That scene is only a sky: the original picture stays in front of it (Layers::viewer's opening leaves it out).
  bool viewer_sky_only(const std::string& picture) const;
  // The ship's flight through the viewer's stars, from now on.
  void set_star_travel(const enhance::StarTravel& t) { star_travel_ = t; }
  FilmResult play_cinematic(const std::string& film, const std::vector<std::uint8_t>& bytes, SDL_AudioDeviceID device, const FilmOptions& options);
  // The new ship models and the generated sky put on the graphics card, under a loading picture: when the
  // game starts (detail: the picture's second line), and again when a battle begins if anything is still
  // missing (a texture size changed in the F1 menu).
  void tow_scout(bool on);  // tactical: the warbird holds the scout in its tractor beam (TacticalModels::tow)
  void prepare_models(const char* detail = "PREPARING TACTICAL DISPLAY");
  // Combat at the screen's refresh rate: the game keeps its 20 steps a second, and between them the last
  // battle picture is drawn again with every ship and the camera part of the way from the step before to the
  // last one (alpha 0..1; camera cuts and new objects jump). present_combat itself draws alpha 0, so the
  // picture runs one step (50 ms) behind the game. Whether it is on (enhanced drawing, the setting, a battle
  // frame shown): smooth_combat().
  bool smooth_combat() const;
  void present_combat_between(double alpha);
  long combat_cuts() const;  // camera shot changes seen in battle pictures (for the log)

  // Tests (AFU_GLCHECK): each enhanced picture is also drawn at its own size off screen and compared
  // with the classic picture; `report` gets a line every 600 pictures and at close.
  void set_check(std::function<void(const std::string&)> report);

 private:
  SDL_Texture* texture_for(int width, int height);
  void set_filters();
  struct SceneOptions scene_options() const;
  void check(const std::uint32_t* rgb, int width, int height);
  void report_check();
  void check_scene(const std::uint32_t* rgb, const afu::space::CapturedFrame& scene, const std::uint32_t* palette);
  struct ChartOptions chart_options() const;
  void check_chart(const std::uint32_t* rgb, const afu::astro::ChartScene& chart, const std::vector<std::uint32_t>& over,
                   const std::uint32_t* palette);
  // the charts' check: charts compared, pixels the kept parts do not give, the card's differences
  long chart_checked_ = 0, chart_left_max_ = 0, chart_bad_max_ = 0;
  long long chart_left_ = 0, chart_bad_ = 0, chart_noticed_ = 0, chart_pixels_ = 0;
  void check_planet(const std::uint32_t* rgb, const afu::astro::PlanetScene& planet, const std::vector<std::uint32_t>& over,
                    const std::uint32_t* palette);
  // the planet's check: pictures compared, the disc's pixels, those that differ, the original's trails
  long planet_checked_ = 0, planet_bad_max_ = 0;
  long long planet_pixels_ = 0, planet_bad_ = 0, planet_trails_ = 0;

  SDL_Window* window_ = nullptr;
  SDL_Renderer* renderer_ = nullptr;
  std::map<std::pair<int, int>, SDL_Texture*> textures_;
  std::unique_ptr<GlView> gl_;
  std::unique_ptr<Cinematics> cinematics_;  // (as models_)
  enhance::StarTravel star_travel_;
  std::unique_ptr<TacticalModels> models_;  // (after gl_: goes first, while the OpenGL context still exists)
  bool gl_window_ = false, gl_ok_ = false, started_ = false;
  std::string gl_problem_, description_;
  GraphicsSettings settings_;
  std::string save_next_;
  void save_kept();
  void save_capture(std::vector<std::uint32_t>& px, int w, int h);
  struct Smooth;
  std::unique_ptr<Smooth> smooth_;
  std::vector<std::uint32_t> last_;
  int last_w_ = 0, last_h_ = 0;
  std::function<void(const std::string&)> check_report_;
  long checked_ = 0, check_bad_frames_ = 0, check_bad_pixels_ = 0;
  // the 3D's check: frames compared, the 3D's own pixels, pixels that differ, the most in one frame
  long scene_checked_ = 0, scene_max_ = 0;
  long long scene_pixels_ = 0, scene_bad_ = 0, scene_noticed_ = 0;
  long long colour_off_ = 0, colour_noticed_ = 0;
  long long lit_corners_ = 0, lit_wrong_ = 0;  // per-pixel light: corners worked out again from their normals  // full colour, unsmoothed: beyond the 256 colours' rounding
};

}  // namespace afu::platform
