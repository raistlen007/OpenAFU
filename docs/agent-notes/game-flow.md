# Game flow — native port notes (2026-12-06)

## Start of the game (main/sttng.cpp 0x13bd4 → 0x13c99 legaleze, 0x13c2e)
- teaser.fvf, title.fvf, shiptour.fvf marked seen without playing (0x19f1d), 0x148f8, then the ship loop 0x1319a.
- 0x1319a: srand(time); brdgtitl.spr (depth −100) into 0x210960; if savegame.0 is missing (0x21bab("savegame.0")), SaveGame(−1) writes it (the new-game state). Room = world +0x20 (0 = bridge at a new game).
- Bridge 0x61d75 with the title: if savegame.idx exists, the bridge is drawn twice and the menu 0x1200d(1) opens; result 0 → continue. The title goes when the bridge is left (0x61d75 end) or the viewer toggles (0x5f5b1).
- Native: with no save named (no away_save= / AFU_SAVE) the first session loads save\savegame\savegame.0 on the bridge with the title and the menu as above. If savegame.0 is missing it is built first (src/game/away/new_game.cpp), as the original's first run writes it: COMPSTAT (0x54d35), ast_stat.dat with 0x501e4 (and 0x5e078) and no selection (0x42ffe), the opening films seen (0x19998, 0x13c2e), empty regions/conversations/sensors, the world as 0xaaa9c leaves it with the crew and inventory of 0xa248e (world 0 screens 0 and 0x70 through 0xa1953/0xa7a3b: set up, then given the screen), world +0x24 = 0x5f, the new Enterprise (0x70513(0), 0x7a2cc(4); delegate 0x6a934 and P +0x75 0x8117b from the difficulty), the loader block's start values. Checked with afu-new-game-check against the original's savegame.0: identical but for bytes the original never set (COMPSTAT is 0x184 bytes and 0x21c are copied: the heap after it; the end records' unused fields; the ship's runtime pointers) and the power block's clock words (the time the start-up took; cleared on load by 0x70220). A game started from either runs the same (same log, same picture).

## Ship loop rooms (0x1319a; result low byte = room, high byte = argument)
0 bridge 0x61d75 · 1 transporter 0x696db (0xb → away 0x3bcf1, then 0x12e8c) · 2 viewscreen talk 0x63278 · 4 astrogation 0x4828f (high byte ≠ 0: the autowarp place 0x210344..) · 5 computer 0x55723 · 7 tactical 0x80e90/0x6d7a0 · 9 engineering 0x6abeb · 10 holodeck 0x64d14 · 0xfe end of game 0x146b8(high byte) · 0xff quit · 0xff00 away mission.
- Bridge poll 0x61ae7 every 25 passes (0x160a8c): autowarp pending → 0x104; else triggers 0xa64e4 (twice when the count wraps to 0) and world +0x20 == 0xfe → (world +0x28 << 8) | 0xfe.
- Talk kind 9 in 0x616d9: drop the conversation, result 1 (transporter room).

## Autowarp
- ExecAlter on 0x5f0100 with univ fields: 0x4f7ec(z + x·1e6 + y·1000) looks the code up in table 0x159f38 (23 × 0x10: code, sector, system, planet, kind, index) → 0x210344..0x21034c; 0x210350 = 1 (saved as loader id 3); 0x210354 = rec worldX (speed; 0x3de = engines' limit).
- 0x4828f with 0x210350: clear, 0x43772(1) (BRIDGE/COMPUTER/ENGINEERING off, warp), speed, COURSE tab, destination record 0x44776 + 0x51f8c. Astro poll 0x437d3 every 16 passes (or a pending hail): triggers; 0x210358 → ENGAGE 0x46566; else 0x616d9; a new 0x210350 → 0x43295 re-aim.
- Native: ScriptHost autowarp_target/pending/speed, ship_result, in_astro/astro_poll; astro start_autowarp / aim_astro / astro_engage. Test hook AFU_AUTOWARP="code,speed".

## Warp-out films (0x46566, warp from rest)
- 0x159ebc = films shown so far (initial 1, loader id 4); 0x21066c (general result 1000) = show the next. If flag && count == 5 → flag off. !flag && count ≠ 0: warpout[(rand>>3) % count]; else count++ and warpout{count}. Most missions set the flag at their end, before the beam-up (o_030312, o_040617, o_040901, o_050119, o_050124, o_050511, o_050512, w003c009); on the ship o_5f0322 and w05fc031 do. The original does not save 0x21066c. Our beam-up is a save and a load, so a save with the flag set counts the film that is due, and `restore_warp_film` takes it back: the last film counted is not marked as seen. rand() is seeded once with the time (0x1319a); ours is seeded for each session (a load or a beam-up starts one), and stays at 1 with AFU_SAVE unless AFU_SEED=n. Journeys > 3.5 LY set 0x167f8c = −1 (pending encounter id; combat, not native).

## End of the game (0x146b8(n))
- n 3 or 0x20: credits 0x142e8("credit1.txt", "theme.rac") → quit. n 4 → 1. Else endgame.rm, conversation (0x5f, 34, 43) responses 0..13 state 3, response n−1 state 2, world +0 = 0, speech box 0x102f18 = (0x32, 0x1c7), object 0x5f0106 active, talk "@95,34,43" (Admiral's logs: 14 endings), then 0x1200d(0) (menu without RESUME/SAVE, difficulty shown) until a result with a high byte or 0xff.
- Credits 0x142e8: screen 0x80, palette 0x78..0x7f from 0x102c8c, fade out, font 8, lines wrapped at 0x2c6: "NL" +0x15, "NL1.5" +0x1f, "NEWPAGE" fade in, hold to start+0x451, fade out, clear; '>' indent 0x1e, tab column at 0x12c, text at (10+indent, y) from y 0x19, +0x15 per line; theme.rac to its end; a key stops both.
- Native matches the original pixel for pixel (credits pages, the log screen). Test hooks AFU_ENDGAME=n, AFU_CREDITSHOTS.

## Script services made native this session
- ExecChoice requester 0x1ffb2 (was always button 0).
- General results 1000 (warp film flag), 2000 (0x505e4: systems 0x15a178 {1326, 2577, 3914, 3858, 3906} charted |= 0x10), 4000 (0xa76c9: active timer triggers (+8 == 1) +0x18 = 0), 8000/9000/10000 (computer: table 0x15a1f8 library entries; 0x5760f learn the reading of that entry, 0x57279 new bit on/off). 7000 (repair all systems, engineering) still open.
- Computer block 0 (0x21c bytes from computer +300) written to saves (was not: learned readings were lost).
- 0xb09df "@a,b" talk strings for hails; screen start-up records list 0x21154c; path results: walk regions by id on/off (0x3ff40/0x3ff6e via 0x3fe32/0x3fe9e) and scripted sprite paths 0x24b72(sprite, n, points, 0).
- Travelling ships (0xa28e6 list 0x2115cc, tick 0xa7cad on bridge/astro, not saved) on the galaxy chart.

## Still open
- Tactical/engineering rooms; general result 7000; 0x167f8c.
- set_global_2114dc, f148f8/f14964 screen clears after films (cosmetic).
