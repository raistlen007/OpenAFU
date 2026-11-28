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

# Textures, materials, models (src/formats/textures.cpp)

* `.img`: ordinary GIF (first frame; LZW, interlace, local palette handled). `.lbm`: IFF `FORM PBM ` with BMHD/CMAP/BODY (PackBits-style RLE when BMHD compression = 1; chunks are not word-padded); other chunks (CRNG colour cycling, DPPS, TINY thumbnail) are skipped for now.
* `.mtl/.mtr/.dmg`: 0x1e-byte header (`u32 data_size, u32 count, u16 110, 20-byte name`), then 36-byte entries (`u32,u32,u32 type,u32 0, char[13] image file, char[7] object name`). The seven `*x.mtl` test files carry 10 trailing bytes.
* `.3dv/.3dr/.pc1-6`: header (`u32 data_size, u16 110, u16 max vertices, u16 max faces, name` to 0x1e), then model header (meshes, size, centre) and mesh headers (44 bytes each) whose offsets (relative to 0x1e) point at vertices, UVs (raw u32 pairs), faces (`u16 material|flag<<15` + 3 x u16), vertex normals, face normals and face distances. A negative vertex count sets `vertices_flag`.

Verified against independent Python readers (`tools/verify/make_golden_textures.py`): 384 files, 565 items (197 .img, 4 .lbm, 71 materials, 112 model files' meshes).
