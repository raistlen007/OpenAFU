# Changes

## Unreleased

- **New Cutscenes** has four more films, the arrivals at Allanor, Morassia, Horst III and Shonoisho Epsilon VI. Their planets are drawn anew, with mountains, clouds, air and a night side, sharp on any screen. The ship's course and the sound are the original's.
- Enhanced mode draws the Garidian warbird in space combat with a new high-detail model, colored like the one on the game's viewscreen ("Star Trek - D'Deridex Class Warbird" by Wholock on Sketchfab, CC BY 4.0, modified; credits in `Enhancements/Models/Garidian-Warbird`). Only the picture changes: weapons, hits, damage and timing stay the original's. **Enhancements → Space Combat → New Ship Models** turns it off.
- **New Cutscenes** also covers the chase that opens the story: the warning shot, the Enterprise crossing the tractor beam and the loss of the scout are drawn live in 3D, with the original sound. The same goes for the bridge's viewscreen while it shows the warbird, the scout or a planet (Allanor, Morassia, Horst III, Shonoisho Epsilon VI and the nameless ones). Tactical shows the scout in the warbird's tractor beam as long as the story has it there; it is a picture only and changes nothing in the battle. Where the scout's model is not installed, the original films and pictures show.
- **New Cutscenes** draws the Romulan warbird: live on the bridge's viewscreen, and in the film of the attack on Outpost Gamma One Five, with a new outpost, asteroids and the original sound ("Star Trek - D'Deridex Class Warbird" by Wholock on Sketchfab, CC BY 4.0, modified; credits in `Enhancements/Models/Romulan-Warbird`). The film follows the original more closely: the fleet turns past the camera and through the asteroids, and the attackers fire straight ahead at the outpost.
- The Enterprise-D has a new finish, in space combat and in all new cutscenes: painted panels that catch the light differently, detailed hatches, varied cabin lights, a soft light on the hull around the registry, a complete NCC-1701-D on top of the saucer, finer hull plating, no gap between the saucer and the rest of the ship at the back, and new deflector, collector and engine lights, with all three impulse engines glowing red (credits and changes in `Enhancements/Models/Enterprise-D/README.md`).
- **New Cutscenes** needs much less of the graphics card, above all at 4K: the nebula, the galaxy and the comet of the title sequence, where weaker cards stuttered, are drawn up to ten times faster, and the ships in all films up to a third faster. They look the same. If a card still cannot keep up, only the soft clouds in the background get a little coarser instead of the film stuttering.
- The title sequence moves more smoothly: the first picture fades in with the camera already under way, the first shot has a still, distant Milky Way, the galaxy, the comet and the camera's flight into its tail follow the TV series' titles, the planet casts its shadow on its rings, and the stars stay far behind until the camera leaves for the Enterprise, and one long, even turn leads from the ringed planet to the Enterprise. The ringed planet's lava has finer crust, cracks and glowing hearts. All three impulse engines of the Enterprise glow there. The Enterprise's two long shots follow their originals: she flies straight and level while the camera moves around her, on her arrival as in the TV series' titles, and in the last long sweep as in the game's own film, over the bridge, down behind her and below until she goes to warp.
- The arrival at Allanor follows the original film's camera and course, over a cloud-covered planet. The Enterprise's flight, the camera, the light on the ship and the planet, which the bridge's viewscreen and the film of the Chodak's escape show too, are by [Scavanger](https://github.com/Scavanger).
- **New Cutscenes** now also play with a language pack that has subtitles, such as the German one. The subtitles show over the new pictures. Until now the original film played instead. By [Scavanger](https://github.com/Scavanger).
- New under **Enhancements → Display**: **Scene Resolution** sets how many lines the new cutscenes are drawn with (full, 1440, 1080 or 720) before they are enlarged to the screen. Fewer lines run smoother and spare the graphics card. Lettering and subtitles stay sharp. By [Scavanger](https://github.com/Scavanger).
- For developers: `openafu-cutscenes` plays the new cutscenes with the original films beside them. By [Scavanger](https://github.com/Scavanger).
- Starbases repair the ship again. Flying to Starbase 45 or Starbase 131 now plays the docking film, brings the starbase on the viewer and repairs every system, as in the original. OpenAFU had taken the starbase for an ordinary star system and only went into orbit. Tactical shows the starbase while the ship is there.
- The Garidian and Romulan warbirds stand up to a close look, as in the film where the Enterprise crosses the tractor beam: the inner sides of their wings, their warp engines and their heads have real hull plates, with pipes, deep glowing warp grilles and sharp rows of windows.
- **New Cutscenes** draws the Chodak dreadnought, a new model made from scratch: live on the bridge's viewscreen, in the film of the attack on Outpost Delta Zero Eight, where every shot heard is now seen, and in the film of its escape from Allanor, with Brodnack, his eyes glowing orange-red, behind his window. The sound is the original's.
- **New Cutscenes** draws Mertens Station anew: the burning station with its pulsing core in the film of the Enterprise's arrival and in the film of the Chodak probe, with the original sound, and live on the bridge's viewscreen, burning and later calmer. Sparks burst from its torn edges and broken conduits, and the hull hides what is behind it. The Chodak probe has a new model too.
- **New Cutscenes** draws the stars on the bridge's viewscreen anew, sharp on any screen: still stars in open space and behind the ships and stations that keep their original pictures, and star streaks at warp, also when leaving a battle. The streaks follow the ship's speed: short and slow at warp 1, long and fast at warp 9, with a smooth change when a new speed is ordered.
- **New Cutscenes** draws the ship shots of the opening film anew: the Enterprise at warp, the Garidian scout, the warbird that uncloaks behind it and the tractor beam. The scenes on the bridge stay the original film, and picture and sound keep their places.
- **New Cutscenes** draws the arrivals at the Unity Device: the clouds of the nebula that part before it, and the flight over its surface of dark strands and glowing signs, with its ring of light and the red star, all made from scratch. The bridge's viewscreen shows it live. The ship's course and the sound are the original's.

## 0.3.2-alpha

- Windows: started from a command line such as PowerShell, OpenAFU no longer writes over the prompt. Its message about the update check goes to `openafu.log`.
- Background sounds on away missions, in astrogation and in the library computer now repeat from the same place as in the original. They used to start over from their quiet beginning, so the sound dipped each time round.
- Enhanced mode: repeating background sounds, such as the bridge's hum, no longer click where they start again, as they do in the original (**Enhancements → Gameplay → Smooth Loops**).
- Wide screens, astrogation's system view: systems with many planets are no longer cut apart, the star's magnitude shows whole, the planets' line reaches the star, and the pointer no longer shows twice around the turning planet. The thin line left of the planet is gone.
- New under **Enhancements → Display**: **Pixel-Style Effects** draws the new transporter's light in the game's own 640 x 480 pixels, so it blends in with the original artwork. The figures keep their smooth fade, and the timing is the same. Off by default.
- OpenAFU has an icon: a Starfleet combadge, in the window, the taskbar and on Windows also on `openafu.exe`.
- **Install Language Pack** in the launcher installs a finished language pack, or makes one from a translated release you own (its folder, CD or CD image), after asking.
- Language packs can use all accented letters of Western European languages, not only the German ones. The conversation replay is shown in the pack's language too.
- Language packs now also cover the texts on consoles in away missions, the star charts, engineering, and more of the bridge's labels. Packs made earlier from a translated release lack these: make the pack again to get them.
- Packs made from a translated release now include its pictures: the lettering and buttons of the pause menu, astrogation, the computer, engineering, Tactical and the tricorder. Make the pack again to get them.
- Films can have subtitles from a language pack (`films/teaser.srt`, the common SubRip format). The German and French releases bring subtitles for 13 films, and packs made from them include these. **Text Off** in the pause menu hides them. The holodeck's film titles are translated too.
- German language packs now also translate the texts only OpenAFU has: the tooltips and side panels of away missions (Look, Use, Talk, Walk, Put back ...), the wide consoles, and the requests when the ship is hailed. Packs you already installed get them without being made again; a pack's own translations win.
- Capital umlauts and accents in the library computer's list are shown as capitals with a language pack.
- Tactical now shows its messages, maneuvers, ship systems, key names and options in the pack's language. German packs have these at once; make a pack from another translated release again to get them.
- The launcher and the F1 menu of Enhanced combat are available in German, with the descriptions of all enhancements. The launcher changes with the language chosen under **Text**. Translators find the texts in the export under `launcher`.
- The transporter room shows the names of crew and equipment in the pack's language.
- Space combat no longer stops at the first key press with German copies of the game that lack some of its model files. The names of keys and actions on its F1 screen are complete again.
- The last row of switches in combat's F1 menu is no longer covered by **Defaults** and **Resume**.
- The new `afu-lang` program makes a language pack from a translated release you own: conversations, descriptions, object names, actions, the library computer, consoles, star charts, engineering, the program's labels, pictures and film subtitles. See the translator guide in `languages/README.md`.
- New under **Enhancements → Display**: **Upscaling** smooths enlarged rooms, characters, panels, dialogue and films with Lanczos or xBR. **CRT Screen** adds the scan lines and glow of a 1990s monitor. Both are off by default and need Enhanced mode.
- New under **Enhancements → Display**: **New Cutscenes** draws films of the Enterprise anew with the high-detail model, sharp on any screen shape and as smooth as your monitor allows. They keep the original's ideas, length and sound, with new, calmer camera moves. The first are the title sequence and the five warp sequences; all other films play as before. On by default, in Enhanced mode only.

## 0.3.1-alpha

- Choose text and voices independently in the launcher. OpenAFU now reads optional PO translations, captions for standalone announcements, bitmap graphics, fonts and WAV or VAC recordings. Includes a partial German example and a template exporter for translators.
- Tactical now opens with the German CD release (issue #7). An unrecognized game program now returns to the bridge with a message instead of crashing during combat cleanup.
- Bug reports now include the Git commit and GitHub Actions build number in `openafu.log`. Away missions also log crew positions, floor regions and health.
- On Frigis, changing the floor pattern now checks where each crew member is standing after a room change or reload. Crew on the main platform stay safe.
- Beaming up restores the crew to full health for the next away mission. Saving and loading also preserves recovery from a stun.
- Enhanced mode draws the Enterprise-D in space combat with a new high-detail model ("Big D" by Chris Kuhn, CC BY-NC-SA 3.0; credits in `Enhancements/Models/Enterprise-D`). Only the picture changes: weapons, hits, damage and timing stay the original's, and other ships keep their original look. **Enhancements → Space Combat → New Ship Models** turns it off; **Model Textures** trades detail for graphics memory. Ships without a new model, or with a missing or damaged one, are drawn as before.
- Space combat in Enhanced mode has a new sky made by OpenAFU: thousands of stars at fixed places, the galaxy's band and faint coloured clouds, turning with the view (**Enhancements → Space Combat → New Stars**; off brings back the game's stars).
- On wide screens, the Tactical station now draws the battle over its whole viewscreen at the screen's own resolution: no empty bands above and below, and no blocky scaling. The full view now ends on the PHASERS / BOTH / TORPEDOES buttons at the bottom of the panel instead of floating mid-panel, and no thin line crosses the viewscreen any more (the Tactical header's edge was being read into the battle picture's top row).
- `openafu.log` now says why a battle ends in a warp: when the officer you delegated to takes the ship away from an enemy about to self-destruct (or from a much stronger enemy at close range), as the original's tactics do, and when a computer ship starts its self-destruct.
- Ultrawide Tactical station: ALERT STATUS now sits in the left column under the CONN controls, and the right column, now only as wide as its buttons need, gives the split and full views more room; its grey matches the panel behind the DELEGATE and BRIDGE / ENGINEERING buttons.
- When the ship goes to warp in battle, the bridge viewer with the warp streaks now shows whole, as in the original, instead of being cut into the wide Tactical station's panels. The station returns with the console. `openafu.log` names the screen picture combat shows (`combat: screen picture ...`).
- Space combat moves smoothly at your screen's refresh rate (**Enhancements → Space Combat → Smooth Motion**). The battle still runs at the original 20 steps a second; between steps, ships and the camera glide from one position to the next, and camera cuts change at once. The picture runs one step (50 ms) behind. `openafu.log` reports every 10 seconds of battle how many game steps and pictures were shown and how often the camera shot changed.
- The new ship models are lit like ships in space: the game's light as a strong key light that casts the ship's own shadows, a cool outline light from behind, and ambient light and reflections from the new sky. Engines, Bussard collectors, windows and running lights glow, and the game's phasers, torpedoes and explosions glow through the same pass. The models and the sky are loaded when the game starts, under a loading picture, so battles begin without a pause.
- The launcher checks for a newer OpenAFU release when it opens. If there is one, a pop-up says so and offers its release page, and the bar at the top stays a link to it. Nothing is downloaded; drafts are not offered. **Game Source → Update Check** turns it off, and then nothing is sent at all.
- **Load Game** in the launcher lists your saved games, newest first, with when each was saved, and starts straight from the one you pick, as the pause menu's Load does (no opening films). Your extra save slots show in Enhanced mode, as in the game.
- New weapon effects in Enhanced space combat (**Enhancements → Space Combat → New Weapon Effects**). Phasers fire as glowing beams with a white-hot core; from the new Enterprise-D they start at its nearest phaser array. Torpedoes are red stars with five or six sharp spikes that keep changing direction as they fly. A shield hit flashes where it struck, sends a ring of light across a bubble around the ship and fades, in the ship's own shield colour (blue on the Enterprise, green on the Romulan Warbird). Where and when each appears is still the original's: only how it looks has changed.
- New for modellers: OpenAFU Model Viewer (`openafu-modelview`) shows a model, a ship folder or a cinematic scene with the new renderer and lists problems in the files. The rules for new ship models are in `docs/agent-notes/enhanced-models-asset-contract.md`.

## 0.3.0-alpha

### Widescreen and controls

- The bridge, viewscreen, transporter room and ship stations now have layouts for 16:9 and ultrawide displays. The transporter room lets you swap crew between pads and move equipment between the ship and the away kit.
- Away missions use the full window height. Pick a crew member on the left and manage inventory on the right. Drag an item to an empty slot to move it or onto another item to use it.
- Move dialogue boxes into the side areas. Expanded Choices fits more replies on screen, supports scrolling and lets you press **1–9** or **0** for the first ten replies. It also works in 4:3.
- The launcher and game remember their window sizes and fullscreen settings separately. **F11** toggles borderless fullscreen. Launcher animation and sound have independent switches.

### Graphics and saves

- Enhanced mode draws scaled characters and objects from their full sprite artwork, reducing shimmer as they move into the distance.
- Standard transports now use staggered filaments, a silver shimmer and a gradual fade. Turn off **Enhancements → Display → TNG Transporter** to restore the original dissolve. Classic mode and Chodak transports keep their original effects.
- Enhanced mode adds named saves beyond the original nine slots. Companion `.afu` files remember the selected crew member, inventory arrangement and dialogue positions without changing the original save format.

### Fixes

- Fixed a brief return to the 4:3 layout during course changes and beam-down transitions.
- Kept console messages aligned with the room artwork on widescreen displays, including the warning on Cymkoe IV.
- Shortened the descent for low objects such as the cable on Cymkoe IV, keeping the strands at the same speed and spacing as crew transports.
- Restored the correct character pose after certain conversations, including Aelont's after leaving stasis.

## 0.2.3-alpha

- The face in the speech box talks: while a line is spoken, the speaker's head next to the text moves its mouth, and rests when the voice ends, as in the original. It used to show one still picture for the whole line. (The portrait in the away-team panel does not talk, in the original either.)

## 0.2.2-alpha

- Astrogation, Enhanced drawing: zoomed in with the mouse wheel, stars, line ends and labels of the galaxy and sector charts no longer land on the panel around the chart, where they stayed and smeared into trails as the view turned. The original draws its charts with the whole screen open to them, which is harmless at its fixed viewing distance; zoomed in, what the chart draws outside its window is now taken off again. At the original's distance nothing changes.
- People talk with their mouths again: while a line is spoken, the speaker's figure on the screen plays its talking pictures and goes back to rest when the voice ends, as in the original (the bridge crew, and anyone else on the screen who speaks). The bridge crew are now tied to their figures on the bridge as in the original, and let go when the bridge is left.

## 0.2.1-alpha

- Space combat works with the earlier English release of the game (the CD without STTNG.DIR, whose STTNG.OVL is 1,999,939 bytes). Before, combat ended the moment it began with "Combat stopped: memory fc56007c outside the arena (write)" (GitHub issue #3). The native combat keeps the original program's settings at the places the 1.01a release has them; the earlier release has them elsewhere, so OpenAFU now moves them into 1.01a's places when a battle starts. With a release OpenAFU does not know yet, combat says so plainly instead of a memory error, and the log names the game program's release when the first battle starts.
- Away missions: on a close-up screen (for example the transporter console on Cymkoe IV) the away team no longer stays standing over the picture. As in the original, the team's pictures are hidden while a close-up is shown.

## 0.2.0-alpha

- OpenAFU now runs the game in its own engine instead of running the original program in an emulator. `openafu.exe` is this new engine. The emulator version is kept for developers as `openafu-emu`. It now always shows the original game exactly as it was, with no graphics-card drawing or other enhancements; those are in `openafu` only.
- The launcher: shown on every start. Its GAME SOURCE page asks for the game's folder, CD drive or CD image, checks it at once and remembers it (CD images are read in place, as before); with a working copy remembered it opens ready, and ENGAGE or Enter starts the game. Holding Shift is no longer needed.
- The launcher's ENHANCEMENTS page: Classic or Enhanced drawing. Enhanced draws the window with the graphics card (OpenGL 3.3). Without OpenGL 3.3 OpenAFU uses Classic by itself, and the log says which drawing is in use.
- Enhanced drawing, space combat: the ships, beams and shields are drawn by the graphics card at your screen's resolution, with smooth edges (4× or 8×), shapes placed between pixels and perspective-correct textures, using the game's own models, textures, lighting and colours. The panels and text stay the original art on top. Each of these has its own switch on the ENHANCEMENTS page. The game, its timing and saved games are exactly the same as in Classic.
- Enhanced drawing, space combat, full colour: light, distance haze and see-through parts worked out in millions of colours from the same rules the game's 256-colour tables were made with, so hulls are shaded without bands, with the light worked out for every point from the ships' own shapes and lights; textures smoothed up close and blended down with distance (no sparkle), sharp on slanted surfaces; shields and other see-through texture parts with soft edges. Each can be switched off on the ENHANCEMENTS page.
- Astrogation: hold the left button on the star chart and drag to turn the view with the pointer (it also stops the automatic turning). A click without dragging picks a place exactly as before, now when the button comes up. Works in Classic and Enhanced drawing; saved games keep whole degrees, as the original.
- Enhanced drawing, space combat: the stars are fine round points that glide smoothly between pixels as the view turns.
- Enhanced drawing, astrogation: the galaxy and sector charts are drawn by the graphics card at your screen's resolution: fine smooth grid and course lines, round stars, smoothed pictures of stars, ships and stations, all exactly where they are. The mouse wheel zooms the chart (clicks pick what you see), the charts turn smoothly instead of a degree at a time, and far parts can fade. Each has its own switch in the new STAR MAPS group on the ENHANCEMENTS page; the game and saved games are unchanged.
- Enhanced drawing, astrogation: the turning planet is drawn by the graphics card as a round sphere at your screen's resolution, from the very surface the original makes, with a smooth edge, a smoothed surface and gliding spin. Switches in the new PLANETS group.
- Extras not in the original: GLOW in combat (phasers, torpedoes, engines and explosions glow; the panels do not); a planet's SUNLIGHT with a night side, its RELIEF, and an ATMOSPHERE rim on worlds with air.
- NEW TEXTURES: hull pictures of your own, from a `textures` folder beside OpenAFU, used in place of the game's (any size); OpenAFU can save the game's pictures there for you to start from. None come with it.
- The ENHANCEMENTS page shows what the setting under the pointer does at the top, so all groups fit beside the EXIT and ENGAGE buttons.
- Every enhancement is now on unless you turn it off, the extras (glow, new textures, planet sunlight, relief, atmosphere, depth fade) included. `openafu.ini` keeps only the switches you changed, so the rest follow the defaults; the launcher's DEFAULTS button turns every switch back on (Classic or Enhanced stays as chosen).
- The ENHANCEMENTS page is divided into sections, each with its own tab: GRAPHICS for now, so that later enhancements that are not about drawing get sections of their own.
- F1 in space combat, Classic drawing: the original's options screen, which was missing ("routine 97e30 not supplied"). Key reassignment, stars, resolution, radar, rendering detail (Gouraud shading and texture mapping), DEFAULT / CANCEL / USE and the turning ship, exactly as the original, checked against it; it reads and writes `savegame\options.dat` as the original does, and the battle is paused while it is open.
- F1 in space combat, Enhanced drawing: OpenAFU's own options menu over the paused battle, in the launcher's style. Its pages: each section of the enhancements (every switch of the ENHANCEMENTS page), BATTLE (the original's rendering detail, stars, radar and 3D resolution) and CONTROLS (the sixteen flight keys; click one, press its new key). Changes take effect at once: the switches are saved in `openafu.ini`, the battle settings and keys in `savegame\options.dat` as the original saves them.

## 0.1.2-alpha

- Fixed a freeze: the game could get stuck on a black screen, for example when moving to another screen on an away mission. It happened when OpenAFU skipped one of the game's waiting loops just as the game briefly paused its interrupts; nothing could then wake it up. OpenAFU now only skips waiting while interrupts are on.
- Other game versions (for example the German 1.0a): OpenAFU now finds the game's clock in any version of the program. Before, it watched the place where the English 1.01a keeps it, which in other versions holds something else. Waiting screens now skip properly there, and the game gets the processor time it expects.
- The log says where the game clock was found.

## 0.1.1-alpha

- Works with CD releases that have no STTNG.DIR next to STTNG.ZIP: OpenAFU now makes that file itself, in memory, from STTNG.ZIP. Before this, it said "the CD's STTNG.ZIP and STTNG.DIR are missing".
- If the game program is a version OpenAFU doesn't know, space combat is left to the game's own drawing instead of risking a crash. The log says which program version was found.

## 0.1.0-alpha (first test release)

- Runs the original *A Final Unity* (`STTNG.OVL`) in OpenAFU's own x86/DOS environment, with no DOSBox needed.
- Finds the game by itself in a folder, a CD drive, a CD image (`.cue`/`.bin`/`.iso`) or the GOG release. You choose it on the first start; hold Shift while starting to choose again.
- Space combat is drawn by the graphics card (OpenGL 3.3) at the window's resolution, with smoothed edges. It uses the original textures, lighting and colours. Switch it off with `hires3d=0`.
- The title card can be skipped with any key or click. The logo and films still play. To keep the original behaviour, use `skip_title=0`.
- Resizable window and borderless fullscreen (F11 or Alt+Enter).
- Sound Blaster music, sound effects and speech.
- Saves, settings and logs are kept next to the program. F12 takes a snapshot for bug reports.
- Windows (64-bit); Linux (experimental, untested).
