// SPDX-License-Identifier: GPL-3.0-or-later
// Real-time cinematic scenes (Enhancements/Cinematics/*.json): which models, planets, lights and camera a
// scene uses, keyframed tracks that move them, timed events and the audio to play. This file is the
// data and the timeline only: evaluate(t) gives the state at any time, so playback follows the clock
// (not the frame rate) and a preview can scrub. Drawing is src/platform/model_renderer.*; the format is
// described in docs/agent-notes/cinematic-format.md.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "afu/enhance/json.h"
#include "afu/enhance/math.h"

namespace afu::enhance {

enum class Ease { Linear, Step, Smooth, In, Out, InOut, Spline };

struct Key {
  double t = 0;
  std::vector<float> v;  // numbers (1, 3 or 4)
  std::string s;         // text value (discrete properties: look_at, follow, animation)
  Ease ease = Ease::Linear;  // how the segment that ends at this key moves
};

struct Track {
  std::string target;    // "<object>.position", "camera.fov", "env.warp", "sun.intensity", ...
  std::vector<Key> keys; // sorted by time
  int width = 0;         // numbers per key (0: text)
  bool rotation = false; // Euler degrees (3) or quaternion (4): interpolated as rotations
};

struct ScenePlanet {
  float radius = 6000;           // metres
  std::string texture;           // relative to Enhancements/Environments ("" : plain colour)
  float colour[3] = {0.4f, 0.5f, 0.7f};
  float atmosphere[3] = {0.35f, 0.55f, 1.0f};
  float atmosphere_thickness = 0;  // part of the radius (0: none)
  float spin_period = 0;         // seconds per turn (0: still)
  float light_wrap = 0.05f;      // night side ambient
};

// A burst of light: a hot core with spikes, always facing the camera (the flash as a ship goes to warp).
struct SceneFlare {
  float colour[3] = {1, 1, 1};
  float brightness = 1;
  float size = 0.03f;            // the core's radius, as a part of the picture's height
  float vertical = 0.6f;         // the spikes' lengths, also as parts of the picture's height
  float horizontal = 0.2f;
  bool beam = false;             // the show's burst: a tall, soft shaft of light and a fan of rays, instead of a star
};

// A painted sky that fills the picture behind everything else, drawn by a shader (Enhancements/Backdrops).
struct SceneBackdrop {
  std::string shader;            // file name
  float progress = 0;            // the shader's own clock (usually animated)
  Vec3 sun{0, 0, 1};             // the way to the sun
};

struct SceneTextLine {
  std::string text;              // UTF-8
  std::string glyph;             // or one named shape of the lettering (a logo)
  std::string style;             // the lettering's spacing
  float size = 0.05f;            // a capital letter's height; all sizes are parts of the picture's height
  float x = 0;                   // the line's middle, from the picture's middle (right is positive)
  float y = 0.5f;                // the baseline, from the picture's top
};

// Flat letters over the finished picture: no light, bloom or tone mapping changes their colour.
struct SceneText {
  std::string font;              // file name in Enhancements/Fonts
  float colour[3] = {1, 1, 1};   // as shown on the screen (sRGB)
  std::vector<SceneTextLine> lines;
};

struct SceneObject {
  std::string id;
  enum class Kind { Model, Planet, Flare, Backdrop, Text } kind = Kind::Model;
  std::string model;             // ship name or folder in Enhancements/Models, or a .glb path
  std::string variant = "cinematic";
  Vec3 position;
  Quat rotation;
  Vec3 scale{1, 1, 1};
  bool visible = true;
  std::string animation;         // glTF animation played (empty: none)
  float animation_speed = 1;
  bool animation_loop = true;
  std::map<std::string, float> emission;  // group pattern -> level (multiplies ship.json's)
  ScenePlanet planet;
  SceneFlare flare;
  SceneBackdrop backdrop;
  SceneText text;
  float opacity = 1;             // backdrops and texts
};

struct SceneLight {
  std::string id;
  enum class Type { Directional, Point, Ambient } type = Type::Directional;
  Vec3 direction{-0.4f, -0.3f, -1.0f};  // the way the light travels
  Vec3 position;
  float colour[3] = {1, 1, 1};
  float intensity = 3;
  float range = 0;               // point: 0 = no limit
  bool shadows = false;
};

struct SceneCamera {
  Vec3 position{0, 50, -800};
  Vec3 target;
  std::string look_at;           // object id: aims at it (target becomes an offset from it)
  bool turned = false;           // orientation says where it looks; target, look_at and roll do not
  Quat orientation;              // looks along its +Z with +Y up, like a ship
  std::string follow;            // object id: position is in that object's frame
  float fov_deg = 40;            // vertical
  float focal_mm = 0;            // >0: overrides fov with a 36 x 24 mm camera's focal length
  float roll_deg = 0;
  float near_m = 1, far_m = 2.0e6f;
};

struct SceneEnvironment {
  float background[3] = {0, 0, 0};
  float ambient[3] = {0.02f, 0.025f, 0.035f};
  int star_count = 6000;
  unsigned star_seed = 1;
  float star_brightness = 1;
  // stars that drift past as the ship travels: a box of them this many metres deep around the camera
  int drift_count = 0;
  float drift_depth = 20000;
  Vec3 star_travel;              // how far the ship has flown through them (metres, usually animated)
  float shutter = 1.0f / 30;     // seconds the shutter stays open: the drifting stars' streaks
  float warp = 0;                // 0..1: star streaks
  float exposure = 1;
  float bloom = 1;               // strength multiplier
  float fade = 0;                // 0..1 to black
  float flash = 0;               // 0..1 to white
};

struct SceneEvent {
  double t = 0;
  std::string type;              // "sound", "marker", "music", ...
  Json params;
};

struct SceneAudio {
  enum class Source { None, Film, File } source = Source::Film;  // Film: the replaced FVF's own sound
  std::string file;              // (File) relative to Enhancements/Cinematics
  float volume = 1;
  double offset = 0;             // seconds into the sound at t = 0
};

struct CinematicScene {
  std::string path, name;
  std::vector<std::string> replaces;  // original films ("warpout1.fvf"), lower case
  double duration = 0;
  std::string aspect = "fill";   // "fill" (whole window), "4:3", "16:9", "2.39:1"
  std::vector<SceneObject> objects;
  std::vector<SceneLight> lights;
  SceneCamera camera;
  SceneEnvironment environment;
  std::vector<Track> tracks;
  std::vector<SceneEvent> events;  // sorted by time
  SceneAudio audio;

  // The largest value a track gives an object's scale (its own scale if none does).
  float largest_scale(const SceneObject& o) const;
  int find_object(const std::string& id) const;
  int find_light(const std::string& id) const;
};

// The time whose picture the shutter opened on for time t: at most `shutter` before it, and never on the other
// side of a "cut" event (a new shot).
double shutter_open(const CinematicScene& scene, double t);

// The scene at one moment.
struct SceneState {
  double t = 0;
  std::vector<SceneObject> objects;   // with tracks applied (emission holds the animated levels)
  std::vector<float> animation_time;  // per object (seconds into its animation)
  std::vector<SceneLight> lights;
  SceneCamera camera;
  Vec3 eye, look, up{0, 1, 0};        // the camera worked out (world space)
  float fov_deg = 40;
  SceneEnvironment environment;
};

bool read_cinematic(const std::string& path, CinematicScene& out, std::vector<std::string>& warnings, std::string& error);
bool parse_cinematic(const Json& j, CinematicScene& out, std::vector<std::string>& warnings, std::string& error);
void evaluate(const CinematicScene& scene, double t, SceneState& out);
// Events with from < t <= to (playback calls this each frame with the last and current time).
void events_between(const CinematicScene& scene, double from, double to, std::vector<const SceneEvent*>& out);
// The ease curve: u in 0..1 -> 0..1.
float ease(Ease e, float u);

// Enhancements/Cinematics: which scene replaces which film.
struct CinematicLibrary {
  std::map<std::string, std::string> by_film;  // "warpout1.fvf" -> scene path
  std::vector<std::string> messages;
  void scan(const std::string& enhancements_root);
  std::string for_film(const std::string& film) const;
};

}  // namespace afu::enhance
