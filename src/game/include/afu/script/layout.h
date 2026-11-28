// Views over the original in-memory structures (see afu/records.h). Offsets are the original game's; field
// names are working names taken from the original's own debug messages where possible.
#pragma once
#include <cstdint>
#include <cstring>
#include <span>

namespace afu::script {

inline std::int32_t rd_i32(std::span<const std::uint8_t> m, std::size_t at) { std::int32_t v; std::memcpy(&v, &m[at], 4); return v; }
inline std::int16_t rd_i16(std::span<const std::uint8_t> m, std::size_t at) { std::int16_t v; std::memcpy(&v, &m[at], 2); return v; }
inline std::int8_t rd_i8(std::span<const std::uint8_t> m, std::size_t at) { return static_cast<std::int8_t>(m[at]); }
inline void wr_i16(std::span<std::uint8_t> m, std::size_t at, std::int16_t v) { std::memcpy(&m[at], &v, 2); }

// Object structure (0x108 bytes).
namespace obj {
inline constexpr std::size_t kId = 0x00;         // i32
inline constexpr std::size_t kFlags = 0x04;      // u8: 0x20 active, 0x40 in inventory
inline constexpr std::size_t kState = 0x08;      // i8
inline constexpr std::size_t kWorldX = 0x10, kWorldY = 0x14;            // i32
inline constexpr std::size_t kUnivX = 0x1c, kUnivY = 0x20, kUnivZ = 0x24;  // i32
inline constexpr std::size_t kScreen = 0x30;     // i8
inline constexpr std::size_t kPhaserData = 0x44; // pointer in the original; held separately here
inline constexpr std::size_t kSkills = 0xd0;     // i16, four hex digits = four skill levels
inline constexpr std::size_t kFlags104 = 0x104;  // u8: 0x20 "has a counted condition"
inline constexpr std::uint8_t kActive = 0x20, kInInventory = 0x40;
}  // namespace obj

// Condition structure (0xd0 bytes).
namespace cond {
inline constexpr std::size_t kOther = 0x18;      // i32 object id; -1 any, -2 "must be none"
inline constexpr std::size_t kWhoCan = 0x1c;     // i32 object id; -1 or 0x10 anyone
inline constexpr std::size_t kSub = 0x20;        // 4 sub-conditions of 0x24 bytes
inline constexpr std::size_t kSubSize = 0x24;
inline constexpr std::size_t kOtherX = 0xb0, kOtherY = 0xb4, kOtherZ = 0xb8;  // i32, -1 unused
inline constexpr std::size_t kNearX = 0xbc, kNearY = 0xc0;  // i32, -1: use the object's own position
inline constexpr std::size_t kHowClose = 0xc8;   // i16 distance, -1 unused
inline constexpr std::size_t kSkill = 0xca;      // i16, -1 unused
inline constexpr std::size_t kCounter = 0xcc;    // i16
inline constexpr std::size_t kCounterMode = 0xce;  // i8: -1 none, 1 "do when", 0 "do until"
inline constexpr std::size_t kCounterUsed = 0xcf;  // u8, set when the counter was examined
// inside a sub-condition
inline constexpr std::size_t kSubObject = 0x00;  // i32 id, -1 none
inline constexpr std::size_t kSubWorldX = 0x04, kSubWorldY = 0x08;
inline constexpr std::size_t kSubUnivX = 0x10, kSubUnivY = 0x14, kSubUnivZ = 0x18;
inline constexpr std::size_t kSubScreen = 0x1c;  // i8, -1 unused, -2 "test for inactive"
inline constexpr std::size_t kSubCarried = 0x1d; // i8, -1 unused; for characters: must be in the away team; for things: in inventory (non-zero) or not (zero)
inline constexpr std::size_t kSubState = 0x20;   // i32, -1 unused
}  // namespace cond

}  // namespace afu::script
