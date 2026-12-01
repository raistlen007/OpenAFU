**Fix release for other game versions** (for example the German release, version 1.0a).

OpenAFU speeds the game up by skipping its waiting loops. To spot them, it watches the game's clock. Until now it looked for the clock where the English version 1.01a keeps it; in other versions that spot holds something else. OpenAFU now finds the clock in whatever version you have.

**You need your own copy of the game** (CD-ROM, CD image or GOG). This download contains no game files.

### Download
- **Windows (64-bit):** `OpenAFU-v0.1.2-alpha-windows.zip`. Unzip it over your current OpenAFU; your settings and saves are kept.
- **Linux (experimental, untested):** `OpenAFU-v0.1.2-alpha-linux.tar.gz`.

### Changes
- Finds the game clock in any version of the game program, and logs where it found it.
- Includes 0.1.1: works with CDs that have STTNG.ZIP but no STTNG.DIR.

Problems or questions: https://discord.gg/N8wuwK5hF
