# USS Enterprise NCC-1701-D

**“Big D” by Chris Kuhn (Kuhn Industries)** · [Blend Swap #81407](https://www.blendswap.com/blends/view/81407) · [CC BY-NC-SA 3.0 Unported](https://creativecommons.org/licenses/by-nc-sa/3.0/)

Noncommercial fan art. The two adapted assets and their preview renders carry the same CC BY-NC-SA 3.0 license. Retain the author, source, license and change notice with any copies. No endorsement or grant of separate Star Trek franchise rights is implied.

The conversion uses Kuhn’s geometry and original textures. Changes include removing the interior set, reducing geometry for combat, transferring normals, deriving panel normals and illuminated cabins from the original masks, separating the insignia, replacing glass lighting with emissive materials, setting the ship scale, and adding attachment nodes.

OpenAFU changes (2026-12-19): the bow turned to +Z and the origin moved to the original game model's pivot (one node added above the ship; geometry and textures unchanged); the attachment nodes renamed from `HP_` to OpenAFU's `AP_<Kind>_<Name>` and turned so each points along its local +Y; the engine and light materials renamed to `EM_<Group>`, and the cabin-lit hull materials given an `afu_emission` group. Conversion script: `tools/assets/convert_entd.py`.

OpenAFU changes (2026-12-25), cinematic.glb only: the hull repainted from Kuhn's original masks (the first conversion had his light and dark paint swapped and outlined the panels), fewer cabins lit, and the registry on the pylons and under the saucer redrawn after photos of the show's filming models. Script: `tools/assets/paint_entd.py`.

## Files and use

| File | Use | Triangles | Hull maps |
| --- | --- | ---: | ---: |
| tactical.glb | Tactical combat (replaces the game's `enterprs.3dv`) | 21,915 | 2048 × 2048 |
| cinematic.glb | Real-time cinematics (fly-bys, arrivals, title shots) | 382,695 | 4096 × 4096 |
| ship.json | OpenAFU's description: what it replaces, fitting, emission controls | | |

Decoded on the graphics card with full mipmaps, the textures take about 219 MiB (tactical) and 859 MiB
(cinematic). The launcher's MODEL TEXTURES setting can halve them.

## Conventions (OpenAFU asset contract)

glTF 2.0, metres, +Y up, bow +Z, port +X; origin at the pivot of the game's own `ENTERPRS.3DV`. Full
rules: `docs/agent-notes/enhanced-models-asset-contract.md` in the OpenAFU source.

| Original name | OpenAFU emission group |
| --- | --- |
| Warp_Port / Warp_Starboard | `Nacelle_P` / `Nacelle_S` |
| Bussard_Port / Bussard_Starboard | `Bussard_P` / `Bussard_S` |
| Deflector | `Deflector` |
| Impulse_Main | `Impulse_Main` |
| Impulse_Port / Impulse_Starboard | `Impulse_Saucer_P` / `Impulse_Saucer_S` |
| Nav_Port / Nav_Starboard / Nav_Strobe | `NavLight_P` / `NavLight_S` / `Strobe` |
| Hull_Upper / Hull_Lower / Hull_Drive / Rim_Windows (cabin lights) | `Windows_Upper` / `Windows_Lower` / `Windows_Drive` / `Windows_Rim` |

Attachment points (28): phasers `AP_Phaser_SaucerDorsal_P/S/Bow`, `AP_Phaser_SaucerVentral_P/S/Bow`,
`AP_Phaser_Pylon_P/S`; torpedoes `AP_Torpedo_Fwd/Aft`; tractor `AP_Tractor_Ventral`; engines
`AP_Engine_Nacelle_P/S`, `AP_Engine_Bussard_P/S`, `AP_Engine_Impulse_Main`, `AP_Engine_Impulse_Saucer_P/S`,
`AP_Engine_Deflector`; shields `AP_Shield_P/S/Bow/Stern`; damage `AP_Damage_Nacelle_P/S`, `AP_Damage_Bridge`,
`AP_Damage_Engineering`; shuttles `AP_Shuttle_Main`.
