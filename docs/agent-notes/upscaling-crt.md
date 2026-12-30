# Upscaling and CRT screen in Enhanced mode

Settings: `upscaling=off|lanczos|xbr|smooth`, `crt=off|soft|strong` (`GraphicsSettings`, both off by default). `Display::set_filters` hands them to `GlView`, and keeps both off while `AFU_GLCHECK` compares pictures.

## Upscaling

It works on the game's own pixels, so it sits in the shaders that enlarge them, not after them. `kScale` in `gl_view.cpp` is a GLSL template: `scaler(name, body)` makes `fetch<name>` (one texel, premultiplied colour) and `scale<name>(position, texels per pixel)` from it. Palette indices are resolved before filtering.

- `kScreenFs` (`present`): films, logo, transitions, unlayered pictures.
- `kLayersFs` (`present_layers`): the room with its actors, the side panels and the interface, each filtered on its own. The interface keeps its coverage, so its edges blend with what is behind.
- Off uses the whole-number texel positions, which are exact at every window size. A picture shown reduced keeps its nearest texels.
- Lanczos has two lobes and is held within the four nearest texels (no rims). xBR follows Hyllian's published edge rules, levels 1 and 2, and is our own code.

- `layers.scaled` sprites: `scaleSprite` when enlarged, still `spritePixel` (exact area average) when reduced. `scaleFront` is the shape of what stands in front of the sprite in the room, so that edge is soft too.
- `draw_scene`, `draw_chart`, `draw_planet`: the picture below goes through `draw_upscaled(screen_prog_)`. What the game drew over it (panels, lettering, pointer) is gathered in `over_rgb_` and blended by `draw_over`. With upscaling off, the chart and planet still draw those pixels as squares.

Not filtered: the preview thumbnail, and 3D, chart lines and planets, which are drawn in full resolution anyway.

## Smooth

`undither.*`, no trained model (Rasi's decision). It takes out the error-diffusion dots, then enlarges three times along the edges. `kScreenFs` pictures, the interface and the front mask only get Lanczos (`upscaling_` is 1, `cleaner_` is set).

- The kernel (`undither_kernel.inc`) is compiled twice, plain and AVX2, chosen at run time. No templates or shared inline functions in it: the linker could keep the AVX2 copy for everybody.
- `estimate`: LPA-ICI, quick, leaves some dots. `group`: two passes of NL-Bayes with the dots' measured covariance (`kDots`). `enlarge`: Lanczos, averaging along the structure tensor, clamped sharpening. On seven dithered pictures with known colours: 33.7 dB dithered, 35.1 dB cleaned. A guided non-local mean on the graphics card alone reached 33.9.
- `Cleaner` works on 32 x 32 tiles with 20 pixels around them, keyed by their colours, on low-priority threads. The estimate shows until the proper result is there. A tile keeps to its first proper picture wherever nothing within 4 pixels has changed, or walls behind moving figures would shimmer.
- Colours are cleaned without the fade (`Layers::full`, `Layers::light`), so a fade does not clean each step anew.
- Sprites are cleaned one frame at a time. Chequerboard shadows become half-transparent.

## CRT screen

With `crt` on, `frame_target` gives a window-sized texture to draw into instead of the window, and `finish_frame` draws it to the window through `kCrtFs`. Every way of showing a picture must go through both. `draw_overlay` comes after, so OpenAFU's F1 menu stays clear. The look joins two shaders (2026-12-23): ST25 Refit's `crt.gdshader` (beam-shaped scan lines, staggered dots, light in sRGB, two glows) and the first version of this one (Soft and Strong, dots that grow with the window and fade in bright parts).

- 480 scan lines, one to a game row, from three pixels a line (1440 rows). They fade out below that: from 2.6 pixels down there are none.
- Below that, Strong shades 240 lines over the finished picture. Do not draw 240 beams: each takes its colour from one row, which loses every second row (faces fall apart).
- The wide glow is kept very faint, or black areas turn grey.
- Lines, dots and glow each keep the average brightness.

 The picture is not bent: that would need the same bend in `to_game`.

## Checking

`afu-gl-test --filters <prefix> <width> <height>` shows a made-up picture (plain, layered and as a widescreen away mission with side panels) with every combination in a hidden window, saves the pictures, prints the times and fails if "off" is not the classic picture. In the game, `AFU_LAYER_SHOT="ms,file.bmp"` saves the window as shown. `AFU_SHOTS` saves the 640 x 480 picture, without the filters. Its prefix cannot contain a colon, so no `C:/`.

## Pixel-style effects

`pixeleffects=on` (off by default) draws the new transporter's light in the game's own pixels, like ST25 Refit's switch of the same name. `beamLight` in `kLayersFs` averages `energize` over 3 x 3 points of the game pixel, found through `roomAt` and `roomStep`, so it lines up with the room in every layout. The figure and its fade keep their own detail. For the 3D, **3D Resolution** at 640 x 480 is the matching setting.
