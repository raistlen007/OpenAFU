// Object operations used by the alter executor's flag bits: ports of 0xa5193, 0xa5235, 0xa5546, 0xa557d, 0xa56c2, 0xa570c, 0xa57ad.
#include "afu/script/layout.h"
#include "afu/script/results.h"

namespace afu::script {
namespace {
constexpr std::size_t kInventory = 0x80, kRoom = 0x78, kAway = 0x7c, kList84 = 0x84, kList88 = 0x88, kList8c = 0x8c, kListA4 = 0xa4, kTimed = 0xa8;
std::int32_t id_of(Object& o) { return rd_i32(o.m, obj::kId); }
}  // namespace

void object_get_impl(ResultHost& host, Object& o) {
  if (o.m[obj::kFlags] & obj::kInInventory) return;
  if (host.fad7e4(id_of(o)) != -1) host.fad1a8(id_of(o));
  o.m[obj::kScreen] = 0xff;
  host.f3986f(id_of(o));
  o.m[obj::kFlags] |= obj::kActive;
  o.m[obj::kFlags] |= obj::kInInventory;
  host.list_push_front(kInventory, o);
  host.fa7eac(o);  // "Got object %x"
}

void object_drop_impl(ResultHost& host, Object& o) {
  const std::int32_t screen = host.current_screen();
  if (static_cast<std::uint32_t>((id_of(o) >> 8) & 0xff) == static_cast<std::uint32_t>(screen)) {
    if (host.fad7e4(id_of(o)) != -1) host.fad1a8(id_of(o));
  } else {
    host.fad301(o, screen);
  }
  o.m[obj::kScreen] = static_cast<std::uint8_t>(screen);
  o.m[obj::kFlags] &= 0xbf;
  host.f39be9(id_of(o));
  host.list_remove(kInventory, o);
  host.fa7eac(o);  // "Object %x is Dropped"
}

void object_activate_impl(ResultHost& host, Object& o) {
  o.m[obj::kFlags] |= obj::kActive;
  host.fa7eac(o);  // "Object %x is Activated"
}

void object_deactivate_impl(ResultHost& host, Object& o) {
  const std::uint8_t before = o.m[obj::kFlags];
  o.m[obj::kFlags] &= 0xdf;
  o.m[obj::kFlags] &= 0xbf;
  for (std::size_t list : {kTimed, kList88, kList84})
    if (host.list_contains(list, o)) host.list_remove(list, o);
  if (before & 0x40) host.f39be9(id_of(o));  // "Object %x is Deactivated"
  host.fa7eac(o);
}

void object_f56c2_impl(ResultHost& host, Object& o) {
  if (rd_i32(o.m, 0xe8) != 0 && rd_i32(o.m, 0xec) == 1) {
    host.queue_event(o, 2);
    host.f24d94(static_cast<std::uint32_t>(rd_i32(o.m, 0xe8)));
  }
}

void object_f570c_impl(ResultHost& host, Object& o) {
  if (id_of(o) < 0x10) {
    if (host.list_contains(kListA4, o) && !host.list_contains(kAway, o)) host.list_append(kAway, o);
  } else {
    o.m[5] |= 0x80;
    host.fa7eac(o);
  }
  host.list_remove(kListA4, o);
}

void object_f57ad_impl(ResultHost& host, Object& o) {
  o.m[5] &= 0x7f;
  if ((host.list_contains(kAway, o) || host.list_contains(kList8c, o) || host.list_contains(kRoom, o)) && !host.list_contains(kListA4, o))
    host.list_append(kListA4, o);
  if (id_of(o) < 0x10) host.list_remove(kAway, o);
  else host.fa7eac(o);
}

}  // namespace afu::script
