// The event core of the object system: ports of Execute (0xa92ee), Delay (0xaa8fa) and the event queue (0xaa4bf)
// from newobj/object.cpp.
#pragma once
#include <cstdint>
#include <list>
#include <vector>

#include "afu/script/results.h"

namespace afu::script {

// Events (Execute's second argument).
enum Event : std::uint8_t { kUse = 0, kGet = 1, kLook = 2, kTimer = 3, kWalk = 4, kTalk = 5, kTalkArrived = 6 };

// Lists run_list can run: an object's four entry lists, then its phaser lists.
enum ListId : int { kListUse = 0, kListGet = 1, kListLook = 2, kListTimer = 3, kListStun = 4, kListGtp = 5, kListKill = 6 };

struct QueuedEvent {
  ConditionContext ctx;       // the original's 0x18-byte record
  std::uint64_t serial = 0;   // stands in for the record's address (identity)
};

// Original globals: 0x2115ac (inside Execute), 0x2115c0 (object being executed), 0x2115c8 (queue 0: events waiting
// for a character to finish walking), 0x2115c4 (queue 1: events to run at the next opportunity). New events go to the front.
struct EventState {
  bool executing = false;
  Object* current = nullptr;
  std::list<QueuedEvent> queue0, queue1;
  std::uint64_t next_serial = 1;
};

class EventHost : public ResultHost {
 public:
  virtual EventState& events() = 0;
  virtual void set_leader_id(std::int32_t id) = 0;             // global 0x2115bc
  virtual void f3db6a(int on) = 0;                             // cursor / input state around an outermost Execute
  // 0xa26ec on one of `owner`'s lists (a real host calls run_entries with execute_result).
  virtual std::uint32_t run_list(const ConditionContext& ctx, Object& owner, int list) = 0;
  virtual void delay(ConditionContext& ctx, int queue) = 0;    // 0xaa8fa (delay_event)
  // 0x3c405 with the arrival callback 0xa9237: starts `who` walking to x,y (may adjust them). False: no path.
  virtual bool walk_start(Object& who, std::int16_t& x, std::int16_t& y) = 0;
  virtual void faced6(Object& o) = 0;                          // records the phaser state in the saved-game differences
  virtual std::vector<Object*> list_objects(std::size_t list) = 0;  // objects on a world list (0x7c, 0x8c, ...)
  virtual void fa139a(std::int32_t screen, int flag) = 0;      // screen change
  virtual void f3b13f() = 0;
  // --- used by object setup (0xa7eac) ---
  virtual bool f3fa61_r(int kind, std::int32_t x, std::int32_t y, std::int32_t& out_field_c4, std::int32_t* out_value) = 0;  // 0x3fa61 with its result
  virtual std::uint32_t sprite_create(std::int16_t bitmap) = 0;   // 0x24e12 + 0x23ce6: loads the object's sprite; 0 = failed
  virtual void sprite_set_bounds(std::uint32_t sprite, std::int16_t left, std::int16_t top, std::int16_t right, std::int16_t bottom) = 0;  // sprite +0x18..+0x1e
  virtual std::uint32_t region_create(std::int16_t left, std::int16_t top, std::int16_t right, std::int16_t bottom) = 0;  // 0x1ae45: a clickable area without a picture
  virtual void region_disable(std::uint32_t region) = 0;         // sets flag 2 in the region's byte +0x15
  virtual void dispose_region(std::uint32_t region) = 0;         // 0x1af91 then free
  virtual void sprite_set_owner(std::uint32_t sprite, Object& o) = 0;  // 0x62b9c: sprite +0xa4 = the object
  virtual std::uint32_t execute_event(Object* self, std::uint8_t event, std::int32_t who, std::int32_t other, std::int32_t x, std::int32_t y) = 0;  // 0xa92ee
};

// 0xa92ee. Returns status bits (ConditionBits plus 0x4000 "nothing to say", 0x80000 "phaser not usable").
std::uint32_t execute_event_impl(EventHost& host, Object* self, std::uint8_t event, std::int32_t who, std::int32_t other, std::int32_t x, std::int32_t y);

// 0xaa8fa. Queue 0 keeps one event per (object, event, who): a second one overwrites the first in place.
// A `who` of 0x10 is replaced by the world's default speaker (world +8) in the caller's context too.
void delay_event(EventHost& host, ConditionContext& ctx, int queue);

// 0xaa4bf. mode 0: run queue-0 events waiting for character `o`; 1: run all of queue 1; 2: drop queue-0 events of `o`
// (and stop its sprite); 3: clear both queues. `o` is only used by modes 0 and 2.
void process_queue(EventHost& host, Object* o, int mode);

// 0xa7eac: brings an object's presentation and list memberships in line with its fields: creates or removes its sprite or
// clickable region, places it, and adds it to / removes it from the world lists (0x80 inventory, 0x88 action squares, 0x8c,
// 0x90 regions, 0x94, 0x9c, 0xa0, 0xa8 timed objects). An action square (+0xc9 == 3) fires a "use" for every away-team member
// standing on it.
void object_setup_impl(EventHost& host, Object& o);

// 0xa58e2: true when (x1,y1) and (x2,y2) are within `distance`.
inline bool within_distance(std::int32_t distance, std::int32_t x1, std::int32_t y1, std::int32_t x2, std::int32_t y2) {
  return (y1 - y2) * (y1 - y2) + (x1 - x2) * (x1 - x2) <= distance * distance;
}

}  // namespace afu::script
