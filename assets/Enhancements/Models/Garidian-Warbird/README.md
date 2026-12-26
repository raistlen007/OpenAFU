# Garidian warbird

**“Star Trek - D'Deridex Class Warbird” by [Wholock](https://sketchfab.com/wholock)** · [Sketchfab](https://sketchfab.com/3d-models/star-trek-dderidex-class-warbird-4cd1e185eaa645b2ad3eeae31d0c5d0d) · licensed under [Creative Commons Attribution (CC BY 4.0)](https://creativecommons.org/licenses/by/4.0/) · **modified for OpenAFU**

The two adapted models keep Wholock's license. Retain the author, source, license and change notice with any copies. No endorsement by the author or grant of separate Star Trek franchise rights is implied.

## Changes to Wholock's model

- Turned bow-forward, scaled to the ship's size and placed at the pivot of the game's own `garidian.3dv`.
- Recolored as the Garidian warbird of the game's viewscreen: tan hull, blue-gray inner wings, crimson markings, engines blue in front and cyan inside. The dark panel on the face is gone, and the windows are fewer and dimmer.
- Textures resampled (without AI) and given fine hull plating, with normal and roughness maps derived from them.
- The tip of the beak slightly blunted. Curved edges rounded in `cinematic.glb`. The rest of the hull keeps its supplied shape.
- Glowing parts split into emission groups, attachment points and detail levels added.

## Files and use

| File | Use | Triangles (LOD0 / 1 / 2) | Hull maps |
| --- | --- | ---: | ---: |
| tactical.glb | Tactical combat (replaces the game's `garidian.3dv`) | 30,828 / 8,323 / 2,620 | 2048 × 2048 |
| cinematic.glb | Real-time cinematics (no scene uses it yet) | 114,394 / 33,992 | 4096 × 4096 |
| ship.json | OpenAFU's description: what it replaces, fitting, emission controls | | |

The game's Romulan warbird (`romulan.3dv`) keeps its original model.

## Conventions (OpenAFU asset contract)

glTF 2.0, metres, +Y up, bow +Z, port +X. Full rules: `docs/agent-notes/enhanced-models-asset-contract.md` in the OpenAFU source.
Emission groups: `Windows`, `Nacelle_P/S` (inner grilles), `Engine_Fwd_P/S` (front).
