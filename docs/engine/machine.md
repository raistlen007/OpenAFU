# The machine: running the original game code

OpenAFU can run the original game program (`STTNG.OVL` from the player's own copy of the game) inside its own small x86 processor, and supply everything around it natively. This makes the game playable in OpenAFU long before every part has been rewritten. Rewritten parts then replace original functions one by one, each checked against the original while the game runs.

The code is in `src/machine`:

- `memory.h`: a flat 32-bit address space made of 4 KB pages. Touching an unmapped page stops the processor with a page fault (no silent garbage).
- `cpu.h`, `cpu.cpp`: the 386 integer instructions in 32-bit protected mode, the way the DOS/4G extender runs the game. Segment registers are supported (their base comes from a descriptor table in guest memory), because the game uses a few non-flat segments for DOS memory and the video window.
- `fpu.h`, `fpu.cpp`, `cpu_fpu.cpp`: the x87 floating point instructions. Values are kept as host doubles, not 80-bit; if this ever makes a visible difference it can be changed there alone.
- `Host`: everything outside the processor. The game reaches DOS, DPMI, the video BIOS and the mouse driver through `INT` instructions, and hardware through `IN`/`OUT`; the host answers those.
- `Cpu::add_hook(address, fn)`: run native code instead of the original function at `address`. This is how rewritten parts take over.
- `Cpu::undefined_flags`: flags the last instruction left undefined by the Intel manual. The game does not depend on them; the comparison test uses this to ignore them.

## How it is checked

`tests/machine_lockstep.cpp` runs the core from a snapshot of the real game and compares every register after every instruction with a reference trace made by an independent emulator from the same snapshot. Snapshots and traces come from the player's own game files, so they are not in the repository and the check is run by hand.

Results so far (bridge scene, mouse polling, timer interrupt, pointer drawing): 3,000,000 instructions, all equal except where the reference emulator interrupted a `REP` string instruction halfway (legal on real hardware; our core finishes the string instruction first, which is also legal).

## Instruction coverage

Measured on the game: the start-up, title, intro and bridge execute 99 distinct instructions (20 of them x87). A static scan of all 2,444 functions adds mainly x87 maths for 3D (fsqrt, fsin/fcos, fpatan, fptan, fyl2x, fxch, fsub/fdiv variants, fnsave/frstor). All of these are implemented. Anything else stops the core with a clear "unsupported instruction" message and its address.
