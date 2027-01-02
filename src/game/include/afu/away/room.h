// The away-team screen ("room") in the native engine: walk regions, sprite actors and drawing.
// Behaviour follows the original (objects/regions.cpp, newobj/screen.cpp, lib/sprite.cpp); original
// addresses are given at each function.
#pragma once
#include "afu/sprite/layers.h"
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "afu/sprite/player.h"
#include "afu/sprite/render.h"

namespace afu::away {

// ---------------------------------------------------------------- walk regions (stWWWSSS.scr)
// The file: i16 count, then per region an i32 id and an i32 offset of its polygon. A polygon starts
// with 4 bytes (byte 0: the region's initial state, byte 3: vertex count), then vertices of three i16:
// x, y and the size (in 1/256) a character has standing at that vertex.
// After the vertices: a count byte, then (neighbour region id: signed byte, shared edge: vertex index)
// pairs. The polygon header's byte 1 is the path finder's "visited" mark.
struct Vertex { int x = 0, y = 0, size = 0; };
struct Region {
  std::int32_t id = 0;
  std::uint8_t state = 0;  // 1: walkable (scripts can change it)
  std::vector<Vertex> polygon;
  struct Link { std::int8_t region; std::uint8_t edge; };
  std::vector<Link> links;
  std::uint8_t visited = 0;
};
std::optional<std::vector<Region>> parse_regions(std::span<const std::uint8_t> file);

// 0x3f3e4: is (x, y) inside the polygon (even-odd rule, the original's integer arithmetic)?
bool contains(const Region& r, int x, int y);
// 0x3f511: the region at (x, y). mode 0: walkable regions only; 1: walkable first, else one in state
// 0; 2: like 1, then searches outwards up to 10 pixels. nullptr if none.
const Region* region_at(const std::vector<Region>& regions, int x, int y, int mode);
// 0x3f888: the size at (x, y) on the plane through the polygon's vertices (x, y, size).
int plane_size(const Region& r, int x, int y);
// 0x3fa61: size (1/256) for a character standing at (x, y): from the region found with `mode`,
// limited to 2..300, 256 above 300; 256 when the screen has no regions; nullopt when no region is found.
std::optional<int> size_at(const std::vector<Region>& regions, int x, int y, int mode, std::int32_t* region_id = nullptr);

// ---------------------------------------------------------------- sprite actors
// Sprite files loaded once and shared; data pointers (see afu/sprite/player.h) are file << 24 | offset.
class SpriteBank : public sprite::PictureSource {
 public:
  explicit SpriteBank(std::vector<std::filesystem::path> folders) : folders_(std::move(folders)) {}
  // The files from `loader` (a name, any case) instead of folders.
  using Loader = std::function<std::optional<std::vector<std::uint8_t>>(const std::string&)>;
  explicit SpriteBank(Loader loader) : loader_(std::move(loader)) {}
  // Loads `name` (e.g. "RIKER.SPR", any case); returns its file number or -1.
  int load(const std::string& name);
  std::span<const std::uint8_t> file(int n) const { return files_[std::size_t(n)]; }
  std::uint8_t data8(std::uint32_t p) const;
  // The file a data pointer is in ("?" if none): for the log.
  std::string name_of(std::uint32_t p) const {
    const std::size_t n = p >> 24;
    return n < names_.size() ? names_[n] : std::string("?");
  }
  std::uint32_t data32(std::uint32_t p) const;
  const sprite::Picture* picture(std::uint32_t data) override;
  std::uint8_t byte(std::uint32_t p) override { return data8(p); }

 private:
  std::vector<std::filesystem::path> folders_;
  Loader loader_;
  std::vector<std::vector<std::uint8_t>> files_;
  std::vector<std::string> names_;
  std::vector<std::pair<std::uint32_t, std::unique_ptr<sprite::Picture>>> pictures_;
};

// A walk path (the original's 0x20-byte structure at sprite +0xb0): the current position and the
// points (0x10 bytes each in the original: x, y, direction code at +8, region at +0xc, size at +0xe).
struct PathPoint { int x = 0, y = 0; std::int16_t direction = 0, region = 0, size = 0; };
struct Path {
  std::int16_t x = 0, y = 0, w = 0, h = 0;  // position (picture corner) and size on screen
  int index = 0;                           // the point being walked to
  std::vector<PathPoint> points;
  int mode = 0;                            // walk animations are mode * 12 + direction
  bool notify = true;                      // 0x3c405's callback: 0xa9237 (arrival) runs when the walk reaches
                                           // its end; never when the path is deleted first (0x24d94)
};

struct Actor {
  std::vector<std::uint8_t> s = std::vector<std::uint8_t>(sprite::spr::kSize);  // the sprite structure
  std::int32_t depth = 0;    // window +0x10: drawn from high to low (-y for things on the floor)
  std::int32_t object = -1;  // the game object it shows (-1 none)
  std::optional<Path> path;  // walking
  std::int32_t last_region = -1;  // sprite +0xac: region of the last path point passed
  int width = 0;             // object +0x3e: width on screen (kept by the sprite, used to walk around it)
  int height = 0;            // object +0x40: height on screen (kept by the sprite)
  int obj_x = -1, obj_y = -1;  // object +0x10/+0x14: where the object stands (kept by the sprite)
  bool crew = false;         // in the away team (others walk around it)
  // 0x24492 -> 0x24f2f: a new animation puts the owner object where the sprite stands (the corner, the
  // hotspot having just been taken off); the script host passes it on to the object
  bool anim_started = false;
  bool stepped = false;      // 0x2678a moved it a step along its path (the owner forgets its region)
  int anim_x = 0, anim_y = 0;
  bool arrived = false;      // a walk with the arrival callback reached its end since the team was last
                             // looked at (a walk can start and end while a script runs: not to be missed)
  // 0x24ab5: a picture of its own (w x h, 0x0d blank) shown in the sprite's box instead (the
  // transporter dissolve); empty: the sprite's own picture
  std::vector<std::uint8_t> custom;
  int custom_w = 0, custom_h = 0;
  // Keep the game's sparkle animation ticking as the timing source, even when invisible.
  bool timing_only = false;
  struct Transport {
    int start;
    bool out;
    bool has_sound = false;
    int reference_height = 0;
    bool swapped_sound = false;  // leaving with beamin.rac, arriving with beamout.rac
    sprite::ScaledPicture::Beam sample(int now, int seed) const {
      // Match beamout.rac and beamin.rac, leaving one second of residual
      // glitter and a short margin before the script releases the sprite.
      // Without audio only TEFFECT and the seven dissolve steps run.
      const float seconds = float(now-start)/291.f;
      const float duration = has_sound ? (out != swapped_sound ? 4.50f : 4.87f) : 2.55f;
      const float linger = has_sound ? 1.f : .65f;
      auto beam = sprite::ScaledPicture::Beam::at(seconds, out, duration, linger);
      beam.seed = float(seed);
      beam.reference_height = reference_height;
      return beam;
    }
  };
  std::optional<Transport> transport;
  // 0x1ae45 / 0x1b787: BSON is on unless STAT or MASK clears it; non-BSON sprites (e.g. vwlabwrl.spr,
  // vwlabfin.spr, vwstarba.spr, viewpin1/2.spr) keep earlier frames on screen under delta COMP frames.
  bool bson = true;
  std::vector<std::uint8_t> retained;
  std::uint32_t retained_first = 0, retained_last = 0;
  int retained_x = 0, retained_y = 0, retained_w = 0, retained_h = 0;
};

// 0x23ce6: a new actor for sprite file `file` (its script prepared, nothing shown yet).
Actor make_actor(SpriteBank& bank, int file, std::int32_t clock);
// 0x2421e: puts the actor's anchor at (x, y) (320, 240 if either is below 1).
void move_to(Actor& a, int x, int y);
// 0x24749: size in 1/256 (outside 1..255: unscaled).
void set_size(Actor& a, int size);
// 0x24492: starts animation `index` of the sprite's LIST (ignored if missing or already running).
void start_animation(SpriteBank& bank, Actor& a, int index);
// 0x24090: hides the actor.
void hide(Actor& a);

// ---------------------------------------------------------------- walking (objects/awaycurs.cpp)
// 0x3c31c: direction code (0, 2, 3, 4, 6, 8, 9, 10 for the eight compass directions) from a to b.
int direction(int x1, int y1, int x2, int y2);
struct Room;
// 0x3f0fd: the path for actor `a` from (sx, sy) to (dx, dy) across the walk regions, walking round
// other away team members. Returns the points (the first is the start); empty if there is no source
// region. `who` is the object id (ids below 0x10 are the crew).
std::vector<PathPoint> find_path(Room& room, const Actor& a, int who, int sx, int sy, int dx, int dy);
// 0x3c405 + 0x24b72: sends the actor walking to (x, y). false if there is nowhere to go.
bool walk_to(Room& room, SpriteBank& bank, Actor& a, int who, int x, int y, bool notify = true);
// 0x24b72(sprite, count, points, 0): a path given as count records of 0x10 bytes (i32 x, i32 y, i16
// direction, i16 region, i16 -, i16 size); the first point becomes where the sprite is
void set_path(SpriteBank& bank, Actor& a, std::span<const std::uint8_t> points, int count);

// ---------------------------------------------------------------- the screen
// Sounds the sprite programs play (SNDF, DIGI, PLAY, SILE, SNDW; lib/sounds.cpp 0x22708 and
// relatives). Handles are nonzero; the front end mixes and plays them.
class SoundPlayer {
 public:
  virtual ~SoundPlayer() = default;
  virtual std::uint32_t play_file(const std::string& name, int channel, int volume) = 0;  // 0x22708: loads and starts
  virtual std::uint32_t from_data(std::vector<std::uint8_t> adpcm, const std::string& name) = 0;  // 0x239d8 (not started)
  virtual void free(std::uint32_t h) = 0;
  virtual std::string name(std::uint32_t h) = 0;
  virtual void rewind(std::uint32_t h) = 0;
  virtual void play(std::uint32_t h, int volume) = 0;
  virtual bool playing(std::uint32_t h) = 0;
};

struct Room {
  std::vector<std::uint8_t> background;  // 640x480 palette indices
  std::vector<Region> regions;
  std::vector<Actor> actors;
  std::int32_t clock = 0;  // game clock (ticks)
  std::uint32_t rand_state = 1;
  SoundPlayer* sounds = nullptr;  // none: the sprites are silent
  // A window drawn by code (the phaser beam, 0x41d43): drawn at `overlay_depth` among the actors
  std::function<void(sprite::Canvas&)> overlay;
  std::int32_t overlay_depth = 0;
  // Text drawn straight into the screen buffer (0xb0644: a console's "^n" text): it lies over the
  // sprites until a sprite under it is drawn again (its window redrawn), which paints its own box.
  // 640x480, -1 where nothing is drawn; empty: none.
  std::vector<std::int16_t> screen_text;
  bool hurry = false;          // a shift key is held (the front end sets it; 0x2678a)
  int hurry_ticks = 0;         // 0x20fa00
  // RGBP (0x14874(data, 0x100, 0, 0)): a sprite sets the whole palette from its data (256 x 3 bytes)
  std::function<void(std::uint32_t data)> on_palette;
  // The object a sprite shows (sprite +0xa4, set by 0x62b9c when the object is set up): the sprite
  // program writes into it (FRAM -> 0x24f2f: where it stands and its size; OBJS: its state; SETI:
  // +0xc). Empty: no such object.
  std::function<std::span<std::uint8_t>(std::int32_t id)> owner;

  // SpriteDestroy (0x240f2): a sprite that goes unloads its sound (+0xa0), so a sound it was playing
  // (a loop such as the neuroscans' hum) stops with it. The actor is left hidden, with no owner.
  void destroy_sprite(Actor& a) {
    std::uint32_t h;
    std::memcpy(&h, &a.s[sprite::spr::kSound], 4);
    if (h != 0 && sounds) sounds->free(h);
    h = 0;
    std::memcpy(&a.s[sprite::spr::kSound], &h, 4);
    a.s[sprite::spr::kFlags] &= 0xfe;
    a.object = -1;
  }

  // A screen change (0xa139a): the new screen's picture, walk regions and sprites (and no window drawn
  // by code) come from `next`; everything else - the clock, the random state, the sounds and whatever
  // the session hung on the room - stays. (Named here so that nothing new is lost by being forgotten.)
  void take_screen(Room&& next) {
    for (Actor& a : actors) destroy_sprite(a);  // the old screen's sprites go, and their sounds with them
    background = std::move(next.background);
    regions = std::move(next.regions);
    actors = std::move(next.actors);
    overlay = nullptr;
    overlay_depth = 0;
    screen_text.clear();  // (the whole screen is drawn again)
  }
};

// 0x2678a (animation part): runs every actor's script that is due.
void update(Room& room, SpriteBank& bank);
// Runs an animation to its end at once, silently (a picture shown again in the state it was left in).
void settle(Room& room, SpriteBank& bank, Actor& a);
// Background, then actors from the highest depth to the lowest (the original's window order).
// One sprite as its window shows it: its kept picture (the first picture of a many-picture set with the later
// ones drawn over it, 0x2678a's retained frames) when it has one, else its current picture.
void draw_actor(sprite::Canvas& canvas, Actor& a, SpriteBank& bank);
void draw(Room& room, SpriteBank& bank, sprite::Canvas& canvas, sprite::Layers* layers = nullptr);

}  // namespace afu::away
