# Conversation files (`w<world>c<number>.bst`)

`w%03xc%03d.bst`: world in hex, conversation number in decimal (both signed bytes in the engine). Loaded by the routine at 0x9c05f (`newobj/converse.cpp`), ported as `afu::load_conversation` (`src/formats/records.cpp`, types in `afu/conversation.h`). Checked against the original routine in an emulator: 800 synthetic cases, some loading two files into one conversation (`tests/vectors/conversation.txt`, run by `afu-format-tests`) and all 182 real files (`afu-golden-tests`). Generator: `tools/verify/conv_vectors.py`.

## In memory
A conversation is an array of **situations** (0xc bytes each: state count, state bytes, list of responses). A situation's state bytes are indexed by response id. A **response** is a 0x44-byte structure; new ones go to the front of their situation's list.

## Records
All tags are 16-bit; every record except the response has a 16-bit length after the tag.
- `0x1128` response, fixed 0x13a bytes with the tag and no length: +2 situation index, +4 response id, +6 text (zero-terminated), +0x105 starting state byte, +0x10a and +0x10c signed words (structure +0x18, +0x1c), +0x122 dword (+0x34), +0x126 signed word (+0x38), +0x130 and +0x134 dwords (+0x08, +0x0c), +0x138 word (+0x10). The starting state is stored only on a first load; a reload keeps the states.
- The records that follow apply to the response just read:
  - `0x1129` who can say it: a dword character id per record; 0x10 means anyone (mask of all ones), otherwise bit `id & 31` is set in the mask at +0x14.
  - `0x1130`..`0x1133` four lists of word pairs (structure +0x20..+0x2c), newest first.
  - `0x1134` text lines: text, then at +0x105/+0x109 from the length word two dwords and at +0x10d a word; kept in file order (+0x3c).
  - `0x1135` a result list in the object-file layout (count byte, entries); structure +0x30.
- Runs of `0x1129`, `0x113x` and `0x1134` records repeat the tag before each record and end with `0x1125`. A different tag inside a run is the original's "Confused ..." fatal error; any other tag is "Unknown record".
- A lone `0x1125` is skipped; two in a row, or one at the end of the file, end the load.

## Result order
After every record it reads into a block, the shared record reader (0x9e2d1) sorts the block's results by the signed byte at +0x0a of their structures, with a simple exchange sort (0x2b8eb, comparison 0x9e294). The order in memory is therefore not the file order. This applies to object files and phaser files too; the port reproduces the sort exactly because it is not stable. The conversation and phaser checks compare the result kinds in list order.

## The conversation store (0x9d0fc, 0x9ccb4, 0x9c9fd, 0x9cd76, 0x9d98f)

Implemented in `src/game/conversation/store.cpp` (`afu::ConversationStore`), checked on 600 sequences of the original routines (`tools/verify/store_vectors.py`, `tests/vectors/store.txt`).

- Table of loaded conversations (0xc bytes each: world, number, situation count, index into the situation pool or -1). World 0 means 0x5f.
- A conversation is loaded on first use (initial load, which stores each response's starting state), then **put away**: the situation array moves into the situation pool (`{count, offset}`) and each state array into the state pool; all responses are freed. A later run reloads the responses (reload leaves states alone) and puts them away again.
- A state byte of 4 is never overwritten by `set_state`; an id out of range logs "Bad ACTIONID"; a situation past the count is fatal.
- Pool capacities follow the grow helper 0x14ae8: while capacity <= needed, capacity = (capacity * size + 0x1ff) / size. They are saved, so savegames depend on them (table and situation pool 42 on first use, state pool 511).
- Replay buffers: 4-byte length, entries, closed with `ff ff`; the list keeps nine, newest first.
- Savegame part: marker byte 0, six dwords (used and capacity of table, situation pool, state pool), the raw table, the raw situation pool, the state pool bytes, the replay buffers (dword length, bytes), and three 14-byte buffers. Pointer fields are written as zero here; the original writes stale heap pointers, which loading ignores.

Not ported yet: the step routine 0x9ac1c (menu, speech, animation) behind `ConversationHost::step`.
