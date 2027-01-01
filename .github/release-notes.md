**OpenAFU v0.3.4-alpha** adds an experimental version for **Macs** and makes problems much easier to find.

### What changed

- **macOS, experimental:** OpenAFU now comes as an app for Macs with Apple silicon (M1 or later, macOS 11 or later). It is built and tested automatically, but **nobody has played it on a real Mac yet**. If you have one, please tell us how it runs.
- **A better log:** `openafu.log` now says what system, graphics card, driver, screen and sound device the game runs on, and where in the program a crash or freeze happened. Failures that were silent until now are logged too.
- **Logs are kept:** the log of a run that crashed stays as `openafu-crash.log`, and the one before the current as `openafu-previous.log`.
- OpenAFU says why when it cannot open its window.

The full list is in `CHANGELOG.md`.

### Credits

Many thanks to **[Scavanger](https://github.com/Scavanger)**, whose work is in most of the new cutscenes: whole films, camera work, light, planets, the starbase and other models, the Garidian warbird's paint, Scene Resolution and the subtitles over the new films.

Ship models adapted for OpenAFU:

- Enterprise-D, and the Galaxy- and Nebula-class ships made from it: [Big D by Chris Kuhn](https://www.blendswap.com/blends/view/81407), [CC BY-NC-SA 3.0](https://creativecommons.org/licenses/by-nc-sa/3.0/), non-commercial use only
- Garidian and Romulan warbirds: [D'Deridex Class Warbird by Wholock](https://sketchfab.com/3d-models/star-trek-dderidex-class-warbird-4cd1e185eaa645b2ad3eeae31d0c5d0d), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)
- [Excelsior](https://sketchfab.com/3d-models/excelsior-refit-uss-enterprise-ncc-1701-b-76c9ccff44f04333b18a54265a09707c) and [Miranda](https://sketchfab.com/3d-models/miranda-class-miranda-ii-lantree-variant-00a8549581d242318e1ddcd8b7f6b328) classes by Major Stress, CC BY 4.0
- [Type 6 shuttle by octave767](https://sketchfab.com/3d-models/star-trek-type-6-shuttle-e2ca902b9115429ab20293617a9d3317), CC BY 4.0
- [Ferengi Marauder by Crusty Bread](https://sketchfab.com/3d-models/ferengi-marauder-6fc27fc80c90416ea3619f00ab20b40d), CC BY 4.0

The changes made to each model are listed in the `README.md` files under `Enhancements/Models`.

### Download and upgrade

- **Windows 64-bit** — `OpenAFU-v0.3.4-alpha-windows.zip`
- **Linux, experimental** — `OpenAFU-v0.3.4-alpha-linux.tar.gz`
- **macOS, experimental, Apple silicon only** — `OpenAFU-v0.3.4-alpha-macos.zip`

The download is about 500 MB.

**On a Mac**, drag OpenAFU into your Applications folder and open it. macOS refuses the first time, because OpenAFU has no paid Apple developer signature. Then open **System Settings → Privacy & Security**, scroll down and click **Open Anyway**. Your settings, saves and log are in `~/Library/Application Support/OpenAFU`.

You need your own copy of *Star Trek: The Next Generation – A Final Unity*. To upgrade on Windows or Linux, close OpenAFU and extract the contents into your existing OpenAFU folder. Include both the `Enhancements` and `languages` folders. Keep your `openafu.ini`, saves, companion files and any custom packs.

This is an alpha. Please [report problems on Discord](https://discord.gg/AnGKjNfVwz) with your version, your system, whether you used Classic or Enhanced mode, and `openafu.log` (after a crash, `openafu-crash.log`).
