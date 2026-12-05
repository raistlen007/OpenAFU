**Bug-fix release.**

Fixes a freeze where the game could stop on a black screen, for example when moving to another screen on an away mission. Also finds the game's clock in other versions of the game, such as the German 1.0a.

**You need your own copy of the game** (CD-ROM, CD image or GOG). This download contains no game files.

### Download
- **Windows (64-bit):** `OpenAFU-v0.1.2-alpha-windows.zip`. Unzip it over your current OpenAFU; your settings and saves are kept.
- **Linux (experimental, untested):** `OpenAFU-v0.1.2-alpha-linux.tar.gz`.

### Changes
- Fixed a freeze on a black screen. OpenAFU speeds the game up by skipping its waiting loops; if the game briefly paused its interrupts at that moment, nothing could wake it up again. That can no longer happen.
- Finds the game clock in any version of the game program (for example the German 1.0a), and logs where it found it.
- Includes 0.1.1: works with CDs that have STTNG.ZIP but no STTNG.DIR.

Problems or questions: https://discord.gg/N8wuwK5hF
