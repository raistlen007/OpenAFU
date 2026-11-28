# Bitmaps: .mrg, cursor.dat, .fon

All pixel data are palette indices (local half 0-127 from the screen's background, global half 128-255 from standard.pal).

* `.mrg`: `u16 count`, `u32 offsets[count]`, `u32 end-of-file`; images at the offsets with zero padding between;
  each image `u16 w, u16 h, w*h` bytes. Index 13 is transparent. The last image ends exactly at end-of-file.
* `cursor.dat`: back-to-back `(u16 w, u16 h, w*h bytes)` records to end of file (index 13 transparent). Uses standard.pal for both halves.
* `.fon`: 9-byte header `01, height, first, last, u16 size, 00, type, data_width`, then per character a width byte and data.
  Type 0: 1 byte per row, MSB = leftmost pixel (1-bit ink), data_width is 0. Type 1: height*data_width palette bytes,
  width 0xFF means data_width; only the first `width` columns are visible. Some files are truncated or carry one extra
  glyph; we read glyphs `first..last` and stop at end of file.

Verified against an independent reader (`tools/verify/make_golden_bitmaps.py`): 11 .mrg, 10 .fon, cursor.dat (1,224 items).
Still open: .pic, .lbm, .anm, and the draw-time handling of font ink colour for type 0 fonts.
