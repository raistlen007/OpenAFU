// Execute (0xa92ee), Delay (0xaa8fa) and the event queue (0xaa4bf): ports from newobj/object.cpp.
#include "afu/script/event.h"

#include <cstdio>
#include <cstring>

#include "afu/script/layout.h"

namespace afu::script {
namespace {
void wr_i32(std::span<std::uint8_t> m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
std::uint32_t rd_u32(std::span<const std::uint8_t> m, std::size_t at) { std::uint32_t v; std::memcpy(&v, &m[at], 4); return v; }
std::int32_t id_of(const Object& o) { return rd_i32(o.m, obj::kId); }
constexpr std::size_t kTransition = 0xcc, kText = 0x5c, kWalkFlags = 0x104, kSprite = 0xe8, kSpriteKind = 0xec;

bool has_list(Object& o, int list) { return !(list < 4 ? o.lists[list] : o.phaser_lists[list - 4]).empty(); }

// Objects run their lists only in their own world, unless the current world is 0 or above 9, or they belong to world 0 or 0x5f.
bool in_this_world(EventHost& host, const Object& o) {
  const std::int32_t sector = rd_i32(host.world_bytes(), 0x24), w = id_of(o) >> 16;
  return w == sector || sector == 0 || sector > 9 || w == 0 || w == 0x5f;
}
}  // namespace

std::uint32_t execute_event_impl(EventHost& host, Object* self, std::uint8_t event, std::int32_t who, std::int32_t other,
                                 std::int32_t x, std::int32_t y) {
  if (event > 6) return 0;  // "Unknown event type"
  EventState& st = host.events();
  const bool outermost = !st.executing;
  if (outermost) {
    host.f3db6a(1);
    host.set_leader_id(who);
    st.current = self;
    st.executing = true;
  }
  ConditionContext ctx;
  ctx.self = self; ctx.event = event; ctx.other = other; ctx.who = who; ctx.x = x; ctx.y = y;
  Object* who_obj = who != -1 ? host.object_find_loaded(who) : nullptr;
  std::uint32_t status = 0;
  const std::uint32_t uother = static_cast<std::uint32_t>(other);

  // Starts `walker` towards xy; shared by walk and talk.
  auto start_walk = [&](Object& walker, std::int16_t wx, std::int16_t wy) {
    if (!host.walk_start(walker, wx, wy)) {
      if (wx == rd_i32(walker.m, obj::kWorldX) && wy == rd_i32(walker.m, obj::kWorldY)) host.queue_event(walker, 0);
      else status |= kWalking;
    } else {
      ctx.event = kWalk; ctx.other = -1; ctx.x = wx; ctx.y = wy; ctx.self = &walker;
      host.delay(ctx, 0);
    }
  };
  // Queues a "use" of the object `owner` points to through its transition field (+0xcc).
  auto transition = [&](Object& owner, std::int16_t& tx, std::int16_t& ty) {
    Object* t = host.object_find(rd_i32(owner.m, kTransition));
    if (!t) host.fatal("aborting...");  // "Cannot find transition object"
    tx = static_cast<std::int16_t>(rd_i32(t->m, obj::kWorldX));
    ty = static_cast<std::int16_t>(rd_i32(t->m, obj::kWorldY));
    ctx.self = t; ctx.event = kUse; ctx.other = -1; ctx.x = tx; ctx.y = ty;
    host.delay(ctx, 0);
  };

  switch (event) {
    case kUse: {
      bool generic = true;
      if (uother == 0x7000 || uother == 0x7001 || uother == 0x7004) {
        // Medical items used on someone: 0x7000, 0x7004 on a character report or restore the phaser (health) state.
        Object* item = host.object_find(other);
        if (!item) host.fatal("item object missing");  // the original would follow a null pointer
        if (!(item->m[obj::kFlags] & obj::kInInventory)) break;
        if (ctx.self && id_of(*ctx.self) < 0x10 && uother != 0x7001) {
          Object& target = *ctx.self;
          if (!target.phaser) host.fatal("character without phaser data");  // null pointer in the original
          auto& p = *target.phaser;
          const auto p6 = static_cast<std::int8_t>(p[6]), p7 = static_cast<std::int8_t>(p[7]), p9 = static_cast<std::int8_t>(p[9]);
          const std::int32_t id = id_of(target);
          char text[40];
          auto say = [&](std::int32_t n) { std::snprintf(text, sizeof text, "@95,34,%d", n); };
          if (p7 == p6) {
            if (uother == 0x7004) std::strcpy(text, "@95,34,2"); else say(id + 6);
          } else if (p7 < p9) {
            if (uother == 0x7004) {
              say(id + 0xf);
              p[7] = static_cast<std::uint8_t>(ctx.who == 5 ? p9 + (p7 < 0 ? 2 : 4) : p9);
              if (static_cast<std::int8_t>(p[9]) < static_cast<std::int8_t>(p[7])) host.fa52f8(target, 1);
              host.faced6(target);
            } else {
              say(id + (p7 < 0 ? 0x21 : 0x18));
            }
          } else {
            if (uother == 0x7004) std::strcpy(text, "@95,34,2"); else say(id + 0xf);
          }
          if (id == ctx.who && uother == 0x7000) std::strcpy(text, "@95,34,4");
          if (text[0]) host.talk(id >> 16, target, ctx.who, text, -1, -1, -1);
          status = kPassed;
          break;
        }
      } else if (uother == 0x7003) {
        // The phaser.
        generic = false;
        Object* shooter = host.object_find(ctx.who);
        Object* item = host.object_find(other);
        if (!item) host.fatal("phaser object missing");  // null pointer in the original
        if (item->m[obj::kFlags] & obj::kInInventory) {
          // The shooter is only looked at once the target qualifies.
          auto shooter_cannot = [&] {
            if (!shooter || !shooter->phaser) host.fatal("shooter without phaser data");  // null pointer in the original
            auto& sp = *shooter->phaser;
            return static_cast<std::int8_t>(sp[7]) < 1 || static_cast<std::int8_t>(sp[7]) <= static_cast<std::int8_t>(sp[9]);
          };
          if (!self || !self->phaser || id_of(*self) < 0x11 || shooter_cannot()) {
            status = 0x80000;
          } else {
            status = host.run_list(ctx, *self, event);
            if ((status & 0x804) == 0) {
              host.fab55e(shooter, *ctx.self);
              auto& p = *self->phaser;
              std::span<std::uint8_t> world = host.world_bytes();
              const std::int32_t setting = rd_i32(world, 0x18);
              auto b = [&](std::size_t i) { return static_cast<std::int8_t>(p[i]); };
              if (b(0xc) != -1 && setting <= b(0xc) && has_list(*self, kListGtp)) status = host.run_list(ctx, *self, kListGtp);
              if (b(0xd) <= setting) {
                wr_i32(p, 0x24, 4);
                p[7] = static_cast<std::uint8_t>(p[7] - ((world[0x18] - p[0xd]) + 1));
                if (b(0xe) <= setting && b(0xc) == -1 && has_list(*self, kListGtp)) status = host.run_list(ctx, *self, kListGtp);
                if (b(7) < 0) {
                  if (has_list(*self, kListKill)) status = host.run_list(ctx, *self, kListKill);
                } else if (b(7) <= b(9) && p[10] == 0) {
                  if (has_list(*self, kListStun)) status = host.run_list(ctx, *self, kListStun);
                  p[10] = 1;
                  wr_i32(p, 0x1c, host.now());
                  wr_i32(p, 0x20, rd_i32(p, 0x1c));
                }
              }
              status = (status & 0xfffffffd) | kPassed;
              host.faced6(*self);
            }
          }
        }
      }
      if (!generic) break;
      if (self && in_this_world(host, *self)) {
        status = host.run_list(ctx, *self, event);
        if (!(status & kOtherMatched) && other != -1 && other != id_of(*self)) {
          ctx.self = host.object_find(other);
          if (ctx.self) {  // else "Cannot find target object"
            ctx.other = id_of(*self);
            if (in_this_world(host, *ctx.self)) status |= host.run_list(ctx, *ctx.self, event);
          }
        }
      }
      break;
    }
    case kGet:
    case kTimer:
      if (self) status = host.run_list(ctx, *self, event);
      break;
    case kLook:
      if (!self) host.fatal("look at nothing");  // null pointer in the original
      if (id_of(*self) == 0x7001) status = 1;
      if (!has_list(*self, kListLook)) {
        host.faaf8e(who, *self);
        status = 0;
      } else if (in_this_world(host, *self)) {
        status = host.run_list(ctx, *self, event);
        if (rd_i32(self->m, kTransition) != -1) {
          std::int16_t tx, ty;
          transition(*self, tx, ty);
        }
      }
      break;
    case kWalk:
      if (Object* walker = host.object_find(who)) {
        std::int16_t wx, wy;
        if (!self) {
          wx = static_cast<std::int16_t>(x); wy = static_cast<std::int16_t>(y);
        } else if (rd_i32(self->m, kTransition) == -1) {
          wx = static_cast<std::int16_t>(rd_i32(self->m, obj::kWorldX)); wy = static_cast<std::int16_t>(rd_i32(self->m, obj::kWorldY));
        } else {
          transition(*self, wx, wy);
        }
        walker->m[kWalkFlags] |= 1;
        start_walk(*walker, wx, wy);
      }
      break;
    case kTalk:
    case kTalkArrived:
      if (!self) host.fatal("talk to nothing");  // null pointer in the original
      if (self->m[kText] == 0) {
        status = 0x4000;  // "Talk string empty"
      } else {
        const char* text = reinterpret_cast<const char*>(&self->m[kText]);
        const std::int32_t id = id_of(*self), sx = rd_i32(self->m, obj::kWorldX), sy = rd_i32(self->m, obj::kWorldY);
        if (!who_obj) {
          host.talk(id >> 16, *self, rd_i32(host.world_bytes(), 8), text, rd_i32(self->m, 0x38), rd_i16(self->m, 0x3c), rd_i32(self->m, 0x34));
        } else if (rd_i32(host.world_bytes(), 0x24) < 0x10 && event != kTalkArrived &&
                   !within_distance(0xb4, sx, sy, rd_i32(who_obj->m, obj::kWorldX), rd_i32(who_obj->m, obj::kWorldY))) {
          // Too far away: queue the talk for after the walk, and walk up to the object.
          ctx.event = kTalkArrived;
          host.delay(ctx, 0);
          who_obj->m[kWalkFlags] |= 1;
          std::int16_t dx = rd_i16(self->m, 0x3e);
          if (rd_i32(who_obj->m, obj::kWorldX) < sx) dx = static_cast<std::int16_t>(-dx);
          start_walk(*who_obj, static_cast<std::int16_t>(static_cast<std::int16_t>(sx) + dx), static_cast<std::int16_t>(static_cast<std::int16_t>(sy) + 2));
        } else {
          const std::int32_t speaker = (text[0] == '@' || text[0] == '!') ? ctx.who : id;
          host.talk(id >> 16, *self, speaker, text, rd_i32(self->m, 0x38), rd_i16(self->m, 0x3c), rd_i32(self->m, 0x34));
        }
      }
      break;
  }

  if (outermost) {
    std::span<std::uint8_t> world = host.world_bytes();
    if (world[0] != 0) {
      for (std::size_t list : {std::size_t{0x7c}, std::size_t{0x8c}})
        for (Object* o : host.list_objects(list)) wr_i32(o->m, 0xc4, -1);
      host.fa139a(rd_i32(world, 0x20), 0);
      const std::int32_t sector = rd_i32(host.world_bytes(), 0x24);
      if (sector != 0 && sector != 0x5f) host.f3b13f();
    }
    host.f3db6a(0);
  }
  st.executing = !outermost;
  if (outermost) st.current = nullptr;
  return status;
}

void delay_event(EventHost& host, ConditionContext& ctx, int queue) {
  EventState& st = host.events();
  QueuedEvent* found = nullptr;
  if (queue == 0) {
    for (QueuedEvent& q : st.queue0)
      if (q.ctx.self == ctx.self && q.ctx.event == ctx.event && q.ctx.who == ctx.who) { found = &q; break; }
  }
  if (ctx.who == 0x10) ctx.who = rd_i32(host.world_bytes(), 8);
  if (found) { found->ctx = ctx; return; }
  if (queue == 0) st.queue0.push_front({ctx, st.next_serial++});
  else if (queue == 1) st.queue1.push_front({ctx, st.next_serial++});
}

void process_queue(EventHost& host, Object* o, int mode) {
  EventState& st = host.events();
  auto find = [](std::list<QueuedEvent>& q, std::uint64_t serial) {
    auto it = q.begin();
    while (it != q.end() && it->serial != serial) ++it;
    return it;
  };
  switch (mode) {
    case 0: {
      const std::int32_t id = id_of(*o);
      auto node = st.queue0.begin();
      while (node != st.queue0.end()) {
        while (node != st.queue0.end() && node->ctx.who != id) ++node;
        if (node == st.queue0.end()) return;
        const QueuedEvent ev = *node;
        node = st.queue0.erase(node);  // now the following event
        if (ev.ctx.event != kWalk) {
          const bool had_next = node != st.queue0.end();
          const std::uint64_t next_serial = had_next ? node->serial : 0;
          const std::uint32_t status = host.execute_event(ev.ctx.self, ev.ctx.event, ev.ctx.who, ev.ctx.other, ev.ctx.x, ev.ctx.y);
          if (!(status & kWalking)) {
            // Carry on from the following event if it still exists, else from the front of the queue.
            node = had_next ? find(st.queue0, next_serial) : st.queue0.end();
            if (had_next && node == st.queue0.end()) node = st.queue0.begin();
          } else {
            // The character is walking again: everything else it had queued is dropped.
            st.queue0.remove_if([&](const QueuedEvent& q) { return q.ctx.who == ev.ctx.who; });
            return;
          }
        }
      }
      break;
    }
    case 1:
      while (!st.queue1.empty()) {
        const QueuedEvent ev = st.queue1.front();
        std::span<std::uint8_t> world = host.world_bytes();
        const std::int32_t saved = rd_i32(world, 8);
        wr_i32(world, 8, ev.ctx.who < 0x10 ? ev.ctx.who : saved);
        host.execute_event(ev.ctx.self, ev.ctx.event, ev.ctx.who, ev.ctx.other, ev.ctx.x, ev.ctx.y);
        wr_i32(host.world_bytes(), 8, saved);
        auto it = find(st.queue1, ev.serial);
        if (it != st.queue1.end()) st.queue1.erase(it);
      }
      break;
    case 2: {
      if (st.queue0.empty()) break;
      const std::uint32_t sprite = rd_u32(o->m, kSprite);
      if (sprite != 0 && rd_i32(o->m, kSpriteKind) == 1) {
        host.f24d94(sprite);
        if (id_of(*o) < 0x10 && rd_i8(o->m, obj::kState) != 3 && rd_i8(o->m, obj::kState) != 2) host.f24492(sprite, 0x4e);
      }
      const std::int32_t id = id_of(*o);
      st.queue0.remove_if([&](const QueuedEvent& q) { return q.ctx.who == id; });
      break;
    }
    case 3:
      st.queue0.clear();
      st.queue1.clear();
      break;
  }
}

}  // namespace afu::script
