// Result executors and the entry/result runners: ports of newobj/result.cpp (original addresses in comments).
#pragma once
#include <array>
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
  virtual void f3fa61(int kind, std::int32_t x, std::int32_t y, std::int32_t& out_field_c4, std::int32_t& out_value) = 0;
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

  // --- used by react (0xa32ca) ---
  virtual Object* object_from_sprite(std::uint32_t sprite) = 0;         // 0x20cec
  virtual std::vector<Object*> away_team() = 0;                          // list at world +0x7c
  virtual std::vector<Object*> room_objects() = 0;                       // list at world +0x78
  virtual std::int32_t current_sector() = 0;                             // world +0x24
  virtual std::uint32_t rand_b1b57() = 0;                                // 0xb1b57 (0..0x7fff)
  virtual std::int32_t f275d0(std::uint32_t sprite) = 0;
  virtual void damage(Object& o, std::int32_t slot, std::int8_t amount) = 0;  // 0xab389: may change the phaser bytes
  virtual void fab55e(Object* self, Object& target) = 0;
  virtual void fa5415(Object& o) = 0;
  virtual void fa52f8(Object& o, int flag) = 0;
  virtual void fa7eac(Object& o) = 0;                                    // creates the object's sprite (may change +0xe8 / +0xec)
  virtual std::int32_t fad7e4(std::int32_t id) = 0;
  virtual void fad1a8(std::int32_t id) = 0;
  virtual void fad301(Object& o, std::int32_t screen) = 0;
  virtual void f62be4(const std::vector<std::uint32_t>& sprites, int a, int b) = 0;  // group beam effect; a: 0/1, b: quick flag
  virtual void f23940(int a, int b) = 0;
  virtual void f3f7b5(std::int32_t screen, std::int32_t entrance, std::int32_t index, std::int32_t& x, std::int32_t& y) = 0;
  virtual void remove_from_away_team(Object& o) = 0;                     // 0x2b76f on world +0x7c
  virtual void remove_from_room(Object& o) = 0;                          // 0x2b76f on world +0x78
  virtual void remove_from_list_a4(Object& o) = 0;                       // 0x2b76f on world +0xa4
  virtual void remove_from_list_74(Object& o) = 0;                       // 0x2b4fa on world +0x74
  virtual void dispose_sprite(std::uint32_t sprite) = 0;                 // 0x240f2 then 0x279d0
  [[noreturn]] virtual void fatal(const char* message) = 0;              // "No entrance ID" / "Interworld beaming now supported yet"

  // --- used by screen (0xa40ec) ---
  virtual std::span<std::uint8_t> world_bytes() = 0;                     // raw world structure: +0 flag, +0x20 screen, +0x24 sector, +0x28
  virtual std::int32_t leader_id() = 0;                                  // global 0x2115bc: the leading character's object id
  virtual std::array<std::uint8_t, 36>* screen_info(std::int32_t id) = 0;  // list 0x21154c: per-screen startup/advice data (null: none)
  virtual void f3c405(Object& o, std::int16_t x, std::int16_t y) = 0;    // sends an away-team member towards a position
  virtual void wait_game_ticks(std::int32_t ticks) = 0;                  // original: pump the update loop until the clock advanced this much
  virtual void f24d94(std::uint32_t sprite) = 0;
  virtual void f3b38c(std::int32_t a, std::int32_t b) = 0;
  virtual void f3ccc4(std::int32_t a, std::int32_t b) = 0;
  virtual void fad435(std::span<std::uint8_t> info) = 0;                 // applies a screen-info structure
  virtual void fad6d4(std::span<std::uint8_t> info) = 0;
  virtual void set_global_2114dc(std::int32_t v) = 0;

  // --- used by path, trigger, conversation ---
  virtual void f3ff40(std::int32_t v) = 0;
  virtual void f3ff6e(std::int32_t v) = 0;
  virtual void f24b72(std::uint32_t sprite, std::uint32_t slot, std::span<std::uint8_t> path_data) = 0;  // path_data: record +0x1c onward
  virtual std::array<std::uint8_t, 0x20>* trigger_find(std::int32_t id) = 0;                            // 0xa6885; +0x10 enabled, +5 changed, +8 type, +0x18 counter
  virtual void start_conversation(std::int32_t a, std::int32_t b, std::int32_t c, std::int32_t d, std::int8_t e) = 0;  // 0x9cd76

  // --- used by general (0xa471b), communicate (0xa4b4f), choice (0xa4d91) ---
  virtual std::int32_t global_i32(std::uint32_t address) = 0;           // reads 0x18955b (byte), 0x105340, 0x105344, 0x2107d8
  virtual void f19ec1(std::int32_t v) = 0;
  virtual void f148f8() = 0;
  virtual void f345ba(std::int32_t a, std::int32_t b, std::int32_t c, std::int32_t d) = 0;
  virtual void f14964() = 0;
  virtual void f23b58(std::int32_t v) = 0;
  virtual void set_flag_21066c() = 0;
  virtual void f505e4(std::int32_t v) = 0;
  virtual void f628e0(std::int32_t v) = 0;
  virtual void f76c9() = 0;
  virtual void f6ed42(std::int32_t a, std::int32_t b, std::int32_t c) = 0;
  virtual void f70173() = 0;
  virtual void f5732a(std::int32_t g, std::int32_t idx) = 0;
  virtual void f572f8(std::int32_t g, std::int32_t idx) = 0;
  virtual void f572c9(std::int32_t g, std::int32_t idx) = 0;
  virtual std::span<std::uint8_t> comm_globals() = 0;                   // 9 bytes at 0x21157c: i32 id, i16 a, i16 b, u8 c
  virtual void fb09df(const char* name, std::int32_t& a, std::int32_t& b) = 0;  // parses a "@..." talk string
  virtual void f659b0() = 0;
  // 0x1ffb2 + 0x1be4d: shows the two-way choice dialog (title text at record +0x18, options +0x7c / +0x8c), returns the pick (0/1)
  virtual std::int16_t choice_dialog(std::int32_t a, std::int32_t b, const char* title, const char* option0, const char* option1, std::int32_t c) = 0;
  virtual void f1be4d_after_choice() = 0;                               // pump (&0x18aa44, 7)

  // --- world lists and object bookkeeping, used by the object operations (object_ops.cpp) ---
  // `list` is the byte offset of the list head in the world structure: 0x74, 0x78 (room), 0x7c (away team), 0x80 (inventory),
  // 0x84, 0x88, 0x8c, 0xa4, 0xa8 (timed objects).
  virtual bool list_contains(std::size_t list, Object& o) = 0;       // 0x2b80e
  virtual void list_remove(std::size_t list, Object& o) = 0;         // 0x2b76f
  virtual void list_push_front(std::size_t list, Object& o) = 0;     // 0x2b4c5
  virtual void list_append(std::size_t list, Object& o) = 0;         // 0x2b4fa
  virtual void f3986f(std::int32_t id) = 0;
  virtual void f39be9(std::int32_t id) = 0;
  virtual void queue_event(Object& o, int event) = 0;                // 0xaa4bf
};

// 0xa32ca: react. Picks target sprites by mode (record byte +0x2c: 1 the acting character, 3 whole away team and the room,
// 6 one named object, 7 a random away-team member), then stuns/kills/moves/beams them. Returns 0 or kStopHere.
std::uint32_t execute_react(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> react);

// 0xa49bb beam down, 0xa5047 planet (does nothing but stop), 0xa50a6 encounter (not implemented in the original: returns 0),
// 0xa4a86 trigger, 0xa4cd4 conversation, 0xa45f0 path.
std::uint32_t execute_beam_down(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> r);
std::uint32_t execute_planet(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> r);
std::uint32_t execute_encounter(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> r);
std::uint32_t execute_trigger(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> r);
std::uint32_t execute_conversation(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> r);
std::uint32_t execute_path(ResultHost& host, const ConditionContext& ctx, std::span<std::uint8_t> r);

// 0xa471b general, 0xa4b4f communicate, 0xa4d91 choice (runs the nested list a or b through `run_list`).
std::uint32_t execute_general(ResultHost& host, const ConditionContext& ctx, std::span<std::uint8_t> r);
std::uint32_t execute_communicate(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> r);
std::uint32_t execute_choice(ResultHost& host, const ConditionContext& ctx, Result& r,
                             const std::function<std::uint32_t(std::vector<Result>&)>& run_list);

// Object operations behind the alter flag bits (0xa5193 get, 0xa5235 drop, 0xa5546 activate, 0xa557d deactivate, 0xa56c2,
// 0xa570c, 0xa57ad; 0xa56a3 "Walk Object not supported yet" does nothing). A real host implements ResultHost::object_get
// etc. by calling these.
void object_get_impl(ResultHost& host, Object& o);
void object_drop_impl(ResultHost& host, Object& o);
void object_activate_impl(ResultHost& host, Object& o);
void object_deactivate_impl(ResultHost& host, Object& o);
void object_f56c2_impl(ResultHost& host, Object& o);
void object_f570c_impl(ResultHost& host, Object& o);
void object_f57ad_impl(ResultHost& host, Object& o);

// 0xa40ec: screen. Changes the world's sector/screen, brings the away team along, edits screen advice data. Changes the record (+0x16/+0x17).
std::uint32_t execute_screen(ResultHost& host, const ConditionContext& ctx, std::span<std::uint8_t> screen);

// 0xa3ff5: command. Runs Execute(object, event byte +0x24, who, +0x1c, i16 +0x20, i16 +0x22); who 0x10 = world +8, 0x20 = the acting character.
std::uint32_t execute_command(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> command);

// 0xa28e6. Returns 0, 2 (no object to alter) or kStopHere.
std::uint32_t execute_alter(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> alter);

// Runs one result (dispatch on the kind byte at +0x0b); returns the executor's status (0 = carry on).
using ResultExecutor = std::function<std::uint32_t(const ConditionContext&, Result&)>;

// 0xa27a7: runs results in order until one returns non-zero; returns that status (0 if none did).
// `service` is called before each result (the original services the sound queue there).
std::uint32_t run_results(const ConditionContext& ctx, std::vector<Result>& results, const ResultExecutor& exec,
                          const std::function<void()>& service = {});

// 0xa26ec: runs an entry list. For each entry: no condition -> run its results; otherwise evaluate the condition
// and run the results only if nothing but kPassed / kOtherMatched came back. Stops after kStopHere.
// Returns the accumulated status bits.
std::uint32_t run_entries(ResultHost& host, const ConditionContext& ctx, std::vector<Entry>& entries, const ResultExecutor& exec,
                          const std::function<void()>& service = {});

// 0xa27a7 + the executor table at 0x1683ec: runs one result through the executor for its kind byte (+0x0b).
// Executors that change their record (screen, path, general) change it in place, as the original does.
std::uint32_t execute_result(ResultHost& host, const ConditionContext& ctx, Result& r, const std::function<void()>& service = {});

}  // namespace afu::script
