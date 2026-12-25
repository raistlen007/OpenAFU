# Astrogation — native port notes (2026-12-06)

Entry: main loop 0x1319a room 4 → 0x4828f(6 shorts target or -1). Code: astro/astro.cpp 0x44776–0x5524d (+ handlers 0x42d80–0x44776 "phasanim" boundary), astgrid.cpp 0x52454–0x5402d, universe.cpp/fractal.cpp 0x58614–0x5d100, travel 0x63929–0x63e00. Concatenated decomp: Study/build/fx/src/astro.c, astro2.c, fractal.asm, selgrid.asm. Arg extractor for calls: device /tmp/cs/ca.py ADDR SIZE (names in /tmp/cs/names.txt). Native: src/game/astro/{universe,planets,astro,fractal}.cpp; preview glue in src/platform/game.cpp.

## Data
- astro.db (0x5b678): 0x200 sector headers × 0x24 (int index, nsys +4, nthings +8, nlistA +0xc, alignment +0x10 (0 Fed, 1 Rom, 2 neutral zone, 3 Z'Tarnis, 4 nonaligned; identical to the region table 0x16068c), runtime ptrs +0x14 systems/+0x18 things/+0x1c listA, +0x20 text offset or -1); then systems × 0x44, things × 0x28, then count A, count B, list A × 0x24, list B × 0x24, string pool (offsets relative to it).
- System 0x44: +4 short id (index into the charted flags), +6 kind (0x20 star), +8 seed, +0xc/+0x10/+0x14 x,y,z light years (universe 0..160), +0x1c name, +0x20 flags (1 white dwarf, 2 binary, 4 has list-B place, 8 that place is 0x83, 0x10 inhabited), +0x22/+0x23 bytes set from the list-B place (planet index, kind), +0x24 star class (/10 → OBAFGKM), +0x26 absolute magnitude ×10 (also scales orbits), +0x30 catalogue name (shown as "name ( it )", used for planet names), +0x34 "n,Name" planet override, +0x38 "n,text" planet text override ('m' = the unit's), +0x3c planets (runtime), +0x40 list-B place.
- Thing 0x28: +4 id, +6 kind ('@'..'F' hazards, 0x49 hidden), +8 seed, +0xc xyz, +0x1c name, +0x20 short zone radius.
- List A: +4 id, +6 kind (0x80.. units), +8 seed, +0xc xyz, +0x1c name, +0x20 int sector. List B: +0x20 short sector, +0x22 byte system, +0x23 byte; its +0xc.. hold the orbit (s, m, h).
- sector.ast: one name per line (\r\n).
- Save block 1 (ast_stat.dat, 9596 bytes) = the ship: +0 start clock, +4 ETA days (float), +8 progress (float), +0xc travelling, +0x10 speed, +0x14 position (LY), +0x20 start, +0x2c destination, +0x38 orbit in system (s, m, h), +0x50 destination orbit, +0x5c..+0x66 where it arrived (6 shorts) and +0x6a its kind, +0x68 destination system id, +0x6c..+0x76 destination selection, +0x7a its kind, +0x7c destination name (0x13 + flag +0x8f: no alignment voice), +0xbc 0x180 bytes fractal state, +0x23e mode (0 warp, 1 impulse), +0x240 journey length (LY, int); then +0x25c the view state 0x210258..0x2102dc (offset = address − 0x210258 + 0x25c), +0x6e2 charted flags (u16 per system id: 1 charted, 2, 4 seen, 8 scanned, 0x10 story, bit 5+n planet n scanned).
- View state: 0x210259 info tab, 0x21025a mode, 0x21025b view (0 galaxy, 1 sector, 2 system), 0x21025c warp speed 500 (100..990), 0x210260 impulse 1..10, 0x2102bc angle A, 0x2102be angle E, 0x2102cc known filter, 0x2102ce alignments shown (0x1f), 0x2102d0 display (1 grid, 2 stars, 4 inhabited, 8 starbases), 0x2102d2 turning, 0x2102d4 fresh. The selection (0x2102f0) is not in it: kept in memory between visits; fresh → the ship's +0x5c.

## Planets (0x5bada, never stored)
- srand(system seed); 3 rands; 0x5ba01 srand again: count (white dwarf 10%: 1; else <10/100 none, else 1+rand(0..9, binary 0..5)); at least 1 if inhabited or with a place. rand = Watcom LCG; 0xafc1c(n) = ((rand & 0xff)·n + 0x80) >> 8.
- Each planet 0x5cf55: seed, ordinal, orbit = 0x16053a[ordinal]·magnitude/10 seconds as h/m/s (0x5db1c), type 0x5d355 by zone (0x5d980/0x5e73d) and room budget 0x22 (0x5d78f/0x5d8e4), rings, name "<catalogue or name> <roman>", moons (budget 10, 1..4) with orbit 0x5dbac, seed, name "<planet>a..e", class 0x5dee1. Belt (rand > 0x45) on one planet; inhabited 0x5dcce (srand's own reseed). Last: N rands into planet 0's seed (a bug, copied).
- Texts: star 0x5c20f, planet 0x5c6b6 (table 0x159e68), moon 0x5c84e, unit 0x5c901, hazard 0x5bfaa.
- Verified: M'kyru Beta (5 planets G J J G J, moons, descriptions) identical to the original.

## Spinning planet picture (fractal.cpp, native, exact)
- 0x4a23f(type, seed, 1): ClearRows, generate 0x58a35, render 0x5abf4 with outside 0x80, blit at (0x8c, 0xb0); regenerated only when (type, seed) change; starbase/outpost show pic 52/81 and reset to −1. Seed/type from the planet (+8, +0x24) or moon (+8, +0x22).
- State 0x21035c (type, seed parts, W 256 × H 168, id = seed&0xff + ((seed>>8)&0xf)·256 + type·4096). Look record kLooks[id>>8] (generated from the OVL into fractal_tables.inc): palette, kind, roughness.
- Kinds: 'm' craters then halve; 'b' bands + patches (its smoothing lands in the second buffer and is lost — copied); 'a' bands, specks, smoothing, patches, smoothing; 'y' bands, walks, in-place row smoothing; 'c'/'s' heights 0x588fb + clouds 0x5a6e9; 'n' heights then halve.
- Sphere 0x5a9ea (120×120 lookup, long double with chopping), render map[(row·256 + ((u+turn)&0xff)) & 0xffff], bottom half mirrored. Turn = GameClock >> 4 each tick in the system view. Palette entries 1..0x7f. Colour 13 is not drawn (0x32b99), so the screen keeps trails there — native keeps a persistent planet_screen, reset when the chart redraws.
- Every kind (a, b, c, m, n, y) matches the original pixel for pixel (harness AFU_CALL="4a23f:type:seed:1", turn 1693).

## Projection (0x53df1, 0x5b20c, 0x5b3ec, 0x540be)
- Angles to 1/0x4000 turn: (deg << 14) / 360. Sin/cos from the cosine table 0x15c4f4 with quadrant logic 0x5b2fa.
- Point: v = ((x−cx)·32, (cy−y)·32, (z−cz)·32) with x,y,z taken as shorts; f = 80·32; d = dist·32 + f + oz; screen = centre + chop(f·o/d). ProjMany 0x53e70 is the same per point.
- Galaxy: centre (80,80,80), screen (0xc2,0xb8), dist 0x780. Sector: centre its middle, dist 0xd2.

## Lines (0x34e62 / 0x34ef4 / 0x35007)
- Drawn only when both ends are inside the clip rect (0x35064 sets it from 4 dwords; astro uses 0,0,0x27f,0x1df).
- Horizontal runs go through 0x35007 (byte/dword/byte fill): when x1 − x0 > 3 the last pixel (x1) is NOT drawn. Native draw_line copies this.

## Views
- Galaxy 0x4d05f (see git history for details).
- Galaxy with STARS off 0x4cecc → 0x52fcc DRAWSELGRIDS(8,8,8, 0x14, 0,0,0, clip 0x159ec0, sx,sy,sz): grid lines 0x82 through the selected sector's middle (sx·20+10 …) in its three planes (order: x-plane, z-plane, y-plane groups); back faces of the outer 0xa0 box 0x5432e(0) colour 0xad (front faces would be 0x84; face side test from its first three projected corners); then the planes' edge ticks 0x52dfd (k = 0 and 8 whole, k = 1..7 short 0..6 and 0x9a..0xa0) in 0xc4 (z-plane), 0xa4 (y-plane), 0xd5 (x-plane); then the selected cube 0x4a388 and the line from the ship 0x90. Native exact (whole screen matches the harness, cursor aside).
- Sector 0x4b746 (list 0x4ebee): floor grid 0x52454(4, 5,5,5, 4) under or over the pictures depending on the view; stalks 0x86 to the floor; pictures pics[32+class/10] scaled 0xe0−magnitude (0x40..0x100, 0x32c44), things pics[kind−25], units pics[kind−0x51], the ship pics[46]; drawn far to near (qsort on chopped depth); box ±16 colour 0xac round the selection, else three crossed squares 0x4af4e (0xae, 0xa6, 0xc6).
- System 0x4c29a (list 0x4f116): star pic 30 at (10, 25) with class/magnitude font2 at (13, 0x83/0x93), sister star pic 31 at 0x15e; planets on y 0x4c (spacing by room 0x159ef8 and ordinal gaps, radius 0x159ef6), pics 53+type, class letters at y 0x66, moons pic 29 up-left, belt pic 26, units 27/51; selection mark pic 28 at (x, 0x92); "UNCHARTED" / "NO PLANETS" / "UNSCANNED STAR SYSTEM" font4; the spinning planet picture (above).
- Name of the selection at (0xc7 − len/2·4, 0x1e) font2 (not in the system view).
- All views match the original pixel for pixel (harness astrofree.state, cursor aside).

## Controls
- Arrows 0x43cf0 (rects 0x15a0a8): ±3°, a second press within 0x3c ticks starts turning; centre resets E 6 / A 3 or stops. View buttons 0x43a75. Coordinate arrows 0x440d7.. (galaxy: sector 0..7, else place 0..19; 0x43fdc). Chart click 0x443fd (hit test 0x4f6f4).
- COURSE 0x4688e: engine.spr (set 0 warp / 2 impulse: full panel 256×342 then a 243×141 loop), warp/impulse areas, speed up/down 0x45f25/0x4605a (repeat: interval 100 → ×0.8 to 0x18, steps 10/30 or 1/3), readout 0x45e3d ("%.1f" at 0x1a9 / "%d%%" at 0x242, font4, y 0x61), ENGAGE pic 84, DISENGAGE pic 85.
- DISPLAY 0x46d4d: pics 77/78, font4 labels at x 0x210, bars on 0x90 / off 0xac, Data voices fe090055..69.

## Course and travel
- 0x49e6a distance and units = LY·87600000 + time in systems (0x4a1b3); 0x63a60 journey time (warp table 0x160d3c, impulse 0x160ea4; split 0x63929).
- ENGAGE 0x46566: 0x4618c (needs a destination; warp ≤ engine limit 0x43235 = 940 with whole engines; impulse ≤ 512000 units), 0x44880 (start, destination, ETA days ≥ 25 warp / 8.5 impulse, record via 0x44776 → 0x652ec), voice fe000287, warp: bed off and warpout1.fvf (GameClock put back after it), result 0x100 = bridge with the viewer on (0x61d75(1)).
- 0x4fe29: progress = (clock − start)·0.005219887772·0.658333/ETA; position chopped; arrival copies the destination, marks the system scanned (|0xc), trigger 8 at a starbase, 10 at a system. Speech boxes put GameClock back when they close (0x1cc98): native shifts the start instead.
- Bridge 0x625c7: every 0x246 ticks WARP/LY swap ("LY:%5.1f" = (1−progress)·length, "IMPL: %.1f" = speed/10); arrival turns the viewer off; a new sector: encounter triggers 0x5036d and the alignment voice 0x159e2c.

- The kind stored with a course (+0x7a, on arrival +0x6a) is what was picked inside the system (0x4dd14): 0x21 planet, 0x22 moon, 0x83 starbase, 0x84 outpost, -1 the star itself; not the system's own 0x20. Only 0x83 gives trigger 8 (object 0x5f0308: docking film 19, general result 7000 repairs everything). Both starbases (45 and 131) lie inside systems. Arriving there also sets the encounter 0x50 (0x167f8c); setting off clears it and the ship's viewer picture (0x625c7).

## Random encounters (0x5036d) — follow the campaign
- On entering a sector of another alignment (or any Romulan sector): triggers 0xd0+k whose end alignment (table 0x15a12c) is the one left are switched off; then one is picked by the new alignment and two story flags, read as the state byte at +8 of the objects:
  - 0x5f0605 "-Did Rom. Invasion-" (1 = Romulan invasion completed; set by the invasion's ending scripts, e.g. o_5f062d "Rom Invade ending").
  - 0x5f0606 "-Did Chdk Invasion-" (1 = Chodak invasion completed; e.g. o_5f012c "Post ChodakInvasion").
- Federation (0): only after the Romulan invasion, 0xd5/0xd6. Romulan (1): on entering (or 1 in 4 moving within), 0xcf or 0xd1 before the invasion, 0xcf or 0xd4 after. Neutral zone (2): after the Romulan invasion, 0xd2/0xd3/0xd8/0xd9/0xda. Z'Tarnis Nebula (3): after the Chodak invasion, 0xd7/0xdb..0xdf. Nonaligned: none.
- The preview had read +0x5c (the object's name, never 0), so encounters fired from the start; fixed 2026-12-06 (19c66f6).

## Status
- Commits (local only): 9b083ed, ff1662b, 8a22eee, fc9d7cf (planet picture), 86f3343 (stars-off chart + horizontal line rule), 19c66f6 (encounters read the story flags). Windows exe delivered 2026-12-06.
- Not native yet: the planet picture copied to the ship for the viewer in orbit, game objects in the charts (0x2115cc), pressed-button pictures, the engine limit from damage (waiting for engineering), 0x210310 record marker.
