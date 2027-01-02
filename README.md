# OpenAFU

**An open-source engine for *Star Trek: The Next Generation – A Final Unity* (Spectrum HoloByte, 1995), so the game runs on modern computers without DOSBox.**

OpenAFU is a new engine written from scratch that plays the original game's own data: its rooms, scripts, conversations, voices, music and films. It aims to behave exactly like the original. It contains **no game files**: you need your own copy of the game.

## Language packs

On **Game Source**, use **Text** and **Voices** to choose a language pack or return to **Original**. The included **Deutsch (Demo)** is a partial translation for an English game copy. Try talking to Data on the bridge. See the [translator guide](https://github.com/raistlen007/OpenAFU/blob/main/assets/languages/README.md) for the catalogue exporter, custom graphics and voice recordings. In a player download, the guide is in `languages/README.md`.

If you own a translated release of the game, you can install it as a language pack for your English copy:

1. Select the English copy on **Game Source**.
2. Click **Install Language Pack** and choose the translated copy: its folder, CD drive or CD image.
3. OpenAFU shows what it found and asks before it makes the pack. Both copies stay unchanged.
4. Choose the new pack under **Text**.

The pack takes over the texts, the pictures with lettering and the film subtitles, but not the voices. It is for your own use only, so please do not pass it on.

**This is the recommended way to play in another language, especially in German.** The German release has bugs of its own. With the English copy and a German language pack you play the English version of the game with German texts, and avoid them.

## Getting started

1. Download the zip for your system from the [Releases](https://github.com/raistlen007/OpenAFU/releases) page.
2. Unzip it into any folder you like. OpenAFU keeps everything it writes in that folder (settings, saved games, log). Nothing is installed.
3. Start `openafu.exe` (on Linux: `openafu`; on a Mac: see [On a Mac](#on-a-mac)).
4. OpenAFU opens with its launcher. The first time, it asks where your game is. You can choose:
   - a **folder**: the folder where the game is installed (GOG or Steam), your CD drive, or a folder with the CD's files;
   - a **CD image**: `.cue`, `.bin`, `.iso`, Nero's `.nrg`, or GOG's `.gog`/`.inst` files.

   OpenAFU checks your choice at once and shows what it found. Press **ENGAGE** (or Enter) to begin. It remembers your choice: from then on the launcher opens ready, and Enter starts the game.

   The launcher fits your display, including widescreen and ultrawide. Resize the window or press **F11** for full screen. Use **Tab** and **Shift+Tab** to step through the pages. **UI Sound** toggles the launcher's short synthesized tones. **Motion** controls the rotating globe, orbit and panel animations. Both choices are remembered when you engage and leave in-game effects alone.

   The launcher and game each remember their window size and whether you left them windowed, maximized or fullscreen. The game starts with the launcher's settings the first time. After that you can keep the launcher in a window and play fullscreen. Press **F11** to return to your last window size.

   Choose **Classic** for the original picture or **Enhanced** for hardware rendering and gameplay improvements. OpenAFU selects Classic if OpenGL 3.3 is unavailable. Under **Enhancements**, select **Display**, **Space Combat**, **Star Maps**, **Planets** or **Gameplay**. Point at a switch for details, including what it needs if it is dimmed. **Reset All** restores the defaults on all five pages and keeps your renderer and launcher preferences.

Your original game files are never changed, and nothing is unpacked: CD images are read where they are. Saved games go into the `save` folder next to the program.

### On a Mac

The Mac version is **experimental**: players report that it works, but it has had less testing than the Windows version. It needs a Mac with Apple silicon (M1 or later) and macOS 11 or later.

1. Unzip the download and drag **OpenAFU** into your Applications folder.
2. Open it. macOS says that it cannot check the app, because OpenAFU has no paid Apple developer signature. Close the message.
3. Open **System Settings → Privacy & Security**, scroll down and click **Open Anyway**. You only do this once for each version.

On a Mac, OpenAFU keeps its settings, saves, log, language packs and textures in `~/Library/Application Support/OpenAFU`, not beside the app. To get there, choose **Go → Go to Folder** in the Finder and paste that path. Wherever this page says that something is beside the program, look there (only the `Enhancements` folder is inside the app). Replacing the app with a newer one leaves those files alone.

Mac keyboards need **fn** for the function keys, such as **fn+F11** for full screen. If macOS uses F11 itself, the green button of the window does the same.

## Widescreen

In Enhanced mode, resize the window or press F11 to use your display. You can drag a dialogue box by its frame to either side. Click the box there to continue, or click a choice to select it. Empty space beside the room ignores clicks. The original films stay centred at 4:3. The new cutscenes fill the screen.

The **Wide Canvas** switch under **Enhancements → Gameplay** controls this feature. OpenAFU remembers wide speech and choice positions in the companion file when you save. The original game still gets positions that work in its 640 × 480 picture.

## Ship controls

Press **F11** to fill the current monitor with a borderless desktop window. Press it again to restore the window or return to maximized mode. The launcher and the game remember their display settings separately.

With **Wide Canvas** and **Side Controls** enabled, the bridge and viewscreen use a compact lower console at 16:9 and fixed side consoles on ultrawide displays. 16:10 and 3:2 screens show the 16:9 layout with a thin bar above and below. Click **Previous Destinations** to open the full list. Scroll with the wheel or arrows, then click an entry. On ultrawide, click the thumbnail or its label to change views.

In the transporter room, click a portrait, an empty slot or a pad to choose the away team. Select a pad in the picker and click an officer to assign them. Choosing an officer already on another pad swaps the two positions. Click the equipment tray to move items between the ship and the away kit. Close either picker with **Done** or **Esc**. The beam-down map and energize sliders stay visible.

The same widescreen settings apply to incoming hails and the ship's stations.

- **Tactical** switches between **Full** and **Split** with the upper-right button or **Insert**.
- **Astrogation** shows one chart at a time. Use **Galaxy**, **Sector** or **System** to change charts.
- **Library** wraps articles to the available width. Use the mouse wheel over the article or topic list to scroll. Ultrawide keeps the primary core alongside an open branch.
- **Engineering** shows one system tab at a time. Drag a gauge to adjust it.
- **Holodeck** lists films you've seen. Select a title, then click **Play** or press **Enter**. The wheel and scrollbar browse the list without changing the selection. The arrow keys, **Page Up**, **Page Down**, **Home** and **End** change the selection.

## Upscaling and CRT screen

Both are under **Enhancements → Display** and are off by default. You can combine them. They need Enhanced mode.

- **Upscaling** changes how rooms, characters, panels, dialogue and films are enlarged. **Lanczos** is smooth and natural. **xBR** turns stair-steps into clean curves, like a drawing. It suits people and lettering best and can make the dithered backgrounds look painted. The ships, planets and star map lines are not affected, since they are already drawn in full resolution.
- **CRT Screen** gives the whole picture fine scan lines, coloured dots and a soft glow, like a 1990s monitor. Choose **Soft** or **Strong**. It looks best in a window at least 1440 pixels high. In a smaller one, Soft leaves out the scan lines and Strong draws fewer.

## Away missions

**Enhancements → Display → TNG Transporter** starts standard beam-ins and beam-outs with descending shafts of light. A silver shimmer follows each silhouette as the sprite fades in or out. The switch defaults to on in Enhanced mode. Turn it off to restore the pixel dissolve. Classic mode and Chodak transports keep their original effects.

**Enhancements → Gameplay → Transporter Sounds** plays the sounds of beaming out and beaming in as in the TV series. The original game has the two swapped. The switch is on by default in Enhanced mode; Classic mode keeps the original's order.

**Enhancements → Display → Sprite Scaling** keeps distant characters and objects sharp. Enhanced mode draws from the full sprite at the size it appears on your monitor. When several source pixels fit inside a single screen pixel, their colours are averaged. This works in 4:3, widescreen and ultrawide. Turn it off for the original scaling.

With Wide Canvas and **Side Controls** on, the room fills the height of a widescreen window. Click a portrait on the left to select a crew member or press **Space** to cycle through the team. The action buttons, computer and communicator are below the portraits. The phaser settings appear on the left at 16:9 and below the inventory on ultrawide displays.

The right panel shows 12 slots at 16:9 or 24 at 21:9. Right-click an item to switch between the eye (**Look**) and the hand (**Use**), then left-click to perform the action. You can also choose Look or Use on the left or press **L** or **U**.

Drag an item into an empty slot to move it. Drop it on another item or a room object to use it there. When the inventory overflows, use the wheel over the panel, the arrow buttons, **↑** and **↓**, or **Page Up** and **Page Down**. Hold a dragged item over a scroll button to reach more slots.

**Enhancements → Gameplay → Hide Side Panels** (off by default) shows only the room. Move the pointer past the left edge of the room for the crew and actions, or past the right edge for the items. The panel slides in, stays while you use it or drag an item, and slides away when the pointer leaves.

Enhanced saves remember the layout, including empty spaces, when item memory is enabled. Narrow windows, Classic mode and **Enhancements → Gameplay → Side Controls** switched off use the original bottom panel.

## Dialogue choices

**Expanded Choices** is on by default under **Enhancements → Gameplay**. On the bridge, on the viewscreen and on away missions, the list grows to fit the replies in 4:3 or widescreen. Drag the frame to move it. If the list needs more room than the screen provides, scroll with the mouse wheel or the arrow buttons.

Click anywhere on a reply or press its number on the keyboard or keypad. Keys **1–9** select the first nine replies and **0** selects the tenth. You can click any replies beyond ten. Turn off Expanded Choices to restore the original list independently of Wide Canvas.

## Saved games

Press Esc and choose SAVE. In Enhanced mode, scroll down or press End to reach **+ New save**. Click it, type a name and press Enter. To replace an existing save, click its name and press Enter. Use the wheel, Page Up, Page Down, Home or End in either list.

The first nine slots are shared with the original game. Classic mode shows just those nine. OpenAFU stores additional slots as `openafu-10.sav`, `openafu-11.sav` and so on in `save/savegame`. To use one in the original, copy its .sav file into a free numbered slot in the original's save folder, for example `savegame.3`. The original displays its own name for that slot.

Enhanced mode remembers your away team member and item order. Keep the matching `.afu` files when backing up your saves. They also hold the names of extra slots. If a companion file is missing or belongs to an older save, the game uses its usual crew selection and item order.

## Keys

| Key | What it does |
|---|---|
| F1 (in space combat) | Options. Classic drawing: the original's options screen (keys, stars, resolution, radar, rendering detail), exactly as in the original. Enhanced drawing: OpenAFU's own options menu, with every enhancement switch, the original's battle settings that still change the picture (rendering detail, stars, radar, 3D resolution) and its key reassignment. Changes take effect at once and are saved. The battle is paused while either is open |
| F11 | Borderless fullscreen on/off |
| F12 | Saves a snapshot of the game for bug reports (`save/f12-….sav`) |
| 1–9, 0 | Choose a numbered dialogue reply with Expanded Choices on |
| Esc | Pause menu (save, load, options, quit), as in the original |

All other keys and the mouse work as in the original game, with two additions in astrogation: you can hold the left button on the star chart and drag to turn it (a click without dragging picks a place, as before), and with Enhanced drawing the mouse wheel brings the galaxy or sector chart nearer or takes it further away.

## Settings (`openafu.ini`)

| Line | Effect |
|---|---|
| `game=<folder or CD image>` | Your game copy (written by the launcher) |
| `graphics=enhanced` or `classic` | Renderer selected in the launcher |
| `launchermotion=on` or `off` | Animate the launcher |
| `launchersound=on` or `off` | Play console tones in the launcher |
| `launcherwindow=1280x720,windowed` | Launcher size and mode, saved on Engage or exit |
| `gamewindow=1600x900,fullscreen` | Game size and mode, saved on exit. Both windows accept `windowed`, `maximized` and `fullscreen` |
| `settings=2` | Written with the settings: only the switches you turned off (or changed) are listed; any switch not listed is on |
| `widecanvas=on` or `off` | Enhanced mode draws the background, actors and interface in layers and allows dialogue boxes in the side areas. |
| `sidecontrols=on` or `off` | Move away mission controls to the sides on wide displays. Requires Wide Canvas. |
| `hidepanels=on` or `off` | Away missions show the side panels only while the pointer is beside the room. Requires Side Controls. Off by default. |
| `tngtransporter=on` or `off` | Smooth fades and procedural transporter light in Enhanced mode. On by default. |
| `transportersounds=on` or `off` | Enhanced mode plays the sounds of beaming out and in the right way round, as in the TV series. Off: swapped, as in the original game. On by default. |
| `spritescaling=on` or `off` | Draw scaled away mission sprites directly from the original artwork at display resolution. Enabled by default in Enhanced mode. |
| `upscaling=off`, `lanczos` or `xbr` | Enhanced: how rooms, characters, panels, dialogue and films are enlarged. Off by default. |
| `crt=off`, `soft` or `strong` | Enhanced: the picture as on a tube monitor. Off by default. |
| `expandedchoices=on` or `off` | Fit dialogue replies to the available space and enable numbered shortcuts and wheel scrolling. |
| `extraslots=on` or `off` | Enhanced mode shows additional save slots. Switching this off hides them and keeps the files. |
| `remembercrew=on` or `off` | Enhanced mode remembers the selected away team member. |
| `rememberitems=on` or `off` | Enhanced mode remembers the order of carried items. |
| `pixeleffects=on` or `off` | Draws the new transporter's light in the game's own 640 × 480 pixels, so it blends in with the original artwork. Off by default. |
| `pixel3d=on` or `off` | Draws all 3D (space combat, the new cutscenes, the viewscreen and the star maps) in the game's own 640 × 480 pixels, so it blends in with the original artwork. Off by default. |
| `smoothloops=on` or `off` | Enhanced mode plays repeating background sounds without a click where they start again. |
| `resolution=full` or `game` | Enhanced: 3D at the window's resolution, or at the game's 640 × 480 |
| `antialiasing=4`, `8` or `off` | Enhanced: smoothing of the 3D's edges |
| `subpixel=on` or `off` | Enhanced: 3D shapes placed between pixels (off: snapped to whole pixels as in the original) |
| `perspective=on` or `off` | Enhanced: combat textures follow the perspective (off: the original's shortcut) |
| `truecolour=on` or `off` | Enhanced: the 3D's light, haze and see-through parts in full colour (off: the original 256 colours) |
| `smoothtextures=on` or `off` | Enhanced, full colour: textures smoothed up close and blended down far away |
| `anisotropic=on` or `off` | Enhanced, smooth textures: surfaces seen at a slant stay sharp |
| `smoothlighting=on` or `off` | Enhanced, full colour: light worked out for every point of a hull, light and haze without visible bands |
| `cleancutouts=on` or `off` | Enhanced, full colour, smooth edges: soft edges on see-through texture parts (shields) |
| `sharpstars=on` or `off` | Enhanced: combat's stars as fine points that glide between pixels |
| `starmaps=on` or `off` | Enhanced: astrogation's galaxy and sector charts drawn by the graphics card at full resolution |
| `smoothlines=on` or `off` | Star maps: lines and stars fine, smooth and exactly placed |
| `filteredpictures=on` or `off` | Star maps: the charts' pictures smoothed and exactly placed |
| `depthfade=on` or `off` | Star maps: far parts of the charts fade |
| `wheelzoom=on` or `off` | Star maps: the mouse wheel zooms the chart |
| `smoothturning=on` or `off` | Star maps: the charts turn in parts of a degree, at the original's speed |
| `planets=on` or `off` | Enhanced: astrogation's turning planet drawn by the graphics card as a round sphere |
| `smoothsurface=on` or `off` | Planets: the surface smoothed, calm towards the edge |
| `smoothspin=on` or `off` | Planets: the planet turns gliding, at the original's speed |
| `glow=on` or `off` | Not in the original: phasers, torpedoes, engines and explosions glow softly |
| `newtextures=on` or `off` | With full colour: hull pictures from the `textures` folder beside OpenAFU replace the game's (see below) |
| `planetlight=on` or `off` | Not in the original: the planet lit by its star, with a night side |
| `planetrelief=on` or `off` | With planet light: the surface's light and dark parts catch the light as heights |
| `planetair=on` or `off` | Not in the original: a glowing rim on planets with air |
| `shipmodels=on` or `off` | Not in the original: ships that have a new model in the `Enhancements` folder (the Enterprise-D and the Garidian warbird) are drawn with it in space combat |
| `newcutscenes=on` or `off` | Enhanced: films that have a new version in the `Enhancements` folder (23 films, among them the title sequence, the opening, the planet arrivals and the second finale) and the pictures on the bridge's viewscreen are drawn live with the new models, at the window's resolution and shape and with the original's sound. Off: the original films |
| `sceneresolution=full`, `1440`, `1080` or `720` | New cutscenes: the most lines a picture is drawn with before it is enlarged to the window. Lower values run smoother and ask less of the graphics card. Subtitles and lettering stay sharp |
| `modeltextures=full`, `2048` or `1024` | The new ship models' largest texture size: smaller needs less graphics memory |
| `smoothframes=on` or `off` | Not in the original: space combat drawn at the screen's refresh rate, ships and camera gliding between the game's 20 steps a second (the picture is 50 ms behind) |
| `newstars=on` or `off` | Not in the original: space combat's stars made by OpenAFU, a whole sky that turns with the view and lights the new ship models (off: the game's own stars) |
| `data=<folder>` | For developers: read the game's files from these folders instead (several lines allowed; the installed game, the CD's files and the unpacked contents of its `STTNG.ZIP`) |
| `text=on` or `off`, `difficulty=0`, `1` or `2`, `effectsvolume=` and `musicvolume=0` to `32767` | The pause menu's settings, written when it closes |
| `movies=off` | No films |
| `startup=off` | Skip the logo and opening films |

### Your own hull pictures (`newtextures=on`)

OpenAFU ships no new pictures, but it can use yours. Make a folder `textures` beside `openafu.exe`, and in
it a folder `originals`, then play a battle with full colour and `newtextures=on`: every hull picture the
game shows is saved in `originals`, named by a number (for example `1a4d575f2051b460.bmp`). Draw a better
one of any size and put it in `textures` with the same name; it is used in place of the game's from then on
(see-through where the game's is, unless your picture has its own transparency; it fades and dims with the
game's). Delete `originals` when you are done collecting.

### New ship models (`Enhancements` folder)

In Enhanced mode, space combat draws the Enterprise-D ("Big D" by Chris Kuhn) and the Garidian warbird
("D'Deridex Class Warbird" by Wholock) with new high-detail models (credits below). Only the picture
changes: the battle, its weapons, hits and timing stay the original's.
Turn it off under **Enhancements → Space Combat → New Ship Models**. Behind the battle, **New Stars** draws a
sky made by OpenAFU (stars, the galaxy's band, faint clouds) that also lights the new ships. The models live in the `Enhancements`
folder beside `openafu.exe`. Without that folder the original ships are drawn. **OpenAFU Model Viewer**
(`openafu-modelview.exe`) shows any model there: drag a `.glb` file or a ship folder onto it. Modellers
will find the rules for new cutscenes in `docs/agent-notes/cinematic-format.md` and for new ships in `docs/agent-notes/enhanced-models-asset-contract.md`.

## Community and reporting problems

Questions, ideas or a bug? **Join us on Discord: https://discord.gg/M4CFYX2zGj**

When you report a problem, please bring `openafu.log` from the program's folder (after a crash `openafu-crash.log`, if the game was started again since) and, if you can, an F12 snapshot taken right when the problem is visible. The logs hold no passwords, but they do name your system, your graphics card and the folders of OpenAFU and your game copy. Please don't share any of the game's own files.

## How it works (for the curious)

OpenAFU was built by studying the original program closely and rewriting it system by system: the away-team screens, the bridge, astrogation, engineering, conversations, films, sound and space combat. Each part is checked against the original game running in OpenAFU's own x86/DOS emulator, so that both show the same pictures and reach the same game state. Graphics, sound, mouse and keyboard go through SDL3.

The emulator is still in the source code as a developer tool, `openafu-emu`. It runs the original program (`STTNG.OVL`) itself and was used for OpenAFU's first test releases.

## Building from source

You need CMake 3.24 or newer and a C++20 compiler. SDL3 and FreeType are downloaded automatically.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

On Linux you also need the usual SDL3 development packages: X11/Wayland, ALSA/PulseAudio, and OpenGL (`libgl1-mesa-dev`). See `.github/workflows/build.yml`.

On a Mac you need Xcode's command line tools (`xcode-select --install`). The build makes `build/src/platform/OpenAFU.app`.

| Folder | Contents |
|---|---|
| `src/formats` | Loaders for the game's file formats |
| `src/game` | The engine: away-team screens, bridge, astrogation, engineering, scripts, conversations, space combat |
| `src/platform` | The programs: `openafu` (the game) and `openafu-emu` (the original program in the emulator, for developers) |
| `src/dos` | Reading the game from folders, CDs and CD images; the minimal DOS/DPMI environment for `openafu-emu` |
| `src/machine` | The x86 interpreter used by `openafu-emu` and the tests |
| `tests` | Unit tests and test runners that compare OpenAFU with the original |
| `tools` | Scripts for checking OpenAFU against the original |
| `docs` | Notes on the game's formats and the engine |

## License

GPL-3.0-or-later. See `LICENSE`.

OpenAFU's own screens use the Antonio typeface by Vernon Adams (SIL Open Font License 1.1, `src/platform/assets/Antonio-OFL.txt`; the Thin, Light, Regular, SemiBold and Bold weights are in `src/platform/assets`) and stb_truetype by Sean Barrett (public domain). The fonts of language packs are drawn by FreeType: portions of this software are copyright © 2026 The FreeType Project (https://freetype.org). All rights reserved.

The Enterprise-D model in `Enhancements/Models/Enterprise-D` is "Big D" by Chris Kuhn (Kuhn Industries), [Blend Swap #81407](https://www.blendswap.com/blends/view/81407), adapted under [CC BY-NC-SA 3.0](https://creativecommons.org/licenses/by-nc-sa/3.0/): non-commercial fan art, under its own licence (not the GPL), with its credits and changes in that folder's `README.md`. The Garidian warbird in `Enhancements/Models/Garidian-Warbird` is ["Star Trek - D'Deridex Class Warbird"](https://sketchfab.com/3d-models/star-trek-dderidex-class-warbird-4cd1e185eaa645b2ad3eeae31d0c5d0d) by [Wholock](https://sketchfab.com/wholock) on Sketchfab, licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) and modified for OpenAFU: recolored as the game's Garidian warbird, with new detail maps, dimmer lights and a slightly blunted beak. The Romulan warbird in `Enhancements/Models/Romulan-Warbird` is the same model by Wholock, under the same CC BY 4.0 licence, also modified: its green paint kept and cleaned up, a smoother head, new detail maps and lights. The USS Berlin in `Enhancements/Models/Excelsior-Class` is ["Excelsior Refit USS Enterprise NCC-1701-B"](https://sketchfab.com/3d-models/excelsior-refit-uss-enterprise-ncc-1701-b-76c9ccff44f04333b18a54265a09707c) and the USS Trial in `Enhancements/Models/Miranda-Class` is ["Miranda Class ( Miranda II Lantree Variant)"](https://sketchfab.com/3d-models/miranda-class-miranda-ii-lantree-variant-00a8549581d242318e1ddcd8b7f6b328), both by [Major Stress](https://sketchfab.com/MajorStress), renamed and adapted; `Enhancements/Models/Type-6-Shuttle` is ["Star Trek - Type 6 shuttle"](https://sketchfab.com/3d-models/star-trek-type-6-shuttle-e2ca902b9115429ab20293617a9d3317) by [octave767](https://sketchfab.com/octave767), adapted; all three under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). `Enhancements/Models/Galaxy-Dock` and `Enhancements/Models/Nebula-Class` are made from Chris Kuhn's "Big D" and stay under CC BY-NC-SA 3.0. [Scavanger](https://github.com/Scavanger) adapted these five and made the spacedock, its gate and the dock shuttle from scratch. The full lists of changes are in those folders' `README.md` files. The Garidian scout, the asteroids, the Neutral Zone outpost, the Chodak dreadnought and probe, the Mertens Station of the viewscreen, the Klingon cruiser, relay 543 and the Garidian life pod were made from scratch for OpenAFU. The Ferengi Marauder in `Enhancements/Models/Ferengi-Marauder` is ["Ferengi Marauder"](https://sketchfab.com/3d-models/ferengi-marauder-6fc27fc80c90416ea3619f00ab20b40d) by Crusty Bread, adapted under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), with its changes in that folder's `README.md`.

[Scavanger](https://github.com/Scavanger) contributed to the new cutscenes: the Enterprise's flight, the camera, the light and the planet in the arrival at Allanor, the docking film with its starbase, the films of Mertens Station, the probe's departure, the warning shot, the tractor beam, the loss of the scout, the Chodak's invasion and escape and both arrivals at the Unity Device, the arrivals at Horst III, Morassia and Shonoisho Epsilon VI, the five films of the Enterprise going to warp, the Garidian warbird's paint, the logo and notice at the start, the stars, the flybys and the last camera of the title sequence, the camera, the light and the ships' courses of the teaser, the ending with the Chodak in the glowing hall, the scene resolution setting, the subtitles over the new films and the cutscene player `openafu-cutscenes`. All of it is under the GPL-3.0-or-later, like the rest of OpenAFU, except the adapted ship models named above, which keep their own licences.

Models load with cgltf by Johannes Kuhlmann (MIT) and stb_image by Sean Barrett (public domain).

The program's icon is ["Starfleet Combadge TNG"](https://commons.wikimedia.org/wiki/File:Starfleet_Combadge_TNG.svg) by [Shisma](https://commons.wikimedia.org/wiki/User:Shisma) & [Tetryon](https://memory-alpha.fandom.com/de/wiki/Benutzer:Tetryon), licensed under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). Changes: converted from SVG to PNG and ICO at several sizes, with the small sizes cropped slightly.

*Star Trek* and *Star Trek: The Next Generation* are trademarks of CBS Studios / Paramount. *A Final Unity* was published by Spectrum HoloByte. OpenAFU is a fan project. It is not affiliated with or endorsed by any of them, and it contains none of their files.
