# Script records (object .bst files): how the original loads them

Source: the original loader (`newobj/loader.cpp`, dispatch routine at 0x9e2d1 in STTNG.OVL), read from the
disassembly. Third-party format notes were used only as a cross-check.

Every record starts with a `u16` type `0x11tt`. Entry records then carry an `i16` body length and the body.
"Repeating" types are followed directly by further `length + body` pairs until a `0x1125` terminator.
The dispatcher fills a result block `{ condition, list of results }`; results are appended in file order.

| Type   | Meaning (working name) | Original parser | In-memory size | Repeats |
| ---    | ---                    | ---             | ---            | ---     |
| 0x1106 | condition              | 0x9f02e         | 0xd0           | no (stored as the block's condition) |
| 0x1107 | alter                  | 0x9f315         | 0xc4           | yes |
| 0x1108 | reaction               | 0x9f582         |                | yes |
| 0x1109 | command                | 0x9f6da         |                | yes |
| 0x1110 | screen                 | 0x9f8a1         |                | no  |
| 0x1111 | path                   | 0x9fa69         |                | no  |
| 0x1113 | general                | 0x9fc1c         |                | no  |
| 0x1114 | conversation           | 0x9fd23         |                | yes |
| 0x1115 | beam-down              | 0x9fe2c         |                | no  |
| 0x1116 | trigger                | 0x9ff0d         |                | yes |
| 0x1117 | communicate            | 0x9ffea         |                | no  |
| 0x1118 | choice                 | 0xa00e3         |                | no; followed by nested blocks tagged 0x1126 / 0x1127 (each parsed recursively; a condition inside is a fatal error), ended by 0x1125 |
| 0x1119 | (planet?)              | 0xa02ee         |                | no  |
| 0x1120 | skipped                | none            |                | body is ignored |
| 0x1121 | (game?)                | 0xa030b         |                | no  |
| 0x1122 | (encounter?)           | 0xa021f         |                | no  |

Any other type is the fatal error "Bad record". Many 16-bit fields are stored in the file as the top half of an
unaligned 32-bit read (`value >> 16`), i.e. they are signed 16-bit values; `0xFF` bytes often mean "none" (-1).

## Helpers that must behave exactly

* `rand`: `state = state * 0x41C64E6D + 0x3039; return (state >> 16) & 0x7FFF` (Watcom runtime).
* `Random(n)` (0x281dd): `((rand() & 0xFF) * n + 0x80) >> 8`.
* `ObjectFind(id)` (0xa908e): valid ids are 0..0x610000 except 0x10; looks in the loaded set, else loads from file.
* Lists (lib/lists.cpp): singly linked, node = `{data, ?, next}`; append walks to the tail.
