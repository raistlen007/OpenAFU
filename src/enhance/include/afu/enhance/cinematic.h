// SPDX-License-Identifier: GPL-3.0-or-later
// Real-time cinematic scenes (Enhancements/Cinematics/*.json): which models, planets, lights and camera a
// scene uses, keyframed tracks that move them, timed events and the audio to play. This file is the
// data and the timeline only: evaluate(t) gives the state at any time, so playback follows the clock
// (not the frame rate) and a preview can scrub. Drawing is src/platform/model_renderer.*; the format is
// described in docs/agent-notes/cinematic-format.md.
#pragma once

#include <map>
#include <set>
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
  int shot = -1;         // only in this shot (-1: in all)
};

struct ScenePlanet {
  float radius = 6000;           // metres
  std::string texture;           // relative to Enhancements/Environments ("" : plain colour)
  std::string surface;           // a shader in Enhancements/Planets that paints it, instead of a texture
  int size = 2048;               // the painted surface's detail: texels along a quarter of the way round
  Vec3 seed;                     // moves the shader's noise: another planet of the same kind
  float features = 1;            // how many times smaller everything on it is than the shader draws it (a close view)
  struct Close {                 // a part painted much finer; a later one lies over the ones before it
    Vec3 at;                     // its direction, in the planet's own axes
    float spread = 20;           // degrees from its middle to its sides
    int size = 4096;
  };
  static constexpr std::size_t kMostClose = 6;
  std::vector<Close> close;
  float colour[3] = {0.4f, 0.5f, 0.7f};
  float atmosphere[3] = {0.35f, 0.55f, 1.0f};
  float atmosphere_thickness = 0;  // part of the radius (0: none)
  float atmosphere_density = 0.12f; // how much light the air scatters, straight down
  float haze = 0.3f;             // glow of the air around the sun
  float cloud[3] = {0.8f, 0.8f, 0.8f};
  float relief = 1;              // the heights' strength
  float detail = 0.5f;           // roughness finer than the painted surface
  float spin_period = 0;         // seconds per turn (0: still)
  float light_wrap = 0.05f;      // night side ambient
  Vec3 sun{0, 0, 0};             // the way its sunlight travels, if not the scene's (a moon with a phase of its own)
  // lights in the ground: the surface shader's `cloud` then holds their shapes (lamp() in its head)
  float lights = 0;              // their brightness (0: none)
  float light_range = 1e-5f;     // how far from a light's edge its shape is kept, in radii: about twice the width of the finest line
  float light_colour[3] = {1, 0.25f, 0.02f}, light_hot[3] = {1, 0.45f, 0.05f};
  // a hoop around it: a curtain of light as wide as a wheel's rim, seen through
  struct Band { float at = 0, colour[3] = {0, 0, 0}, cover = 0; };  // from one edge (0) to the other (1), the way its axis points
  static constexpr std::size_t kMostBands = 24;
  std::vector<Band> ring;
  float ring_radius = 3, ring_width = 0.5f;  // in the planet's radii
  float ring_brightness = 1;
  Vec3 ring_axis{0, 1, 0};       // in the planet's own axes
};

// A burst of light: a hot core with spikes, always facing the camera (the flash as a ship goes to warp).
struct SceneFlare {
  float colour[3] = {1, 1, 1};
  float brightness = 1;
  float size = 0.03f;            // the core's radius, as a part of the picture's height
  float vertical = 0.6f;         // the spikes' lengths, also as parts of the picture's height
  float horizontal = 0.2f;
  bool beam = false;             // the show's burst: a tall, soft shaft of light and a fan of rays, instead of a star
  // the flash of an engine's glowing strip: light that swells out of this line (up to kMostLine places in the axes of the object
  // `on`, in metres) instead of a round burst. `out` is the way each place faces; it fades as that turns away from the camera.
  static constexpr int kMostLine = 8;
  std::string on;
  std::vector<Vec3> line, out;
  float width = 8;               // how far the light reaches from the line, in metres (times the object's scale)
  bool behind = false;           // a sun whose glare stays behind the planet too, as in the original films
  bool disc = false;             // a sun: `size` is its radius, brightness that of its glare
  bool glow = false;             // engines flaring up: white out to size around a line, then a hem of colour, vertical wide;
                                 // over everything that stands there
  Vec3 to;                       // where the line ends, from the position
};

// A beam between two points (a phaser, a tractor beam). Each end is a point of an object (in its own axes) or of the scene.
struct SceneBeam {
  std::string from, to;          // object ids ("": the offsets are scene positions)
  Vec3 from_offset, to_offset;
  float colour[3] = {0.25f, 0.5f, 1.0f};
  float brightness = 1;
  float width = 4;               // metres across at the source
  float spread = 1;              // width at the far end, times that at the source
  float start = 0, reach = 1;    // the lit part of the way (0..1)
  bool tractor = false;          // soft, with bands running along it, instead of a thin hot line
};

// A ship blowing up: hot gas and sparks thrown out from a point. All of it follows from the time since `start`.
struct SceneBurst {
  float start = 0;               // seconds on the scene's clock
  float radius = 30;             // metres the gas reaches
  float life = 3;                // seconds until it has faded
  int puffs = 60, sparks = 400;
  unsigned seed = 1;
  float brightness = 1;
  Vec3 drift;                    // metres a second (the ship's own way)
  float colour[3] = {0, 0, 0};   // of its gas, white where it is hottest (black: the red to yellow of fire)
};

// A beam of light between two points: a phaser, a tractor beam. What stands in front of it hides it.
struct SceneRay {
  float colour[3] = {1, 1, 1};
  float brightness = 1;
  float width = 4;               // metres
  Vec3 to;                       // the far end (the object's position is the near one)
  std::string on, to_on;         // the objects the near and the far end are fixed to (empty: the scene; to_on: as on)
  float start = 0, end = 1;      // the part of the way that shines (0..1, animated as it shoots out)
  float soft_start = 0, soft_end = 0;  // metres over which the shining part fades out towards its two ends
  std::vector<Vec3> path;        // points the way passes between its ends, in the near end's frame (empty: straight)
};

// Something that burns on without going out (a leaking reactor, glowing wreckage): a white core in an uneven, flickering glow.
// What stands in front of its middle hides it.
struct SceneFireball {
  float colour[3] = {1, 0.36f, 0.09f};  // of the glow; the core is white
  float brightness = 1;
  float core = 0;                // the white ball's radius, metres (0: only the glow)
  float size = 100;              // where the glow ends, metres from the middle
  float rough = 0.6f;            // how uneven the glow is (0..1)
  std::string on;                // the object the position is fixed to (empty: the scene)
};

// Fire that never ends: a tongue of burning gas from a point along a direction, or a ball of it around a glowing core.
// All of it follows from the scene's clock.
struct SceneFire {
  std::string on;                // object id: the place and the direction are in its axes, and it moves with it
  Vec3 direction{0, 1, 0};
  float length = 40;             // metres the flames reach (a ball: from its middle)
  float width = 12;              // metres from the axis to the flames' edge at the source (a ball: the core's radius)
  bool ball = false;
  unsigned seed = 1;
  float speed = 1;               // how fast it burns
  float brightness = 1;
  float colour[3] = {0, 0, 0};   // black: the red to yellow of fire
};

// Sparks spat out of broken places on an object, in short bursts that come and go irregularly. As in space they fly straight on,
// never slow down or fall, and fade as they cool. All of it follows from the scene's clock.
struct SceneSparks {
  struct Source {
    Vec3 position, direction;    // in the axes of `on`
    float reach = 40;            // metres the fastest spark flies
  };
  std::string on;                // object id
  std::vector<Source> sources;
  int count = 40;                // in one burst
  float spread = 16;             // degrees to each side of the direction
  float every = 3;               // seconds between a source's bursts, about
  unsigned seed = 1;
  float brightness = 1;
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

// Letters over the finished picture: no light, bloom or tone mapping changes their colour.
struct SceneText {
  std::string font;              // file name in Enhancements/Fonts
  float colour[3] = {1, 1, 1};   // as shown on the screen (sRGB)
  std::vector<SceneTextLine> lines;
  // solid letters: their sides run back towards a point of the picture and fade out there; scale is then about that point
  float depth = 0;               // how far back, in distances from the eye at scale 1 (0: flat; can be animated)
  float side[3] = {0, 0, 0};     // the sides' colour (sRGB)
  float vanish[2] = {0, 0.5f};   // the point: from the picture's middle, from its top
};

struct SceneObject {
  std::string id;
  enum class Kind { Model, Planet, Flare, Beam, Burst, Ray, Fire, Sparks, Fireball, Backdrop, Text } kind = Kind::Model;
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
  SceneBeam beam;
  SceneBurst burst;
  SceneRay ray;
  SceneFireball fireball;
  SceneFire fire;
  SceneSparks sparks;
  SceneBackdrop backdrop;
  SceneText text;
  float opacity = 1;             // of models, planets (behind thinning mist), backdrops and texts
  bool shadows = true;           // models: casts shadows (where a light has them)
  struct Ripple { float size = 0, length = 90, period = 1.6f; } ripple;  // models: waves running in over its picture (metres, seconds)
  // models: beamed out from `start` on (seconds), as in the transporter room; height: a standing person's, metres; heart: where the last glitter is, in its axes
  struct Transport { float start = -1, duration = 4.5f, linger = 1, height = 1.8f, seed = 0; Vec3 heart; } transport;
};

struct SceneLight {
  std::string id;
  enum class Type { Directional, Point, Ambient } type = Type::Directional;
  Vec3 direction{-0.4f, -0.3f, -1.0f};  // the way the light travels
  Vec3 position;
  std::string on;                // point: an object id; the position is in its axes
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
  float frame = 0;               // >0: the shape (width / height) the scene is composed for; narrower pictures show more above and below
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
  float star_size = 1;           // how wide a star is drawn, against the usual
  bool star_soft = false;        // the drifting ones small and soft, few of them bright, as on film
  // stars that drift past as the ship travels: a box of them this many metres deep around the camera
  int drift_count = 0;
  float drift_depth = 20000;
  float drift_distant = 0;       // the part of them (0..1) too far off to pass by: they only turn with the camera
  float distant_speed = 0;       // ... or pass by at this part of the ship's speed, for the slow drift of a far background
  Vec3 star_travel;              // how far the ship has flown through them (metres, usually animated)
  Quat star_turn;                // how they are turned (to carry the same sky across a jump of the camera); star_travel is in their frame
  float shutter = 1.0f / 30;     // seconds the shutter stays open: the drifting stars' streaks
  float drift_per_warp = 0;      // metres a second through the drifting stars for each warp factor of the game's own ship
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

// A camera shot. Shots follow one another; each may dissolve in over the one before it, which goes on meanwhile.
struct SceneShot {
  std::string id;
  double from = 0;               // seconds
  double dissolve = 0;           // seconds from `from` until only this shot shows (0: a cut)
  bool film = false;             // shows the original film's own pictures of these moments
};

struct SceneAudio {
  enum class Source { None, Film, File } source = Source::Film;  // Film: the replaced FVF's own sound
  std::string file;              // (File) relative to Enhancements/Cinematics
  float volume = 1;
  double offset = 0;             // seconds into the sound at t = 0
};

// A stretch of the scene in which the original film's own picture shows, in seconds.
struct FilmPassage {
  double from = 0, to = 0;
};
constexpr double kFilmFrame = 0.066666;  // seconds a picture of the original films stands (66666 microseconds in every one)

struct CinematicScene {
  std::string path, name;
  std::vector<std::string> replaces;  // original films ("warpout1.fvf"), lower case
  std::vector<std::string> stars_behind;  // pictures of the viewer that keep what they show, with this scene as their sky
  double duration = 0;
  std::string aspect = "fill";   // "fill" (whole window), "4:3", "16:9", "2.39:1"
  std::vector<SceneObject> objects;
  std::vector<SceneLight> lights;
  SceneCamera camera;
  SceneEnvironment environment;
  std::vector<Track> tracks;
  std::vector<SceneEvent> events;  // sorted by time
  SceneAudio audio;
  std::vector<FilmPassage> film;  // in order; the scene is drawn between them

  std::vector<SceneShot> shots;   // by time (empty: the scene is one shot)

  int find_shot(const std::string& id) const;
  int shot_at(double t) const;               // the shot that has begun last (-1: the scene has none)
  bool shows_film() const;                   // in one shot or more
  // The original film's picture (from 0) for time t of this shot (-1: the one shot_at() gives). Never one of the shot before
  // or after, whichever way the times round, so that none of their pictures flashes up at a cut.
  int film_picture(double t, int shot, double seconds_per_picture) const;
  float shot_share(int shot, double t) const;  // how much of it shows over the shot before it (0..1)

  // Whether the original film's picture shows at this time instead of the scene.
  bool shows_film(double t) const;
  // The largest value a track gives an object's scale (its own scale if none does).
  float largest_scale(const SceneObject& o) const;
  int find_object(const std::string& id) const;
  int find_light(const std::string& id) const;
};

// How far the game's own ship has flown through the viewer's stars. Its speed follows the ship's smoothly: a new
// speed is reached in about two seconds, without a jump at either end.
struct StarTravel {
  double distance = 0;  // warp factor x seconds
  float speed = 0;      // the warp factor shown now
  float rate = 0;       // how fast that changes, a second
  void step(float warp, double seconds);
};

// The time whose picture the shutter opened on for time t: at most `shutter` before it, and never on the other
// side of a "cut" event (a new shot) or of a passage of the original film.
// `shutter`: seconds, where a track changes it (below 0: the scene's own).
// shot: as in evaluate(); no streak reaches back over its start either.
double shutter_open(const CinematicScene& scene, double t, double shutter = -1, int shot = -1);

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
  // the place of a point given in an object's own axes ("": in the scene's)
  Vec3 place(const std::string& object, const Vec3& offset) const;
};

bool read_cinematic(const std::string& path, CinematicScene& out, std::vector<std::string>& warnings, std::string& error);
bool parse_cinematic(const Json& j, CinematicScene& out, std::vector<std::string>& warnings, std::string& error);
// shot: whose tracks count (-1: the one shot_at() gives). In a dissolve the shot before is asked for by its number.
void evaluate(const CinematicScene& scene, double t, SceneState& out, int shot = -1);
// The vertical field of view (degrees) for a picture of this shape: opened up when it is narrower than camera.frame.
float framed_fov(const SceneState& st, float aspect);
// Events with from < t <= to (playback calls this each frame with the last and current time).
void events_between(const CinematicScene& scene, double from, double to, std::vector<const SceneEvent*>& out);
// The ease curve: u in 0..1 -> 0..1.
float ease(Ease e, float u);

// Enhancements/Cinematics: which scene replaces which film.
struct CinematicLibrary {
  std::map<std::string, std::string> by_film;  // "warpout1.fvf" -> scene path
  std::set<std::string> sky_only;              // those whose scene is only the sky behind the original picture
  std::vector<std::string> messages;
  void scan(const std::string& enhancements_root);
  std::string for_film(const std::string& film) const;
  bool only_sky(const std::string& picture) const;
};

}  // namespace afu::enhance
