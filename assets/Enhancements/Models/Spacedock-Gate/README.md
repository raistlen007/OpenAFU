# Spacedock gate

The roof around the spacedock doors, the two doors and the hall behind them with its great column, wings, pier and round wall, for close shots. Made from scratch for OpenAFU by [Scavanger](https://github.com/Scavanger) with `tools/assets/build_spacedock.py gate`. The plan of the roof and doors was measured in the original film `basarriv`, the hall is our own design; no original geometry, texture or picture is part of it. Fan art: no endorsement or grant of separate Star Trek franchise rights is implied.

| File | Use | Maps |
| --- | --- | ---: |
| cinematic.glb | Real-time cinematics | up to 4096 × 4096 |
| ship.json | OpenAFU's description | |

The origin is the doorway's upper left corner, +X runs to the right, +Y up the slope of the roof and +Z out of it. The animation `Doors_Open` slides the doors apart: at 0 s they are closed, at 1 s each has moved by its own width. Emission groups: `Windows_Roof`, `Windows_Far`, `Lights_Door`, `Strip`, `Rail`, `Hall_Wall`, `Hall_Floor`, `Hall_Column`, `Hall_Block`, `Hall_Rail`, `Pier`, and `Beam_0` to `Beam_4`: the lamps on the beam, which blink in five turns so that they run towards the gate.
