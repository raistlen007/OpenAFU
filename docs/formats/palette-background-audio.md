# Palette, backgrounds, audio

Verified against reference output from the original game files (10,432 files, byte-exact).

## Palette (`standard.pal` and the start of picture files)
128 colours, 3 bytes each (R, G, B), VGA DAC values 0-63; multiply by 4 for 8-bit. The screen has 256 colours: indices 0-127 are the picture's own ("local") half, 128-255 are the shared ("global") half, normally the first 128 colours of `standard.pal`.

## Full-screen backgrounds (`.rm`, `sb*.scr`)
Fixed file sizes decide the layout:

| size | rows | contents |
|---|---|---|
| 256384 | 400 | local palette, then 640x400 pixels |
| 307584 | 480 | local palette, then 640x480 pixels |
| 307968 | 480 | local palette, own global palette, then 640x480 pixels |

Pixels are one palette index per byte, row by row. Rows not in the file (the 400-row case) are black. Known oddity: `sb005012.scr` has palette bytes above 63, so it does not scale cleanly; it is not in the reference set yet.

## Audio (`.vac` voice, `.mac` effects, `.rac` ambient)
4-bit IMA ADPCM, starting from predictor 0 and step index 0, with the **low nibble of each byte first**. 22050 Hz, 16-bit. `.vac` and `.mac` are mono. `.rac` is stereo with the bytes alternating left, right (each channel is its own ADPCM stream).

## Checking against the original
`tests/golden_test.cpp` hashes decoded output and compares with a manifest of hashes made from the original files. Set `AFU_GAME_DIR` (folder with the game's files) and `AFU_GOLDEN_DIR` (folder with `manifest.tsv`); without them the test is skipped. The manifest is not in the repo.
