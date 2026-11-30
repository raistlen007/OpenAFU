# Changes

## 0.1.0-alpha (first test release)

- Runs the original *A Final Unity* (`STTNG.OVL`) in OpenAFU's own x86/DOS environment, with no DOSBox needed.
- Finds the game by itself in a folder, a CD drive, a CD image (`.cue`/`.bin`/`.iso`) or the GOG release. You choose it on the first start; hold Shift while starting to choose again.
- Space combat is drawn by the graphics card (OpenGL 3.3) at the window's resolution, with smoothed edges. It uses the original textures, lighting and colours. Switch it off with `hires3d=0`.
- The title card can be skipped with any key or click. The logo and films still play. To keep the original behaviour, use `skip_title=0`.
- Resizable window and borderless fullscreen (F11 or Alt+Enter).
- Sound Blaster music, sound effects and speech.
- Saves, settings and logs are kept next to the program. F12 takes a snapshot for bug reports.
- Windows (64-bit); Linux (experimental, untested).
