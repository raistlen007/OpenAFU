// Object setup: port of 0xa7eac (newobj/object.cpp).
#include <cstring>

#include "afu/script/event.h"
#include "afu/script/layout.h"

namespace afu::script {
namespace {
void wr_i32(std::span<std::uint8_t> m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
std::uint32_t rd_u32(std::span<const std::uint8_t> m, std::size_t at) { std::uint32_t v; std::memcpy(&v, &m[at], 4); return v; }
constexpr std::size_t kPriority = 0x0a, kFrame = 0x0c, kBitmap = 0x0e, kWorld38 = 0x38, kWidth = 0x3e, kHeight = 0x40, kRegion = 0xc4,
                      kKind = 0xc9, kTimerSecs = 0xd2, kSprite = 0xe8, kSpriteKind = 0xec, kTimerDue = 0x100;
}  // namespace

void object_setup_impl(EventHost& host, Object& o) {
  auto& m = o.m;
  const std::int32_t id = rd_i32(m, obj::kId);
  auto world = [&] { return host.world_bytes(); };
  auto is_active = [&] { return (m[obj::kFlags] & obj::kActive) != 0; };
  auto carried = [&] { return (m[obj::kFlags] & obj::kInInventory) != 0; };
  auto on_screen = [&] { return rd_i8(m, obj::kScreen) == rd_i32(world(), 0x20); };
  auto sprite = [&] { return rd_u32(m, kSprite); };
  auto add = [&](std::size_t list) { if (!host.list_contains(list, o)) host.list_append(list, o); };
  auto drop = [&](std::size_t list) { if (host.list_contains(list, o)) host.list_remove(list, o); };

  // Action squares: listed, and anyone of the away team standing in the same region "uses" them.
  if (rd_i8(m, kKind) == 3 && on_screen() && is_active()) {
    if (!host.list_contains(0x88, o)) host.list_append(0x88, o);  // "added to action square list"
    if (world()[0] == 0) {
      std::int32_t region = rd_i32(m, kRegion);
      host.f3fa61_r(1, rd_i32(m, obj::kWorldX), rd_i32(m, obj::kWorldY), region, nullptr);
      wr_i32(m, kRegion, region);
      for (Object* member : host.list_objects(0x7c)) {
        if (rd_i32(m, kRegion) != rd_i32(member->m, kRegion)) continue;
        host.queue_event(*member, 2);
        host.execute_event(&o, kUse, rd_i32(member->m, obj::kId), -1, -1, -1);
      }
    }
  }

  // The "use" above may have changed the object; everything below reads it afresh.
  const bool active = is_active();
  const std::int32_t x = rd_i32(m, obj::kWorldX), y = rd_i32(m, obj::kWorldY);
  const std::int16_t width = rd_i16(m, kWidth), height = rd_i16(m, kHeight);
  auto priority = [&] { return rd_i16(m, kPriority) == -1 ? -y : -static_cast<std::int32_t>(rd_i16(m, kPriority)); };

  if (m[5] & 0x80) add(0x8c); else drop(0x8c);

  if ((id >> 16) == rd_i32(world(), 0x24) && on_screen() && active && !carried() && rd_i32(world(), 0x24) != -1) {
    if (sprite() == 0 && id > 0xf) {
      const std::int16_t bitmap = rd_i16(m, kBitmap);
      if (bitmap != -1 && bitmap != -2 && x != -1) {
        const std::uint32_t h = host.sprite_create(bitmap);
        std::memcpy(&m[kSprite], &h, 4);
        if (h != 0) wr_i32(m, kSpriteKind, 1);  // else "Couldn't construct sprite!"
      }
      const std::int32_t left = x - width / 2, top = y - height, right = x + width / 2, bottom = y;
      if (left > 0 && top > 0 && right > 0 && bottom > 0 && sprite() != 0)
        host.sprite_set_bounds(sprite(), static_cast<std::int16_t>(left), static_cast<std::int16_t>(top), static_cast<std::int16_t>(right),
                               static_cast<std::int16_t>(bottom));
    }
    if (sprite() == 0 || rd_i32(m, kSpriteKind) != 1) {
      if (sprite() == 0 && id > 0x10 && x != -1 && width != -1) {
        // No picture: a clickable region the size of the object.
        const auto left = static_cast<std::int16_t>(static_cast<std::int16_t>(x) - static_cast<std::int16_t>(width >> 1));
        const std::uint32_t h = host.region_create(left, static_cast<std::int16_t>(static_cast<std::int16_t>(y) - height),
                                                   static_cast<std::int16_t>(left + width), static_cast<std::int16_t>(y));
        std::memcpy(&m[kSprite], &h, 4);
        wr_i32(m, kSpriteKind, 0);
        host.f124b8(h, priority());
        if ((m[obj::kFlags] & 0xa0) == 0) host.region_disable(h);
      }
    } else {
      if (x != -1 && y != -1) {
        if (rd_i8(m, kKind) == 1 && world()[0] == 0) {
          std::int32_t region = rd_i32(m, kRegion), scale = 0;
          const bool found = host.f3fa61_r(2, x, y, region, &scale);
          wr_i32(m, kRegion, region);
          if (found) host.f24749(sprite(), scale);
        } else {
          host.f24749(sprite(), 0x100);
        }
        host.sprite_move(sprite(), x, y);
      }
      if ((m[obj::kFlags] & 0xa0) == 0) host.f24090(sprite()); else host.f20d30(sprite());
      const std::int16_t frame = rd_i16(m, kFrame);
      if (frame == -1) host.f24492(sprite(), 0);
      else if (frame < 0) host.f24090(sprite());
      else host.f24492(sprite(), frame);
      host.sprite_set_owner(sprite(), o);
      host.f124b8(sprite(), priority());
    }
  }

  if (!active || carried() || !on_screen()) {
    if (sprite() != 0) {
      if (rd_i32(m, kSpriteKind) == 1) host.dispose_sprite(sprite());
      else if (rd_i32(m, kSpriteKind) == 0) host.dispose_region(sprite());
      wr_i32(m, kSpriteKind, -1);
      wr_i32(m, kSprite, 0);
    }
    if (!carried()) drop(0x80);
  }

  if (rd_i32(m, kWorld38) == 0x5f && active && id != kEnterpriseId) add(0x94);

  if (!active || !on_screen()) {
    drop(0x90);
    drop(0xa0);
  } else {
    if (width != -1 && height != -1 && id > 0x10) add(0x90);
    if (m[kKind] == 0 && rd_i16(m, kBitmap) != -1) add(0x9c);
    if (id > 0x10 && rd_i8(m, kKind) == 1) add(0xa0);
  }

  if (rd_i16(m, kTimerSecs) != -1) {
    if (!active || !on_screen()) {
      drop(0xa8);
    } else if (rd_i16(m, kTimerSecs) != 0) {
      wr_i32(m, kTimerDue, host.now() + rd_i16(m, kTimerSecs) * 0x123);
      if (!host.list_contains(0xa8, o)) host.list_push_front(0xa8, o);
    }
  }
}

}  // namespace afu::script
