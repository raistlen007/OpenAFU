# Real-time cinematic scenes: file format (2026-12-19)

A scene is one JSON file in `Enhancements/Cinematics/`. It replaces an original film by name. The
file `warpout1.json` replaces `WARPOUT1.FVF` unless `"replaces"` says otherwise. The game's own logic
still decides which film plays, when it counts as seen and how long the game clock moves on.

The parser and timeline are in `src/enhance/cinematic.*`. Open a scene in `openafu-modelview` to play,
pause and scrub it. Playback inside the game is section 5 of `enhanced-models-architecture.md`.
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

- `model`: a ship's `name` or folder in `Enhancements/Models` (or a path to a `.glb`). `variant`:
  `cinematic` (the default) or `tactical`. If the variant is missing, the other one is used.
- `rotation`: yaw (about +Y), pitch (about +X), roll (about +Z) in degrees, applied roll first.
  `orientation`: a quaternion `[x, y, z, w]` instead.
- `emission`: levels per group pattern, multiplying `ship.json`'s (§13 of the asset contract).
- `planet.texture`: an equirectangular PNG or JPEG in `Enhancements/Environments` (longitude
  across, north at the top). Without one, `colour` is used.
- `flare`: a burst of light with spikes that always faces the camera (the flash as a ship goes to
  warp). `size` (the core's radius), `vertical` and `horizontal` (the spikes) are parts of the picture's height.
  `"beam": 1` draws the burst of the television titles instead: a tall, soft white shaft in a haze of `colour`, with a fan of faint rays.
- `backdrop`: a sky painted by a shader from `Enhancements/Backdrops`. It covers the stars behind it and
  stands behind everything else. See "Backdrop shaders" below.
- `text`: flat letters over the finished picture. Exposure, tone mapping and bloom do not change their
  `colour` (sRGB); `env.fade` and `env.flash` do. In a line, `size` (a capital's height), `x` (the line's middle
  from the picture's middle) and `y` (the baseline from the top) are parts of the picture's height. The object's `position`
  moves the text the same way (right, up), and `scale` enlarges it about the picture's middle.
- `starfield.drift`: this many stars in a box `depth` metres across around the camera. They wrap
  round, so they never run out, and `env.star_travel` says how far the ship has flown through them:
  keep the ship near the origin and move the stars. Each is drawn as a streak over the time the
  `shutter` (seconds) is open, from the camera's and the stars' real movement.
- `camera.look_at`: aims at an object, and `target` is then an offset from it. Without `look_at`,
  `target` is a point. `follow`: the camera rides with an object, and `position` and `target` are in
  its frame (chase and bridge shots). `focal_length` (millimetres on a 36 × 24 mm frame) can replace
  `fov` (vertical degrees). `orientation` (or `rotation`) turns the camera like an object instead of aiming it: it
  looks along its own +Z with +Y up, and `target`, `look_at` and `roll` are ignored. Use it where a shot passes straight up or down.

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
| `<object>` | `position` (3), `rotation` (3) / `orientation` (4), `scale` (1 or 3), `visible` (0/1), `animation` (text), `animation_time`, `animation_speed`, `emission.<group pattern>`, `brightness` (flares), `colour` (3) (flares, texts), `opacity` (backdrops, texts), `progress`, `sun` (3) (backdrops) |
| `camera` | `position`, `target` (3), `orientation` (4), `fov`, `focal_length`, `roll`, `look_at`, `follow` (text) |
| `<light id>` | `intensity`, `colour` (3), `direction` (3), `position` (3), `range` |
| `env` | `exposure`, `bloom`, `warp`, `fade` (0..1 to black), `flash` (0..1 to white), `star_brightness`, `star_travel` (3), `background` (3), `ambient` (3) |

## Backdrop shaders

`Enhancements/Backdrops/<name>.glsl` defines `vec3 backdrop(vec2 p, vec3 dir)`, the linear colour of one point:
`p` in halves of the picture's height from its middle (y up), `dir` the way the camera looks there. The engine
puts `kBackdropHead` (`model_renderer.cpp`) in front: the uniforms `u_size`, `u_progress`, `u_eye`, `u_view` (the camera's
right, up and forward), `u_zoom` and `u_sun`, and the functions `n3`, `fbm`, `ridge` (noise), `stars` and `sph` (ray and
sphere). A shader can lower the global `cover` from 1 where the engine's stars should show through. If a shader does not compile, the log says why and the original film plays.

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
the drifting stars' streaks do not reach across it. `sound` and `music` are **(reserved)**: they do
not play yet. The game plays only the replaced film's own sound.

## Errors

The parser refuses a scene with a track on an unknown object, light or property, keys out of order,
a key with the wrong number of values, two objects with the same id, or no length. It gives the line
and column for JSON errors. A refused scene is logged, and the game plays the original film instead.
Unknown ease names, aspects and light types give warnings, and the scene still plays.
