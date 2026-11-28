// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/worldfiles.h"

#include <cstdio>
#include <cstring>

namespace afu {
namespace {

constexpr std::size_t kScrnRecord = 0x1b;
constexpr std::size_t kStrtRecord = 0x2d;
constexpr std::size_t kObjRecord = 0x128;

std::int32_t i32(const std::vector<std::uint8_t>& b, std::size_t o) {
  std::int32_t v; std::memcpy(&v, b.data() + o, 4); return v;
}
std::uint16_t u16(const std::vector<std::uint8_t>& b, std::size_t o) { return static_cast<std::uint16_t>(b[o] | (b[o + 1] << 8)); }
std::int32_t s16(const std::vector<std::uint8_t>& b, std::size_t o) { return static_cast<std::int16_t>(u16(b, o)); }

std::string name(const char* fmt, int a, int b = 0) {
  char buf[64];
  std::snprintf(buf, sizeof buf, fmt, a, b);
  return buf;
}

std::nullopt_t fail(std::string* error, const std::string& why) {
  if (error) *error = why;
  return std::nullopt;
}

}  // namespace

std::optional<ScreenList> load_screen_list(int world, const FileLoader& load, std::string* error) {
  ScreenList out;
  if (world < 10 && world != 0) {
    auto sl = load(name("sl%03d.scr", world));
    if (!sl) return fail(error, "Can't open screen entrance file");
    // The original walks the offset table (count at +0, entries of 8 bytes from +6) and so needs it inside the file.
    if (sl->size() < 2) return fail(error, "screen entrance file too short");
    if (const std::size_t n = u16(*sl, 0); n != 0 && sl->size() < 6 + 8 * n + 4) return fail(error, "screen entrance file too short");
    out.entrance = std::move(*sl);
    auto adv = load(name("w%03da000.dat", world));
    if (!adv) return fail(error, "Can't open advice file");
    out.advice = std::move(*adv);
  }
  auto strt = load(name("w_%02xstrt.bst", world));
  if (!strt) return fail(error, "Can't open screen startup file");
  auto scrn = load(name("w_%02xscrn.bst", world));
  if (!scrn) return fail(error, "can't open screen file");

  for (std::size_t p = 0; p < scrn->size(); p += kScrnRecord) {
    if (p + kScrnRecord > scrn->size()) return fail(error, "truncated screen record");
    const std::int32_t id = i32(*scrn, p + 2);
    if (id == -1) return fail(error, "screen id -1 (the original loops forever)");
    auto obj = load(name("w%02x%02xobj.bst", world, id));
    if (!obj) return fail(error, "Can't open scr/obj index");
    if (id < 0 || (static_cast<std::size_t>(id) + 1) * kStrtRecord > strt->size())
      return fail(error, "screen id outside the startup file");

    ScreenEntry e;
    const std::size_t s = static_cast<std::size_t>(id) * kStrtRecord;
    e.id = id;
    e.f08 = u16(*strt, s + 6);
    e.f0c = i32(*strt, s + 8);
    e.f10 = (*strt)[s + 0xc];
    e.f14 = i32(*strt, s + 0xd);
    e.f18 = i32(*strt, s + 0x11);
    e.f1c = s16(*strt, s + 0x15);
    e.f20 = s16(*strt, s + 0x17);
    e.f24 = u16(*strt, s);
    e.f26 = u16(*strt, s + 2);
    e.f28 = (*strt)[s + 4];
    e.f29 = (*strt)[s + 5];
    e.f2a = (*strt)[s + 0x19];
    for (std::size_t q = 0; q < obj->size(); q += kObjRecord) {
      if (q + kObjRecord > obj->size()) return fail(error, "truncated object record");
      const std::int32_t oid = i32(*obj, q + 2);
      if (oid == -1) return fail(error, "object id -1 (the original loops forever)");
      e.objects.push_back(oid);
    }
    e.object_count = static_cast<std::int32_t>(e.objects.size());
    out.screens.push_back(std::move(e));
  }
  return out;
}

}  // namespace afu
