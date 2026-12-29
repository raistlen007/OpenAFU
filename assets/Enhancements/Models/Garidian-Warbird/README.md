# Garidian warbird

**“Star Trek - D'Deridex Class Warbird” by [Wholock](https://sketchfab.com/wholock)** · [Sketchfab](https://sketchfab.com/3d-models/star-trek-dderidex-class-warbird-4cd1e185eaa645b2ad3eeae31d0c5d0d) · licensed under [Creative Commons Attribution (CC BY 4.0)](https://creativecommons.org/licenses/by/4.0/) · **modified for OpenAFU**

The two adapted models keep Wholock's license. Retain the author, source, license and change notice with any copies. No endorsement by the author or grant of separate Star Trek franchise rights is implied.

## Changes to Wholock's model

- Turned bow-forward, scaled to the ship's size and placed at the pivot of the game's own `garidian.3dv`.
- Recolored as the Garidian warbird of the game's films: beige hull, gray-green inner wings with dark gaps, a wine-red crest, beak and keel, engines blue in front and cyan inside. The colors and where they go follow the paint scheme of [Scavanger](https://github.com/Scavanger)'s warbird for OpenAFU, laid over this model's own detail. The dark panel on the face is gone, and the windows are fewer and dimmer.
- Textures resampled (without AI) and given fine hull plating, with normal and roughness maps derived from them.
- The tip of the beak slightly blunted. Curved edges rounded in `cinematic.glb`. In `cinematic.glb` the crease down the front of the head is rounded too (`Animation-Handover/Romulan-Warbird/Tools/seam.py`, applied to the finished .glb, so `Blender/cinematic.blend` still has the crease). The rest of the hull keeps its supplied shape.
- In the detailed level of `cinematic.glb`, the inner faces of the wings and both warp engines have new hull plates, pipes and fittings, a new recessed warp grille with slats and ribs, louvres over the side collectors, and new pictures (`Garidian_Plating_*`, `Garidian_Grille_Emission`, `Garidian_Collector_Emission`, `Garidian_Bands_*`). Also, the sides and back of the head have new hull plates cut from the supplied surface, and its window bands have new pictures with frames. All of these are made from formulas for OpenAFU (`Animation-Handover/Garidian-Warbird/Tools/Inner-wing`). The outline, size and attachment points are unchanged.
- Glowing parts split into emission groups, attachment points and detail levels added.

## Files and use

| File | Use | Triangles (LOD0 / 1 / 2) | Hull maps |
| --- | --- | ---: | ---: |
| tactical.glb | Tactical combat (replaces the game's `garidian.3dv`) | 30,828 / 8,323 / 2,620 | 2048 × 2048 |
| cinematic.glb | Real-time cinematics and the bridge viewscreen | 419,527 / 36,030 | 4096 × 4096 |
| ship.json | OpenAFU's description: what it replaces, fitting, emission controls | | |

The game's Romulan warbird (`romulan.3dv`) keeps its original model.

## Conventions (OpenAFU asset contract)

glTF 2.0, metres, +Y up, bow +Z, port +X. Full rules: `docs/agent-notes/enhanced-models-asset-contract.md` in the OpenAFU source.
Emission groups: `Windows`, `Nacelle_P/S` (inner grilles), `Engine_Fwd_P/S` (front).
