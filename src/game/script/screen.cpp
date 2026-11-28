// The "screen" result executor: port of 0xa40ec (newobj/result.cpp).
#include <algorithm>

#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {
namespace {
void wr_i32(std::span<std::uint8_t> m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
}  // namespace

std::uint32_t execute_screen(ResultHost& host, const ConditionContext&, std::span<std::uint8_t> r) {
  std::span<std::uint8_t> w = host.world_bytes();
  constexpr std::size_t kFlag = 0, kScreen = 0x20, kSector = 0x24, kField28 = 0x28;
  auto sector = [&] { return rd_i32(w, kSector); };

  if (rd_i16(r, 0x14) != -1 || rd_i8(r, 0x16) != -1) {
    if (rd_i16(r, 0x14) != -1) {
      wr_i32(w, kSector, rd_i16(r, 0x14));
      if (rd_i16(r, 0x14) == 0) {
        if (rd_i8(r, 0x16) == -1) r[0x16] = 0;
        if (rd_i8(r, 0x17) == -1) r[0x17] = 0;
        host.set_global_2114dc(0);
      }
    }
    if (sector() == 0 || sector() == 0x5f) {
      if (rd_i8(r, 0x16) != -2) host.f3b38c(0, 1);
    } else if (rd_i8(r, 0x17) != -1 && (r[0x17] & 0x40)) {
      // Everyone in the away team walks to the leader, then we wait a moment and refresh their sprites.
      if (Object* leader = host.object_find(host.leader_id())) {
        for (Object* o : host.away_team())
          if (o != leader) host.f3c405(*o, static_cast<std::int16_t>(rd_i32(leader->m, obj::kWorldX)), static_cast<std::int16_t>(rd_i32(leader->m, obj::kWorldY)));
      }
      host.wait_game_ticks(0x61);
      for (Object* o : host.away_team())
        if (rd_i32(o->m, 0xe8) != 0) host.f24d94(static_cast<std::uint32_t>(rd_i32(o->m, 0xe8)));
    }
    if (rd_i8(r, 0x16) != -1) wr_i32(w, kScreen, r[0x16]);
    wr_i32(w, kField28, rd_i8(r, 0x17));
    w[kFlag] = 1;
    if (sector() > 0 && sector() < 0x10) host.f23940(2, 3);
  }

  // Advice number: either the screen's startup data is changed, or a temporary change is made.
  if (rd_i8(r, 0x18) == -1) {
    if (rd_i16(r, 0x1a) != -1) host.f3ccc4(rd_i16(r, 0x1a), rd_i16(r, 0x46));
  } else {
    std::array<std::uint8_t, 36>* info = host.screen_info(rd_i8(r, 0x18));
    if (info) {
      std::span<std::uint8_t> m(*info);
      std::memcpy(&m[0x1c], &r[0x1a], 2);
      if (rd_i16(r, 0x46) != -1) std::memcpy(&m[0x1e], &r[0x46], 2);
      host.fad435(m);
    }
  }
  if (rd_i16(r, 0x1c) != -1) host.fad435(r.subspan(0x1c, 36));

  // Lighting / music-style data keyed by screen id.
  if (rd_i16(r, 0x42) == -1) {
    if (sector() == 0 || sector() == 0x5f) {
      if (rd_i8(r, 0x16) != -2) host.f3b38c(0, 1);
    } else {
      host.f3b38c(rd_i8(r, 0x45), rd_i8(r, 0x44));
    }
  } else {
    std::array<std::uint8_t, 36> local{};  // the original leaves the bytes it does not set uninitialised
    std::array<std::uint8_t, 36>* info = host.screen_info(rd_i16(r, 0x42));
    if (!info) {
      std::memcpy(&local[0], &r[0x42], 2);
      std::memset(&local[4], 0xff, 4);
      local[8] = 0xff;
      std::memset(&local[0xc], 0xff, 16);
      std::memset(&local[0x1c], 0xff, 4);
      local[0x20] = r[0x40];
      local[0x21] = r[0x44];
      local[0x22] = r[0x45];
    } else {
      host.fad6d4(*info);
      local = *info;
      if (rd_i8(r, 0x40) != -1) local[0x20] = r[0x40];
      if (rd_i8(r, 0x44) != -1) local[0x21] = r[0x44];
      if (rd_i8(r, 0x45) != -1) local[0x22] = r[0x45];
    }
    host.fad435(local);
  }
  return r[0x0c] == 0 ? 0 : kStopHere;
}

}  // namespace afu::script
