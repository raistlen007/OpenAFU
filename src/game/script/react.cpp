// The "react" result executor: port of 0xa32ca (newobj/result.cpp). Picks target sprites by mode, then stuns, kills,
// moves or beams them. Engine services go through ResultHost; unidentified ones keep their original address.
#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {
namespace {
void wr_i32(std::span<std::uint8_t> m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
std::uint32_t rd_u32(std::span<const std::uint8_t> m, std::size_t at) { std::uint32_t v; std::memcpy(&v, &m[at], 4); return v; }

constexpr std::size_t kSprite = 0xe8, kSpriteKind = 0xec, kHasCounted = obj::kFlags104;

struct Ph {  // the phaser bytes the executor looks at
  explicit Ph(Object& o) : p(o.phaser ? &*o.phaser : nullptr) {}
  bool present() const { return p != nullptr; }
  std::int8_t threshold() const { return static_cast<std::int8_t>((*p)[7]); }  // byte 7
  std::int8_t taken() const { return static_cast<std::int8_t>((*p)[9]); }      // byte 9
  std::array<std::uint8_t, 0x28>* p;
};
}  // namespace

std::uint32_t execute_react(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> r) {
  auto sprite_of = [](Object& o) { return rd_u32(o.m, kSprite); };
  auto kind_of = [](Object& o) { return rd_i32(o.m, kSpriteKind); };
  const std::int32_t screen = host.current_screen();
  std::vector<std::uint32_t> sprites;  // original: array of 8 on the stack

  // --- choose the targets ---
  switch (static_cast<std::int8_t>(r[0x2c] - 1)) {
    case 0:  // the acting character
      if (ctx.who != -1) {
        if (Object* o = host.object_find(ctx.who)) {
          if (kind_of(*o) == 1) sprites.push_back(sprite_of(*o));
          o->m[kHasCounted] |= 2;
        }
      }
      break;
    case 2:  // the whole away team, then everything in the room that is on this screen
      for (Object* o : host.away_team()) {
        if (kind_of(*o) == 1) sprites.push_back(sprite_of(*o));
        o->m[kHasCounted] |= 2;
      }
      for (Object* o : host.room_objects()) {
        if (rd_i8(o->m, obj::kScreen) == screen) {
          if (kind_of(*o) == 1) sprites.push_back(sprite_of(*o));
          o->m[kHasCounted] |= 2;
        }
      }
      break;
    case 5:  // one named object
      if (Object* o = host.object_find(rd_i32(r, 0x14))) {
        if (sprite_of(*o) == 0) {
          o->m[obj::kScreen] = static_cast<std::uint8_t>(screen);
          host.fa7eac(*o);
        }
        if (kind_of(*o) == 1) sprites.assign(1, sprite_of(*o));
        o->m[kHasCounted] |= 2;
      }
      break;
    case 6: {  // a random member of the away team
      std::vector<std::uint32_t> candidates;
      for (Object* o : host.away_team())
        if (kind_of(*o) == 1) candidates.push_back(sprite_of(*o));
      if (candidates.empty()) return 0;
      std::int32_t pick = static_cast<std::int32_t>(host.rand_b1b57()) >> 8;
      pick %= static_cast<std::int32_t>(candidates.size());
      sprites.assign(1, candidates[pick]);
      if (Object* o = host.object_from_sprite(sprites[0])) o->m[kHasCounted] |= 2;
      break;
    }
    default:  // original logs "ERROR: %s FILE: %s LINE: %d"
      break;
  }

  if (sprites.empty()) return 0;  // "No react object in %x"

  const bool quick = r[0x2f] != 0;
  auto damage_slot = [&](Object& o) { return host.f275d0(sprite_of(o)) % 0xc; };
  auto stunned_or_dead = [&](Object& o) {
    Ph ph(o);
    return ph.present() && ph.threshold() <= ph.taken();
  };

  if (r[0x2e] == 0) {
    switch (r[0x2d]) {
      case 0:  // stun
        for (std::uint32_t h : sprites) {
          Object* o = host.object_from_sprite(h);
          if (!o) continue;
          Ph ph(*o);
          if (ph.present() && ph.taken() < ph.threshold()) {
            if (quick) host.fab55e(ctx.self, *o);
            std::int8_t amount = static_cast<std::int8_t>(ph.threshold() - ph.taken() + 1);
            host.damage(*o, damage_slot(*o), amount);
          }
          if (stunned_or_dead(*o)) host.fa5415(*o);
        }
        break;
      case 1:  // kill
        for (std::uint32_t h : sprites) {
          Object* o = host.object_from_sprite(h);
          if (!o) continue;
          Ph ph(*o);
          if (ph.present() && ph.threshold() != 0) {
            if (quick) host.fab55e(ctx.self, *o);
            std::int8_t amount = ph.threshold();
            host.damage(*o, damage_slot(*o), amount);
          }
          if (stunned_or_dead(*o)) host.fa5415(*o);
        }
        break;
      case 2: {  // move to a position on this screen
        const std::int32_t x = rd_i32(r, 0x20), y = rd_i32(r, 0x24);
        for (std::uint32_t h : sprites) {
          host.sprite_move(h, x, y);
          Object* o = host.object_from_sprite(h);
          if (!o) continue;
          wr_i32(o->m, obj::kWorldX, x);
          wr_i32(o->m, obj::kWorldY, y);
          std::int32_t c4 = rd_i32(o->m, 0xc4), v = 0;
          host.f3fa61(2, x, y, c4, v);
          wr_i32(o->m, 0xc4, c4);
          if (rd_i8(o->m, 0xc9) == 1) host.f24749(sprite_of(*o), v);
          o->m[obj::kScreen] = static_cast<std::uint8_t>(screen);
          if (rd_i32(o->m, obj::kId) < 0x10) {
            host.fa52f8(*o, 0);
          } else {
            if (host.fad7e4(rd_i32(o->m, obj::kId)) != -1) host.fad1a8(rd_i32(o->m, obj::kId));
            host.fad301(*o, screen);
          }
          if (stunned_or_dead(*o)) host.fa5415(*o);
        }
        host.f62be4(sprites, 0, quick);
        break;
      }
      case 3: {  // beam
        const std::int32_t dest_world = rd_i16(r, 0x18), dest_screen = rd_i16(r, 0x1a), entrance = rd_i16(r, 0x1c);
        const bool same_screen = dest_screen == screen;
        if (dest_world == -1 || dest_world == host.current_sector()) {
          if (entrance == -1) host.fatal("No entrance ID");
          if (!same_screen) {  // beam to another screen
            host.f62be4(sprites, 1, quick);
            for (std::size_t i = 0; i < sprites.size(); ++i) {
              const std::uint32_t h = sprites[i];
              std::int32_t x, y;
              if (dest_world == 0) {
                x = 0x140;
                y = 0xf0;
              } else {
                host.f3f7b5(dest_screen, entrance, static_cast<std::int32_t>(i), x, y);
                host.sprite_move(h, x, y);
              }
              host.f24090(h);
              if (Object* o = host.object_from_sprite(h)) {
                o->m[obj::kScreen] = r[0x1a];
                wr_i32(o->m, obj::kWorldX, x);
                wr_i32(o->m, obj::kWorldY, y);
                if (rd_i32(o->m, obj::kId) < 0x10) {
                  host.fa5415(*o);
                } else {
                  if (host.fad7e4(rd_i32(o->m, obj::kId)) != -1) host.fad1a8(rd_i32(o->m, obj::kId));
                  host.fad301(*o, dest_screen);
                }
                host.f24090(sprite_of(*o));
              }
            }
          } else {  // beam within this screen
            for (std::size_t i = 0; i < sprites.size(); ++i) {
              const std::uint32_t h = sprites[i];
              std::int32_t x = 0, y = 0, v = 0;
              const std::int32_t index = static_cast<std::int32_t>(i);
              if (dest_world != 0) {
                host.f3f7b5(screen, entrance, index, x, y);
                host.sprite_move(h, x, y);
              }
              if (Object* o = host.object_from_sprite(h)) {
                o->m[obj::kScreen] = r[0x1a];
                if (dest_world != 0) {
                  std::int32_t c4 = rd_i32(o->m, 0xc4);
                  host.f3fa61(2, x, y, c4, v);
                  wr_i32(o->m, 0xc4, c4);
                }
                if (rd_i8(o->m, 0xc9) == 1) host.f24749(sprite_of(*o), v);
                if (rd_i32(o->m, obj::kId) < 0x10) {
                  host.fa52f8(*o, 0);
                } else {
                  if (host.fad7e4(rd_i32(o->m, obj::kId)) != -1) host.fad1a8(rd_i32(o->m, obj::kId));
                  host.fad301(*o, dest_screen);
                }
                if (stunned_or_dead(*o)) host.fa5415(*o);
              }
            }
            host.f62be4(sprites, 0, quick);
          }
        } else if (dest_world == 0) {  // beam off the ship: take the objects out of every list
          host.f62be4(sprites, 1, quick);
          for (std::uint32_t h : sprites) {
            Object* o = host.object_from_sprite(h);
            if (o) {
              host.remove_from_away_team(*o);
              host.remove_from_room(*o);
              host.remove_from_list_a4(*o);
              host.remove_from_list_74(*o);
              wr_i32(o->m, kSprite, 0);
              o->m[obj::kScreen] = 0xff;
              wr_i32(o->m, 0xc4, 0xfe);
            }
            if (h != 0) host.dispose_sprite(h);
          }
          if (r[0x2c] == 3) host.f23940(2, 3);
        } else {
          host.fatal("Interworld beaming now supported yet");
        }
        break;
      }
      default:
        break;
    }
  } else {  // command branch: record byte +0x2e is the damage (0x7f: revive)
    for (std::uint32_t h : sprites) {
      Object* o = host.object_from_sprite(h);
      if (!o) continue;
      Ph ph(*o);
      if (r[0x2e] == 0x7f) {
        if (stunned_or_dead(*o)) {
          (*o->phaser)[7] = static_cast<std::uint8_t>(ph.taken() + 1);
          host.fa52f8(*o, 1);
          o->m[obj::kState] = 1;
        }
      } else {
        if (quick) host.fab55e(ctx.self, *o);
        host.damage(*o, damage_slot(*o), static_cast<std::int8_t>(r[0x2e]));
        if (stunned_or_dead(*o)) host.fa5415(*o);
      }
    }
  }
  return r[0x0c] == 0 ? 0 : kStopHere;
}

}  // namespace afu::script
