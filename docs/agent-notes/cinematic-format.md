# Real-time cinematic scenes: file format (2026-12-19)

A scene is one JSON file in `Enhancements/Cinematics/`. It replaces an original film by name. The
file `warpout1.json` replaces `WARPOUT1.FVF` unless `"replaces"` says otherwise. The game's own logic
still decides which film plays, when it counts as seen and how long the game clock moves on.

The parser and timeline are in `src/enhance/cinematic.*`. Open a scene in `openafu-modelview` to play,
pause and scrub it. `openafu-cutscenes [film]` (`src/platform/cutscene_view.cpp`) lists every new film and plays it with the
original's sound, with the original film instead (Tab) or beside it (V) at the same moment. It reads the scenes from the
repository, so F5 shows an edit at once; `--shot file.png --time t --view new|original|both` saves a picture, and `--bench --time t --size 3840x2160 [--lines n]` prints
the graphics card's time for one picture. Playback inside the game is section 5 of `enhanced-models-architecture.md`.
The five warp sequences (`warpout1.json` to `warpout5.json`) and the arrivals at Horst III (`ho3arriv.json`), Shonoisho Epsilon VI (`5tharriv.json`), Allanor (`admarriv.json`), Morassia (`zooarriv.json`) and the Unity Device (`udarriv1.json`, and `udarriv2.json` over its surface) the warning shot at the Garidian warbird (`warnshot.json`) the Enterprise blocking its tractor beam (`tracbloc.json`), the arrival at the starbase (`basarriv.json`), the arrival at the burning station (`labarriv.json`) the space shots of the teaser (`teaser.json`) and most of `finale2` (`finale2.json`) ship with the game.

Cameras that follow an original film are found with `tools/assets/match_camera.py`: `openafu-cutscenes <film> --dump film.rgb`
writes the film's pictures, a few places on the ship are marked by hand in two or so of them, and the script matches the
model's outline in the rest and lays one smooth curve through the shot. Its head says how. The pictures and marks stay out of the repository.
In `ho3arriv` the planet stands still against the ship throughout, 46.8 degrees to each side of a fixed direction, so
`horst3.glsl` leaves out `u_eye` and places the planet by direction only.
In `5tharriv` the camera stands still at the origin and only tilts down (22.7 degrees in all, measured from the clouds, which move
as one with the stars), while the ship flies past it in a straight line at 32 to 40 m a film picture without turning. `match_camera.py`
does not fit such a shot: the ship soon gets too small. Its line, attitude and speed were found from the ship's extents in all pictures at once.
Our model's nacelles stand a little closer together than the film ship's. `gas-giant.glsl` lays its clouds out on a map (`chart`) of that still sky.
In `admarriv` the camera flies past in a straight line at an even speed and turns after the ship. Its turn was measured from the stars, and
its way from the edges of planet and moon (the planet grows from 18.2 to 20.9 degrees to each side). The scene keeps the camera at the origin:
`sky.progress` moves the eye past planet and moon in `allanor.glsl`, in radii of the planet, and the ship's track is relative to the camera.
The ship was fitted by its extents, the ends of its saucer and a few marks, with place and attitude as smooth curves: it gathers speed and is some
12 km away at the end. The film's lamp stands close to the planet, so less than half of it is lit (`DAWN`). The blue light on the ship's stern is a point light whose `position` track rides along with the ship.
In `udarriv1` the camera does not turn (the stars stand still). The ship keeps its attitude and flies in a straight line, 9 m a film picture, which meets
its outline within about a point in all pictures. The clouds grow about one fixed point; `pink-nebula.glsl` holds the measured growth as a polynomial of the
film's picture number, so `sky.progress` must run evenly. That shader mixes display colours, as the film does, and turns them into light at the end (`to_light`,
the ACES curve backwards). The game's list of films (`movie.map`) names the places of all of them.

`udarriv2` has two shots, which dissolve from 9.27 to 10.6 s. Its surface is one square pattern, 17,020 m wide if the ship is as long as our model, that
repeats in both. `unity-device.glsl` paints it as a chart, with the signs where the film has them (in the part of the pattern that the film shows only from
afar, on the left, they are guesses). Points of the surface were followed from picture to picture and solved together with the ship's outline, to about half a
point: in the second shot the ship stands at the origin over level ground 4,034 m below, flies straight ahead at some 190 m a picture and slows down to a stop
at about picture 400; `sky.progress` is its way in patterns, with 2 added so that it stays above zero. In the first shot (`progress` -1) the camera stands
still and only turns, and the ship flies off at 176 m a picture. The film's surface ends nearer there, so the shader lets it curve away faster.

`zooarriv` has two shots, which dissolve from 14.67 to 18.27 s; each has its own backdrop shader, switched by `opacity`. In both the ship keeps its attitude and
flies in a straight line at an even speed (11.0 and 5.1 m a film picture, within about 1.2 and 0.4 points of its outline). In the first the camera stands still, the sun
rises, and the stars sink behind the planet at the same time, against all sense: `env.star_turn` does as the film does. The line between day and night on the planet
(`sunrise.glsl`) fits a lamp that rises by 4.75 degrees in 100 pictures. The turn of its clouds is only roughly known, as they are faint in the film. In the second the camera
turns by 0.75 degrees in 100 pictures, measured from the stars, and the planet by 2.9. `ice-planet.glsl` paints the ground as a chart, with land, sea and ice where the film has them;
what only wide windows show, to the right, is made up. Both shaders mix display colours; their `to_light` starts from sRGB, which matters for the dark tones.

In `warnshot` both ships stand still and the camera stands at the origin and turns by 48 degrees from one to the other, measured from the stars (smoothed by at most 0.06 degrees).
Each ship has one pose for the whole film, fitted to its outline. The phaser starts where the film's two lights meet on the array under the saucer. They run along the middle line of our model's array,
measured from below (an oval, 145 to 164 m from its centre, not a circle), at the angles the film shows; they are longer than the film's and fade out at both ends. The beam's tip and tail were measured along its line: it shoots out from picture 13.2 to 17.5 and runs out from 29.2 to 31.6, with soft ends.
The blue line is the warbird's tractor beam, which holds a Garidian scout (compare `tracbloc`). How far away the scout is cannot be told from this film: 1,200 m from the camera is a guess.
The scout's proportions come from the first pictures of `scoutblo`, where it is near: its outline fits a ship 40 m wide (a guess) with a length and height of about 0.75 and 0.5 of the source model's.
Our model uses 0.78 and 0.65, so that its round nacelles do not look squashed.
The film leaves a dark mark where the beam struck; the scene does not.

`tracbloc` has two shots with a cut at picture 141 (9.4 s). In both the camera's turn comes from the stars. In the first the camera stands at the origin and tilts by 26 degrees, and the
warbird stands still. The Enterprise flies off and banks to port from about picture 55; its track is its outline, fitted in every fifth picture and smoothed. In the second the camera
is inside the warbird, between its head and its starboard engine, and moves by some 60 m. It was fitted to the warbird's outline, which our model does not meet everywhere: the film's engines lie at another angle to its head.
So the warbird turns by 7 degrees between pictures 210 and 250, when the head has left the picture or is about to, to show the engine as the film does.
The Enterprise comes between the warbird and the scout: from picture 196 to 229 the beam ends on its hull. The scene works that out from the model:
`tractor.end`, `strike.position` (in the ship's frame) and `strike_light.position` hold where the beam meets it, so they must be found again if a ship's track changes.
The scout must therefore be further off than the Enterprise. 3,300 m fits the way from the spot of light to the scout, and there it needs a scale of about 3 to look as large as in the film.
How the scout lies cannot be told from the film's few points. In the second shot it is turned by 38 degrees, so that a glowing engine shows, and `scout_light` lights it from the camera's side.
The beam's root differs between the shots, because the film's does. The blue light over the Enterprise's stern and the lights in the warbird are tracks that ride with the ships.

`romvade` has four shots, with cuts at 14.5, 28 and 35.53 s. In the first the camera stands at the origin of the scene and turns by some 150 degrees, measured from the stars (pictures 52 to 216); the ships'
tracks are relative to it. Five warbirds fly past: each one's place was fitted to its extents in the film, mostly within 3 points, with one attitude for all. Which ship before the turn is which after it is a guess, as all but
the near one leave the picture in between. In the second the film shows no ships; the two that curve over the outpost are ours, and the guns hit them: `head0`, `head1`, `torp0` to `torp7`, `hit0` to `hit7`
(in the ship's frame), `boom0` to `boom7` and the light `blaze` were worked out from the ships' tracks and hulls and must be found again if a track changes. The third is one shot without a cut, as in the film: the near warbird was fitted to its outline and its engines, the far one to its extents. The film's phasers leave the head lower down
than ours, which start at its middle; their times are the film's.

`basarriv` has two shots, which dissolve from 13.43 to 14.77 s. In the first the camera stands at the origin of the scene. The Enterprise flies straight on and keeps its attitude among the stars, so before picture 44, where the stars are too few or too
fast, the camera's turn comes from the ship's outline, and afterwards from the stars. The station's proportions and its way past the camera were solved together from the edges of its rings (about one point); its windows, hangars and door were read from the film unrolled onto that outline.
Its size is a choice: a unit of its plan is 47 m, just large enough for the ship to stay in front of the roof. From picture 150 on the ship is too small to measure, and its distance is a guess. In the second shot the camera looks level at a roof that slopes by 24.3 degrees and moves closer; corners of doorway and
panels were followed together to about 0.75 points. The doorway counts as 1,000 m wide. The doors' way is the measured edge of the opening (`gate.animation_time`, 1 is a door's own width). The height of the hall's floor, the ring in it and the rail were placed by their shift from picture to picture. The rest of the hall is our own design after the spacedocks of the films, not the film's picture: a column on the ring's axis with collars, wings and a pier, and a round wall with galleries (`HALL`, `COLUMN`, `BOWL`, `WINGS`, `PIERS` in `build_spacedock.py`). Its light is painted in (`Plan.lit`), so lamps in the scene hardly change it. `gate_key` lights that shot
without shadows, since the film's ship throws none on the roof. The lamps on the beam are lit in five turns of two pictures each (`Beam_0` to `Beam_4` in the gate's `ship.json`, a turn every 10 pictures), on both sides towards the gate; the one in the middle is always on.
From picture 336 to 393 a few dark points cross the hall from the right to the left: `shuttle`. Its way on the picture was followed to about 0.65 points; its distance (2,000 m at picture 388) and thus its size, and its shape, are guesses. All three models come from `tools/assets/build_spacedock.py`.
The other ships are our addition, the film does not have them. In the first shot `type6` comes from under the camera and flies off over the station's rim (from picture 102 on, lit by `near_lamp` at the camera), `berlin` is parked in front of the roof (its place against the station is fixed) and `cab1` and `cab2` fly
further off. These three small craft fly dead straight through space, so they do not wobble, and stay clear of the station's outline in the picture, or they seem to run into it. In the hall `galaxy`, `nebula` and `trial` lie by the column and its pier; the tubes to them belong to the gate's model (`CRATES` in `build_spacedock.py`: move ship and tube together). `hop1` to `hop5` fly about. `hall_lamp` and `hall_glow` light them all; `hall_lamp` must stay below the plane of the roof, or it lights the roof from outside. The ships come from `tools/assets/convert_dock_ships.py`.

In `labarriv` the camera stands still at the origin and looks along -Z, so places in the file are what the picture shows: x to the right, y up. Only the stars turn (`env.star_turn`, measured from the stars, up and down alone).
There are two shots, which dissolve from 12.87 to 13.8 s. The station's shape came from the transporter room's side view and the viewscreen's two pictures; its length of 1,646 m from the Enterprise beside it.
Its turn (some 1.5 degrees a picture) was fitted to marks on arms, drums and bowl: to about 1.5 to 3 points in the first shot, and up to 7 in the second, where the film's arms and drums stand at slightly other distances than our model's.
The Enterprise was fitted in single pictures by saucer rim, engines and pylons, with one smooth path through them (up to 2.6 points beside the single fits, for an even speed); before picture 26 it is above the picture, and that part is a guess. In the second shot it does not move.
The planet's edge is a circle of 22.75 degrees to within a point; its surface is `cymkoe.glsl`, as in `probesc` and on the viewscreen, a little brighter here because the light falls flatter.
The `fireball` called `fire` is the reactor. Its white core was measured in every second picture (it swells about every 28 pictures) and drives `fire.core`, `fire.size` and `reactor.intensity` alike. `ember0`, `ember1` and `drums` are the light of the broken arms and drums, `rim` that on the Enterprise in the second shot. Their tracks follow the station's, since they are older than a light's `on`: change them together.
The station, `Mertens-Station`, comes from `tools/assets/build_mertens.py`. `probesc` and the viewscreen's scenes (`viewscreen-mertens-burning`, `viewscreen-mertens-calm`) show it too. They were made for another model of the station: its place and turn were converted (45 degrees about its axis, 45 m along it), and flames and sparks moved to this model's broken ends.

`teaser` keeps the film's own pictures for the crew ("Shots" below) and draws its five space shots anew. In all of them the camera stands at the origin and only turns, as
measured from the stars. In the first (pictures 0 to 315) it does not turn at all: the Enterprise comes straight at it, some 64 m closer in each picture at first and 14 m at the end, and passes over it. The stars run
together behind the ship, so the camera flies ahead of it. The film mixes stars that stand still with fast ones; ours all move, the near ones faster.
In the second (471 to 651) the scout passes and the camera whips round after it. Between pictures 554 and 574 no star can be followed, so the turn there
was fitted to the length and direction of the star streaks: up to 14 degrees a picture, most of it a roll. The ship is out of the picture then (`visible`).
The scout's track there is one smooth path fitted to the whole shot, at an almost even speed with the nose along the path. It is not fitted picture by picture: far away the film ship is only a few pixels wide, and following those made it tip and drift.
In the third (742 to 844) the camera follows the scout.
In the fourth (1126 to 1274) the warbird decloaks behind the scout (`opacity` from picture 1146 to 1249, with waves running over it, `ripple`, strongest from 1206 to 1232). Its attitude is a compromise: the film ship's engines
stand at another angle to its head than our model's (as in `tracbloc`), so the head sits about eight points too far left when the engine fits.
In the fifth (1435 to 1563) the warbird's outline fits throughout. The scout is placed 960 m away, a guess from its size. The Enterprise's saucer was fitted by its rim alone, which many distances fit;
the camera is 157 m below the ship.

`finale2` is mixed in the same way, but only one film shot is left (68.5 to 79.7 s, the captain close by). Where it dissolves, the film's pictures already hold a ghost of the old ship. Ours stands where the
film's does, so the ghost lies under it. In the four space shots (film pictures 0 to 203, 408 to 660, 814 to 1043 and from 1174) the camera stands at the origin and only turns, and its turning was measured
from the stars; the ship flies on straight. In the third the picture comes out of white (`env.flash`, which is mixed in as light: the film's grey to the power of 2.2). The leap at 85.5 s goes
along the ship's own axis, up to three times stretched. The nebula (`red-nebula.glsl`) has a fixed place on the sky, and the dome (`Glass-Capsule`) is a model of our own.
In the dome shot (188 to 421) the camera keeps still, so `Glass-Dome` is painted for that one view. The ship's reflection is a second, tiny `Enterprise-D` in front of the glass. Models that are see-through as a whole are
drawn before glass and would punch a hole into it; with a `ripple` too small to see they are drawn last instead. The Chodak shot (637 to 814) has no reflections either: figure and hall are there twice, the second time with a
negative `scale` below a see-through floor. He does not rise, the liquid sinks. Camera, hands and balls of light were solved from marks in 18 pictures, with his height set to 1.3 m; everything is four times as large in the
scene, because the camera shows nothing nearer than 2 m (`near`). His arms' shadow is a flattened copy (`shadow.glb`).
The mist is nine upright sheets that drift against one another. In the dome shot the man pushes his upper body up from the floor; his shadow is a sheared copy of him, drawn with `opacity` alone, because a model with `ripple` has one depth for all of it.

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
  "aspect": "fill",                       // fill (whole window), 4:3, 8:5, 16:9, 1.85:1, 2.39:1 (bars around)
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
    { "id": "phaser", "ray": { "on": "enterprise", "to": [210, -100, 70], "to_on": "warbird", "colour": [1, 0.05, 0.02],
      "brightness": 1.4, "width": 3, "start": 0, "end": 1 }, "position": [-74, 7, 252] },
    { "id": "sky", "backdrop": { "shader": "galaxy.glsl", "progress": 0, "sun": [0, 0, 1] }, "opacity": 1 },
    { "id": "card", "text": { "font": "tng-title.json", "colour": [0.139, 0.402, 0.922], "lines": [
        { "text": "PATRICK STEWART", "style": "name", "size": 0.067, "x": 0, "y": 0.454 },
        { "glyph": "star", "size": 0.163, "x": -0.244, "y": 0.449 } ] }, "opacity": 1 }
  ],
  "camera": { "position": [700, 120, 900], "look_at": "enterprise", "target": [0, 0, 0],
              "fov": 35, "roll": 0, "near": 1, "far": 2000000 },
  "shots": [ {"id": "far"}, {"id": "near", "from": 9.27, "dissolve": 1.33} ],   // optional (below)
  "tracks": [ ... ],
  "events": [ ... ]
}
```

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
- `opacity` of a model (1 at first, mostly tracked): below 1 the whole ship is see-through, for one that cloaks. The stars and whatever stands behind it show
  through its nearest surface, but not its own inside. Its lights fade with it. At 0 it is not drawn. Beams and flares count it as solid as soon as it is drawn.
- `"ripple": { "size": 0, "length": 90, "period": 1.6 }` of a model: waves over its picture, as through running water, for a cloak going up or down. `size` (metres
  at the ship's middle, tracked as `<object>.ripple`) is how far they push the picture, `length` the way from crest to crest, `period` the seconds until the next
  one comes by; they run in towards the ship's middle. The ship is drawn by itself and laid over the scene, so the stars and other ships stay still. All of it
  counts as being as far away as its middle: nothing should fly between its parts while `size` is above 0.
- `"transport": { "start": 20.2, "duration": 3.7, "linger": 1, "height": 1, "heart": [x, y, z], "seed": 0 }` of a model: it is beamed out from `start` on (seconds), with the light of the
  game's own new transporter (`transporter_light.h`, one shader for both). `duration` is all of it, and for the last `linger` seconds only glitter is left, about the point `heart` (in the
  model's axes). `height` (metres) sets how close and how fast the threads of light are: a standing person's, less for one seen foreshortened. The curtain keeps to the model's outline. Like `ripple`,
  it draws the model by itself, over whatever is see-through, and nothing should stand in front of it. Other things that belong to it, such as a painted shadow, need their own `opacity` track.
- `"shadows": false`: this model casts no shadow, neither on others nor on itself.
- `flare`: a burst of light with spikes that always faces the camera (the flash as a ship goes to
  warp). `size` (the core's radius), `vertical` and `horizontal` (the spikes) are parts of the picture's height.
  `"disc": 1` draws a sun instead: a blinding disc of radius `size` that a planet's edge cuts as it rises, in a soft glare (`brightness`,
  as far as `vertical` and `horizontal`) that lies over everything; animate the brightness with the part of the disc in sight.
  `"beam": 1` draws the burst of the television titles instead: a tall, soft white shaft in a haze of `colour`, with a fan of faint rays.
  `"glow": 1` draws engines flaring up: a white band about the line from `position` to `to`, `size` to each side, and a hem of
  `colour` (display values) that is `vertical` wide. It goes over the finished picture, so nothing hides it. `"on": "<object>"` fixes both ends
  to an object: they are then in its frame, and follow its place, turn and scale. The flare's own `scale` multiplies `size` (x) and `vertical` (y).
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
- `fireball`: something that burns on, at `position`, such as `"fireball": {"on": "lab", "core": 100, "size": 400, "colour": [1, 0.3, 0.055], "brightness": 1.5, "rough": 0.35}`.
  `core` is the radius of its white ball (0, the default: only the glow), `size` where the uneven, streaming glow ends, both in metres. `rough` (0 to 1) makes the glow more ragged.
  `"on"` fixes the position to an object: it is then in its frame. The fireball adds its light to the picture and faces the camera; what stands in front of its middle hides it. It lights nothing by itself: put a point light beside it.
- `ray`: a beam of light (phaser, tractor beam) from `position` to `to`, `width` metres wide. It adds its light and is hidden by what stands in
  front of it. `"on"` fixes the near end to an object and `"to_on"` the far end (left out: the same object as `on`); each is then in its object's frame. Only the part of the way
  from `start` to `end` (0..1) shines: track `end` to let it shoot out and `start` to let it run out. `soft_start` and `soft_end`
  (metres, 0 at first) let the shining part fade out towards its two ends. `path` (a list of points in the near end's frame) leads the way round bends, such as along a phaser
  array; without it the beam is straight. The beam's depth is moved 1.5 widths towards the camera, so that light on a hull does not sink into it.
  It lights nothing by itself, so add a point light at each end.
- `backdrop`: a sky painted by a shader from `Enhancements/Backdrops`. It covers the stars behind it and
  stands behind everything else. See "Backdrop shaders" below.
- `text`: flat letters over the finished picture. Exposure, tone mapping and bloom do not change their
  `colour` (sRGB); `env.fade` and `env.flash` do. In a line, `size` (a capital's height), `x` (the line's middle
  from the picture's middle) and `y` (the baseline from the top) are parts of the picture's height. The object's `position`
  moves the text the same way (right, up), and `scale` enlarges it about the picture's middle.
  `"sides": { "depth": 0.62, "colour": [0.09, 0.38, 0.94], "vanish": [0, 0.93] }` makes the letters solid: their sides run back towards the
  point `vanish` (from the picture's middle, from its top) and fade out there. `depth` is how far back, in distances from the eye at scale 1.
  `scale` is then about that point, so the letters move away along their own sides. Track `depth` to let the sides grow.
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
  `fov` (vertical degrees). `frame`: the picture's shape (width / height) the shots are composed for. In a
  narrower window the camera opens up, so that nothing is cut off at the sides. `orientation` (or `rotation`) turns the camera like an object instead of aiming it: it
  looks along its own +Z with +Y up, and `target`, `look_at` and `roll` are ignored. Use it where a shot passes straight up or down.

## Pictures on the bridge's viewscreen

`"replaces"` can also name a picture of the main viewer, such as `"vwscout.spr"`. The scene is then drawn live inside the
viewer's frame, also while someone speaks, and starts over at the end of its `duration`: make the last key equal the first.
If its models are not there, the original picture shows.

`"stars_behind": ["vwwonk.spr"]` lists viewer pictures without a scene of their own. The original picture stays, and this scene is
drawn in place of its painted stars: whatever is lit and larger than a star counts as the ship, station or glow and is kept.
A scene that `replaces` a picture wins over `stars_behind`. `viewscreen-stars.json` is open space, `viewscreen-warp.json` travel at warp. All films and viewer scenes use these drifting stars (`count` 0). For the same look everywhere, choose `drift` by the lens: about 6000 / tan²(fov / 2) with `brightness` 3 in films, half as many with `brightness` 8 on the viewer, which is drawn smaller. The streaks only show while the ship travels, so check it in the game (`AFU_AUTOWARP="60,500"`: warp 5).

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
| `<object>` | `position` (3), `rotation` (3) / `orientation` (4), `scale` (1 or 3), `visible` (0/1), `animation` (text), `animation_time`, `animation_speed`, `emission.<group pattern>`, `brightness` (flares, beams, bursts, rays, fires, fireballs), `core`, `size` (fireballs), `colour` (3) (flares, beams, rays, fireballs, texts), `to` (3) (flares, rays), `width`, `start` (beams, rays), `reach` (beams), `end`, `soft_start`, `soft_end` (rays), `opacity` (models, planets, backdrops, texts), `ripple` (models), `progress`, `sun` (3) (backdrops), `depth` (texts with sides) |
| `camera` | `position`, `target` (3), `orientation` (4), `fov`, `focal_length`, `roll`, `look_at`, `follow` (text) |
| `<light id>` | `intensity`, `colour` (3), `direction` (3), `position` (3), `range` |
| `env` | `exposure`, `bloom`, `warp`, `fade` (0..1 to black), `flash` (0..1 to white), `star_brightness`, `star_distant`, `shutter`, `star_travel` (3), `star_turn` (a quaternion that turns all drifting stars; `star_travel` is then in their frame), `background` (3), `ambient` (3) |

## Shots

`shots` is for scenes with several cameras that dissolve into one another. Each shot has an `id`, begins at `from` (the first at 0) and comes in over
`dissolve` seconds (0 or left out: a cut), while the one before it goes on underneath; it must have come in before the next begins. A track with
`"shot": "near"` counts only in that shot, and one without in all of them. So give the camera, and whatever else differs, a track for each shot; a single key
sets a fixed value. Both shots are drawn in full during a dissolve, which then takes the graphics card twice as long. Drifting stars leave no streaks across a shot's start.

`"film": true` makes a shot show the original film's own pictures of the same moments (scene time plus `audio.offset`), so that a film can be drawn anew in part:
`{"id": "crew", "from": 21.0667, "film": true}`. Give `from` as the film picture's number / 15. The first and last picture are kept to the shot whichever way the
times round (`CinematicScene::film_picture`), so no picture of a neighbouring shot flashes up at a cut. Such a shot can dissolve into one drawn anew and the other way
round, but not into another film shot. Of the tracks only `env.fade` counts there. The film's 320 x 200 points are shown square, so use `"aspect": "8:5"`: the picture then
keeps its shape across the cuts. If the film cannot be read, the scene does not play and the caller plays the film as usual. `FilmReel` (`src/platform/film_reel.*`) reads the
pictures; it is the place to hand in better ones, such as those of a video pack. `openafu-modelview` has no film and shows these shots black.

## Backdrop shaders

`Enhancements/Backdrops/<name>.glsl` defines `vec3 backdrop(vec2 p, vec3 dir)`, the linear colour of one point:
`p` in halves of the picture's height from its middle (y up), `dir` the way the camera looks there. The engine
puts `kBackdropHead` (`model_renderer.cpp`) in front: the uniforms `u_size`, `u_progress`, `u_eye`, `u_view` (the camera's
right, up and forward), `u_zoom` and `u_sun`, and the functions `n3`, `fbm`, `ridge` (noise), `stars` and `sph` (ray and
sphere). `n3` reads a table (`u_lattice`) and repeats every 128 units. A shader can lower the global `cover` from 1 where the engine's stars should show through. If a shader does not compile, the log says why and the original film plays.

Keep the sum of noise calls small: these shaders run for every pixel, also at 3840 x 2160. For slopes, work out slowly changing parts once.

A shader may also define `vec4 chart(vec2 uv)`, a map with four values from 0 to 1 that is painted once, when the scene is loaded (4096 x 4096, some 90 MB on the card),
and read with `textureGrad(u_chart, uv, dx, dy)`. It repeats and has mipmaps, so a surface seen at a flat angle does not flicker, and it may cost far more
than the picture could. `uv` runs from 0 to 1, and the left edge must match the right and the top the bottom: use noise that repeats (`pn` in `unity-device.glsl`).
Take `dFdx` and `dFdy` of `uv` outside of any `if`.

The setting `sceneresolution=` (`RenderQuality::max_lines`) draws the 3D and the backdrops smaller and enlarges the finished light in
the composite pass; flares with `glow`, texts and subtitles are drawn at the window's size.

At 4K a backdrop runs for 8 million points a picture, so what is slow and has no fine edges belongs in a layer, painted with
fewer pixels: `vec4 wide(vec2 p, vec3 dir)` (at most 540 rows, for gas and light) and `vec4 soft(vec2 p, vec3 dir)` (at most 1080,
for finer things). A shader may have either, both or none. `backdrop` reads them at its own point with `wide_layer()` and
`soft_layer()`, or the first at any point with `wide_at(p)`, and adds stars and sharp edges. In a layer `u_size` is the layer's size and `u_whole` the picture's; values below 0 become 0.
In a film the layers get coarser, down to 60% of these rows, when the card needs more than 15.5 ms for a picture five times running.
The log's last line about the film says so. `openafu-modelview scene.json --enh Enhancements --bench --times 5,8 --size 3840x2160`
prints the card's time for each part of the picture, and `--layers 0.6` shows the coarser layers.

## Planet shaders

`Enhancements/Planets/<name>.glsl` defines `void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud)` for
the point in direction `n` from the planet's middle: the linear `colour` of the ground, the `height` in planet radii (0.005 is
already rugged) and the `cloud` cover (0 to 1; for a planet with `lights` it is `lamp(d)`, `d` the distance to the nearest light's edge in radii, below 0 inside it). It runs once, when the scene loads, into cube maps, so it may use a lot of noise. The
engine puts `kSurfaceHead` (`model_renderer.cpp`) in front: `u_seed` (add it to `n` before any noise) and the functions `h1`, `h3`,
`n3`, `fbm` and `ridge` (these add octaves by themselves in a scene's `close` part). `u_texel` is a texel's size in radii: leave out what is finer. `n` is longer than 1 when the scene asks for smaller `features`. Light, shadows, clouds' shadows and air are the engine's. There are
`allanor`, `moon`, `morassia`, `horst-iii`, `shonoisho`, `cymkoe`, `unity-device` and `planet` (grey rock to tint, for any other world). `allanor` is a closed cover of cloud, as `Backdrops/allanor.glsl` in `admarriv`: no craters.
In `chodesc` the dreadnought leaps at 25.73 s, where the film's picture and its sound have it.

`Chodak-Bridge` (scale 10, 14.1 to 17.6 s) is made by `tools/assets/build_chodak_bridge.py`: Brodnack is a broad cone, as the game draws the Chodak, and stands in a hall 15 m wide and 13 m deep. The hall lights itself (emission groups `Hall`, `Lamps`, `Screens`); the scene's `face`, `side` and `wall` lights are for him. He and each of the crew blink at their own times (`Eyes`, `Eyes_Crew_1` to `Eyes_Crew_4`). Seen from outside, the window is a picture of that model on the dreadnought's display, put there by `tools/assets/paint_chodak_window.py`. After changing the bridge, take that picture again: camera 0.9 m before the glass at x = -0.34, 53.13 degrees, the frame cut off.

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
