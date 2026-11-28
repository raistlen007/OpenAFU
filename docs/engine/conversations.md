# The conversation runner (0x9d0fc, 0x9ccb4, 0x9ac1c)

Code: `src/game/conversation/store.cpp` (opener, loop, store) and `step.cpp` (one step). The engine supplies a `ConversationHost`: one virtual method per routine the original calls (objects 0xa908e, away-team list, sprites, dialogs, menu, voice, rand, result runner 0xa26ec). Checked against the original with 150 stored sequences of `0x9d0fc` (run flag set) in `tests/vectors/step.txt`; the generator is `tools/verify/step_vectors.py` and compares the call sequence plus the final pools, replay buffers and speaker state.

## Opener (0x9d0fc)
- Outermost run only: speaker state reset, replay buffer started. At the end the replay buffer is closed (or dropped if nothing was said: out flag 0) and the speaker is put back into the animation it was in (`ConvSpeaker`).
- A nested run (from a result) shares the replay buffer and speaker.

## Step (0x9ac1c)
1. Nothing is said when the world's flag byte is set.
2. Candidates: a response is looked at when its who-mask is all ones and its text starts with a space or is empty, or when the mask has the asker's bit (bit 16 stands for ids 0x10 and up and for -1). Away worlds other than 0 and 0x5f require the asker to be in the away team (for asker ids up to 0x10).
3. A state byte of 1 becomes 2 as soon as the response is looked at (when the step flag is set). Only state 2 speaks. The responder (field +0x34: 0x10 = default speaker, 0x20..0x30 minus 0x20 = "away-team only", 0x30..0x40 minus 0x30 = "optional") must be active; in worlds 1..15 a character who is not in the away team is skipped. The responder variable is left at the value of the last response looked at; the speaker-turn code uses it.
4. A text of exactly 0xfe characters ending in `@` at offset 0xfd carries voice codes after an opening `@`. The line is cut in front of the codes (spaces before the `@` dropped) by writing a NUL and 0x7f into the stored text, in place. All 111 such texts in the real files have 100+ spaces in front and field +0x0c = 0xfd.
5. One candidate: say it. Several: show the menu of texts and take the answer.
6. Speaker animation (only when the asker has an object and no speaker is set): worlds outside 1..15 use animation 0; otherwise the speaker turns towards the responder when both are on the same screen (animations 0x29 left / 0x2a right, or 0x4d when the responder is lower); the loop waits until the turn animation ends.
7. Field +0x0c picks the voice: 0xfb and 0xfc make the speaker turn left or right (the voice arguments are then uninitialised stack values in the original; the port passes zeros and the tests ignore them), 0xfd reads the codes from the tail (`%1x%02x` after the asker's id digit, searched backwards in groups of four), anything else passes +0x0c, the signed word at +0x10 and +0x08.
8. Replay entry (6 bytes: world, number, situation, response id, asker or 0xff, reply count - 1) when the replay flag 0x1683c0 is set and a line was said, or when there is a reply.
9. Reply: the response's text list (+0x3c). One text is picked at random for the voice fields only; the spoken text is always the first (an original quirk, kept). A first text of 0xfe+ characters ending in `>` is joined with the second text. The reply's speaker is looked up without the 0x10 substitution; its animation comes from the sprite state flags.
10. State changes: the four change lists set values 3, 1, 2, 4; then the result list runs through the host with context {event 0, self = executing object or asker, other -1, who, -1, -1}. The next situation is field +0x1c.

Real data: the 24 turn lines (+0x0c = 0xfb or 0xfc) have no text, so nothing is spoken and the uninitialised voice arguments never reach the voice routine; all 828 four-character groups in the 111 voice-code tails are one decimal digit plus three hex digits.

Not modelled: a nested run that reloads the same conversation and frees responses of the current one (the original reads freed memory afterwards); cases where the original reads uninitialised memory or dereferences null (an asker below 0 in the turn code, a `>` text with no second text).
