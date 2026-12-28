# Enhanced 3D models and real-time cinematics: architecture and progress (2026-12-19)

Goal (the maintainer, 2026-12-19): replace individual tactical ship models with external high-detail
models (glTF), and replace selected FVF films (`WARPOUT1..5.FVF`, arrivals, fly-bys, the title) with
real-time 3D scenes. This work is the engine infrastructure. The Enterprise-D models are being made
separately in Blender, to the asset contract (`enhanced-models-asset-contract.md`).

Rules kept from the 3D plan (`3d-rendering-plan.md`): Classic stays the original pixel for pixel;
enhanced drawing changes pictures only, never logic, timing, hit tests or saves; each technique has
its own setting; no other engine; OpenGL 3.3.

**Change of direction.** The 3D plan of 2026-12-14 left out physically based materials, normal maps
and shadows because they "need new art". New art is now coming, so they are added for the external
models only. The original models keep the table-faithful drawing of stage 2.

## Phases

| # | Phase | State |
|---|---|---|
| 1 | Architecture investigation and asset specification | **done** (this file, the asset contract, the cinematic format) |
| 2 | External model loading and validation | **done**: `src/enhance`, `afu-asset-check`, 90 unit checks |
| 3 | Shared model renderer and developer preview | **done**: `src/platform/model_renderer.*`, `openafu-modelview` |
| 4 | Materials, lighting, HDR and bloom | **done** (in the renderer): PBR, sun, point and ambient light, shadows, HDR, bloom, tone mapping, MSAA, culling, LOD |
| 5 | Tactical replacement integration | **done** (2026-12-19): the Enterprise-D in combat; see §4 |
| 6 | Cinematic scene and camera infrastructure | **timeline done** (`cinematic.*`: format, tracks, easing, camera, events); scrubbable preview in the viewer |
| 7 | Cinematic playback integration (film lifecycle) | **done 2026-12-25** (`cinematic_player.*`, section 5); scenes: `warpout1.json` to `warpout5.json`, `title.json` |
| 8 | Launcher settings, optimisation, regression | **started**: NEW SHIP MODELS, MODEL TEXTURES and NEW STARS (launcher and F1); models read ahead, a loading picture at battle start; the rest designed below |

## 1. What the investigation found

**Renderer.** `GlView` (`gl_view.*`) owns the window's OpenGL 3.3 context and draws the game's 640x480
picture with three graphics-card paths: combat's captured 3D (`draw_scene`), the star maps
(`draw_chart`) and the astrogation planet (`draw_planet`). Its OpenGL function table is private to
`gl_view.cpp`. Combat 3D is recorded by `afu::space::GpuCapture` while the classic software drawing
goes on unchanged, and then redrawn by the card from the recorded polygons (corners in view space,
the filler the original chose, textures and lights). Depth on the card is `gl_FragDepth = 1/z` in a
32-bit float buffer compared GREATER (the original's "nearer wins"). The picture is built in layers:
*under* (the screen without the 3D's own pixels), the polygons, then *over* (panels and the pointer).

**Where a ship's identity and placement are known.** `space::render_object(m, host, obj)`
(`render3d.cpp`, the original's 0xbb504) runs once per object per view, before any polygon:

- position: `obj+0..8` (floats); angles: `obj+0xc, 0x10, 0x14` (1/0x4000 turns), turned into
  `rotation_matrix` (row-vector convention `v · M`), stored at `obj+0x1c`;
- camera: position `0x211f2c`, matrix `0x211e94`; the object's view-space origin is written to
  `kOrigin` (`0x236974`) and the model-view matrix to `0x2132cc`;
- projection: `x_scale 0x211e74`, `y_scale 0x211e7c`, centre `0x211ecc/c8`, the view's screen origin
  (`CapturedView`);
- the model: `obj+0x18` is the LOD record, whose `+8` is the loaded model's address. The model cache
  (list at `0x2369a8`, entries of 0x5c bytes: name at +0, model at +0x54, next at +0x58, filled by
  `load_model`, `models.cpp`) maps that address back to the file name, e.g. `ENTERPRS.3DV`. Entities
  are made by `create_entity` from `<name>.3dv` with `<name>.mtl`.

The game's frame is x starboard, y down, z forward (`view3d.cpp`: `sx = x·kx/z + cx`, scales positive).
The original Enterprise mesh measures 465 × 132 × 641 units, against 642 m for the real ship. Its
saucer is at +z, its secondary hull at +y (down), and the red-light side at −x is port. glTF
(+X port, +Y up, +Z forward) maps to it by a half turn about z: `game = (−x, −y, z)`.

**Films.** Every FVF goes through `film_by_name` in `game.cpp` (about line 923). It marks the film seen
for the holodeck, checks `movies=on`, stops the sound bed, plays (`play_film`, blocking, Esc skips,
F11), moves the game clock on by the time played, restarts the bed, and traces. The warp-out choice
(`astro_finish`: `warpout<n>.fvf` from `host.warp_films` / `warp_film_new`), the startup films and
the holodeck replay (`holo.film` → `film_by_name`, about line 4463) all call it. So a replacement
placed inside `film_by_name` keeps the original selection logic, the seen marks, the holodeck list
and the timing.

**Planets.** Astrogation's sphere (`draw_planet`) samples the generated 256 × 168 surface map with
the original's longitude and latitude lookup: an equirectangular map. The cinematic planet uses the
same mapping (UV sphere, u = longitude, v = latitude), so a generated map can be put on it as a
texture (stage 7).

## 2. Libraries (new dependencies)

| Library | Version | Licence | Used for | Where |
|---|---|---|---|---|
| cgltf | 1.15 | MIT | glTF 2.0 / GLB parsing, accessors, validation | `src/third_party/cgltf.h` |
| stb_image | 2.34 | public domain / MIT | PNG and JPEG decoding | `src/third_party/stb_image.h` |
| stb_image_write | 1.19 | public domain / MIT | PNG for screenshots and the test ship | `src/third_party/stb_image_write.h` |

All three are single headers, already compatible with GPL-3.0 and with no build-system needs.
stb_truetype (already in `src/platform/third_party`) draws the viewer's text. Nothing is downloaded
at build time beyond SDL3, as before.

## 3. Structure

```text
src/enhance/            afu-enhance (plain C++20, no SDL, no OpenGL)
  json.*                JSON with comments and line/column errors
  math.h/.cpp           Vec3, Quat, Mat4, glTF <-> game conversion
  model_asset.*         .glb -> ModelAsset: meshes, PBR materials, images (decoded), nodes, LODs,
                        emission groups, attachments, animations; tangents/normals when missing
  ship_config.*         ship.json, emission patterns, LOD rules, the Enhancements folder scan
  cinematic.*           scene format, tracks with easing, camera, events, evaluate(t)
  asset_check.*         the checker (also afu-asset-check)
  test_ship.*           a procedural ship and scene written as real files (no third-party art)
  image_io.*            PNG writing, image decoding
src/platform/model_renderer.*   ModelRenderer: OpenGL 3.3, two outputs (HDR and inline)
src/platform/model_view.cpp     openafu-modelview: model / ship / scene preview
tests/enhance_tests.cpp         afu-enhance-tests (ctest "enhance")
```

`ModelRenderer` has its own OpenGL function table (the same pattern as GlView's). When stage 5 joins
the two, the table should move into a shared `gl_api.h` so that one context is loaded once.

**Two outputs, one material model.**

- `render_hdr` (cinematic, viewer): a 16-bit float multisampled target with a 32-bit float depth,
  then stars, planets, models and blended parts, resolve, bloom (soft threshold, 13-tap down chain,
  tent up chain, up to 6 levels), exposure, tone mapping (ACES fit, Reinhard, Khronos Neutral,
  clamp), fade and flash, sRGB, into the caller's rectangle (letterbox / pillarbox by the caller).
- `render_inline` (tactical): into the framebuffer already bound, tone mapped in the shader, with
  `game_depth` writing `gl_FragDepth = depth_scale / z` and comparing GREATER, so the external
  models sort against the original's polygons in the combat target exactly as they sort among
  themselves.

**Shading.** Metallic-roughness GGX (Smith height-correlated, Schlick Fresnel), normal maps
(tangent space, glTF +Y), occlusion, emission (× group level), alpha mask and blend, double-sided
parts, `KHR_materials_unlit`. Lights: up to four directional lights, the first with a shadow map
(PCF 3x3, slope bias, texel snapping against shimmer; scenes use a 4096 map and a wide 7x7
edge, `RenderQuality::shadow_softness`, because light grazing the hull stretches texels into teeth), up to 8 point lights with range falloff,
ambient. Ambient and reflections come either from a simple analytic surrounding (sky / ground
colours, the viewer and cinematics so far) or, in combat, from the generated sky's cube map (L2
spherical harmonics for the diffuse part, its mip levels for reflections), with Karis'
environment-BRDF fit. The model shader's second output carries the light before tone mapping
(emission and the brightest glints) for combat's glow (§4).

**LOD and culling.** Per primitive: bounding sphere against the six frustum planes. Per instance:
LOD by the part of the view's height the model's bounding sphere covers, with `ship.json` rules
(`min_screen`, `max_distance`, `lod_bias`) or defaults (25 % / 7 % / 2 %).

**Emission.** Per draw: material emissive × strength × group level. The level comes from
`ShipConfig::emission_level(group, t)` (patterns), × the instance's levels (scene tracks or game
state) × the settings' emission scale. The node's group wins over the material's.

**Caching.** Models are cached by path and texture cap; textures go to the card with full mip
chains (sRGB formats for colour), and the decoded pixels are freed after upload. `gpu_bytes()`
estimates the use (shown in the viewer).

## 4. Stage 5: tactical replacement (done 2026-12-19)

**As built.** `render_object` calls `GpuCapture::begin_object` / `end_object` (render3d.cpp); the capture
records a `CapturedObject` per object (model file from the cache list at 0x2369a8, rotation 0x2132cc, view
origin 0x236974, the original model's vertex bounds, its lights after `lights_for_object`) and tags every
polygon with it. `TacticalModels` (src/platform/tactical_models.*) scans `Enhancements` once (beside the
program; configured by `game.cpp` after the display starts and logged), loads a ship's tactical `.glb` on
first sight (a failure keeps the original, logged once), and draws it per view with
`ModelRenderer::render_inline` (projection rebuilt from kx, ky, cx, cy, the view origin and the measured
offset; depth 1 / z, GREATER). `GlView::draw_scene` leaves out replaced objects' polygons, draws each view's
models first after its depth clear, then the game's other polygons. Settings: `shipmodels`, `modeltextures`
(GraphicsSettings, launcher SPACE COMBAT page, combat's F1 menu; the F1 rows are 34 instead of 38 high so
the extra row fits). Assets: `assets/Enhancements` in the repository (each ship with its own licence and
credits), copied beside `openafu` after each build and into both CI packages; `.gitattributes` marks `.glb`
binary. The Enterprise-D: `tools/assets/convert_entd.py` brought the delivered files to the contract
(half turn to +Z, origin on the original's pivot, AP_ and EM_ names); `fit: original_length` scales it by
641.1 / 642.

**Checked** (Linux build, Mesa llvmpipe, the player's own game files without voices, save 1, `AFU_TACTICAL`,
encounters 8 and 20): the new ship lies on the original's pixels in every camera (behind, both sides, top,
bottom, front: same place, size and facing; underside darker as in the original, so the light's sense is
right); a battle against an original Romulan Warbird with phasers, shields, hits and an explosion drawn
together; `shipmodels=off`, a missing `tactical.glb` (the cinematic model is used), a damaged one and a broken
`ship.json` (original ships, reasons in the log); launcher and F1 pages; AFU_GLCHECK unchanged (full colour
0, per-pixel light 0). Encounters 2, 3, 5 and 12 stop with this save in classic drawing too (forced
encounter numbers without their context): not this work.
New test hooks: `AFU_TACTICAL=ms` (open combat that long after the start), `AFU_COMBATGLSHOTS=prefix:ms,...`
(the window's enhanced picture during a battle). Windows: a mingw build (static, system DLLs only) is
installed in OpenAFU-game; it has not been run on Windows yet.

**Lighting, glow, sky and loading (added 2026-12-19, second pass).**
- *Lights* (`TacticalModels::draw_view`, view space): the game's first light of the first replaced object
  as the key light (× 2.4, the light colour, casting the shadows; a second game light at 35 %). It is a sun
  fixed in the world (logged: (0, −0.71, −0.71), from above and behind), so the default chase camera sees
  the ship front-lit. A faint cool light from beyond the ship (× 0.25: at 1.5 it glared across the saucer
  seen at a slant, which made the first version look washed out), a faint fill from below (× 0.1), and
  ambient = the object's game ambient (0.55) × 0.07 plus a small cool floor; exposure 0.9. Measured on the
  saucer top in the aft view: mean 224/255 before, 159 after. Specular anti-aliasing (Kaplanyan–Hoffman:
  roughness widened by the normal's change within the pixel) keeps panel detail from glittering. The
  model shader takes up to four directional lights (`u_dir`, `u_dcol`); the first one's shadow map is drawn
  in `render_inline` with the caller's scissor switched off and restored (2048 texels).
  `AFU_MODELLIGHT=key,rim,fill,ambient` tunes; `AFU_SKYLOG` logs the camera and the lights per frame.
- *Sky* (`ModelRenderer::make_sky`, `draw_sky`; setting `newstars`, default on): a 256² RGB16F cube map
  in the game's world frame (a galaxy band with dust lanes and a bright core, three soft coloured clouds,
  a faint grain; fixed seed, `AFU_SKYSEED` for tests) plus 9,000 point stars (a third along the band).
  The camera turn is captured per view (`CapturedView::camera`, 0x211e94, read at view start and again
  at each object). `draw_scene` removes the game's star pixels from *under*, makes black pixels inside
  the views see-through, draws each view's sky (scissored), then *under* over it with alpha. The same
  cube lights the models: L2 spherical harmonics (normalised to average 1, times the ambient) for diffuse
  ambient, its mip levels for reflections (`u_env_rot` = view → world). About 0.35 s on the CPU, done at
  battle start.
- *Glow*: when ship models are on, the combat target gets a second colour attachment (R11F_G11F_B10F,
  same samples) written only while views draw: the model shader's light before tone mapping (emission
  plus reflected light above 2.5), the game's polygons 0, or with `glow` on their bright parts (×1.6),
  so polygons in front hide a model's glow. It is resolved and blurred with the bloom chain
  (`ModelRenderer::add_glow`, threshold 0.25, strength 0.8; `AFU_MODELGLOW=strength,threshold`) and
  added inside the views; GlView's older picture-based glow is then skipped (it bloomed the white hull).
- *Loading* (at the maintainer's request, before the game begins, not at the first battle):
  `Display::configure_models` starts `TacticalModels::start_preload` (a thread decoding every ship's
  tactical model with the current texture size), and right after it `game.cpp` calls
  `Display::prepare_models("PREPARING ENHANCEMENTS")`: a loading picture (loading_screen.cpp, LCARS style,
  Antonio), then `load_now` waits for the thread, uploads the models and makes the sky, before the first
  screen of the game. `start_combat` calls `prepare_models()` again, which does nothing unless something is
  missing (a texture-size change in the F1 menu). Measured in the container: about 1 s at the start,
  nothing at the battle.
- *Wide Tactical station* (ultrawide windows): the station showed the 640 × 276 view scaled uniformly into
  a taller panel, leaving empty bands above and below (black, now that the sky makes them visible), and
  copied it from the 4:3 target with nearest-pixel scaling (jagged edges, glitter). Now `stations.cpp` gives
  the scene its panel (`SceneRect::ax..ah`), and `GlView::present_scene` draws the battle straight into a
  target of the panel's own pixel size: `SceneMap` places the 640 × 480 picture in it at the panel's scale
  (clip-space `x' = ax x + bx w` for the polygons, the models' and the sky's projections; the 2D layers by
  viewport, cut to the scene's rectangle), views inside the scene are drawn over the whole panel, and the
  result is copied pixel for pixel. Objects partly in the original view are drawn whole into the bands
  (their polygons are captured before clipping); an object wholly outside the original view appears when it
  reaches it (the game culls it before that). Clicks in the bands do nothing.
  The 2D layers' shaders clamp their reads to the scene's rectangle (`GlView::scene_layer_clip`): the
  viewport and the scissor round to whole pixels separately, so at a scale of about 3.5 the scissor's top
  row read the game's row 18, the Tactical header's blue edge, and drew it as a one-pixel line across the
  panel (with gaps where the header has lettering).
- *The camera* (`AFU_SKYLOG`, encounter 20, Worf delegated): between its cuts the game's camera turns
  smoothly, at times about 18° a second; at cuts its position and direction jump together (to the other
  side of the ship), and the sky follows. The game's own stars scrolled at 611 px per radian in the full
  view against the camera's true 554, so the new sky turns no faster than the old stars. Oblique views
  checked against the classic picture (AFU_GLCHECKDUMP, frames 340 and 360): the model's attitude matches.
- Launcher: SPACE COMBAT has 11 switches now; a page with more than five rows draws them closer.
- Fonts: the whole Antonio family (Thin, Light, Regular, SemiBold, Bold; OFL) is in
  `src/platform/assets` for OpenAFU's own screens. The TNG lettering itself (Swiss 911 / Helvetica Ultra
  Compressed) is commercial; free LCARS fan fonts are personal-use only (Okuda) or incomplete (Okemos).

**Not yet:** the ship's own state does not drive emission yet (warp, impulse, damage, cloak); beams and
torpedoes still start at the original's points, not at the model's `AP_` points; wrecks stay original;
the Romulan and other ships keep their original look.

### The design, for reference

1. **Capture identity.** In `render_object`, when `GpuCapture::active` and replacements are on, call
   `GpuCapture::begin_object(model_name, object_matrix, view_origin)` before the LOD loop and
   `end_object()` after it. The name comes from the model cache list (an address → name map rebuilt
   when the list head changes). Every polygon captured in between gets the object's index.
   `CapturedFrame` gains `objects` (name, row-vector rotation `obj+0x1c` × camera `0x211e94`,
   view-space origin, view index, the original model's extents).
2. **Decide per object.** `EnhancementLibrary::for_original(name)` (scanned once at start) gives the
   ship. Its tactical `.glb` is loaded on first use. A failure marks that name as failed for the
   session, and the original draws (automatic fallback, logged once).
3. **Draw.** In `draw_scene`, per view: skip polygons whose object is replaced (their pixels are
   already the 3D's own, so *under* shows what lay behind them). Draw the external instances with
   `render_inline` into the same target, scissored to the view and with `game_depth` on. Then draw
   the remaining original polygons (other ships, shields, phasers, torpedoes, explosions) as now:
   they sort against the models through the shared depth, and translucent effects blend over them.
4. **Matrices.** model (glTF) → `diag(−1, −1, 1)` → fit (`ship.json`: original length or bounds from
   the original model's vertices, offset, rotation) → the object's rotation and view origin (game,
   row vectors: transpose for OpenGL) → a projection built from `kx, ky, cx, cy`, the view's screen
   origin and the (0.49, 0.49) offset measured in stage 2, with clip w = z. Lights: the frame's
   lights (`CapturedLights`, turned back from object space) and ambient, with the light colour.
5. **Stays original:** simulation, AI, flight, collisions, weapons, targeting, hit tests, damage,
   shields, the interface, timing; the classic rasterizer still runs (the layers need it).
   Wrecks (`.pc1..6`) and shields (`shield_N.3dv`) stay original until they get their own assets.
6. **Checks:** `AFU_GLCHECK` builds its own options and keeps replacements off, so the classic
   comparisons stay exact. A new dump `AFU_MODELDUMP` writes each replaced object's matrices, so
   the placement can be compared with the original's projected corners (the bounding box's
   projection must enclose the original's pixels).

Architectural issues to settle before step 3: GlView's private OpenGL table (share it, item above),
and the combat target's colour format (RGBA8, which is why tactical tone-maps in the shader).

## 4b. New weapon effects (added 2026-12-19, `weaponeffects`, default on)

`GlView::build_effects` / `draw_effects` (gl_view.cpp, shader `kFxVs`/`kFxFs`). The original's effect objects
are recognised by model file and their polygons left out (`fx_hidden`, like replaced ships); what replaces them
is drawn after every view's polygons and models, per view (scissored), as light added (`GL_ONE, GL_ONE`), depth
tested against the scene (1 / z, GREATER, not written), and written into the glow picture as well, so it
blooms. Only the picture changes: where and while each effect shows is the original's.

- **Phaser** (`phaser.3dv`): the original is three crossed triangles from the emitter (the object's origin) to
  the tip (corner 1 of its first polygon: the shield hit point or the target's middle), texture 100×5 animated.
  New: a camera-facing beam (white-hot core, coloured halo, light running along it, slight flicker) with glints
  at both ends; colour = the beam texture's bright pixels averaged. If the firing ship (a replaced object whose
  origin is within 0.8 of its size of the emitter) has `AP_Phaser_*` points, the beam starts at the one nearest
  the tip (`TacticalModels::attachment_points`). The part behind the camera is cut off at z = 8.
- **Torpedo** (`photon.3dv`): a 60-unit camera-facing picture (all torpedoes share one object). Design (2026-12-19: "a red star like thing", "5 or 6 star like protrusions ... changing directions as they go"): shader
  mode 4: white-hot centre, red glow, six sharp one-sided spikes at uneven angles, each swinging (two sines) and
  flickering on its own, one at a time nearly out; 60 to 180 px across. Seed: the torpedo's place in the frame's
  list. Torpedoes closer on the screen than a third of a star's size are drawn as one star (the game fires a close
  stream: stacked stars made a fuzzy ball with a dozen spikes). No trail (rejected with the first round glow).
- **Shield hit** (`shield*.3dv`): the original places a dome patch (208 × 208 × 35) on the ship's radius toward
  the attacker, model +z outward, animated `SHIELD.LBM`, about 6 game steps. New: the ship is the non-effect
  object behind the patch along its axis; a bubble (an ellipsoid on the original model's bounds × 1.18, no axis
  under 0.42 of the largest) with a flash where it struck, a ring running outward, a short glow over the bubble
  and its edge lit, fading over 0.9 s, following the ship (by `CapturedObject::address`). A hit is new when the
  patch was not seen for 300 ms. One colour per hit: the most saturated of the shield picture's frames (it animates: a white flash, then fading sparkles; per-frame colour made the bubble flick to white and grey). The original's pictures: blue-cyan starburst on the Enterprise (shield_1), an expanding green ring on the Romulan (shield_2). No pattern across the surface (a stripe pattern there showed as bands); output dithered below one 8-bit step.
- Timing uses the wall clock (`SDL_GetTicks`), so the smooth-motion pictures between game steps animate too.
  A beam starts at 45 % strength and reaches full in 70 ms; a gap over 600 ms means a new shot.
- Test hooks: `AFU_EFFECTLOG=prefix` (each effect object per frame, its polygons; replaced ships; the shield's
  pictures as BMPs), `AFU_EFFECTSHOT=prefix` (the picture of every third frame with a phaser, up to 24; with
  `AFU_EFFECTSHOTTORPEDO` / `AFU_EFFECTSHOTSHIELD` also torpedoes / shield hits, with the effects off too), `AFU_CLICKHOLD=ms` (combat test clicks held longer
  on slow machines). In tests, `AFU_COMBATKEYS="1500,20,64"` (D) turns DELEGATE on so Worf fires.
- Not yet: torpedoes still leave from the original's launch point (not `AP_Torpedo_*`); no impact sparks on the
  hull; the bubble ignores the shield facing that took the hit.

## 5. Stage 7: cinematic playback (done 2026-12-25)

- `Cinematics::play` (`src/platform/cinematic_player.*`) has the same contract as `play_film`:
  blocking, Esc skips, F11, closing the window quits, returns the time played.
  `Display::play_cinematic` calls it. `SceneView` (`scene_view.*`) draws a scene at a time, for the
  game and the model viewer alike.
- Hook in `film_by_name`, after the seen mark and the `movies` check. On any failure (scene invalid,
  model missing, OpenGL problem) the reason is logged and the FVF plays. A language pack's subtitles are
  drawn over the scene (`FilmOptions::overlay`), where and as large as on the film. Game clock and trace lines stay as for the film.
- `Display::expect_film` reads a scene's models ahead on a thread (astrogation, the holodeck's list).
- Sound: the replaced FVF's own track, decoded whole and started with the first timed picture. The
  scene runs on `SDL_GetTicksNS`, not the audio position. `File` sounds are not played yet.
- Picture: `aspect` letterboxes, `fill` uses the whole window. It passes through the CRT filter.
  Vertical sync is on while a scene plays and put back afterwards.
- Test hooks: `AFU_FILM=warpout4.fvf` plays a film at the start; `AFU_SCENEAT=sec,...` shows only
  these times; `AFU_SCENESHOTS=prefix` saves every picture as `prefix_<n>.bmp`; `AFU_FILMSKIP` skips.
- The cameras follow the original films. Each film picture was matched with the model's outline to find where
  the camera stood. Each shot's measured places and turns were then replaced by one smooth curve (least squares with
  a penalty on third differences, about as stiff as the match with the film allows). Playing the measurements
  themselves shakes, because each is a little off. The keys are samples of that curve, two film pictures apart: do not
  nudge single keys, and keep the decimals (rounding to 0.1 m shows at 4K). The films (15 pictures a second, picture k at
  (k + 0.5) / 15 s) are drawn with square pixels at 320 x 200, 45 degrees wide: `fov` 29.01 with `camera.frame` 1.6.
  After the flash the camera comes to rest within about ten film pictures, before the burst, and the ship flies off
  on a straight, accelerating path. In the films it is drawn out along its length as it leaves (about 2 to 4.5 times, matched picture
  by picture like the cameras; it looks like a tilt at first sight): `enterprise.scale` does that, rising while the
  glow hides the ship and back to 1 as it disappears. The width of the white and the blue of the engines' glow (`flare.glow`) is measured from the film too. The burst has the film's place and time.
  Known differences: the model's proportions are not quite the film ship's, and the flight over the back of the
  saucer (92 to 93.5 s in the title) and the start of warpout3's departure are less certain.
- `legaleze.json` replaces the logo and the legal text at the start of the game (`Cinematics::still`, called by `run_startup`; see
  `startup.md`).
- `title.json` follows the television show's opening with the original film's shots and sound: a nebula, a
  galaxy with a comet, a moon and a ringed planet (backdrop shaders), the Enterprise's pass, the logo, the
  game's own credits in the show's lettering, and the flight over the saucer. Its look is settled: solid
  blue letters without a border, the logo with sides (2026-12-26), and no swirl in the galaxy. The stars follow the television titles: small, grey and many.
  Where the camera's place or turn jumps but the sky must not (32.9 s and 83.6 s), `env.star_travel` and `env.star_turn` make up the difference;
  after the names the sky also takes up the camera's turn over 1.5 s. Work both out again if a camera key near these times changes. Its camera tracks are dense samples of smooth
  curves (above), so change a whole shot rather than single keys. The turn runs on unbroken from the planet to the
  Enterprise's pass (32.9 s), although the places jump there.

Not built yet:

- Planets: a scene planet may name a game planet (system, planet). Its surface map comes from the
  same generator as astrogation (`fractal.cpp`), as an equirectangular texture. The stage 5 extras
  of the 3D plan (relief from the height bits, clouds as their own layer from `byte & 7`) carry over.

## 6. Stage 8 design: settings

New `GraphicsSettings` entries (openafu.ini, launcher ENHANCEMENTS → a MODELS group, shown only when
an `Enhancements` folder exists, dimmed with classic drawing):

| Setting | ini | Values | Default |
|---|---|---|---|
| Enhanced ship models | `shipmodels` | on / off | on |
| Real-time cinematics | `newcutscenes` (built: **New Cutscenes**, Display group) | on / off | on |
| Model detail | `modeldetail` | low / medium / high (LOD bias 0.6 / 1 / 1.6) | medium |
| Texture quality | `texturequality` | full / 2k / 1k | full |
| Shadows | `shadows` | off / low (1024) / high (2048) / ultra (4096) | high (cinematic), off (tactical) |
| Bloom | `bloom` | on / off (combat keeps `glow` for the original polygons) | on |
| Emissive lighting | `emission` | on / off | on |
| Anti-aliasing | existing `antialiasing` | off / 4 / 8 | 4 |
| Cinematic quality | `cinematicquality` | standard (MSAA 4) / high (MSAA 8); shadows 4096 in both | standard |

Classic mode ignores all of them. Without an Enhancements folder nothing changes.

## 7. Tests and results (2026-12-19, Linux container, Mesa llvmpipe software OpenGL 4.5)

- `afu-enhance-tests` (ctest `enhance`): 90 checks pass. They cover JSON (errors with line, duplicate
  keys, comments, BOM); the test ship (3 LODs with falling triangle counts, 12 attachments with
  directions, emission groups, the animation pose at 0.5 s, sRGB/linear choice per image use,
  bounds, halving to a texture cap, tangent generation); damaged files (empty, junk, cut in half, an
  index past the vertices, a required Draco extension, a file without normals → flat);
  `ship.json` (patterns, levels over time); the folder scan with a broken ship and `mapping.json`;
  the cinematic parser and timeline (easing, splines through their keys, look-at, text tracks,
  rotation slerp, events, errors); the conventions (no mirroring).
- Existing suites: unit, save slots, window state, script, formats, store, ship console, step: all
  pass. golden: skipped (needs the game files; run it on the PC).
- Full build of every target, the game included: no errors.
- Viewer pictures (`--shot`): the test ship lit, from four sides; wireframe; LOD colours; attachment
  gizmos; the demonstration scene at 0.5, 3, 4, 6, 11.5 and 11.8 s (planet with air, culling while
  the camera passes the hull, warp streaks, white flash).
- **Not done here:** a Windows (MSVC) build, a real graphics card, the golden and 2D regression runs
  on the PC. The Windows build must come first: the code avoids GCC-only features, `NOMINMAX` and
  `WIN32_LEAN_AND_MEAN` are set where OpenGL headers are included, and `_CRT_SECURE_NO_WARNINGS`
  is set for the third-party code.

## 8. Known limits

- Shadow casters are the visible opaque parts (parts outside the view cast nothing into it).
  Enough for ships. A cascaded map would be needed for large scenes.
- HDR depth is 32-bit float with the standard mapping (OpenGL 3.3 has no clip control): scenes
  with near 1 m and far 2,000 km keep ships and planets apart, but a ship flying very close in
  front of a distant planet's limb is not exact. Planets could get their own depth range if needed.
- Planet textures: PNG and JPEG, 8 bits. No height or cloud layers yet.
- The viewer draws ASCII text only and plays no sound.
- Point lights: 8 per draw, no shadows.

## Smooth motion (`smoothframes`, default on)

The game logic stays at 20 battle steps a second (game.cpp paces battle frames at 50 ms). `Display::Smooth`
keeps the last captured frame and each object's rotation/origin from the step before (matched by
`CapturedObject::address`), plus the views' camera turn and place (`CapturedView::camera`, `camera_at` from
0x211e94 / 0x211f2c). In the combat wait loop, `present_combat_between(alpha)` redraws the last frame with
alpha = time since that step / 50 ms: object polygons go back to model space with step N's placement and out
again with a slerp/lerp between N-1 and N; polygons without an object are treated as fixed in the world while
the camera blends. The step itself is shown at alpha 0, so the picture is one step late. A camera cut (turn
over 25 degrees or a jump over 3000 units) or an object that jumps or turns too far is not blended. A
between picture is drawn only when it fits before the next step (average picture time), so the battle never
slows down. `openafu.log` gets "battle display: steps/s, pictures/s, camera shot changes" every 10 s.
Tests: `AFU_SMOOTHDUMP=prefix AFU_SMOOTHAT=n,..` saves steps n and n+1 at alpha 0, .25, .5, .75, 1.

