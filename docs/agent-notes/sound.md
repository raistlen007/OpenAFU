# Sound (2026-11-29)

## Approach (decided with the maintainer)
Stage 1 (done): emulate a Sound Blaster 16 + 8237 DMA controller (`src/dos/sound_blaster.*`). The game's own HMI SOS driver (loaded from the data at run time into its own 32-bit code segment, selector 0x48, base ~0x145e000) runs unchanged and mixes into its DMA buffer; OpenAFU plays that buffer through SDL3. Exact by construction, and a reference recording for later.
Stage 2 (later, for enhancements): replace the game's own sound calls ("play voice file", "play effect", volumes) with native code that feeds SDL3 directly (better quality voices, separate volumes, replacement sounds). Check against stage-1 output.

## What the driver does (observed)
- sttng.ini: Audio=SB16, Port=0x220, IRQ=0x5, DMA=0x1, Sound/Music/Voices=ON. OpenAFU writes this as the default ini (with Movies=ON, Video=LO15).
- DSP reset, version, sets rate with 41h (0x5622 = 22050 Hz), DMA channel 1 mode 59h (auto-init, read), buffer at 0x4100 (DOS memory), count 0x0fff, then DSP B4h (16-bit, auto-init) mode 30h (signed, stereo) length 0x0fff. 16-bit sound goes through the 8-bit DMA channel (HDMA = DMA 1), two byte transfers per sample. Output so far is mono content (L = R).
- IRQ 5: handler installed with INT 21h AH=25h, vector 0Dh, at DS:EDX = driver segment:0x748. Unmasks IRQ 5 in the PIC (port 21h b8 -> 98).
- Polls DMA count (ports 0Ch/03h) for the play position.

## Bugs fixed on the way
- Interrupt/mouse handlers must be selector:offset (driver has its own CS); external_interrupt loads the handler's CS; mouse callback returns via POPAD/IRETD stub so the interrupted CS is restored.

## Real-time playback (emu_main.cpp)
- Audio stream at the card's rate (SDL converts). Queue target 120 ms; queue level smoothed (EMA ~1 s); playback ratio nudged at most 1%. Earlier versions (per-frame ratio up to 5%, or dropping chunks) caused wavering music and pops.
- Emulated CPU speed default 30,000 instructions per game ms (`cpu=` in openafu.ini). The maintainer's PC: ~40 achieved at a 40k target with dips to 34 in heavy scenes, which ran game time behind real time and starved the audio.

## Status / open
- Headless WAV of the intro (31 s): no clipping, sound-like signal; copy at OpenAFU-test\intro_test.wav for the maintainer to listen to (decides whether music distortion is in the emulation or in real-time playback).
- Mixer volume registers are not applied (full scale). FM (OPL) not emulated: the game's music is digital.
- Machine save states do not include the Sound Blaster/DMA state yet.
- (Note: the native engine, openafu, plays sound on SDL streams through its own mixer, SdlSounds, not through this emulation; this document describes the emulator build, openafu-emu.exe.)

## Repeating sounds (2026-12-23)
- The sound bed 0x22828(name, repeat, from, volume): after its end a repeating sound goes on from frame `from`, not from its start (astro.rac 0x1b140, compute.rac 0x19740, one value per away ambient in 0x3b486, bridgamb.rac 0). Measured in afu-dos-run (AFU_WAV): astro.rac comes round every 727,582 frames, compute.rac every 730,668; openafu the same (recorded with SDL_AUDIO_DRIVER=disk).
- The original clicks at the seam too: bridgamb.rac jumps from about -4420 to 0 on the right channel every 1.48 s. Classic keeps that; Enhanced blends the last 1024 frames into those before `from` (`afu::smooth_loop`, `smoothloops=`).

## Films
- Video=HIxx: 320x200 film drawn in a box in a 640x480 mode. Video=LO15: 320x200 15-bit mode, film fills the screen (matches DOSBox, per the maintainer). The film decoder writes 5-5-5 pixels even in 16-bit modes, so HI16/LO16 look green. Default LO15.
- Remaining slight green in dark film pixels is what the original decoder computes (lockstep-verified); possibly authentic.

## CPU speed work
- Lazy arithmetic flags + single-compare instruction fetch: ~15% fewer host instructions per guest instruction (about 163 now; a decoded-instruction cache would be the next big step).
