// SPDX-License-Identifier: GPL-3.0-or-later
// The shared renderer for external 3D models (glTF, afu::enhance::ModelAsset) on OpenGL 3.3: physically
// based materials in linear light, directional / point / ambient lights, dynamic shadows, emission
// groups, LODs and frustum culling, plus a starfield with warp streaks and simple planets.
// Two ways out (docs/agent-notes/enhanced-models-architecture.md):
//  - render_hdr: cinematic quality. HDR (16-bit float) multisampled target, bloom, tone mapping, then
//    written into the caller's framebuffer rectangle (model viewer, real-time cinematics).
//  - render_inline: tactical. Drawn straight into the caller's (combat) framebuffer with tone mapping in
//    the shader and, optionally, the combat's depth convention (gl_FragDepth = 1 / z, GREATER), so the
//    replaced ships sort correctly against the game's own polygons and effects.
// Needs a current OpenGL 3.3 core context (the window's, GlView's or the viewer's).
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "afu/enhance/cinematic.h"
#include "afu/enhance/model_asset.h"
#include "afu/enhance/ship_config.h"

namespace afu::platform {

struct RenderQuality {
  int samples = 4;               // MSAA (1: none)
  int max_lines = 0;             // render_hdr: the picture's height at most, then enlarged to the rectangle (0: no limit)
  bool shadows = true;
  int shadow_size = 2048;        // shadow map (texels per side)
  float shadow_softness = 1;     // >1 smooths the shadow's edge over more of the map (slower)
  bool bloom = true;
  float bloom_strength = 0.6f;
  float bloom_threshold = 1.0f;  // HDR brightness above which light blooms
  bool emission = true;          // emission groups lit at all
  float emission_scale = 1;
  enum class ToneMap { Aces, Reinhard, Neutral, Clamp } tone_map = ToneMap::Aces;
  float exposure = 1;
  bool environment_light = true; // ambient sky light and reflections of the (simple) surroundings
  float lod_bias = 1;            // >1 keeps detailed LODs longer
  int max_point_lights = 8;
  bool steady = false;           // a film plays: coarser painted skies if the card cannot keep up with 60 pictures a second
  float slower = 1;              // (tests) act as if the card took so many times as long
  float layer_scale = 1;         // (tests) at most this part of the painted skies' rows
};

struct RenderLight {
  enum class Type { Directional, Point, Ambient } type = Type::Directional;
  enhance::Vec3 direction{-0.4f, -0.3f, -1.0f};  // travels this way
  enhance::Vec3 position;
  float colour[3] = {1, 1, 1};   // linear, intensity included
  float range = 0;
  bool shadows = false;
};

struct RenderCamera {
  enhance::Mat4 view, projection;  // OpenGL conventions (view space -Z forward)
  enhance::Vec3 eye;
  float fov_y = 0.7f;              // radians (for LOD screen coverage)
  int width = 1, height = 1;       // pixels of the picture (for LOD and point sizes)
};

struct RenderEnvironment {
  float background[3] = {0, 0, 0};
  float sky[3] = {0.02f, 0.025f, 0.035f};    // ambient from above (linear)
  float ground[3] = {0.008f, 0.008f, 0.01f}; // ambient from below
  int star_count = 6000;
  unsigned star_seed = 1;
  float star_brightness = 1;
  float star_size = 1;           // how wide a star is drawn, against the usual
  bool star_soft = false;        // the drifting ones small and soft, few of them bright, as on film
  float warp = 0;                // 0..1 star streaks
  // stars the camera flies through (render_hdr): a box of them, drift_depth metres a side, around the eye. Each is
  // a streak from where it stood when the shutter opened (the `open` values) to where it stands now.
  int drift_count = 0;
  float drift_depth = 20000;
  float drift_distant = 0;       // the part of them (0..1) that is too far off to pass by
  float distant_speed = 0;       // ... or that passes by at this part of the speed only
  enhance::Vec3 star_travel, open_travel, open_eye;
  int star_turns = -1;           // >= 0: whole boxes flown through along +Z; the stars stand elsewhere in each new one
  enhance::Mat4 open_view;
  enhance::Quat star_turn, open_turn;  // turns the whole box, now and when the shutter opened
  float fade = 0, flash = 0;     // to black / to white (0..1)
  float exposure = 1;            // multiplies RenderQuality::exposure
  float bloom = 1;               // multiplies RenderQuality::bloom_strength
};

// A planet's surface painted by a shader (ModelRenderer::paint_planet): cube maps, `size` texels to a side.
struct PlanetSurface {
  unsigned paint = 0;            // the colour's square root; alpha: the cloud cover
  unsigned height = 0;           // in planet radii
  int size = 0;
  // the parts close shots look at, painted again much finer (flat, from the planet's middle onto a square)
  struct Close {
    unsigned paint = 0, height = 0;
    int size = 0;
    float axes[9] = {};          // the planet's axes -> the square's right, up and outwards
    float reach = 0;             // half its side at distance 1
  };
  static constexpr int kMostClose = int(enhance::ScenePlanet::kMostClose);
  Close close[kMostClose];
  int closes = 0;
};

struct RenderPlanet {
  enhance::Vec3 position;
  float radius = 6000;
  float colour[3] = {0.4f, 0.5f, 0.7f};      // linear
  float atmosphere[3] = {0.35f, 0.55f, 1.0f};
  float atmosphere_thickness = 0;            // part of the radius
  float atmosphere_density = 0.12f;          // how much of the light the air scatters, straight down
  float haze = 0.3f;                         // glow around the sun
  float cloud[3] = {0.8f, 0.8f, 0.8f};
  float relief = 1, detail = 0.5f;
  enhance::Vec3 sun{0, 0, 0};    // the way its sunlight travels, if not the scene's
  enhance::Quat rotation;
  float spin = 0;                // radians about its own +Y
  float night = 0.05f;
  unsigned texture = 0;          // 0: plain colour (equirectangular otherwise; colour tints it)
  PlanetSurface surface;         // instead of a texture
  float opacity = 1;             // below 1 the backdrops show through it
  const enhance::ScenePlanet* more = nullptr;  // its lights and its ring (until render_hdr is done), if it has any
};

// A burst of light facing the camera (enhance::SceneFlare): sizes are parts of the picture's height.
struct RenderFlare {
  enhance::Vec3 position;
  float colour[3] = {1, 1, 1};   // linear, brightness included
  float size = 0.03f, vertical = 0.6f, horizontal = 0.2f;
  bool beam = false;             // a tall, soft shaft with a fan of rays instead of a star
  int points = 0;                // above 1: light that swells out of a line of places instead
  enhance::Vec3 line[enhance::SceneFlare::kMostLine];
  float seen[enhance::SceneFlare::kMostLine] = {};  // how much of each place's light the camera sees
  float width = 0;               // of that light, in metres
  bool behind = false;           // the sun's glare is hidden by what stands in front of it, like the disc
  bool disc = false;             // a sun: a blinding disc that a planet's edge can cut, in a glare that it cannot
  float glare = 1;               // of a disc: how strong the glare is
  bool glow = false;             // white out to size around the line from position to end, then a hem of colour, vertical wide
                                 // (colour in display values, over the finished picture)
  enhance::Vec3 end;
};

// A beam of light between two points (enhance::SceneBeam).
struct RenderBeam {
  enhance::Vec3 a, b;
  float colour[3] = {1, 1, 1};   // linear, brightness included
  float width_a = 4, width_b = 4;  // metres
  float along = 0;               // metres of beam before a (its pattern stays with the source)
  bool tractor = false;
  float time = 0;
};

// Hot gas and sparks thrown out from a point, `age` seconds ago (enhance::SceneBurst).
struct RenderBurst {
  enhance::Vec3 position, drift;
  float age = 0, life = 3, radius = 30, brightness = 1;
  int puffs = 60, sparks = 400;
  unsigned seed = 1;
  float colour[3] = {0, 0, 0};   // black: fire
};

// A beam of light (enhance::SceneRay) along a line of points, added to the picture and hidden by what stands in front of it.
struct RenderRay {
  std::vector<enhance::Vec3> points;
  float soft_start = 0, soft_end = 0;  // metres over which it fades out towards its ends
  float colour[3] = {1, 1, 1};   // linear, brightness included
  float width = 4;               // metres
};

// Something that burns on (enhance::SceneFireball): a white core in an uneven glow, facing the camera.
struct RenderFireball {
  enhance::Vec3 position;
  float colour[3] = {1, 0.36f, 0.09f};  // linear, brightness included
  float core = 0, size = 100, rough = 0.6f;  // metres, metres, 0..1
  float time = 0;                // seconds
  float seed = 0;                // another fire's flames
};

// A sky that fills the picture behind everything else (render_hdr), drawn by a shader made with load_backdrop.
struct RenderFire {
  enhance::Vec3 position, direction;  // direction: unit length
  float length = 40, width = 12; // metres
  bool ball = false;
  unsigned seed = 1;
  float time = 0;                // seconds, the fire's speed included
  float brightness = 1;
  float colour[3] = {0, 0, 0};   // black: fire
};

// One burst of sparks out of a broken place, `age` seconds ago (enhance::SceneSparks).
struct RenderSparks {
  static constexpr float kLongest = 2.1f;  // seconds until the last spark is cold
  enhance::Vec3 position, direction;  // direction: unit length
  float reach = 40;              // metres the fastest spark flies
  float spread = 0.3f;           // radians to each side
  float age = 0, brightness = 1;
  int count = 40;
  unsigned seed = 1;
};

struct RenderBackdrop {
  int shader = -1;
  float progress = 0;
  float opacity = 1;             // over the stars and the backdrops added before it
  enhance::Vec3 sun{0, 0, 1};    // the way to the sun
};

class ModelRenderer {
 public:
  ModelRenderer();
  ~ModelRenderer();
  // Fetches the OpenGL functions and builds the shaders; false with a reason.
  bool init(std::string& error);
  bool ready() const { return ready_; }

  // ---- models (kept on the card until unload) ----
  // Loads and uploads a model (cached by path and options). Returns a handle >= 0 or -1 with error.
  int load(const std::string& path, const enhance::LoadOptions& options, std::string& error);
  int upload(std::unique_ptr<enhance::ModelAsset> asset, const std::string& key);
  const enhance::ModelAsset* asset(int handle) const;
  void unload(int handle);
  void unload_all();
  std::size_t gpu_bytes() const;
  // An RGBA8 picture as a texture (planets, overlays): sRGB colour or not. 0 on failure.
  unsigned texture_rgba(const std::uint8_t* rgba, int w, int h, bool srgb, bool mipmaps, bool repeat);
  void delete_texture(unsigned t);
  // Paints a planet with a surface shader (its contract is in docs/agent-notes/cinematic-format.md). Empty with error if it
  // does not compile. seed: moves its noise. features: how many times smaller everything on it is.
  // light_range: ScenePlanet's.
  PlanetSurface paint_planet(const std::string& source, int size, const enhance::Vec3& seed, float features, const std::vector<enhance::ScenePlanet::Close>& close,
                             float light_range, std::string& error);
  void delete_surface(PlanetSurface& s);
  // The picture in a framebuffer's rectangle as a texture. old: one to use again (0: none).
  unsigned hold_picture(unsigned fbo, int x, int y, int w, int h, unsigned old);
  // A backdrop's shader (its contract is in docs/agent-notes/cinematic-format.md). A handle, or -1 with error.
  int load_backdrop(const std::string& source, std::string& error);
  void delete_backdrop(int handle);

  // ---- a frame ----
  struct Instance {
    int model = -1;
    enhance::Mat4 world;
    int lod = -1;                         // -1: chosen by screen size
    const std::vector<enhance::LodRule>* lod_rules = nullptr;  // ship.json rules (else defaults)
    int animation = -1;
    float animation_time = 0;
    const enhance::ShipConfig* config = nullptr;  // emission controls (patterns, strengths)
    double time = 0;                      // seconds, for emission patterns
    std::map<std::string, float> emission;  // more levels by group pattern (cinematic tracks)
    float emission_scale = 1;
    bool shadows = true;                  // casts shadows
    float opacity = 1;                    // of the whole model (render_hdr only)
    float ripple = 0;                     // waves over its picture, as through running water: how far they push it (metres; render_hdr only)
    float ripple_length = 0, ripple_period = 0;  // from crest to crest (metres), and the seconds until the next one comes by
    // being beamed away (render_hdr only; see transporter_light.h): seconds since the start (below 0: not), a person's height in metres and the last glitter's place
    struct Transport { float seconds = -1, opacity = 1, progress = 0, tail = 0, seed = 0, height = 1.8f; enhance::Vec3 heart; } transport;
  };
  void begin(const RenderCamera& camera, const RenderEnvironment& env, const std::vector<RenderLight>& lights);
  void add(const Instance& instance);
  void add(const RenderPlanet& planet);
  void add(const RenderFlare& flare);  // (render_hdr only)
  void add(const RenderBeam& beam);  // (render_hdr only)
  void add(const RenderBurst& burst);  // (render_hdr only)
  void add(const RenderRay& ray);      // (render_hdr only)
  void add(const RenderFireball& fireball);    // (render_hdr only)
  void add(const RenderSparks& sparks);  // (render_hdr only)
  void add(const RenderFire& fire);    // (render_hdr only)
  void add(const RenderBackdrop& backdrop);  // (render_hdr only)

  // Cinematic: draws into target_fbo's rectangle (x, y from the bottom left, w x h pixels).
  // cover: below 1 the picture is laid over the one that is there already, this much of it.
  void render_hdr(unsigned target_fbo, int x, int y, int w, int h, const RenderQuality& q, float cover = 1);

  // Tactical: draws into the framebuffer that is bound now, in its current viewport, without stars or
  // planets. game_depth: write gl_FragDepth = 1 / (distance ahead), compared GREATER (the combat's).
  struct InlineOptions {
    bool game_depth = false;
    float depth_scale = 1;               // gl_FragDepth = depth_scale / z
    float exposure = 1;
    RenderQuality::ToneMap tone_map = RenderQuality::ToneMap::Aces;
    bool shadows = false;
    int shadow_size = 1024;
  };
  void render_inline(const InlineOptions& o, const RenderQuality& q);

  // ---- the generated sky (enhanced combat's stars and the light the ships get from their surroundings) ----
  struct SkySettings {
    unsigned seed = 1701;
    int stars = 9000;              // point stars (a third of them crowd along the galaxy's band)
    float nebula = 1;              // the coloured clouds (0: none)
    float band = 1;                // the galaxy's band (0: none)
    int size = 256;                // cube map texels per side
    bool operator==(const SkySettings&) const = default;
  };
  // Makes the sky (CPU work of a few tenths of a second, then uploaded); again only when the settings change.
  void make_sky(const SkySettings& s);
  bool sky_made() const;
  // Draws the sky and its stars into the bound framebuffer (its whole viewport, within the scissor box),
  // tone mapped. turn: the sky's frame -> the renderer's eye space (rotation only); projection as
  // RenderCamera's; height_px: the picture's height (star size).
  void draw_sky(const enhance::Mat4& turn, const enhance::Mat4& projection, int height_px, float exposure, float brightness);
  // The next frames' render_inline is lit by the sky: rot turns the scene's directions into the sky's;
  // ambient: the mean ambient light (linear; the sky gives its direction and colour); reflections: how
  // strongly the sky is mirrored, relative to the ambient light.
  void set_environment(bool on, const enhance::Mat4& rot, const enhance::Vec3& ambient, float reflections);
  // A glow from the bright light in src (a float RGB texture, w x h: render_inline's second output) added
  // onto target_fbo (w x h) inside the rectangles (x, y, width, height from the bottom left).
  void add_glow(unsigned src_texture, int w, int h, unsigned target_fbo, const std::vector<std::array<int, 4>>& rects, float strength,
                float threshold);

  // ---- developer views ----
  struct Debug {
    bool wireframe = false;
    int view = 0;           // 0 lit, 1 base colour, 2 normals, 3 roughness, 4 metallic, 5 occlusion, 6 emission, 7 LOD colours
    bool attachments = false;
    bool bounds = false;
    bool grid = false;
    bool profile = false;   // render_hdr times its passes (pass_times)
  };
  Debug debug;
  // The passes of the last render_hdr and the card's time for each in ms (debug.profile; waits for the card).
  std::vector<std::pair<std::string, double>> pass_times();

  struct Stats {
    std::size_t triangles = 0, draw_calls = 0, culled = 0, instances = 0;
    int lod_used = -1;       // the last instance's LOD
    float layer_scale = 1;   // the last backdrop's layers: part of their full rows
    double gpu_ms = -1;      // the last finished frame (if the driver can time it)
  };
  const Stats& stats() const { return stats_; }

  // 2D overlay in pixel coordinates of the current viewport (x right, y down): textured triangles,
  // the texture's red channel as coverage (text) or RGBA when rgba is true.
  struct Vertex2D { float x, y, u, v, r, g, b, a; };
  // Drawn into target_fbo's rectangle (x, y from the bottom left).
  void draw_2d_at(unsigned target_fbo, int x, int y, int w, int h, const std::vector<Vertex2D>& tris, unsigned texture, bool rgba);
  void draw_2d(const std::vector<Vertex2D>& tris, unsigned texture, bool rgba, int viewport_w, int viewport_h);
  // The sides of letters (texture: their coverage) that stand in the rectangle x0..y1 of the viewport and run back towards
  // the point (vx, vy), depth times their distance from the eye; r, g, b, a as in Vertex2D.
  void draw_sides_at(unsigned target_fbo, int x, int y, int w, int h, unsigned texture, const float rect[4], float vx, float vy, float depth,
                     const float rgba[4]);
  unsigned texture_r8(const std::uint8_t* data, int w, int h, bool mipmaps = false);
  // The pixels of a framebuffer's rectangle, top row first, RGBA8.
  bool read_pixels(unsigned fbo, int x, int y, int w, int h, std::vector<std::uint8_t>& rgba);

  struct Impl;  // (opaque: defined in model_renderer.cpp)

 private:
  std::unique_ptr<Impl> p_;
  bool ready_ = false;
  Stats stats_;
};

}  // namespace afu::platform
