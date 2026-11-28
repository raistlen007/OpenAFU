#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {
namespace {
void wr_i32(std::span<std::uint8_t> m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
void copy_cstr(std::span<std::uint8_t> dst, std::size_t at, std::span<const std::uint8_t> src, std::size_t from) {
  for (std::size_t i = 0; at + i < dst.size() && from + i < src.size(); ++i) {
    dst[at + i] = src[from + i];
    if (!src[from + i]) break;
  }
}
}  // namespace

std::uint32_t execute_alter(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> a) {
  Object* target = nullptr;
  if (std::int32_t id = rd_i32(a, 0x14); id != -1) target = host.object_find(id == 0x10 ? ctx.who : id);
  if (!target) return 2;  // "No object to alter"
  std::span<std::uint8_t> t = target->m;
  auto sprite = [&] { return static_cast<std::uint32_t>(rd_i32(t, 0xe8)); };
  auto sprite_kind = [&] { return rd_i32(t, 0xec); };

  // World position.
  if (rd_i32(a, 0x20) != -1 && rd_i32(a, 0x24) != -1) {
    wr_i32(t, 0x10, rd_i32(a, 0x20));
    wr_i32(t, 0x14, rd_i32(a, 0x24));
    wr_i32(t, 0x18, rd_i32(a, 0x28));
    if (sprite() != 0 && sprite_kind() == 1) {
      if (!host.world_flag0()) {
        std::int32_t c4 = rd_i32(t, 0xc4);
        std::int32_t v = 0;
        host.f3fa61(2, rd_i32(t, 0x10), rd_i32(t, 0x14), c4, v);
        wr_i32(t, 0xc4, c4);
        host.f24749(sprite(), v);
      } else {
        wr_i32(t, 0xc4, -1);
      }
      host.sprite_move(sprite(), rd_i32(a, 0x20), rd_i32(a, 0x24));
    }
  }
  if (rd_i32(a, 0x28) != -1) {
    if (sprite() != 0) host.f124b8(sprite(), -rd_i32(a, 0x28));
    wr_i16(t, 0x0a, rd_i16(a, 0x28));
  }

  // Universe position: the Enterprise sets the clock, everything else is queued as travel.
  if (rd_i32(a, 0x2c) != -1) {
    if (rd_i32(t, obj::kId) == kEnterpriseId) {
      host.set_time(static_cast<std::int32_t>(static_cast<std::uint32_t>(rd_i32(a, 0x34)) + static_cast<std::uint32_t>(rd_i32(a, 0x2c)) * 1000000u +
                                              static_cast<std::uint32_t>(rd_i32(a, 0x30)) * 1000u));
      host.set_global_210350(1);
      if (rd_i32(a, 0x20) != -1) host.set_global_210354(rd_i32(a, 0x20));
    } else {
      std::int32_t from[3] = {rd_i32(t, obj::kUnivX), rd_i32(t, obj::kUnivY), rd_i32(t, obj::kUnivZ)};
      std::int32_t to[3] = {rd_i32(a, 0x2c), rd_i32(a, 0x30), rd_i32(a, 0x34)};
      host.queue_travel(rd_i32(t, obj::kId), host.now(), 0x19938, from, to);
    }
  }

  // Flag word.
  if (rd_i16(a, 0x18) != 0) {
    std::uint8_t lo = a[0x18], hi = a[0x19];
    if (lo & 0x08) host.object_get(*target);
    if (lo & 0x04) host.object_drop(*target);
    if (hi & 0x01) host.object_activate(*target);
    if (lo & 0x80) host.object_deactivate(*target);
    if (lo & 0x01) host.execute(ctx.self, 5, rd_i32(host.current_character()->m, obj::kId), -1, -1, -1);
    if (lo & 0x40) host.f56c2(*target);
    if (lo & 0x02) host.f56a3();
    if (lo & 0x20) host.f570c(*target);
    if (lo & 0x10) host.f57ad(*target);
  }

  if (rd_i32(a, 0xb8) != -1) {
    wr_i32(t, 0x34, rd_i32(a, 0xb8));
    wr_i16(t, 0x3c, rd_i16(a, 0xc0));
    wr_i32(t, 0x38, rd_i32(a, 0xbc));
  }
  if (rd_i8(a, 0xc2) != -1) t[0x31] = a[0xc2];
  if (rd_i8(a, 0xc3) != -1) t[0x32] = a[0xc3];

  // Timer.
  if (std::int16_t timer = rd_i16(a, 0x1a); timer != -1) {
    if (timer == 0) {
      wr_i32(t, 0x100, 0);
      wr_i16(t, 0xd2, -1);
      if (host.timed_contains(*target)) host.timed_remove(*target);
    } else {
      wr_i16(t, 0xd2, timer);
      wr_i32(t, 0x100, static_cast<std::int32_t>(static_cast<std::uint32_t>(host.now()) + static_cast<std::uint32_t>(rd_i16(t, 0xd2) * 0x123)));
      if ((t[obj::kFlags] & obj::kActive) && rd_i8(t, obj::kScreen) == host.current_screen() && !host.timed_contains(*target))
        host.timed_add(*target);
    }
  }

  // Bitmap / animation.
  if (std::int16_t raw = rd_i16(a, 0x1c); raw != -1) {
    std::int32_t value = raw;
    if (value < 31000) {
      if (value > 28999) value -= 30000;  // 29000..30999: play the animation and wait for it
      wr_i16(t, 0x0c, static_cast<std::int16_t>(value));
      if (sprite() == 0) {
        if (rd_i32(t, obj::kId) == kEnterpriseId) host.f5fcf2();
      } else if (sprite_kind() == 1) {
        if (value < 0) {
          host.f24090(sprite());
        } else {
          std::int16_t keep3e = rd_i16(t, 0x3e), keep40 = rd_i16(t, 0x40);
          host.f20d30(sprite());
          host.f24492(sprite(), value);
          wr_i16(t, 0x3e, keep3e);
          wr_i16(t, 0x40, keep40);
          if (raw != value) host.wait_for_sprite(sprite(), value);
        }
      }  // else: "Bad bitmap value.  No sprite"
    } else {
      wr_i16(t, 0x0e, static_cast<std::int16_t>(raw - 31000));
    }
  }

  // Text: "1..." speaks a line, anything else renames the object.
  if (a[0x4c] != 0) {
    if (a[0x4c] == '1') {
      std::span<const std::uint8_t> self = ctx.self->m;
      const char* text = reinterpret_cast<const char*>(&a[0x4d]);
      if (a[0x4d] == '@') {
        std::int32_t speaker = ctx.who < 0x10 ? ctx.who : host.world_field8();
        host.talk(rd_i32(self, obj::kId) >> 16, *ctx.self, speaker, text, rd_i32(self, 0x38), rd_i16(self, 0x3c), rd_i32(self, 0x34));
      } else if (t[obj::kFlags] & obj::kActive) {
        host.talk(rd_i32(self, obj::kId) >> 16, *ctx.self, rd_i32(a, 0x14), text, rd_i32(a, 0xbc), rd_i16(a, 0xc0), rd_i32(a, 0xb8));
      }
    } else {
      copy_cstr(t, 0x5c, a, 0x4c);
      wr_i32(t, 0x38, rd_i32(a, 0xbc));
      wr_i16(t, 0x3c, rd_i16(a, 0xc0));
      wr_i32(t, 0x34, rd_i32(a, 0xb8));
      if (t[0xbe] == '-') {  // same name trimming as the object loader
        std::size_t p = 0xbd;
        while (t[p] != '-') --p;
        --p;
        while (t[p] != '-') --p;
        --p;
        while (t[p] == ' ' && p > 0x5c) --p;
        t[p] = 0;
      }
    }
  }
  if (a[0x38] != 0) copy_cstr(t, 0x48, a, 0x38);
  if (rd_i8(a, 0x1e) != -1) t[obj::kState] = a[0x1e];

  // Set the counter of matching entries in one of the object's lists.
  if (rd_i16(a, 0xb4) != -1) {
    std::int8_t list = rd_i8(a, 0xb0);
    if (list >= 0 && list < 4)
      for (Entry& e : target->lists[list])
        if (rd_i8(a, 0xb1) == e.order && e.condition) {
          wr_i16(*e.condition, cond::kCounter, rd_i8(a, 0xb2));
          (*e.condition)[cond::kCounterMode] = a[0xb0];
        }
  }
  if (a[0x1f] != 0) host.faaf8e(ctx.who, *target);

  t[obj::kFlags104] |= 2;
  host.fabe6a(*target);
  return a[0x0c] == 0 ? 0 : kStopHere;
}

}  // namespace afu::script
