// The small result executors of newobj/result.cpp: beam down (0xa49bb), planet (0xa5047), encounter (0xa50a6),
// trigger (0xa4a86), conversation (0xa4cd4) and path (0xa45f0).
#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {
namespace {
void wr_i32(std::span<std::uint8_t> m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
std::uint32_t stop_flag(std::span<const std::uint8_t> r) { return r[0x0c] == 0 ? 0 : kStopHere; }
}  // namespace

std::uint32_t execute_beam_down(ResultHost& host, const ConditionContext&, std::span<const std::uint8_t> r) {
  if (rd_i16(r, 0x14) != -1) {
    std::span<std::uint8_t> w = host.world_bytes();
    if (rd_i16(r, 0x14) == 0) {
      wr_i32(w, 0x30, -1);
      wr_i32(w, 0x34, -1);
      wr_i32(w, 0x38, -1);
    } else {
      wr_i32(w, 0x34, rd_i16(r, 0x14));
      wr_i32(w, 0x30, rd_i16(r, 0x26));
      wr_i32(w, 0x38, 0);
    }
  }
  return stop_flag(r);
}

std::uint32_t execute_planet(ResultHost&, const ConditionContext&, std::span<const std::uint8_t> r) { return stop_flag(r); }

std::uint32_t execute_encounter(ResultHost&, const ConditionContext&, std::span<const std::uint8_t>) { return 0; }

std::uint32_t execute_trigger(ResultHost& host, const ConditionContext&, std::span<const std::uint8_t> r) {
  if (auto* t = host.trigger_find(rd_i32(r, 0x14))) {
    // The original compares the byte at +0x18 with 0xffffffff after zero extension, so this is always true.
    if (r[0x18] == 0) {
      (*t)[0x10] = 0;
    } else {
      (*t)[0x10] = 1;
      if (rd_i32(*t, 8) == 1) wr_i32(*t, 0x18, 0);
    }
    (*t)[5] = 1;
  }  // else: "*****Invalid trigger id in object*****"
  return stop_flag(r);
}

std::uint32_t execute_conversation(ResultHost& host, const ConditionContext&, std::span<const std::uint8_t> r) {
  std::int32_t world = rd_i16(r, 0x14) == -1 ? rd_i16(host.world_bytes(), 0x24) : rd_i16(r, 0x14);
  host.start_conversation(world, rd_i16(r, 0x16), rd_i16(r, 0x18), rd_i16(r, 0x1a), rd_i8(r, 0x1c));
  return stop_flag(r);
}

std::uint32_t execute_path(ResultHost& host, const ConditionContext& ctx, std::span<std::uint8_t> r) {
  for (std::size_t i = 0; i < 4; ++i) {
    if (rd_i8(r, 0x13 + i) != -1) host.f3ff40(rd_i8(r, 0x13 + i));
    if (rd_i8(r, 0x17 + i) != -1) host.f3ff6e(rd_i8(r, 0x17 + i));
  }
  if (rd_i32(r, 0x1c) != -1) {
    // Original bug: the slot counter is never initialised (stack garbage); the port starts at 0.
    std::uint32_t slot = 0;
    while (rd_i32(r, slot * 0x10 + 0x1c) != -1 && slot < 6) ++slot;
    if (rd_i32(ctx.self->m, 0xe8) != 0 && rd_i32(ctx.self->m, 0xec) == 1)
      host.f24b72(static_cast<std::uint32_t>(rd_i32(ctx.self->m, 0xe8)), slot, r.subspan(0x1c));
  }
  return stop_flag(r);
}

}  // namespace afu::script
