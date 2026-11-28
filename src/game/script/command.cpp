// The "command" result executor: port of 0xa3ff5 (newobj/result.cpp). Runs one Execute event on an object.
#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {

std::uint32_t execute_command(ResultHost& host, const ConditionContext& ctx, std::span<const std::uint8_t> r) {
  Object* target = nullptr;
  if (rd_i32(r, 0x14) != -1) target = host.object_find(rd_i32(r, 0x14));
  std::int32_t who = rd_i32(r, 0x18);
  if (who == 0x10) who = host.world_field8();
  else if (who == 0x20) who = ctx.who;
  host.execute(target, r[0x24], who, rd_i32(r, 0x1c), rd_i16(r, 0x20), rd_i16(r, 0x22));
  return r[0x0c] == 0 ? 0 : kStopHere;
}

}  // namespace afu::script
