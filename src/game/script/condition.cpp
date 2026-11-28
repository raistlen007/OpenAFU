#include "afu/script/condition.h"

#include <cstdio>

#include "afu/script/layout.h"

namespace afu::script {

std::uint32_t evaluate_condition(ConditionHost& host, const ConditionContext& ctx, std::span<std::uint8_t> c) {
  std::uint32_t flags = 0;
  Object *other = nullptr, *who = nullptr;

  // "Other object" requirement.
  if (std::int32_t want = rd_i32(c, cond::kOther); want != -1) {
    if (want == -2) {
      if (ctx.other != -1) return flags | kFailOther;
    } else {
      if (want != ctx.other) return flags | kFailOther;
      flags = kOtherMatched;
    }
  }
  if (ctx.other != -1) {
    other = host.object_find(ctx.other);
    if (!other) return flags | kFailNotFound;
  }

  // "How close": the acting character must be within a distance of a point, otherwise it is sent walking there.
  if (std::int16_t dist = rd_i16(c, cond::kHowClose); dist != -1) {
    who = host.object_find_loaded(ctx.who);
    std::int32_t x, y;
    if (rd_i32(c, cond::kNearX) == -1) {
      if (!(ctx.self->m[obj::kFlags] & obj::kInInventory)) {
        x = rd_i32(ctx.self->m, obj::kWorldX);
        y = rd_i32(ctx.self->m, obj::kWorldY);
      } else {  // the original reads through a possibly-null pointer here; the null case returns just below
        x = !who ? host.low_memory_dword(0x10) : rd_i32(who->m, obj::kWorldX);
        y = !who ? host.low_memory_dword(0x14) : rd_i32(who->m, obj::kWorldY);
      }
    } else {
      x = rd_i32(c, cond::kNearX);
      y = rd_i32(c, cond::kNearY);
    }
    if (!who) return flags | 0x14;
    std::int32_t dx = x - rd_i32(who->m, obj::kWorldX), dy = y - rd_i32(who->m, obj::kWorldY);
    // 0xa58e2: 32-bit wrapping arithmetic, signed compare
    std::int32_t d2 = static_cast<std::int32_t>(static_cast<std::uint32_t>(dy) * static_cast<std::uint32_t>(dy) +
                                                static_cast<std::uint32_t>(dx) * static_cast<std::uint32_t>(dx));
    if (!(d2 <= static_cast<std::int32_t>(dist) * dist)) {
      flags |= kWalking;
      host.walk_to(ctx.who, x, y);
      return flags | kPassed;  // yes: the original reports "passed" while the character walks
    }
  }

  // Required location of the "other" object. (Original quirk: passes whenever an "other" object exists.)
  if (rd_i32(c, cond::kOtherX) != -1 && !other) {
    if (!(rd_i32(c, cond::kOtherX) == host.low_memory_dword(0x10) && rd_i32(c, cond::kOtherY) == host.low_memory_dword(0x14) &&
          rd_i32(c, cond::kOtherZ) == host.low_memory_dword(0x18)))
      return flags | kFailOtherLocation;
  }

  // Who may do this.
  if (std::int32_t w = rd_i32(c, cond::kWhoCan); !(w == -1 || w == 0x10 || w == ctx.who)) return flags | kFailWhoCan;

  // Skill check: four hex digits each for the requirement and the character; a shortfall fails by chance.
  if (std::int16_t need = rd_i16(c, cond::kSkill); need != -1) {
    if (!who) who = host.object_find_loaded(ctx.who);
    char a[16], b[16];
    std::snprintf(a, sizeof a, "%04x", static_cast<unsigned>(static_cast<std::int32_t>(need)));
    std::int32_t have = !who ? host.low_memory_dword(0xce) >> 16 : rd_i16(who->m, obj::kSkills);
    std::snprintf(b, sizeof b, "%04x", static_cast<unsigned>(have));
    bool ok = true;
    for (int i = 0; i < 4; ++i) {
      if (a[i] > b[i] && host.random(static_cast<std::uint32_t>(a[i] - b[i])) == 1) { ok = false; break; }
    }
    if (!ok) return flags | kFailSkill;
  }

  // Counter ("do when" / "do until").
  if (std::int8_t mode = rd_i8(c, cond::kCounterMode); mode != -1) {
    ctx.self->m[obj::kFlags104] |= 0x20;
    c[cond::kCounterUsed] = 1;
    if (mode == 1) {
      bool nonzero = rd_i16(c, cond::kCounter) != 0;
      wr_i16(c, cond::kCounter, static_cast<std::int16_t>(rd_i16(c, cond::kCounter) - 1));
      if (nonzero) return flags | kFailDoWhen;
    }
    if (rd_i8(c, cond::kCounterMode) == 0) {
      if (rd_i16(c, cond::kCounter) <= 0) return flags | kFailDoUntil;
      wr_i16(c, cond::kCounter, static_cast<std::int16_t>(rd_i16(c, cond::kCounter) - 1));
    }
  }

  // Up to four object tests.
  bool have_list = false;
  std::vector<Object*> list;
  for (int i = 0; i < 4; ++i) {
    std::span<std::uint8_t> s = c.subspan(cond::kSub + i * cond::kSubSize, cond::kSubSize);
    bool tested = false;
    std::int32_t id = rd_i32(s, cond::kSubObject);
    if (id == -1) {
      // No object: optionally "nothing may stand at this position on the current screen".
      if (rd_i32(s, cond::kSubWorldX) == -1 || rd_i32(s, cond::kSubWorldY) == -1) continue;
      if (!have_list) { list = host.objects_for_position_test(); have_list = true; }
      for (Object* lo : list)
        if (rd_i8(lo->m, obj::kScreen) == host.current_screen() && rd_i32(s, cond::kSubWorldX) == rd_i32(lo->m, obj::kWorldX) &&
            rd_i32(s, cond::kSubWorldY) == rd_i32(lo->m, obj::kWorldY))
          return flags | kFailPosition;
      continue;
    }
    Object* found = id == 0x10 ? host.current_character() : host.object_find(id);
    if (!found) continue;
    std::span<std::uint8_t> o = found->m;  // "condition object not found": logged and skipped

    if (std::int32_t st = rd_i32(s, cond::kSubState); st != -1) {
      tested = true;
      if (rd_i8(o, obj::kState) != st) return flags | kFailState;
    }
    if (!(o[obj::kFlags] & obj::kActive)) {
      if (rd_i8(s, cond::kSubScreen) == -2) return flags;  // "FE" screen: test for inactive (returns without kPassed)
      if (!tested) return flags | kFailNotActive;
    } else if (rd_i32(o, obj::kId) < 0x10 && host.is_stunned(*found)) {
      return flags | kFailStunned;
    }
    if (std::int8_t carried = rd_i8(s, cond::kSubCarried); carried != -1) {
      tested = true;
      if (rd_i32(o, obj::kId) < 0x10 && carried != 0) {
        if (!host.in_away_team(*found)) return flags | kFailWhoCan;
      } else {
        bool in_inventory = o[obj::kFlags] & obj::kInInventory;
        if (!(carried != 0 ? in_inventory : !in_inventory)) return flags | kFailInventory;
      }
    }
    if (rd_i32(s, cond::kSubWorldX) != -1) {
      tested = true;
      if (rd_i32(o, obj::kWorldX) != rd_i32(s, cond::kSubWorldX)) return flags | kFailPosition;
      if (rd_i32(o, obj::kWorldY) != rd_i32(s, cond::kSubWorldY)) return flags | kFailPosition;
    }
    if (rd_i32(s, cond::kSubUnivX) != -1) {
      tested = true;
      if (rd_i32(o, obj::kUnivX) != rd_i32(s, cond::kSubUnivX)) return flags | kFailPosition;
      if (rd_i32(o, obj::kUnivY) != rd_i32(s, cond::kSubUnivY)) return flags | kFailPosition;
      if (rd_i32(o, obj::kUnivZ) != rd_i32(s, cond::kSubUnivZ)) return flags | kFailPosition;
    }
    if (rd_i8(s, cond::kSubScreen) != -1) {
      tested = true;
      if (o[obj::kScreen] != s[cond::kSubScreen]) return flags | kFailScreen;
    }
    (void)tested;  // an untested sub-condition only logs "BLANK CONDITION CHECK"
  }

  if (ctx.other == 0x7001) host.tricorder_sound();
  return flags | kPassed;
}

}  // namespace afu::script
