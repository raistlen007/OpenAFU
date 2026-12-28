# Garidian warbird

**“Romulan Warbird” by Crusty Bread** · [Sketchfab](https://sketchfab.com/3d-models/romulan-warbird-ca8b3eec08b14041a609e15e19af3a3a) · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

Fan art. The adapted model stays under CC BY 4.0. Keep the author, source, license and change notice with any copies. No endorsement or grant of separate Star Trek franchise rights is implied.

Changes for OpenAFU (2026-12-26), all made by `tools/assets/convert_warbird.py`: converted from OBJ to glTF, scaled to the length of the game's own model (1,094.6 m) and moved to its pivot; repainted from Romulan green to the Garidian colours of the original films (beige hull, wine-red crest, beak and keel, turquoise engines with a blue front, almost white cabin lights); the inner side of the engines painted for close shots (an even grid over the grille, a green lamp and light bars before it); some two in five cabins lit, in groups, the others dark; a roughness map made from the shine map; the glowing triangles split into `EM_` materials. Geometry, UV map and normal map are the author's.

| File | Use | Triangles | Maps |
| --- | --- | ---: | ---: |
| cinematic.glb | Real-time cinematics | 10,768 | 4096 × 4096 |
| ship.json | OpenAFU's description | | |

Combat keeps the original model (`"replaces": []`). Emission groups: `Windows_Hull`, `Nacelle_P/S` (the grilles), `Bussard_P/S` (the fronts).
