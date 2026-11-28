// Result executors and the entry/result runners: ports of newobj/result.cpp (original addresses in comments).
#pragma once
#include <cstdint>
#include <functional>
#include <span>
#include <string>

#include "afu/script/condition.h"
#include "afu/script/object.h"

namespace afu::script {

inline constexpr std::uint32_t kStopHere = 0x800;  // executor return bit: stop running this entry list
inline constexpr std::int32_t kEnterpriseId = 0x5f0100;

// Engine services the executors call. Methods named fXXXXX are original routines not yet identified; the
// number is the original address. Sprite arguments are the object's sprite handle (object +0xe8).
class ResultHost : public ConditionHost {
 public:
  virtual bool world_flag0() = 0;                 // byte at world +0
  virtual std::int32_t world_field8() = 0;        // i32 at world +8 (speaker used when "who" is not a character)
  virtual std::int32_t now() = 0;                 // game clock (0x159554)
  virtual void f3fa61(int kind, std::int32_t x, std::int32_t y, std::int32_t& out_field_c4, std::int16_t& out_value) = 0;
  virtual void f24749(std::uint32_t sprite, std::int32_t value) = 0;
  virtual void sprite_move(std::uint32_t sprite, std::int32_t x, std::int32_t y) = 0;  // 0x2421e
  virtual void f124b8(std::uint32_t sprite, std::int32_t value) = 0;                    // sets sprite +0x10 (priority?)
  virtual void set_time(std::int32_t value) = 0;                                        // 0x4f7ec
  virtual void set_global_210350(std::int32_t v) = 0;
  virtual void set_global_210354(std::int32_t v) = 0;
  // queues a timed move in universe space (original: 0x24-byte record pushed on list 0x2115cc)
  virtual void queue_travel(std::int32_t id, std::int32_t start_time, std::int32_t duration, const std::int32_t from[3], const std::int32_t to[3]) = 0;
  virtual void object_get(Object& o) = 0;         // 0xa5193 "Got object"
  virtual void object_drop(Object& o) = 0;        // 0xa5235 "is Dropped"
  virtual void object_activate(Object& o) = 0;    // 0xa5546
  virtual void object_deactivate(Object& o) = 0;  // 0xa557d
  virtual void execute(Object* self, int event, std::int32_t a, std::int32_t b, std::int32_t x, std::int32_t y) = 0;  // 0xa92ee
  virtual void f56c2(Object& o) = 0;
  virtual void f56a3() = 0;                       // "Walk Object not supported yet"
  virtual void f570c(Object& o) = 0;
  virtual void f57ad(Object& o) = 0;
  virtual bool timed_contains(Object& o) = 0;     // world +0xa8 list
  virtual void timed_add(Object& o) = 0;
  virtual void timed_remove(Object& o) = 0;
  virtual void f5fcf2() = 0;
  virtual void f24090(std::uint32_t sprite) = 0;
  virtual void f20d30(std::uint32_t sprite) = 0;
  virtual void f24492(std::uint32_t sprite, std::int32_t value) = 0;
  // Original: loop of "update windows (0x1be4d) / 0x2769f" until the sprite's flag 4 is set.
  virtual void wait_for_sprite(std::uint32_t sprite, std::int32_t value) = 0;
  virtual void talk(std::int32_t world, Object& self, std::int32_t speaker, const char* text, std::int32_t a, std::int32_t b, std::int32_t c) = 0;  // 0xafd5f
  virtual void faaf8e(std::int32_t who, Object& o) = 0;
  virtual void fabe6a(Object& o) = 0;             // called after every alter (marks the object changed)
};

// 0xa28e6. Returns 0, 2 (no object to alter) or kStopHere.
std::uint32_t execute_alter(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> alter);

// Runs one result (dispatch on the kind byte at +0x0b); returns the executor's status (0 = carry on).
using ResultExecutor = std::function<std::uint32_t(const ConditionContext&, const Result&)>;

// 0xa27a7: runs results in order until one returns non-zero; returns that status (0 if none did).
// `service` is called before each result (the original services the sound queue there).
std::uint32_t run_results(const ConditionContext& ctx, const std::vector<Result>& results, const ResultExecutor& exec,
                          const std::function<void()>& service = {});

// 0xa26ec: runs an entry list. For each entry: no condition -> run its results; otherwise evaluate the condition
// and run the results only if nothing but kPassed / kOtherMatched came back. Stops after kStopHere.
// Returns the accumulated status bits.
std::uint32_t run_entries(ResultHost& host, const ConditionContext& ctx, std::vector<Entry>& entries, const ResultExecutor& exec,
                          const std::function<void()>& service = {});

}  // namespace afu::script
