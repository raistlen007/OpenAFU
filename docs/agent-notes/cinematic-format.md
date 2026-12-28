# Real-time cinematic scenes: file format (2026-12-19)

A scene is one JSON file in `Enhancements/Cinematics/`. It replaces an original film by name. The
file `warpout1.json` replaces `WARPOUT1.FVF` unless `"replaces"` says otherwise. The game's own logic
still decides which film plays, when it counts as seen and how long the game clock moves on.

The parser and timeline are in `src/enhance/cinematic.*`. Open a scene in `openafu-modelview` to play,
pause and scrub it. `openafu-cutscenes [film]` (by Scavanger, `src/platform/cutscene_view.cpp`) lists every new film and plays
it with the original's sound, with the original film instead (Tab) or beside it (V) at the same moment. It reads the scenes from
the repository, so F5 shows an edit at once; `--game <folder>` names the game files, `--shot file.png --time t --view new|original|both`
saves a picture, and `--bench --time t --size 3840x2160 [--lines n]` prints the graphics card's time for one picture. Playback inside the game is section 5 of `enhanced-models-architecture.md`.
The five warp sequences (`warpout1.json` to `warpout5.json`) ship with the game.

## Coordinates and units

The same as the models: metres, right-handed, +Y up, +Z forward. A ship placed with rotation
`[0, 0, 0]` flies towards +Z. Times are in seconds from the start. The picture follows time, never
the frame count, so any frame rate gives the same film, and scrubbing gives the same picture.

## Whole file

```jsonc
{
  "format": "openafu-cinematic",
  "version": 1,
  "name": "Warp out 1",
  "replaces": ["warpout1.fvf"],           // films replaced (default: <file name>.fvf)
  "duration": 9.6,                        // seconds (default: the last key or event)
  "aspect": "fill",                       // fill (whole window), 4:3, 16:9, 1.85:1, 2.39:1 (bars around)
  "audio": { "source": "film" },          // film: the replaced FVF's own sound; file: {"file": "x.wav"}; none
  "film": [[316, 471], [652, 742]],       // passages that stay the original film (left out: none; below)
  "environment": {
    "starfield": { "count": 6000, "seed": 7, "brightness": 1.0,    // or false
                   "drift": 0, "depth": 20000, "shutter": 0.0333 },          // stars that pass by (below)
    "background": [0, 0, 0],
    "ambient": [0.02, 0.025, 0.035],      // linear sky light
    "exposure": 1.0,
    "bloom": 1.0,
    "warp": 0                              // 0..1 star streaks (usually animated)
  },
  "lights": [
    { "id": "sun", "type": "directional", "direction": [-0.5, -0.35, -0.8],
      "colour": [1.0, 0.96, 0.9], "intensity": 4, "shadows": true },
    { "id": "flare", "type": "point", "position": [0, 0, 300], "colour": [0.6, 0.8, 1], "intensity": 0, "range": 800 },
    { "id": "fill", "type": "ambient", "colour": [0.01, 0.01, 0.02], "intensity": 1 }
  ],
  "objects": [
    { "id": "enterprise", "model": "Enterprise-D", "variant": "cinematic",
      "position": [0, 0, 0], "rotation": [0, 0, 0], "scale": 1,
      "animation": "Bussard_Spin", "animation_speed": 1, "animation_loop": true,
      "emission": { "Tractor*": 0 } },
    { "id": "planet", "planet": { "radius": 6371000, "colour": [0.2, 0.26, 0.36], "texture": "",
      "atmosphere": [0.4, 0.6, 1.0], "atmosphere_thickness": 0.015, "spin_period": 0, "night_light": 0.05 },
      "position": [-30000, -42000, -60000] },
    { "id": "burst", "flare": { "colour": [1, 1, 1], "brightness": 0, "size": 0.03,
      "vertical": 0.6, "horizontal": 0.2 }, "position": [0, 0, 4000] },
    { "id": "sky", "backdrop": { "shader": "galaxy.glsl", "progress": 0, "sun": [0, 0, 1] }, "opacity": 1 },
    { "id": "card", "text": { "font": "tng-title.json", "colour": [0.139, 0.402, 0.922], "lines": [
        { "text": "PATRICK STEWART", "style": "name", "size": 0.067, "x": 0, "y": 0.454 },
        { "glyph": "star", "size": 0.163, "x": -0.244, "y": 0.449 } ] }, "opacity": 1 }
  ],
  "camera": { "position": [700, 120, 900], "look_at": "enterprise", "target": [0, 0, 0],
              "fov": 35, "roll": 0, "near": 1, "far": 2000000 },
  "tracks": [ ... ],
  "events": [ ... ]
}
```

- `film`: passages in which the original film's own picture shows, straight from the player's copy of the game, such as the
  bridge scenes of `teaser.json`. Each is `[first, one after the last]` in the film's own pictures (15 a second, counted from
  0; one lasts 0.066666 s), in order. It needs `"audio": {"source": "film"}`. Passage ends are cuts by themselves. The film's
  picture keeps its 4:3 shape, so use `"aspect": "4:3"` for the scene too, or the picture changes shape at each cut. Nothing
  of the scene is drawn during a passage. A film with subtitles from a language pack plays as the original.
- `model`: a ship's `name` or folder in `Enhancements/Models` (or a path to a `.glb`). `variant`:
  `cinematic` (the default) or `tactical`. If the variant is missing, the other one is used.
- `rotation`: yaw (about +Y), pitch (about +X), roll (about +Z) in degrees, applied roll first.
  `orientation`: a quaternion `[x, y, z, w]` instead.
- `emission`: levels per group pattern, multiplying `ship.json`'s (§13 of the asset contract).
- `planet`: a ball drawn exactly at any size, lit by the first directional light. `texture`: an equirectangular PNG or
  JPEG in `Enhancements/Environments` (longitude across, north at the top). `surface`: a shader in `Enhancements/Planets`
  that paints it instead (see "Planet shaders" below). With either, `colour` tints it (1, 1, 1 if left out). With neither, the planet has that one colour.
  - The surface: `size` (texels along a quarter of the way round, 2048; 64 to 4096. 2048 takes about 200 MB of graphics
    memory, four times that at 4096), `seed` (a number: another planet of the same kind), `features` (how many times smaller everything on it is,
    for close views), `close` (`{ "at": [x, y, z], "spread": 20, "size": 4096 }`: the part around the direction `at`, in the planet's own axes and
    `spread` degrees to each side, painted again with finer noise for a close shot; about 130 MB, or a list of up to six, a later one over the ones before it), `relief` (the heights' strength), `detail` (roughness finer than the surface) and `cloud_colour`.
  - The air: `atmosphere` (its colour), `atmosphere_thickness` (part of the radius, 0: none), `atmosphere_density` (how much
    light it scatters, 0.12; the films use 0.004 to 0.02) and `haze` (its glow towards the sun).
  - `night_light`: how bright the night side is. `sun`: the way its sunlight travels, if not the light's own (a moon with the
    phase a shot needs). `spin_period`: seconds a turn. The object's `rotation` or `orientation` turns the planet, `scale` its radius.
    `opacity` (animated) lets the backdrop show through it, as mist does.
  - `lights`: signs and lamps in the ground, `{ "brightness": 1.25, "range": 1.7e-5, "colour": [1, 0.17, 0.01], "hot": [1, 0.36, 0.03] }`. The surface
    shader gives their shapes (see below), sharp from close above. `range`: about twice the width of the finest line, in radii. The colour lies between `colour` and `hot`.
  - `ring`: a hoop of light around it, as wide as a wheel's rim and seen through: `radius` and `width` (in radii), `axis` (in the planet's own axes), `brightness`
    and `bands` (2 to 24 of `{ "at": 0.5, "colour": [r, g, b], "cover": 0.3 }` from one edge, 0, to the other, 1, the way the axis points).
- A model's `opacity` (animated, 1 if left out) lets a cloaked ship fade in: the finished picture with it is laid over the one
  without it, so nothing inside the ship shows through. While it is between 0 and 1 the whole scene is drawn once more for each such model.
- `flare`: a burst of light with spikes that always faces the camera (the flash as a ship goes to
  warp). `size` (the core's radius), `vertical` and `horizontal` (the spikes) are parts of the picture's height.
  `"disc": 1` draws a sun instead: a blinding disc of radius `size` that a planet's edge cuts as it rises, in a soft glare (`brightness`,
  as far as `vertical` and `horizontal`) that lies over everything; animate the brightness with the part of the disc in sight.
  `"beam": 1` draws the burst of the television titles instead: a tall, soft white shaft in a haze of `colour`, with a fan of faint rays.
- `beam`: light from one object to another, such as `"beam": {"from": "warbird", "from_offset": [-8, 48, 120], "to": "scout",
  "style": "tractor", "colour": [0.1, 0.36, 1], "brightness": 1, "width": 9, "spread": 0.8}`. The offsets are in each object's own
  metres; without `from` or `to` they are places in the scene. `width` is in metres, and `spread` widens it along the way.
  `start` and `reach` (0 to 1) are the part of the way that is lit, so a beam can shoot out or stop at something in between.
  Without `"style": "tractor"` it is a weapon's: narrow, even and hot in the middle.
- `burst`: an explosion at `position`, such as `"burst": {"start": 6.5, "radius": 21, "life": 4.6, "puffs": 120, "sparks": 900,
  "seed": 21, "brightness": 1, "drift": [0, 0, 5]}`. It begins at `start` seconds and is always the same for one `seed`.
  `colour` (linear) gives gas and sparks that colour, white where they are hottest. Without it they glow like fire.
- `fire`: flames that burn as long as the scene runs, such as `"fire": {"on": "station", "direction": [0, 1, 0], "length": 90, "width": 30,
  "seed": 3, "speed": 0.6, "brightness": 1}`. With `on` (an object) `position` and `direction` are in that object's own axes, so the
  fire rides and turns with it. `length` is how far the flames reach and `width` the radius of their foot, in metres. `"ball": 1`
  burns outwards on all sides of a core of radius `width`, as far as `length`. `speed`: below 1 for large fires. `colour` as in `burst`. Fires throw no light:
  put a point light with the same `on` beside them and let its `intensity` flicker.
  Keep the foot inside an opening: a flame that starts behind plating shows through wherever it is wider than the hull around it.
- `sparks`: short, irregular bursts out of broken places, such as `"sparks": {"on": "station", "sources": [[x, y, z, dx, dy, dz, reach], ...],
  "count": 120, "spread": 15, "every": 1.9, "seed": 4, "brightness": 2.4}`. Each source is a place and a direction in the axes of `on`, and
  the metres its fastest spark flies. `spread` is in degrees to each side, and `every` the seconds between a source's bursts, about. Sparks fly
  straight on and fade as they cool. Whatever stands in front hides them, but nothing stops them: put sources on torn edges and
  in open ends, and check that no plating stands within `reach` in their cone.
- `backdrop`: a sky painted by a shader from `Enhancements/Backdrops`. It covers the stars behind it and
  stands behind everything else. See "Backdrop shaders" below.
- `text`: flat letters over the finished picture. Exposure, tone mapping and bloom do not change their
  `colour` (sRGB); `env.fade` and `env.flash` do. In a line, `size` (a capital's height), `x` (the line's middle
  from the picture's middle) and `y` (the baseline from the top) are parts of the picture's height. The object's `position`
  moves the text the same way (right, up), and `scale` enlarges it about the picture's middle.
- `starfield.size`: how wide the stars are drawn against the usual (1). Small, faint and many is nearer the original films.
- `starfield.drift`: this many stars in a box `depth` metres across around the camera. They wrap
  round, so they never run out, and `env.star_travel` says how far the ship has flown through them:
  keep the ship near the origin and move the stars. Each is drawn as a streak over the time the
  `shutter` (seconds) is open, from the camera's and the stars' real movement.
  `distant` (0 to 1, 0 if left out) is the part of them that is too far off to pass by: they only turn with the camera.
  `per_warp` (metres a second for each warp factor, viewer scenes only) moves them straight ahead at the ship's own speed instead:
  the game eases into a new speed over about two seconds. `openafu-modelview --warp "0:5,10:9"` tries warp 5, then 9 from 10 s on.
- `lights`: a point light's `on` names an object, and its `position` is then in that object's own axes.
- `camera.look_at`: aims at an object, and `target` is then an offset from it. Without `look_at`,
  `target` is a point. `follow`: the camera rides with an object, and `position` and `target` are in
  its frame (chase and bridge shots). `focal_length` (millimetres on a 36 × 24 mm frame) can replace
  `fov` (vertical degrees). `frame`: the picture's shape (width / height) the scene is composed for. In a narrower window
  the angle opens so that its full width stays in view; a wider one shows more at the sides. `orientation` (or `rotation`) turns the camera like an object instead of aiming it: it
  looks along its own +Z with +Y up, and `target`, `look_at` and `roll` are ignored. Use it where a shot passes straight up or down.

## Pictures on the bridge's viewscreen

`"replaces"` can also name a picture of the main viewer, such as `"vwscout.spr"`. The scene is then drawn live inside the
viewer's frame, also while someone speaks, and starts over at the end of its `duration`: make the last key equal the first.
If its models are not there, the original picture shows.

`"stars_behind": ["vwwonk.spr"]` lists viewer pictures without a scene of their own. The original picture stays, and this scene is
drawn in place of its painted stars: whatever is lit and larger than a star counts as the ship, station or glow and is kept.
A scene that `replaces` a picture wins over `stars_behind`. `viewscreen-stars.json` is open space, `viewscreen-warp.json` travel at warp.

## Tracks

A track animates one property with keys. Each key is `[time, value]` or `[time, value, "ease"]`. The
object form `{"t": 1.5, "v": [..], "ease": "in_out"}` works too. Keys must be in time order. Before the
first key the property keeps the first key's value, and after the last key the last value.

```jsonc
"tracks": [
  { "target": "enterprise.position", "keys": [ [0, [0, 0, -400]], [12, [0, 0, 1400], "in_out"] ] },
  { "target": "camera.position", "ease": "spline",
    "keys": [ [0, [700, 120, 900]], [4, [650, 30, 600]], [8, [-600, 60, 1300]], [12, [-500, 90, 2300]] ] },
  { "target": "camera.fov", "keys": [ [0, 35], [6, 28, "in_out"] ] },
  { "target": "camera.look_at", "keys": [ [0, "enterprise"], [7.5, "planet"] ] },
  { "target": "enterprise.emission.Nacelle_*", "keys": [ [0, 0.2], [3, 1.0, "out"], [11, 4.0, "in"] ] },
  { "target": "sun.intensity", "keys": [ [0, 4], [10, 4], [12, 6] ] },
  { "target": "env.warp", "keys": [ [0, 0], [10.5, 0], [12, 1, "in"] ] },
  { "target": "env.flash", "keys": [ [11.7, 0], [11.85, 1, "out"], [12, 0] ] }
]
```

The ease on a key shapes the movement that **ends** at that key. The track's `"ease"` is the default
for its keys.

| Ease | Movement |
|---|---|
| `linear` | even |
| `step` | holds the earlier value, jumps at the key |
| `smooth` | gentle start and stop (smoothstep) |
| `in` / `out` / `in_out` | cubic: accelerate / decelerate / both |
| `spline` | Catmull-Rom through the neighbouring keys, by time (smooth camera paths that pass through every key, with an even speed when the keys are not evenly spaced) |

Two keys at the same time are a jump: splines do not reach across it (add a `cut` event for the stars).

Rotation tracks (`rotation` as degrees, `orientation` as quaternions) turn along the shortest arc
(spherical interpolation) with the key's ease. `spline` passes through the keys without slowing down.

| Target | Properties |
|---|---|
| `<object>` | `position` (3), `rotation` (3) / `orientation` (4), `scale` (1 or 3), `visible` (0/1), `animation` (text), `animation_time`, `animation_speed`, `emission.<group pattern>`, `brightness` (flares, beams, bursts, fires), `colour` (3) (flares, beams, texts), `start`, `reach`, `width` (beams), `opacity` (models, backdrops, texts), `progress`, `sun` (3) (backdrops) |
| `camera` | `position`, `target` (3), `orientation` (4), `fov`, `focal_length`, `roll`, `look_at`, `follow` (text) |
| `<light id>` | `intensity`, `colour` (3), `direction` (3), `position` (3), `range` |
| `env` | `exposure`, `bloom`, `warp`, `fade` (0..1 to black), `flash` (0..1 to white), `star_brightness`, `star_distant`, `shutter`, `star_travel` (3), `background` (3), `ambient` (3) |

## Backdrop shaders

`Enhancements/Backdrops/<name>.glsl` defines `vec3 backdrop(vec2 p, vec3 dir)`, the linear colour of one point:
`p` in halves of the picture's height from its middle (y up), `dir` the way the camera looks there. The engine
puts `kBackdropHead` (`model_renderer.cpp`) in front: the uniforms `u_size`, `u_progress`, `u_eye`, `u_view` (the camera's
right, up and forward), `u_zoom` and `u_sun`, and the functions `n3`, `fbm`, `ridge` (noise), `stars` and `sph` (ray and
sphere). A shader can lower the global `cover` from 1 where the engine's stars should show through. If a shader does not compile, the log says why and the original film plays.

At 4K a backdrop runs for 8 million points a picture, so what is slow and has no fine edges belongs in a layer, painted with
fewer pixels: `vec4 wide(vec2 p, vec3 dir)` (at most 540 rows, for gas and light) and `vec4 soft(vec2 p, vec3 dir)` (at most 1080,
for finer things). A shader may have either, both or none. `backdrop` reads them at its own point with `wide_layer()` and
`soft_layer()` and adds stars and sharp edges. In a layer `u_size` is the layer's size and `u_whole` the picture's; values below 0 become 0.
In a film the layers get coarser, down to 60% of these rows, when the card needs more than 15.5 ms for a picture five times running.
The log's last line about the film says so. `openafu-modelview scene.json --enh Enhancements --bench --times 5,8 --size 3840x2160`
prints the card's time for each part of the picture, and `--layers 0.6` shows the coarser layers.

## Planet shaders

`Enhancements/Planets/<name>.glsl` defines `void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud)` for
the point in direction `n` from the planet's middle: the linear `colour` of the ground, the `height` in planet radii (0.005 is
already rugged) and the `cloud` cover (0 to 1; for a planet with `lights` it is `lamp(d)`, `d` the distance to the nearest light's edge in radii, below 0 inside it). It runs once, when the scene loads, into cube maps, so it may use a lot of noise. The
engine puts `kSurfaceHead` (`model_renderer.cpp`) in front: `u_seed` (add it to `n` before any noise) and the functions `h1`, `h3`,
`n3`, `fbm` and `ridge` (these add octaves by themselves in a scene's `close` part). `u_texel` is a texel's size in radii: leave out what is finer. `n` is longer than 1 when the scene asks for smaller `features`. Light, shadows, clouds' shadows and air are the engine's. There are
`allanor`, `moon`, `morassia`, `horst-iii`, `shonoisho`, `cymkoe`, `unity-device` and `planet` (grey rock to tint, for any other world).

## Lettering

`Enhancements/Fonts/<name>.json` (`"format": "openafu-lettering"`) holds outlines, not a font file. Each of `glyphs` has a `path`
(M, L, C and Z, in 1/1000 of a capital's height, baseline at 0, y down, holes by the even-odd rule), `right` (where
its ink ends), `advance` and `bearing` (added in front, except at a line's start). `styles` set the `space` between words and the
`tracking`. `kerning` is by pair, or by a pair with a space between (`". A"`). A glyph can have a longer name, such as
`star` or `trek` (the logo's words), and be used with `"glyph"`. `tng-title.json` was drawn by hand for OpenAFU.

## Events

```jsonc
"events": [
  { "t": 0.0, "type": "sound", "file": "warpout.wav", "volume": 1.0 },
  { "t": 11.7, "type": "marker", "name": "warp flash" }
]
```

Events fire once when playback passes their time, and again after a rewind. The viewer lists them
as they fire and marks them on the timeline. `marker` is for authors. `cut` marks a new camera shot:
the drifting stars' streaks do not reach across it. `dissolve` (with `duration`, 1 second) lets the last picture
before it stand still and fade over the new shot. `sound` and `music` are **(reserved)**: they do
not play yet. The game plays only the replaced film's own sound.

## Errors

The parser refuses a scene with a track on an unknown object, light or property, keys out of order,
a key with the wrong number of values, two objects with the same id, or no length. It gives the line
and column for JSON errors. A refused scene is logged, and the game plays the original film instead.
Unknown ease names, aspects and light types give warnings, and the scene still plays.

## The arrival at Allanor (`admarriv.json`)

By Scavanger, except the moon and the stars. The camera flies past in a straight line at an even speed and turns after the ship.
Its turn was measured from the original's stars, its way from the edges of planet and moon. The scene keeps the camera at the
origin: `sky.progress` moves the eye past the planet in `Backdrops/allanor.glsl`, in radii of the planet, and the ship's track is
relative to the camera. The ship was fitted by its extents, with place and attitude as smooth curves.
`Planets/allanor.glsl` is the same planet for `chodesc.json` and `viewscreen-allanor.json`.
