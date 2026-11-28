# Sprite files (.spr / .spt)

Container: header `TRPS` (names are stored byte-reversed), `u32` total length, `u32` version `0x100`, then blocks:
4-char reversed name + `u32` length (including the 8-byte header).

* `LIST`: the stored length covers the rest of the file; the real size is `12 + 4*count`. Entries are offsets
  relative to the start of the LIST block.
* Fixed-size blocks: PAUS/EXIT/STAT/MARK/MASK/SNDW/PLAY/SILE/BSON (0 dwords), SETF/TIME/JUMP/OBJS (1),
  POSN/RPOS/MPOS/RAND (2), SNDF (6), RGBP (192 dwords = 256x3 palette bytes), DIGI (embedded audio).
* COMP/SCOM: a picture: `u32 w, u32 h, u16 encoding, u16 type, data`.

## Picture decoding (original routine 0x333ad)

The low byte of `encoding` is the "blank" colour index (transparent; runs of blank leave the destination untouched).

* type 4: raw bytes; pixels equal to blank are skipped.
* type 3: reference. The real data block is at (this block offset - `u32` at +20); it is decoded with this block's width/height.
* type 2 (MSB-first bits): `00`+8-bit n -> n+1 blank; `01`+8-bit colour -> 1 pixel; `10`+8-bit colour+3-bit n -> n+1; `11`+8-bit colour+8-bit n -> n+1.
* type 1: running colour starts at 0xFF (8-bit arithmetic wraps). Prefixes:
  `0 ccc` one pixel (ccc&4==0: c+1+o else c-1-(o&3)); `10 oo lll` run of lll+1 (o&2==0: c+1+o else c+1-o);
  `110`+7-bit(+128)+1-bit length: run of 1-2; `1110`+5-bit length: blank run, running colour becomes blank;
  `11110`+7-bit(+128)+4-bit length; `111110`+8-bit colour+8-bit length; `111111`+1 spare bit: whole row blank, running colour becomes blank.

## Verification

All 15,359 pictures in the 675 sprite files decode bit-exactly the same as the original machine code, which was run
in an emulator (`tools/verify/sprite_emu.py`). The third-party Python extractor (discully/afinalunity) differs in
153 type-1 pictures because it starts the running colour at 0 and keeps it after blank runs; the original does not.
