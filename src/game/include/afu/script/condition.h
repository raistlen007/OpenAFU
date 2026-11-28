// Condition evaluation: a port of the original routine at 0xa5939 (newobj/result.cpp), instruction for instruction.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "afu/script/object.h"

namespace afu::script {

// Result bits, exactly as the original returns them.
enum ConditionBits : std::uint32_t {
  kFailOther = 0x2, kWalking = 0x4, kFailSkill = 0x8, kFailNotFound = 0x10, kFailOtherLocation = 0x20,
  kFailPosition = 0x40, kFailWhoCan = 0x80, kFailInventory = 0x100, kFailNotActive = 0x200, kFailScreen = 0x400,
  kFailState = 0x1000, kOtherMatched = 0x2000, kPassed = 0x8000, kFailDoWhen = 0x10000, kFailDoUntil = 0x20000,
  kFailStunned = 0x40000,
};

// What the evaluator needs from the rest of the engine. Objects are the original 0x108-byte structures.
class ConditionHost {
 public:
  virtual ~ConditionHost() = default;
  virtual Object* object_find(std::int32_t id) = 0;         // 0xa908e: loads from disk if needed; null = not found
  virtual Object* object_find_loaded(std::int32_t id) = 0;  // 0xa9023: already-loaded objects only
  virtual Object* current_character() = 0;                  // object used for id 0x10 (world +0x10)
  virtual std::int32_t current_screen() = 0;                                // world +0x20
  virtual bool in_away_team(const Object& object) = 0;      // world +0x7c list
  virtual bool is_stunned(const Object& object) = 0;        // phaser data present and +7 <= +9
  virtual std::vector<Object*> objects_for_position_test() = 0;  // 0xa78a5(0x20)
  virtual std::uint32_t random(std::uint32_t n) = 0;                        // 0x281dd
  virtual void walk_to(std::int32_t who, std::int32_t x, std::int32_t y) = 0;  // Delay(ctx,0) then Execute(0,4,who,-1,x,y)
  virtual void tricorder_sound() = 0;                                       // plays tricordr.rac unless already playing
  // The original reads absolute address 0x10.. when "other" is absent but a location is required (a null
  // pointer read that DOS/4GW allows). Default: zero.
  virtual std::int32_t low_memory_dword(std::uint32_t address) { (void)address; return 0; }
};

struct ConditionContext {
  Object* self = nullptr;        // the object whose results are being run
  std::int32_t other = -1;       // the "other" object id (-1 none)
  std::int32_t who = -1;         // the acting character's object id
  std::uint8_t event = 0;        // 0 use, 1 get, 2 look, 3 timer, 4 walk, 5 talk, 6 talk (already walked up)
  std::int32_t x = -1, y = -1;   // position argument of the event
};

// Returns ConditionBits; kPassed is set only when every test passed. May modify the condition's counter.
std::uint32_t evaluate_condition(ConditionHost& host, const ConditionContext& ctx, std::span<std::uint8_t> condition);

}  // namespace afu::script
