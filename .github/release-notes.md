### Changes

- `openafu.log` tells much more when something goes wrong. It starts with the program itself, so problems in the launcher are in it too, and says what system, graphics card, driver, screen and sound device the game runs on. A crash or a freeze writes where in the program it happened. Failures that were silent until now are logged: graphics the driver refuses, sounds and films that are missing or damaged, a game copy that cannot be read to its end, and saved games or settings that cannot be written.
- The log of a run that crashed is kept as `openafu-crash.log`, and the one before the current as `openafu-previous.log`. Until now the next start overwrote it.
- OpenAFU says why when it cannot open its window, instead of closing without a word.
- New, experimental: a **macOS** version for Macs with Apple silicon (M1 and later). `OpenAFU.app` keeps settings, saves, log, language packs and textures in `~/Library/Application Support/OpenAFU`, and is drawn with all of a Retina screen's pixels. Nobody has played it on a real Mac yet, so reports are very welcome. macOS asks you to allow the app once; the README says how.
