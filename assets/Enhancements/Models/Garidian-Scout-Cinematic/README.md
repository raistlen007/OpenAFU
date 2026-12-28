# Garidian scout

**“Star Trek Romulan Scout Ship” by Dazza (@Dazza_2028729)** · [Printables](https://www.printables.com/model/1815705-star-trek-romulan-scout-ship) · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

Fan art. The adapted model stays under CC BY 4.0. Keep the author, source, license and change notice with any copies. No endorsement or grant of separate Star Trek franchise rights is implied.

Changes for OpenAFU (2026-12-27), all made by `tools/assets/convert_scout.py`: converted from STL (a model for 3D printing, without colours) to glTF; scaled to 40.2 m width, flattened and shortened to the proportions of the ship in the original films; normals, UV map and baked shade added; painted after the scout in `Garidian-Scout`, which was made for OpenAFU (beige hull with sand-coloured edges, a wine-red star with thin rays on the back and the belly, a red stripe along the middle, red fields on the head and the nacelles, turquoise engines); a thin bow over the neck and two prongs under the tail added; cabin windows along the head and the tail, some of them lit.

| File | Use | Triangles | Maps |
| --- | --- | ---: | ---: |
| cinematic.glb | Real-time cinematics | 47,432 | 4096 × 4096 |
| ship.json | OpenAFU's description | | |

The game has no scout model of its own, so combat does not use it (`"replaces": []`). Emission groups: `Windows_Hull` (the bridge and cabins), `Nacelle_P/S` (the long panels), `Bussard_P/S` (the openings in front).
