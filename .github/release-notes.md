**Fix release.** OpenAFU now works with CD releases of the game that have no `STTNG.DIR` file. If you saw "the CD's STTNG.ZIP and STTNG.DIR are missing", this version fixes that.

**You need your own copy of the game** (CD-ROM, CD image or GOG). This download contains no game files.

### Download
- **Windows (64-bit):** `OpenAFU-v0.1.1-alpha-windows.zip`. Unzip it anywhere and start `openafu.exe`. You can unzip it over 0.1.0; your settings and saves are kept.
- **Linux (experimental, untested):** `OpenAFU-v0.1.1-alpha-linux.tar.gz`.

### Changes
- Works with CDs that have STTNG.ZIP but no STTNG.DIR. OpenAFU now makes the missing file itself, in memory; nothing is written to your game files.
- If your game program is a version OpenAFU doesn't know yet, space combat is drawn by the game itself (original resolution) instead of risking problems. `openafu.log` now shows which version was found; please share that line on Discord.

Problems or questions: https://discord.gg/N8wuwK5hF
