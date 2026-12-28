# Startup sequence — native, 2026-12-06 (commit d164ef1, local)

## The original (main/sttng.cpp)
- 0x13bd4: prints the version lines, 0x13c99 (start-up), 0x13c2e (films), then the ship loop 0x1319a (bridge; first run writes savegame.0 = the new-game state via SaveGame(-1); brdgtitl.spr over the bridge).
- 0x13c99: sttng.zip, timer, VESA, mouse; then legaleze.spr: reads 64000 bytes (0x21880(100) loop), makes a sprite (no file name, data given), picture set 0; reads 10 × 0x21880(200) (time-budgeted background reading of 2 KB pieces); picture set 1; loop: keep reading while the sprite's script position is past the data read, Esc (GetKeyAscii 0x1b) ends it, 0x13c73 runs the windows, until the sprite stops (flag 4). Then fonts, sprite list, movie.map, icon map, engineering, combat …
- 0x13c2e: teaser.fvf, title.fvf (0x1a1c6), marks shiptour.fvf seen.

## legaleze.spr
- Set 0: MASK, palette, the Star Trek logo at (323,286), TIME 20000 (1250 clock units = 4.3 s), the logo with the legal text (576x405 at (317,440)), PAUS.
- Set 1: a dark frame, two empty frames, a new palette, the stars (640x479), BSON, the music (DIGI), ~60 frames of the rainbow streak, MASK, the Spectrum HoloByte logo, MARK/SCOM pairs growing the name, the closing credit text (416 wide at (334,436)), PAUS.
- Harness timing (original at 50 MIPS): logo at 2.5 s, legal text 6.5 s, stars 10.5 s, end 20.9 s (teaser opens). Set 1 starts ~7.9 s after the logo because the file is read (and unpacked) that long; native uses that delay.
- Drawing: BSON (window flag 0x15 bit 1) keeps the screen under the window, so frames come and go over the stars; otherwise pictures stay on the screen. The logo's pictures use blank index 237: the original's decoder fills blanks with 0x0d and 0x36113 draws 0x0d as transparent — native make_picture now maps a picture's own blank index to 0x0d.
- Sprite RGBP palettes: 256 × 3 six-bit values (Room::on_palette; the away screen ignores them).

## Native (src/platform/game.cpp run_startup)
- First start only: legaleze.spr (Esc skips), teaser.fvf, title.fvf (each skippable with Esc), then the away screen (save from openafu.ini) — the bridge was not native yet at the time (it is since 2026-12-06).
- With New Cutscenes, set 0 is drawn from `Enhancements/Cinematics/legaleze.json` (letters only; the sprite still runs and keeps the time). Set 1 is the original's. The original picture shows if the scene cannot be drawn, or if a language pack has its own `legaleze.spr`. `AFU_LEGALSHOTS` then also saves `prefix_new_<ms>.bmp`.
- openafu.ini `startup=off` skips it. Tests: AFU_NOSTARTUP, AFU_LEGALSKIP=<ms>, AFU_LEGALSHOTS="prefix:ms,…", AFU_LEGALTRACE.
- Checked against the harness pictures every 0.5 s: same pictures in the same order; set 1 runs ~9 s natively vs ~10.5 s in the 50-MIPS harness (machine speed, as with walking).
