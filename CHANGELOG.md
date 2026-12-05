# Changes

## 0.1.2-alpha

- Fixed a freeze: the game could get stuck on a black screen, for example when moving to another screen on an away mission. It happened when OpenAFU skipped one of the game's waiting loops just as the game briefly paused its interrupts; nothing could then wake it up. OpenAFU now only skips waiting while interrupts are on.
- Other game versions (for example the German 1.0a): OpenAFU now finds the game's clock in any version of the program. Before, it watched the place where the English 1.01a keeps it, which in other versions holds something else. Waiting screens now skip properly there, and the game gets the processor time it expects.
- The log says where the game clock was found.

## 0.1.1-alpha

- Works with CD releases that have no STTNG.DIR next to STTNG.ZIP: OpenAFU now makes that file itself, in memory, from STTNG.ZIP. Before this, it said "the CD's STTNG.ZIP and STTNG.DIR are missing".
- If the game program is a version OpenAFU doesn't know, space combat is left to the game's own drawing instead of risking a crash. The log says which program version was found.

## 0.1.0-alpha (first test release)

- Runs the original *A Final Unity* (`STTNG.OVL`) in OpenAFU's own x86/DOS environment, with no DOSBox needed.
- Finds the game by itself in a folder, a CD drive, a CD image (`.cue`/`.bin`/`.iso`) or the GOG release. You choose it on the first start; hold Shift while starting to choose again.
- Space combat is drawn by the graphics card (OpenGL 3.3) at the window's resolution, with smoothed edges. It uses the original textures, lighting and colours. Switch it off with `hires3d=0`.
- The title card can be skipped with any key or click. The logo and films still play. To keep the original behaviour, use `skip_title=0`.
- Resizable window and borderless fullscreen (F11 or Alt+Enter).
- Sound Blaster music, sound effects and speech.
- Saves, settings and logs are kept next to the program. F12 takes a snapshot for bug reports.
- Windows (64-bit); Linux (experimental, untested).
