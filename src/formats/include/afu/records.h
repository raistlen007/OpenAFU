// Object script files (o_*.bst): the records the original loader (newobj/loader.cpp) reads.
//
// Each record is decoded into an "image": the exact bytes of the structure the original game builds in memory
// for it (verified record-for-record against the original code run in an emulator). Keeping the original layout
// lets the interpreter be ported offset-for-offset; named accessors are added on top as fields are understood.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace afu {

enum class RecordType : std::uint16_t {
  Object = 0x1100, Description = 0x1101, UseList = 0x1102, GetList = 0x1103, LookList = 0x1104, TimerList = 0x1105,
  Condition = 0x1106, Alter = 0x1107, Reaction = 0x1108, Command = 0x1109, Screen = 0x1110, Path = 0x1111,
  General = 0x1113, Conversation = 0x1114, BeamDown = 0x1115, Trigger = 0x1116, Communicate = 0x1117, Choice = 0x1118,
  Unused1119 = 0x1119, Skipped1120 = 0x1120, Unused1121 = 0x1121, Unused1122 = 0x1122,
  EntryEnd = 0x1123, EntryBegin = 0x1124, End = 0x1125, ChoiceA = 0x1126, ChoiceB = 0x1127, Voice = 0x1140,
};

using RecordImage = std::vector<std::uint8_t>;

// Decodes one record body into the original in-memory structure. nullopt: unknown type, wrong body size, or a
// value the original treats as a fatal error.
std::optional<RecordImage> decode_record(std::uint16_t type, std::span<const std::uint8_t> body);

struct Result {
  std::uint16_t type = 0;   // RecordType
  RecordImage image;        // byte at +0x0b is the original's result kind tag
  std::vector<Result> choice_a, choice_b;  // Choice only (records tagged 0x1126 / 0x1127; the last group wins, as in the original)
};

struct ResultBlock {            // one list entry: optional condition + results in file order
  std::optional<RecordImage> condition;
  std::vector<Result> results;
};

struct Description {
  RecordImage image;  // 0xb4 bytes: 0xa5 bytes from the file (text starts at +0x0f), voice info at +0xa8 (0xFF.. if none)
};

struct ObjectFile {
  RecordImage header;  // 0x108-byte object structure (runtime-only fields are zero)
  std::vector<Description> descriptions;
  std::array<std::vector<ResultBlock>, 4> lists;  // use, get, look, timer
  struct Flat { std::uint16_t type; std::uint32_t offset, length; };
  std::vector<Flat> flat;  // every record body in file order (for tools and tests)
};

std::optional<ObjectFile> parse_object_file(std::span<const std::uint8_t> file);

// Phaser data (p_XXXXXX.bst, loader 0xa06b9): a 0x28-byte header structure and up to three result lists run when a
// phaser shot hits the object (stun, "gtp", kill). The original's pointer fields (+0x10, +0x14, +0x18) are left zero in
// `image`; the lists are in the vectors. An empty list is what the original stores as a null pointer. Returns nullopt
// where the original reports a fatal error (bad magic, unknown or repeated section) or would read outside the file.
struct PhaserData {
  std::array<std::uint8_t, 0x28> image{};
  std::vector<ResultBlock> stun, gtp, kill;
};
std::optional<PhaserData> parse_phaser_file(std::span<const std::uint8_t> file);

}  // namespace afu
