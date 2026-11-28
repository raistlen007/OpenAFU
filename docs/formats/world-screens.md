# World screen lists (`w_XXscrn.bst`, `w_XXstrt.bst`, `w<world><screen>obj.bst`)

Loaded by the engine routine at 0xa0da4 (module `newobj/screen.cpp`); wrapper at 0xa0c14. `XX` is the world number in lowercase hex. Ported in `src/formats/worldfiles.cpp` (`load_screen_list`). The port is checked against the original routine running in an emulator on the real files (`tools/verify/screenlist_golden.py`, compared by `afu-golden-tests`).

## Files read for world W
- Worlds 1-9 only: `slWWW.scr` (screen entrance table) and `wWWWa000.dat` (advice); both are kept whole. The original rewrites the entrance table's offsets into pointers in place: the count is an i16 at +0 and 8-byte entries start at +6, each holding a 32-bit offset.
- `w_XXstrt.bst`: records of 0x2d bytes, indexed by screen id.
- `w_XXscrn.bst`: records of 0x1b bytes; a 32-bit screen id at +2 (bytes +0..1 are not read).
- `w<XX><id>obj.bst` for each screen id: records of 0x128 bytes; a 32-bit object id at +2 (the rest of each record is read elsewhere).

## Result
One entry per `scrn` record, in file order, with the start-table fields copied in (field offsets in `afu/worldfiles.h`; meanings not known yet) and the object ids of that screen's `obj` file. Signed 16-bit fields at strt +0x15 and +0x17 are sign-extended into 32 bits.

## Original quirks
- A record id of -1 in `scrn` or `obj` never advances the original's loop, so it would hang. The port reports an error instead. No shipped file does this.
- A start-table index beyond the file, or a truncated record, makes the original read outside its buffer. The port reports an error.
- The original's unset structure bytes are allocator garbage; the port zeroes them.
- A missing file calls the original's fatal-error routine; the port returns an error string.
