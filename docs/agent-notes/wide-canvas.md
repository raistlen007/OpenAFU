# Wide canvas in Enhanced mode

The original 640 × 480 room starts at (0, 0). Left of it, x is negative. Right of it, x starts at 640. The display is always 480 logical rows high. At 21:9 the canvas spans x = -240 through 879. The margins use complete logical columns, with a defensive limit of 4096 columns total for extremely short windows.

## Adding a screen

Use `sprite::Layout::bounds` to choose Room, Canvas, Left or Right. Bounds have an inclusive start and an exclusive end. Use the same placed rectangle for drawing and hit testing. A screen that wants a control in a margin must route its click before the room fallback in `game.cpp`. The margins accept floating boxes and their scroll buttons. Use `AwayView` and `ShipView` to map wide controls and room clicks back to game coordinates.

`AwayView::slide` moves the side panels out towards the window's edges (`hidepanels=on`, timed by `away::AutoHide`). `AwayView::pixel` and the shader use the same offset, so clicks always meet what is drawn. `AwayView::margin` tells which side of the room a point is on, panel or not.

Side controls need `Layout::kControlsPad` columns beside the picture, which a window has from about 16:9. With side controls on, `Layout::fit(..., compact = true)` gives narrower windows down to about 3:2 (16:10 laptops, MacBooks) the 16:9 layout: as wide as the window, with bars above and below, so `Layout::y` is not 0 there. `GlView::set_compact` keeps drawing and the pointer on the same layout. Films and the new cutscenes don't use it and still fill the window.

## Rendering

The enhanced path copies the original room background and records the sorted sprite and effects pass. Scripted screen text stays in the room plane so it lines up with instruments in the 400-row away view. Dialogue, windows and the pointer use the 480-row interface plane. Use `Canvas::put` for writes. A direct assignment to `pixels` alone bypasses the layer. A covered pixel stores its palette index plus one, so transparent pixels and opaque index zero are distinct. This also preserves coverage where a character matches the colour underneath.

The 640-wide CPU picture is still produced for transitions and reference tests. Wide stations compose their panels in `Layers::sides`. During wide transitions the displayed frame can remain on screen while scripts run. Classic uses the original canvas. Enhanced sprite scaling and transport effects can use layers even with Wide Canvas off.

The OpenGL shader resolves each plane against the current faded palette and combines them in RGB at drawable resolution. `SpriteProjection` maps full-resolution actors and their beam margins into each view. The beam uses the local sprite height for its travel distance and the room scale for speed on low objects. Preserve depth ordering and the overlay insertion point in `room.cpp`.

## Expanded conversation choices

Only the script runner's reply list uses `layout_expanded_choices`. Classic, `expandedchoices=off`, replay and holodeck lists use the original layout. The enhanced list works with `widecanvas=off` too. Wrapped rows store their script index and vertical offset. Number keys select by script index, independently of wrapping and scrolling. Reserve space for the original arrow art on overflow. A change of canvas width rebuilds the rows and tries to keep the first visible reply.

To test the bridge with an isolated English save, set `AFU_SAVE=0`, `AFU_SPEED=4`, `AFU_SWEEP_MANUAL_CHOICES=1` and point `AFU_SWEEP` at a file containing the following steps. The driver skips spoken lines and leaves replies to the normal controls.

```text
limit 90
wait 2
click 130 130
wait 40
end
```

Capture the list at 11000 ms. With `AFU_CLICK=12000,3050,0`, Picard should order Worf to lock phasers and hold fire. At 1120×480, clicking at (390,362) should select the same reply. With the feature off, the number key should leave the original list open.

## Checks

Use a copy of the save files under the build directory, with `AFU_SAVEDIR` pointing to that copy. Set `AFU_GLCHECK=1` to compare GPU window pixels with the reference picture and the side strips. The log reports mismatched frames and pixels. Readback is expensive, so leave it off during normal play.

- `AFU_WINDOW_SIZE=1120x480` tests 21:9. Also check 960x600 for 16:10, 1920x1080 for fractional scaling, 1281x719 for odd dimensions and 640x800 for top and bottom bars.
- `AFU_LAYER_SHOT=1600,wide.bmp` saves the next layered window at 1600 ms. `AFU_SHOTS` still captures the reference picture and ends a test.
- With `AFU_SAVE=0`, startup skipped and the English new game, use `AFU_CLICK=1010,4103,303;1180,1740,234;1350,5740,234;1850,740,265` to drag the opening speech box to the right and advance the line from outside the room.
- Test the same save at 4:3 and with Wide Canvas disabled. The room should be usable even if the matching companion has negative coordinates.
