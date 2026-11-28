# Phaser data (`p_XXXXXX.bst`)

Loaded by the routine at 0xa06b9 (`newobj/loader.cpp`) for an object whose id is `XXXXXX` (hex) when the object can be phasered (see `phaser.map`). The object id is passed as the routine's only argument; Ghidra's decompile drops it. Ported as `afu::parse_phaser_file` in `src/formats/records.cpp`. Checked against the original routine in an emulator: 1,000 synthetic files (`tests/vectors/phaser.txt`, `tools/verify/phaser_vectors.py`, run by `afu-format-tests`) and the 97 real files (`afu-golden-tests`).

## Layout
- `u16` magic `0x1139`, `i16` length N, then N header bytes. The header must cover at least 0x1c bytes: the original clears file bytes 20..31 in place.
- The 0x28-byte structure is built from header bytes: +0 `u32` from file +4, +4 `u16` from +8, +6 and +7 both from +10, +8 and +9 both from +12, +10 zero, +0xb from +16, +0xc from +17, +0xd from +14, +0xe from +15. Pointers at +0x10 (stun), +0x14 (gtp), +0x18 (kill) take the result lists below; +0x1c and +0x20 are zero.
- After the header, sections until the end of the file, each a `u16` tag, a count byte and that many entries in the same layout as object-file use lists (a `0x1124` begin record, result records, `0x1123`): `0x1136` stun, `0x1137` gtp, `0x1138` kill. The result records are the ones in `docs/engine/script-records.md`.

## Original behaviour kept
- A section appearing twice is a fatal error in the original, unless the first one was empty (an empty list is stored as a null pointer, so the check does not fire).
- Bad magic and unknown tags are fatal. A negative count byte would loop for ever in the original; the port reports an error. Both the object-file and phaser readers now share one list reader.
