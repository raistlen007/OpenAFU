// The result executors general (0xa471b), communicate (0xa4b4f) and choice (0xa4d91) of newobj/result.cpp.
#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {
namespace {
void wr_i32(std::span<std::uint8_t> m, std::size_t at, std::int32_t v) { std::memcpy(&m[at], &v, 4); }
std::uint32_t stop_flag(std::span<const std::uint8_t> r) { return r[0x0c] == 0 ? 0 : kStopHere; }
}  // namespace

std::uint32_t execute_general(ResultHost& host, const ConditionContext&, std::span<std::uint8_t> r) {
  if (rd_i16(r, 0x14) != -1 && (host.global_i32(0x18955b) & 0xff) != 0) {
    host.f19ec1(rd_i16(r, 0x14));
    std::span<std::uint8_t> w = host.world_bytes();
    if (rd_i32(w, 0x24) == 0 || rd_i32(w, 0x24) == 0x5f || w[0] == 0) {
      host.f148f8();
      host.f345ba(0, 0, host.global_i32(0x105340) - 1, host.global_i32(0x105344) - 1);
    } else {
      host.f148f8();
      host.f14964();
    }
  }
  if (rd_i16(r, 0x16) != -1) host.f23b58(rd_i16(r, 0x16));
  if (rd_i8(r, 0x18) != -1) r[0x18] = r[0x18] == 0 ? 0 : 1;
  if (rd_i16(r, 0x1a) != -1) {
    const std::int32_t v = rd_i16(r, 0x1a), idx = v % 1000;
    switch (v / 1000) {
      case 1: host.set_flag_21066c(); break;
      case 2: host.f505e4(idx); break;
      case 3: host.f628e0(idx); break;
      case 4: host.f76c9(); break;
      case 7: host.f6ed42(0, 0x100e, 1); host.f70173(); break;
      case 8: host.f5732a(host.global_i32(0x2107d8), idx); break;
      case 9: host.f572f8(host.global_i32(0x2107d8), idx); break;
      case 10: host.f572c9(host.global_i32(0x2107d8), idx); break;
      default: host.fatal("Internal Error");  // "Unknown Misc result"
    }
  }
  return stop_flag(r);
}

std::uint32_t execute_communicate(ResultHost& host, const ConditionContext&, std::span<const std::uint8_t> r) {
  std::span<std::uint8_t> g = host.comm_globals();
  const std::int8_t kind = rd_i8(r, 0x1c);
  if (kind == -1 || kind == 7 || kind == 8) {
    wr_i16(g, 4, rd_i16(r, 0x18));
    wr_i16(g, 6, rd_i16(r, 0x1a));
    g[8] = r[0x1c];
    wr_i32(g, 0, rd_i32(r, 0x14));
  } else {
    Object* o = rd_i32(r, 0x14) != -1 ? host.object_find(rd_i32(r, 0x14)) : nullptr;
    if (!o || o->m[0x5c] == '@') {
      if (!o) {
        wr_i16(g, 4, rd_i16(r, 0x18));
        wr_i16(g, 6, rd_i16(r, 0x1a));
        wr_i32(g, 0, -1);
      } else {
        std::int32_t a = 0, b = 0;
        host.fb09df(reinterpret_cast<const char*>(&o->m[0x5c]), a, b);
        wr_i16(g, 4, static_cast<std::int16_t>(a));
        wr_i16(g, 6, static_cast<std::int16_t>(b));
        wr_i32(g, 0, rd_i32(o->m, obj::kId));
      }
      g[8] = r[0x1c];
    }  // else: "Invalid talk string for a hail (ie; no '@')"
  }
  host.f659b0();
  return stop_flag(r);
}

std::uint32_t execute_choice(ResultHost& host, const ConditionContext&, Result& r,
                             const std::function<std::uint32_t(std::vector<Result>&)>& run_list) {
  std::uint32_t status = 0;
  const char* image = reinterpret_cast<const char*>(r.image.data());
  std::int16_t pick = host.choice_dialog(rd_i16(r.image, 0x14), rd_i16(r.image, 0x16), image + 0x18, image + 0x7c, image + 0x8c, rd_i32(r.image, 0x9c));
  host.f1be4d_after_choice();
  if (pick == 0) {
    if (!r.choice_a.empty()) status = run_list(r.choice_a);
  } else if (pick == 1) {
    if (!r.choice_b.empty()) status = run_list(r.choice_b);
  }
  return r.image[0x0c] == 0 ? status : kStopHere;
}

}  // namespace afu::script
