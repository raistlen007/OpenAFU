# Text tables: `phaser.map`, `icon.map`, `movie.map`

Plain-text lists read at start-up: `phaser.map` by routine 0xa0a45 (module `newobj/loader.cpp`), `icon.map` by 0x1a85c (`lib/newwins.cpp`), `movie.map` by 0x19998 (`lib/movie.cpp`). Ported in `src/formats/maps.cpp`. Checked two ways: 1,000 synthetic files run through the original routines in an emulator (`tests/vectors/maps.txt`, `tools/verify/maps_vectors.py`, run by `afu-format-tests`) and the three real files (`afu-golden-tests`).

## Line formats
- `phaser.map`: one hexadecimal id per line (ids of objects the phaser can hit). Result: `{count, ids...}`; the original returns a null table when there are no lines.
- `icon.map`: `<hex id> <sprite file> [# comment]`. Result: `{id, name}` entries. The shipped file has one entry per talking-head sprite.
- `movie.map`: `<decimal id> <video file> <comment to end of line>`. Result: 16-byte entries `{id, file, comment, flag}` where `flag` is `(byte at 0x18955b == 0x7e)` for every entry.
- Lines starting with `#` are skipped (only in column 0). The scan stops at the first line that starts with the byte 0x1a (phaser and movie) or at the end of the file (icon has no 0x1a test).

## Behaviour kept on odd input
- The engine's file loader returns the file followed by the file's own name and a zero byte. A last line without a newline therefore runs into that name. `phaser.map` ends this way and its last id is read as `104201` followed by `phaser.map`.
- The scanners are loose. A blank line counts as an entry. A line that does not parse leaves the previous value: in `phaser.map` the table gets the previous id again; in `icon.map` the entry is id 0 with an empty name (that is how the shipped `icon.map` ends, because its final line is the 0x1a byte, which is counted). Leading white space is skipped before a field, and white space includes the newline, so a line missing its comment takes the next line's text.
- `phaser.map` pass 1 shifts the scan variable right by 16 bits after each line, so the value a failed line inherits in pass 2 is the high half of the last parsed id.
- A scan running off the end of the loaded buffer reads unrelated memory in the original. The ports return an error instead.
- `sscanf` and `strlen` in the original use segment-register code. The checks ran them as ISO C `sscanf("%x")`, `("%s")` and `strlen`; sign and `0x` prefixes in ids are not covered by any shipped file. `atoi` for movie ids is unchecked above 2^31.
