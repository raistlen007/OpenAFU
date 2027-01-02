# Upscaling and CRT screen in Enhanced mode

Settings: `upscaling=off|lanczos|xbr`, `crt=off|soft|strong` (`GraphicsSettings`, both off by default). `Display::set_filters` hands them to `GlView`, and keeps both off while `AFU_GLCHECK` compares pictures.

## Upscaling

It works on the game's own pixels, so it sits in the shaders that enlarge them, not after them. `kScale` in `gl_view.cpp` is a GLSL template: `scaler(name, body)` makes `fetch<name>` (one texel, premultiplied colour) and `scale<name>(position, texels per pixel)` from it. Palette indices are resolved before filtering.

- `kScreenFs` (`present`): films, logo, transitions, unlayered pictures.
- `kLayersFs` (`present_layers`): the room with its actors, the side panels and the interface, each filtered on its own. The interface keeps its coverage, so its edges blend with what is behind.
- Off uses the whole-number texel positions, which are exact at every window size. A picture shown reduced keeps its nearest texels.
- Lanczos has two lobes and is held within the four nearest texels (no rims). xBR follows Hyllian's published edge rules, levels 1 and 2, and is our own code.

- `layers.scaled` sprites: `scaleSprite` when enlarged, still `spritePixel` (exact area average) when reduced. `scaleFront` is the shape of what stands in front of the sprite in the room, so that edge is soft too.
- `draw_scene`, `draw_chart`, `draw_planet`: the picture below goes through `draw_upscaled(screen_prog_)`. What the game drew over it (panels, lettering, pointer) is gathered in `over_rgb_` and blended by `draw_over`. With upscaling off, the chart and planet still draw those pixels as squares.

Not filtered: the preview thumbnail, and 3D, chart lines and planets, which are drawn in full resolution anyway.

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

`pixeleffects=on` (off by default) draws the new transporter's light in the game's own pixels, like ST25 Refit's switch of the same name. `beamLight` in `kLayersFs` averages `energize` over 3 x 3 points of the game pixel, found through `roomAt` and `roomStep`, so it lines up with the room in every layout. The figure and its fade keep their own detail.

`pixel3d=on` (off by default) does the same for all 3D. `PixelLook` (`pixel_look.cpp`) averages a finished picture over each game pixel (`PixelGrid`) and puts it back as squares, so the anti-aliasing and every effect stay in. It averages light (squares of the stored colours), or the stars would fade away. Where it runs:

- Films and stills: `Cinematics`, after the scene and its lettering, before the subtitles. The pixels are those of the 4:3 screen and go on to the sides.
- Combat and Tactical: `GlView::draw_scene`, in each view, before the game's panels, text and pointer.
- The main viewer: `GlView::present_layers`, on the grid of the bridge's picture.
- Star charts and the turning planet: simply drawn at 640 x 480, since their lettering is part of the chart.

Passages that show the original film and the away missions' sprites are left alone. `openafu-cutscenes --pixels` shows it without the game.
