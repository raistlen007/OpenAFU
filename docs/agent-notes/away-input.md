# Away screen: mouse, keys, pointer and per-tick logic (objects/awayteam.cpp, awaycurs.cpp)

Implemented in openafu (commits 983fb77, 2a00304, d448e74, 86f1d22, b5bc84d, local). Checked against the original with the harness (its pictures include the pointer), including a side-by-side play of the Shonoisho screen (see the end).

## Window events (0x39e0a)
Event kinds: 1 tick, 2 mouse move, 3 left press, 4 left release, 5 key, 6 mouse enters, 7 mouse leaves, 8 draw, 0xb right button. Room window: 2 → 0x37b64, 3/4 → 0x37f93, 0xb/5 → 0x38fbd, 1 → 0x37dc9.

## Panel windows
- Portrait (0x32,0x1aa)-(0x62,0x1dd): press → 0x388ec → 0x36f51(1): next team member (list 0x7c) with flag 0x20 that is still standing (phaser data +7 > +9), else stays.
- Mode buttons (0x38e38): look (0x6c,0x1a8)-(0x93,0x1c2), talk (0x6c,0x1c3)-(0x93,0x1dc), use (0x94,0x1a8)-(0xbc,0x1c2), walk (0x94,0x1c3)-(0xbc,0x1dc). Mode 0x20fda8: 0 look, 1 walk, 2 talk, 3 use. Leaving use mode drops the item in hand (0x20fdac).
- Communicator (0xbf,0x1ab)-(0xe7,0x1da) → 0x38bf8: only if 0x20fda1 (set by 0x3b38c b); combadge.rac; requester 0x1ffb2(0x140, 200, "Do you wish to contact the ship?", buttons table 0x159780 = "Hail"/"Ignore", icon 0x7002); Hail → Execute(0x7002, use, who). Requester measured: speech frame at (320,200), width text+53 rounded to 8, height 120, text 37 in / 34 down, icon frame (dialog.mrg 8) at left−23 / top+33, icon anchor (+28, +54) from it, buttons 14×12 squares (colour of RGB 32,142,227) at +71 / +183, 90 down, labels 22 right and 1 lower. Pixel-exact except 33 pixels in the bottom corners.
- Item slots x 0xf2, 0x128, 0x15e, 0x1da, 0x210, 0x246 (y 0x1ab-0x1da) → 0x3928c (press/release), 0x37a0a (mouse enters), 0x3965f (draw). Arrows (0x19d / 0x1b6), softbop.mac on press; six shown, left lit when scrolled, right when more follow; removing an item scrolls back (0x39be9). Phaser bar (0x19a,0x191)-(0x27f,0x1a4) → 0x38a00. Status line (0,0x192)-(0x199,0x1a2).
- 0x3b38c(a, b): a != 0 blocks keys and the right button (room window +0x15 bit 8), b = communicator on/off.

## Status line
- Picture (0x37b64, on mouse moves only): over nothing or a square (kind 2/3) → cleared and the remembered object 0x1597d0 = −1; over an object → rewritten only when it differs from 0x1597d0 (a mode change alone does not rewrite it). Use mode: "Use X" (0x378c4) for id > 0x10; item in hand: "Use A on B"; other modes "Look at / Talk to / Walk to X". Done.
- Item slots (0x37a0a, on entering a slot window): look "Look at X", use without item "Use X", with item (> 0x10) "Use A on X"; talk/walk unchanged. Done.
- A move made while a speech box or a script holds the screen is not seen. Done.

## Pointer
- cursor.dat (0x3d483): 12 pictures 37×23, hot spots (0x159888): 0/1 look (18,11), 2/3 use (33,11), 4/5 talk (4,4), 6/7 walk (33,22), 8–11 exits (36,22). 0x3d691(mode, lit).
- Arrow (data 0x1583e8: 16×16, hot (0,0), border 0x8f, fill 0x80) on the panel's left part (0,400)-(0xf1,479), on the phaser bar when a phaser is carried (0x38f7b), and anywhere while a speech box, choice or requester is up (they push it, 0x3d791(1)), even with an item in hand.
- Picture (0x37b64): over an object (not kind 2/3): byte 0x32 > 0, odd, walk mode → exit pointer 8 + byte 0x31; else mode pointer lit. Over nothing: mode pointer, lit in walk mode when 0x3fa61(0, x, y) finds an open region. Hit test 0x37778/0x37607.
- Over an item slot (0x37a0a): look mode, or use mode with nothing in hand → lit mode pointer; walk/talk → unchanged. Elsewhere on the panel the pointer stays as it was.
- Item in hand (0x3d89d): the item sprite's picture, hot spot = MPOS or centre, in use mode.
- Dragging (0x37dc9, tick): use mode, press on an object with id > 0x10, moved > 15 pixels → its icon (not deficon.spr) follows the pointer.
- Wait pointer (0x3db6a, waitcurs.dat 15 pictures 32×32, hot (16,16)): an outermost Execute arms it (due = clock + 100, 0xa92ee start; off at its end); every sound service (0x234a4 → 0x3db6a(2)) after that time shows the next picture, 100 clock units apart (counter 0x20fde4 kept between uses). A speech box/choice opened before it shows disarms it (0x3d791). Seen during sound pictures (the orchestrion tune, about 40 s). Done.

## Speech lines (lib/newwins.cpp 0x1e3d0, 0x1e310, 0x1e26d, 0x1e0f6)
- TEXT ON/OFF (0x102abc, toggled only in the pause menu, 1 at the start, not saved). On: the box stays after the voice (or the time len/12*150 clock without one) until a left click anywhere or any key except backspace; that click/key does nothing else; it stops the voice. Right click does nothing. Backspace replays the voices when the voice has finished. Off: the box is placed off screen and the line ends with the voice. Native: the same, but a line that cannot be heard (no recording or no sound device) still shows its box. Done.
- Head: the speaker's icon.map sprite plays picture set 2 (mouth moving) while the line is spoken and set 1 after (0x1e0f6). +0x15 |= 0x24 is only how the window manager redraws it (0x1b2e2, 0x1b787), not a freeze: checked in the emulated original (captain's log: seven different mouth pictures). The viewscreen speaker's line leaves the head alone. Its frame (dialog.mrg 8) at x 158, y = box top + height/2 − 27; head 54 below. Done.
- The panel portrait talks instead only for the viewscreen speaker (0x102f68, bridge).

## Item slot press (0x3928c)
- Slot hidden (its item in hand): put back.
- Nothing in hand, look mode, tricorder 0x7001: tricorder scan 0x4158d(world+0x24, 0x8000) (see tricorder.md). Done.
- (Nothing in hand or not use mode) and not look mode: pick up, mode = use.
- Otherwise: as a press on the item (0x37f93).
- Release on the slot whose item is in hand: ObjectExecute(item, use, who, -1). Slot clicks do not clear the queue.

## Picture press/release (0x37f93), ignored when the current person is down
- Every action first drops the current person's queued events (EventQueueService(person, 2)); without this a talk that could not walk up left a queued event that fired at the next arrival ("There's no way down there."). Done.
- Look: Execute(obj, look). Walk: walk event with the object; nothing → walk to the point. Talk: Execute(obj, talk, who, item in hand or -1).
- Use with an item: Execute(obj, use, who, item); tricorder: | 0x100000 and tricordr.rac unless 0x8000; else | 2; default line 0x371f5 (none when status & 0x8000).
- Use with nothing: remembers the object; release over the item slots → Execute(obj, get); same object → use it; another object B → Execute(obj, use, who, B).

## Right button and keys (0x38fbd)
- Right button: look → use, walk → talk, talk → look, use → walk (talk on close-ups).
- L look, T talk, U use (drops the item), W walk (not on close-ups), space next person, backspace 0x9d4bc replays the last three voices (any key stops it). No number keys in the original.
- Esc 0x38b54 → pause menu (main/adminmnu.cpp 0x1200d: rgcd.mac, "Game paused", LOAD/NEW/SAVE/QUIT, SOUND LEVELS, DIFFICULTY, TEXT ON, RESUME; save slots named, Enter confirms). NOT done: Esc ends a line or stops a sound picture and no longer closes the window.

## Entering the screen (0x3bcf1) and loading
- Current person = first of table 0x168448 (Picard, Riker, Data, La Forge, Worf, Crusher, Troi, 7, 8) in the team (0xab0f9). Done (native always starts this way).
- Loading a save while already on an away screen (0xae294, from the pause menu) does not re-enter 0x3bcf1: current = the saved one, appended first to list 0x7c, then 0x36f51(1) moves to the next one (seen: Riker saved → Data after loading). For the pause menu.

## Every tick
- 0x2678a: a shift key held (BIOS flags & 3) → walkers' scripts run every tick (waits skipped) and they move every tick; every 0x41st tick is normal. Only in the main loop (update kinds 1 and 6), not while a script waits.
- 0x3b06d → 0x3bb87 (sound bed), 0x37263: (1) team member with region −1 that is walking (sprite +0xb0 path), in an action square's region → stop, Execute(square, use); (2) current person without flag 0x20, or whose screen byte (+0x30) is not the current screen, or down → 0x36f51(1); (3) states object +8: 0 well, 1 hurt (health < full), 2 stunned, 3 dead (health < 0); stunned: +1 health every 0x110d ticks (phaser +0x1c/+0x20 = clock), above the stun level +10 = 0; room objects stunned with health > 0 recover the same way, and on this screen get up (0xa52f8, +8 = 1).
- Then queue 1, timers 0xa7be9, and when world+0 == 0 and world+0xe4 == 0, 0x3d1f6: timed advice — every 0x20fdd0 seconds (0x3ccc4: time from the screen entry +0x26 / diff +0x32; −1: the time line of the advice file; −2: off) a random member (game rand 0xb1b57) with advice speaks it ("!"), only with exactly four in the team.
- Triggers (newobj/trigger.cpp, 0xa64e4(1) from 0x3bc6a): TRIGGER.DAT records (0x18/0x20/0x28/0x1c bytes by type +8), states from the save (count and (id, value) pairs after the last 0x30303030); away context (+6 == 1) enabled ones checked: type 0 always, 1 every +0x14 seconds (×0x123 clock); the first that fires runs its object's use list (one-off ones with +4 != 0 are removed). Done.

## Script results used on away screens
- Fades 0x23940 (1 in / 2 out; bit 1 music, 2 screen): 17 steps every 2 clock units. Done.
- Sound pictures 0x23b58 (general +0x16): table 0x102f88, ids 500–559 (futility.rac … level21.mac); waits until it ends or Esc. Orchestrion, field units. Done (checked side by side: the orchestrion tune holds the screen with the wait pointer).
- Films (general +0x14, movie.map, gated by 0x18955b): films 51 (bad ending), 53 (about the Unity device), 6 (Brodnack departs) are started from away screens. Need a native FVF decoder. NOT done (at the time of writing; films were done later, see films.md in the project).
- Misc 3000 → WaitTicksWithUi(n) 0x628e0. Done.

## Display
- Colours: VGA 6-bit levels shown as v*4 + v/16 (63 → 255), as the original's display; the palette loader keeps v*4 for the golden files. Done.

## Side-by-side check (2026-12-06)
- Method: the original harness saved a real game (pause menu, slot 9) on the Shonoisho screen (sector 5, screen 9); the original then loads it from the bridge (Esc, LOAD, row, LOAD; state gb.ppm.64000.state), the native loads the same file; both get the same mouse moves and clicks (move 100 ms before each press), screenshots compared pixel by pixel. Harness voices only end with a click (text on), not a harness fault.
- Sequences: look/talk at the stasis field, walk, look at Data, tricorder on the field, tricorder on the orchestrion; talk to Data from afar (walk up, advice), orchestrion used by itself, exit click.
- After the fixes the remaining differences are animation phases (crew idle turns, stasis field, phaser marker blink, the head's mouth picture).
- Walking: step by step (harness AFU_SPRTRACE, preview AFU_SPRTRACE) the positions, sizes and step order are identical. At the harness's default speed (AFU_IPMS 50000, about a 50 MIPS machine) the original sometimes takes a step 1–3 ticks late, because a frame took longer than a tick to draw, so it arrives about 0.3 s later; with AFU_IPMS 400000 every step is 20 clock units apart, exactly as native (2580 units for the same walk). The original's walking speed therefore depends on the machine; native walks as the original does on a fast one.
