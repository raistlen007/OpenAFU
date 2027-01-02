// SPDX-License-Identifier: GPL-3.0-or-later
#include <cctype>
#include "afu/space/gpu_capture.h"
#include "afu/space/host.h"
#include "afu/space/arena.h"
#include "afu/space/buttons.h"
#include "afu/space/warp.h"
#include "afu/maps.h"
#include "afu/away/room.h"
#include "afu/space/math3d.h"
#include "afu/space/camera.h"
#include "afu/space/camera3d.h"
#include "afu/space/clip.h"
#include "afu/space/emit.h"
#include "afu/space/flight.h"
#include "afu/space/engineering.h"
#include "afu/space/fx.h"
#include "afu/space/ai.h"
#include "afu/space/weapons.h"
#include "afu/space/damage.h"
#include "afu/space/sensors.h"
#include "afu/space/gfx.h"
#include "afu/space/help.h"
#include "afu/space/menu.h"
#include "afu/space/lists.h"
#include "afu/space/models.h"
#include "afu/space/release.h"
#include "afu/space/levels.h"
#include "afu/space/tactics.h"
#include "afu/space/decode.h"
#include "afu/space/setup.h"
#include "afu/space/widgets.h"
#include "afu/space/viewport.h"
#include "afu/space/sound.h"
#include "afu/space/ui.h"
#include "afu/space/panels.h"
#include "afu/space/scanner.h"
#include "afu/space/space_loop.h"
#include "afu/space/submesh_program.h"
#include "afu/space/pipeline.h"
#include "afu/space/raster.h"
#include "afu/space/stars.h"
#include "afu/space/render3d.h"
#include "afu/space/view3d.h"

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace afu::space {

ArenaMem::ArenaMem() : table_(std::size_t(1) << 20, nullptr) {}

void ArenaMem::map(std::uint32_t address, std::uint32_t size) {
  for (std::uint64_t a = address & ~std::uint32_t(kPage - 1); a < std::uint64_t(address) + size; a += kPage) {
    std::uint8_t*& p = table_[std::size_t(a >> 12)];
    if (p) continue;
    pages_.push_back(std::make_unique<std::uint8_t[]>(kPage));
    std::memset(pages_.back().get(), 0, kPage);
    p = pages_.back().get();
  }
}

void ArenaMem::watched() {}
void ArenaMem::read_watched() {}

void ArenaMem::note_read(std::uint32_t a, std::size_t n) {
  for (std::size_t k = 0; k < n; ++k, ++a) {
    auto it = written_.find(a >> 12);
    if (it != written_.end() && it->second[a & 4095]) continue;
    if (!inputs.count(a)) {
      if (a - watch < 4) read_watched();
      std::uint8_t* p = table_[a >> 12];
      inputs[a] = p ? p[a & 4095] : 0;
    }
  }
}

void ArenaMem::note_write(std::uint32_t a, std::size_t n) {
  for (std::size_t k = 0; k < n; ++k, ++a) {
    auto& w = written_[a >> 12];
    if (w.empty()) w.resize(4096);
    w[a & 4095] = true;
  }
}

std::uint32_t ArenaMem::r32(std::uint32_t a) {
  if (trace) note_read(a, 4);
  if ((a & (kPage - 1)) <= kPage - 4) {
    std::uint32_t v;
    std::memcpy(&v, at(a, false), 4);
    return v;
  }
  return std::uint32_t(r8(a)) | std::uint32_t(r8(a + 1)) << 8 | std::uint32_t(r8(a + 2)) << 16 | std::uint32_t(r8(a + 3)) << 24;
}

void ArenaMem::w32(std::uint32_t a, std::uint32_t v) {
  if (trace) note_write(a, 4);
  if (a + 4 - watch < 8) watched();
  if ((a & (kPage - 1)) <= kPage - 4) {
    std::memcpy(at(a, true), &v, 4);
    return;
  }
  for (int k = 0; k < 4; ++k) w8(a + std::uint32_t(k), std::uint8_t(v >> (8 * k)));
}

void ArenaMem::read(std::uint32_t a, void* out, std::size_t n) {
  if (trace) note_read(a, n);
  auto* d = static_cast<std::uint8_t*>(out);
  while (n) {
    const std::size_t chunk = std::min<std::size_t>(n, kPage - (a & (kPage - 1)));
    std::memcpy(d, at(a, false), chunk);
    a += std::uint32_t(chunk);
    d += chunk;
    n -= chunk;
  }
}

void ArenaMem::write(std::uint32_t a, const void* in, std::size_t n) {
  if (trace) note_write(a, n);
  if (watch - a < n || a - watch < 4) watched();
  auto* s = static_cast<const std::uint8_t*>(in);
  while (n) {
    const std::size_t chunk = std::min<std::size_t>(n, kPage - (a & (kPage - 1)));
    std::memcpy(at(a, true), s, chunk);
    a += std::uint32_t(chunk);
    s += chunk;
    n -= chunk;
  }
}

void ArenaMem::fill(std::uint32_t a, std::uint8_t v, std::size_t n) {
  if (trace) note_write(a, n);
  if (watch - a < n || a - watch < 4) watched();
  while (n) {
    const std::size_t chunk = std::min<std::size_t>(n, kPage - (a & (kPage - 1)));
    std::memset(at(a, true), v, chunk);
    a += std::uint32_t(chunk);
    n -= chunk;
  }
}

std::string guest_format(Mem& m, std::uint32_t fmt, const std::uint32_t* args, std::size_t count) {
  std::string out;
  std::size_t next = 0;
  auto arg = [&]() -> std::uint32_t { return next < count ? args[next++] : 0; };
  auto str = [&](std::uint32_t p, int precision) {
    std::string s;
    if (p == 0) return std::string("(null)");
    for (std::uint32_t k = 0; precision < 0 || int(k) < precision; ++k) {
      const char c = char(m.r8(p + k));
      if (!c) break;
      s += c;
    }
    return s;
  };
  for (std::uint32_t p = fmt;; ++p) {
    char c = char(m.r8(p));
    if (!c) break;
    if (c != '%') {
      out += c;
      continue;
    }
    std::string spec = "%";
    c = char(m.r8(++p));
    while (c == '-' || c == '+' || c == ' ' || c == '#' || c == '0') {
      spec += c;
      c = char(m.r8(++p));
    }
    if (c == '*') {
      spec += std::to_string(std::int32_t(arg()));
      c = char(m.r8(++p));
    } else {
      while (c >= '0' && c <= '9') {
        spec += c;
        c = char(m.r8(++p));
      }
    }
    int precision = -1;
    if (c == '.') {
      spec += c;
      c = char(m.r8(++p));
      precision = 0;
      if (c == '*') {
        precision = std::int32_t(arg());
        spec += std::to_string(precision);
        c = char(m.r8(++p));
      } else {
        while (c >= '0' && c <= '9') {
          precision = precision * 10 + (c - '0');
          spec += c;
          c = char(m.r8(++p));
        }
      }
    }
    bool shortv = false;
    while (c == 'h' || c == 'l' || c == 'L' || c == 'N' || c == 'F') {
      if (c == 'h') shortv = true;
      c = char(m.r8(++p));
    }
    char buf[512];
    switch (c) {
      case 'd': case 'i': {
        std::int32_t v = std::int32_t(arg());
        if (shortv) v = std::int16_t(v);
        std::snprintf(buf, sizeof buf, (spec + "d").c_str(), v);
        out += buf;
        break;
      }
      case 'u': case 'x': case 'X': case 'o': {
        std::uint32_t v = arg();
        if (shortv) v &= 0xffff;
        std::snprintf(buf, sizeof buf, (spec + c).c_str(), v);
        out += buf;
        break;
      }
      case 'c':
        std::snprintf(buf, sizeof buf, (spec + "c").c_str(), int(char(arg())));
        out += buf;
        break;
      case 's': {
        const std::string s = str(arg(), precision);
        std::snprintf(buf, sizeof buf, (spec + "s").c_str(), s.c_str());
        out += buf;
        break;
      }
      case 'f': case 'e': case 'E': case 'g': case 'G': {
        const std::uint64_t lo = arg(), hi = arg();
        const std::uint64_t bits = lo | hi << 32;
        double d;
        std::memcpy(&d, &bits, 8);
        std::snprintf(buf, sizeof buf, (spec + c).c_str(), d);
        out += buf;
        break;
      }
      case 'p':
        std::snprintf(buf, sizeof buf, "%08X", arg());
        out += buf;
        break;
      case '%': out += '%'; break;
      case 0: return out;
      default: out += c; break;
    }
  }
  return out;
}

namespace {
using std::int16_t;
using std::int32_t;
using std::int8_t;
using std::uint16_t;
using std::uint32_t;
using std::uint64_t;
using std::uint8_t;
// A space native by its original address (the adapters of src/dos/natives_space.cpp).
std::optional<std::uint64_t> space_native(std::uint32_t address, Mem& m, Fallback& fallback, const std::vector<std::uint32_t>& args,
                                          std::uint32_t esp) {
  auto a = [&](std::size_t i) { return i < args.size() ? args[i] : 0u; };
  (void)esp;
  switch (address) {
#include "host_natives.inc"
    default: return std::nullopt;
  }
}
}  // namespace

// The sprite windows the platform layer keeps (lib/window.cpp and objects/sprite.cpp): actors made
// for records the game allocates (0x23ce6), their depth (0x124b8), on the window list (0x20d30),
// updated and drawn over the back buffer as it was when the first went on (0x1be4d), hidden
// (0x24090) and taken off (0x240f2).
struct CombatHost::Scene {
  explicit Scene(CombatServices& services)
      : bank([&services](const std::string& name) { return services.game_file(name); }) {}
  away::SpriteBank bank;
  away::Room room;
  std::vector<std::pair<std::uint32_t, away::Actor>> made;  // made, not on the list yet
  std::vector<std::uint32_t> listed;                         // room.actors[k] is the record listed[k]
  sprite::Canvas canvas;
  bool have_background = false;
  away::Actor* find(std::uint32_t at) {
    for (std::size_t k = 0; k < listed.size(); ++k)
      if (listed[k] == at) return &room.actors[k];
    for (auto& [a, actor] : made)
      if (a == at) return &actor;
    return nullptr;
  }
};

CombatHost::CombatHost(ArenaMem& m, CombatServices& services) : m_(m), services_(services) {}
CombatHost::~CombatHost() = default;

std::uint32_t CombatHost::alloc(std::uint32_t size) {
  // Rounded and padded: some of the game's code writes a little past what it asked for, which the
  // original's heap blocks absorbed.
  const std::uint32_t n = ((size + 15) & ~15u) + 64;
  const std::uint32_t p = heap_ + 16;
  heap_ = p + n;
  if (heap_ > heap_end_) {
    m_.map(heap_end_, ((heap_ - heap_end_) + 0xffff) & ~0xffffu);
    heap_end_ += ((heap_ - heap_end_) + 0xffff) & ~0xffffu;
  }
  m_.w32(p - 4, size);
  m_.fill(p, 0, size);
  return p;
}

void CombatHost::free(std::uint32_t p) { (void)p; }

// The 0x108-byte object, its 0x28-byte phaser data and their lists, laid out as the original's
// loader does: a list is {data, 0, next} nodes; an entry is {condition, results list, 0, order}.
std::uint32_t CombatHost::place_image(RecordImage& image) {
  const std::uint32_t p = alloc(std::uint32_t(std::max<std::size_t>(image.size(), 4)));
  if (!image.empty()) m_.write(p, image.data(), image.size());
  images_[p] = &image;
  return p;
}

std::uint32_t CombatHost::place_results(std::vector<Result>& list) {
  std::uint32_t head = 0, tail = 0;
  for (Result& r : list) {
    const std::uint32_t n = alloc(0xc);
    m_.w32(n, place_image(r.image));
    if (tail) m_.w32(tail + 8, n);
    else head = n;
    tail = n;
  }
  if (head) result_lists_[head] = &list;
  return head;
}

std::uint32_t CombatHost::place_entries(std::vector<script::Entry>& list) {
  std::uint32_t head = 0, tail = 0;
  for (script::Entry& e : list) {
    const std::uint32_t entry = alloc(0x18);
    if (e.condition) m_.w32(entry, place_image(*e.condition));
    m_.w32(entry + 4, place_results(e.results));
    m_.w32(entry + 0xc, std::uint32_t(e.order));
    const std::uint32_t n = alloc(0xc);
    m_.w32(n, entry);
    if (tail) m_.w32(tail + 8, n);
    else head = n;
    tail = n;
  }
  if (head) entry_lists_[head] = &list;
  return head;
}

namespace {
bool object_pointer_field(std::size_t k) { return (k >= 0x44 && k < 0x48) || (k >= 0xd8 && k < 0xe8); }
bool phaser_pointer_field(std::size_t k) { return k >= 0x10 && k < 0x1c; }
}  // namespace

std::uint32_t CombatHost::place_object(script::Object& o) {
  for (const Placed& p : objects_)
    if (p.o == &o) return p.at;
  const std::uint32_t at = alloc(0x108);
  Placed pl{&o, at, 0};
  for (std::size_t k = 0; k < 0x108 && k < o.m.size(); ++k)
    if (!object_pointer_field(k)) m_.w8(at + std::uint32_t(k), o.m[k]);
  for (int l = 0; l < 4; ++l) m_.w32(at + 0xd8 + 4 * std::uint32_t(l), place_entries(o.lists[std::size_t(l)]));
  if (o.phaser) {
    pl.phaser = alloc(0x28);
    for (std::size_t k = 0; k < 0x28; ++k)
      if (!phaser_pointer_field(k)) m_.w8(pl.phaser + std::uint32_t(k), (*o.phaser)[k]);
    for (int l = 0; l < 3; ++l) m_.w32(pl.phaser + 0x10 + 4 * std::uint32_t(l), place_entries(o.phaser_lists[std::size_t(l)]));
    m_.w32(at + 0x44, pl.phaser);
  }
  objects_.push_back(pl);
  return at;
}

void CombatHost::sync_objects(bool to_arena) {
  for (const Placed& p : objects_) {
    for (std::size_t k = 0; k < 0x108 && k < p.o->m.size(); ++k) {
      if (object_pointer_field(k)) continue;
      if (to_arena) m_.w8(p.at + std::uint32_t(k), p.o->m[k]);
      else p.o->m[k] = m_.r8(p.at + std::uint32_t(k));
    }
    if (p.phaser && p.o->phaser)
      for (std::size_t k = 0; k < 0x28; ++k) {
        if (phaser_pointer_field(k)) continue;
        if (to_arena) m_.w8(p.phaser + std::uint32_t(k), (*p.o->phaser)[k]);
        else (*p.o->phaser)[k] = m_.r8(p.phaser + std::uint32_t(k));
      }
  }
  if (std::uint8_t* g = services_.comm_globals()) {
    if (to_arena) m_.write(m_.g(0x21157c), g, 9);
    else m_.read(m_.g(0x21157c), g, 9);
  }
  const std::span<std::uint8_t> w = services_.world();
  const std::uint32_t at = m_.r32(m_.g(0x2115b8));
  if (!w.empty() && at != 0)
    for (std::size_t k = 0; k < 0xec && k < w.size(); ++k) {
      if (world_pointer_field(k)) continue;
      if (to_arena) m_.w8(at + std::uint32_t(k), w[k]);
      else w[k] = m_.r8(at + std::uint32_t(k));
    }
}

void CombatHost::finish() {
  sync_objects(false);
  objects_.clear();
  entry_lists_.clear();
  result_lists_.clear();
  images_.clear();
}

script::ConditionContext CombatHost::context(std::uint32_t event) {
  script::ConditionContext ctx;
  ctx.event = m_.r8(event);
  const std::uint32_t self = m_.r32(event + 4);
  for (const Placed& p : objects_)
    if (p.at == self) ctx.self = p.o;
  ctx.other = std::int32_t(m_.r32(event + 8));
  ctx.who = std::int32_t(m_.r32(event + 0xc));
  ctx.x = std::int32_t(m_.r32(event + 0x10));
  ctx.y = std::int32_t(m_.r32(event + 0x14));
  return ctx;
}

std::uint32_t CombatHost::scratch(std::uint32_t size) {
  // A few bytes the host's own routines pass by address (below the natives' scratch stack).
  if (!scratch_base_) {
    scratch_base_ = 0x2ff00000;
    m_.map(0x2fe00000, 0x200000);
  }
  scratch_top_ = (scratch_top_ + size + 15) & 0xffff;
  return scratch_base_ + scratch_top_;
}

void CombatHost::show_again() {
  if (shown_.empty()) shown_.assign(640 * 480, 0);
  services_.present_wait(shown_.data(), dac_);
  tick();
}

void CombatHost::tick() {
  if (!clock_started_) {
    clock_base_ = m_.r32(m_.g(0x159554));
    clock_started_ = true;
  }
  const std::uint64_t ms = services_.milliseconds();
  m_.w32(m_.g(0x159554), clock_base_ + std::uint32_t(ms * 728 / 10000) * 4);
}

std::string CombatHost::text(std::uint32_t p) {
  std::string s;
  for (; p != 0; ++p) {
    const char c = char(m_.r8(p));
    if (!c) break;
    s += c;
  }
  return s;
}

std::uint32_t CombatHost::call(std::uint32_t a, std::initializer_list<std::uint32_t> list) {
  const std::vector<std::uint32_t> args(list);
  auto arg = [&](std::size_t i) { return i < args.size() ? args[i] : 0u; };
  if (on_call) on_call(a, args);
  switch (a) {
    // --- memory
    case 0x276ec: case 0x279a8: case 0x279e0: case 0x9a789: return alloc(arg(0));
    case 0x27714: free(arg(0)); return 1;
    case 0x9a7bf: case 0x279d0: case 0x21655: free(arg(0)); return 0;
    case 0x279a4: case 0x9a767: case 0x9a778: return 0;
    case 0x16894: return 0;
    case 0x42d80: return (arg(0) & 0xffff0000u) | m_.r16(arg(0) + 4);
    // --- C library
    case 0x12e60: return 0xffffffff;
    case 0x1422c: throw std::runtime_error("the original stopped: " + text(arg(1)));
    case 0x9a6a0: throw std::runtime_error("the 3D library stopped");
    case 0x27eac: services_.mono(guest_format(m_, arg(0), args.data() + 1, args.size() - 1)); return 0;
    case 0x9a744: services_.mono(text(arg(0))); return 0;
    case 0xb0b03: case 0x9a5b8: case 0x9a5dd: case 0x9a607: {
      const std::string s = guest_format(m_, arg(1), args.data() + 2, args.size() - 2);
      m_.write(arg(0), s.c_str(), s.size() + 1);
      return std::uint32_t(s.size());
    }
    case 0xb1b79: m_.w32(m_.g(0x1687f4), arg(0)); return 0;
    // --- the 3D library's file (one at a time)
    case 0x9a7ed: {
      const std::string name = text(arg(0));
      auto bytes = services_.game_file(name);
      // Each billboard gets a name of its own, "aboard", "bboard", "cboard" ... (0x95298). The files are all
      // the same, and some German copies have only bboard's: the original then stops with an error.
      if (const auto k = name.rfind("board."); !bytes && k != name.npos && k > 0 && (k == 1 || name[k - 2] == '\\')) {
        std::string first = name;
        first[k - 1] = 'b';
        if (first != name) bytes = services_.game_file(first);
      }
      if (!bytes) return 0;
      file_ = std::move(*bytes);
      file_pos_ = 0;
      file_open_ = true;
      return 1;
    }
    case 0x9a9ce: {
      const std::size_t n = std::min<std::size_t>(arg(1), file_.size() - std::min(file_pos_, file_.size()));
      if (n) m_.write(arg(0), file_.data() + file_pos_, n);
      file_pos_ += n;
      return arg(1);
    }
    case 0x9a950: return file_pos_ < file_.size() ? file_[file_pos_++] : 0xffffffff;
    case 0x9aae3: {
      const std::int32_t off = std::int32_t(arg(0));
      if (arg(1) == 0) file_pos_ = std::size_t(off);
      else if (arg(1) == 1) file_pos_ = std::size_t(std::int64_t(file_pos_) + off);
      else file_pos_ = std::size_t(std::int64_t(file_.size()) + off);
      return 1;
    }
    case 0x9a8fb: file_.clear(); file_open_ = false; return 0;
    // --- resources
    case 0x2160c: {
      auto bytes = services_.game_file(text(arg(0)));
      if (!bytes) return 0;
      const std::uint32_t p = alloc(std::uint32_t(bytes->size()));
      m_.write(p, bytes->data(), bytes->size());
      if (arg(1)) m_.w32(arg(1), std::uint32_t(bytes->size()));
      return p;
    }
    case 0x21aa9: {
      const std::uint32_t rec = arg(0);
      if (arg(1) == 0) {
        m_.w16(rec + 4, 0);
        m_.w32(rec + 8, 0);
        m_.w32(rec + 0xc, 0);
      } else {
        const std::uint32_t p = call(0x2160c, {arg(1), 0});
        m_.w16(rec + 4, m_.r16(p));
        m_.w32(rec + 0xc, p + 2);
      }
      return rec;
    }
    case 0x21b24: free(m_.r32(arg(0) + 0xc) - 2); return arg(0);
    case 0x21b52: {
      const std::uint32_t t = m_.r32(arg(0) + 0xc);
      return t - 2 + m_.r32(t + 4 * std::uint32_t(std::int32_t(std::int16_t(arg(1)))));
    }
    // --- stdio (the options file)
    case 0xb0d1e: {  // fopen(name, mode): reading, or writing (kept until fclose writes it whole)
      if (text(arg(1)).find('w') != std::string::npos) {
        streams_.push_back({{}, 0, true, text(arg(0))});
        return std::uint32_t(streams_.size());
      }
      auto bytes = services_.save_file(text(arg(0)));
      if (!bytes) return 0;
      streams_.push_back({std::move(*bytes), 0});
      return std::uint32_t(streams_.size());
    }
    case 0xb1123: {  // fwrite(data, size, count, stream)
      if (arg(3) == 0 || arg(3) > streams_.size() || !streams_[arg(3) - 1].writing) return 0;
      Stream& s = streams_[arg(3) - 1];
      const std::uint32_t n = arg(1) * arg(2);
      for (std::uint32_t k = 0; k < n; ++k) s.bytes.push_back(m_.r8(arg(0) + k));
      return arg(2);
    }
    case 0xb0dcd: {
      if (arg(3) == 0 || arg(3) > streams_.size()) return 0;
      Stream& s = streams_[arg(3) - 1];
      const std::size_t want = std::size_t(arg(1)) * arg(2);
      const std::size_t n = std::min(want, s.bytes.size() - std::min(s.pos, s.bytes.size()));
      if (n) m_.write(arg(0), s.bytes.data() + s.pos, n);
      s.pos += n;
      return arg(1) ? std::uint32_t(n / arg(1)) : 0;
    }
    case 0xb0f7e: {  // fclose
      if (arg(0) != 0 && arg(0) <= streams_.size()) {
        Stream& s = streams_[arg(0) - 1];
        if (s.writing && !services_.write_save_file(s.name, s.bytes)) return 0xffffffff;
        s = Stream{};
      }
      return 0;
    }
    // --- screen library
    case 0x35064:
      for (std::uint32_t k = 0; k < 4; ++k) m_.w16(m_.g(0x159518) + 2 * k, std::uint16_t(m_.r32(arg(0) + 4 * k)));
      return 0;
    case 0x28149: case 0x30846: return 0;  // the monochrome debug screen
    case 0x2769f: {  // the back buffer to the screen
      if (GpuCapture* c = GpuCapture::active) {  // enhanced drawing: the frame's 3D for the graphics card
        CapturedFrame f;
        if (c->finish(m_, f)) services_.scene(std::move(f));
      }
      shown_.resize(640 * 480);
      m_.read(m_.r32(m_.g(0x10534c)), shown_.data(), shown_.size());
      services_.present(shown_.data(), dac_);
      tick();
      return 0;
    }
    case 0x33bda: {  // (palette, count, first): the DAC from palette + first × 3
      const std::uint32_t first = arg(2) & 0xffff, count = arg(1) & 0xffff;
      for (std::uint32_t k = first * 3; k < (first + count) * 3 && k < 768; ++k) dac_[k] = m_.r8(arg(0) + k);
      return 0;
    }
    case 0x148f8: return call(0x33bda, {m_.g(0x20f6e8), 0x100, 0});
    case 0x14874: {  // (colours, count, first, keep): into the palette buffer 0x20f6e8 unless keep, then shown
      const std::uint32_t src = arg(0), count = arg(1), first = arg(2);
      if ((arg(3) & 0xff) == 0) {
        for (std::uint32_t k = 0; k < count * 3; ++k) m_.w8(m_.g(0x20f6e8) + first * 3 + k, m_.r8(src + k));
        if (m_.r8(m_.g(0x1896c4)) != 0) {
          m_.w8(m_.g(0x1896c4), 0);
          return call(0x33bda, {m_.g(0x20f6e8), 0x100, 0});
        }
        return call(0x33bda, {m_.g(0x20f6e8), count, first});
      }
      m_.w8(m_.g(0x1896c4), 1);
      return call(0x33bda, {src, count, first});
    }
    case 0x14910:  // the palette's upper half (0x20f868) from its file, once
      if (m_.r32(m_.g(0x1896b0)) == 0) {
        const std::uint32_t d = call(0x2160c, {m_.g(0xf0c08), 0});
        if (d) for (std::uint32_t k = 0; k < 0x180; ++k) m_.w8(m_.g(0x20f868) + k, m_.r8(d + k));
        m_.w32(m_.g(0x1896b0), 1);
      }
      return 0;
    case 0x1499c: {  // (name, flags): a full-screen picture into the back buffer (palette by flags)
      const std::uint32_t name = arg(0), flags = arg(1);
      background = text(name);
      for (char& c : background) c = char(std::tolower(static_cast<unsigned char>(c)));
      if (flags & 0x20) m_.w32(m_.g(0x1896b0), 0);
      call(0x14910, {});
      const std::uint32_t size_at = scratch(4);
      const std::uint32_t data = call(0x2160c, {name, size_at});
      if ((flags & 0x40) == 0) call(0x14964, {0x80});
      const std::uint32_t hi = flags & 0xff;  // the original tests the low byte (in dh and ah)
      std::uint32_t skip = 0;
      if ((hi & 1) && !(hi & 0x80)) {
        skip = ((hi & 2) ? 0x80 : 0x100) * 3;
        if (flags & 0x20) m_.w8(m_.g(0x1896c4), 1);
        call(0x14874, {data, 0x80, 0, 0});
      } else if ((hi & 1) && (hi & 0x80)) {
        skip = (hi & 2) ? 0x180 : 0x300;
      }
      const std::uint32_t size = m_.r32(size_at);
      if (data && size > skip)
        for (std::uint32_t k = 0; k < size - skip; ++k) m_.w8(m_.r32(m_.g(0x10534c)) + k, m_.r8(data + skip + k));
      free(data);
      return 0;
    }
    case 0xc04b8: {  // the 3D library's colour tables for a palette, and the DAC in mode 0
      const std::uint32_t pal = arg(0), mode = m_.r32(m_.g(0x2114bc));
      if (mode > 3) return 0;
      for (std::uint32_t c = 0; c < 0x100; ++c) {
        const std::uint8_t r = m_.r8(pal + 3 * c), g = m_.r8(pal + 3 * c + 1), b = m_.r8(pal + 3 * c + 2);
        m_.w8(m_.g(0x24e284) + c, r);
        m_.w8(m_.g(0x23c484) + c, g);
        m_.w8(m_.g(0x23d884) + c, b);
        const std::uint32_t q = c >> 3;
        if (mode == 1 || mode == 2) {
          const std::int32_t rs = std::int8_t(r), gs = std::int8_t(g), bs = std::int8_t(b);
          const std::int32_t cube = mode == 1 ? (((rs >> 3) << 5 | (gs >> 3)) << 5) | (bs >> 3)
                                              : (((rs >> 3) << 6 | (gs >> 2)) << 5) | (bs >> 3);
          m_.w16(m_.g(0x23d984) + 2 * c, std::uint16_t(cube));
          m_.w16(m_.g(0x23c584) + 2 * c, std::uint16_t(q << (mode == 1 ? 10 : 11)));
        } else {
          m_.w16(m_.g(0x23c584) + 2 * c, std::uint16_t(q << 10));
        }
        m_.w16(m_.g(0x245b84) + 2 * c, std::uint16_t(q));
        m_.w16(m_.g(0x245d84) + 2 * c, std::uint16_t(q << 5));
      }
      if (mode == 0)
        for (std::uint32_t c = 0; c < 0x100; ++c) {
          dac_[3 * c] = std::uint8_t(m_.r8(m_.g(0x24e284) + c) >> 2);
          dac_[3 * c + 1] = std::uint8_t(m_.r8(m_.g(0x23c484) + c) >> 2);
          dac_[3 * c + 2] = std::uint8_t(m_.r8(m_.g(0x23d884) + c) >> 2);
        }
      return 0;
    }
    case 0x14964: {  // (colour): the back buffer filled, every row marked, shown
      m_.fill(m_.r32(m_.g(0x10534c)), std::uint8_t(arg(0)), 0x4b000);
      return call(0x2769f, {});
    }
    // --- input (the game's mouse record: +0 shown, +1 event, +2 double click, +3 first click,
    // +8 its time, +0xc / +0x10 position, +0x1c buttons, +0x20 / +0x24 left presses / releases,
    // +0x28 / +0x2c right)
    case 0x27a54: {
      const std::uint32_t r = arg(0);
      m_.w32(r + 0xc, 0x140);
      m_.w32(r + 0x10, 0xf0);
      m_.w32(r + 0x1c, 0);
      m_.w8(r + 1, 0);
      m_.w8(r + 2, 0);
      m_.w8(r, 1);
      m_.w8(r + 5, 1);
      for (std::uint32_t f = 0x20; f <= 0x2c; f += 4) m_.w32(r + f, 0);
      return 0;
    }
    case 0x27b5e: case 0x27af4: {
      const std::uint32_t r = arg(0);
      m_.w32(r + 0x1c, 0);
      m_.w8(r + 1, 0);
      m_.w8(r + 3, 0);
      m_.w32(r + 8, 0);
      for (std::uint32_t f = 0x20; f <= 0x2c; f += 4) m_.w32(r + f, 0);
      return 0;
    }
    case 0x27bff: {
      const std::uint32_t r = arg(0);
      const MouseState ms = services_.mouse();
      const std::uint32_t clock = m_.r32(m_.g(0x159554));
      // The mouse driver's callback (MouseEventHandler 0x348fd) keeps the position in 0x15838c/0x158390
      // and, when no fade runs (0x151358), in 0x158384/0x158388: the gauges (0x28a66 / 0x28aef) and the
      // power bars (0x72440) read it. This port has no callback, so the poll keeps it current.
      m_.w32(m_.g(0x15838c), std::uint32_t(ms.x));
      m_.w32(m_.g(0x158390), std::uint32_t(ms.y));
      if (m_.r32(m_.g(0x151358)) == 0) {
        m_.w32(m_.g(0x158384), std::uint32_t(ms.x));
        m_.w32(m_.g(0x158388), std::uint32_t(ms.y));
      }
      m_.w8(r + 1, 0);
      const std::uint32_t presses = ms.left_downs + ms.right_downs;
      m_.w32(r + 0x24, ms.left_ups);
      m_.w32(r + 0x20, ms.left_downs);
      m_.w32(r + 0x2c, ms.right_ups);
      m_.w32(r + 0x28, ms.right_downs);
      m_.w32(r + 0x1c, ms.buttons);
      if (presses == 0) {
        m_.w32(r + 0xc, std::uint32_t(ms.x));
        m_.w32(r + 0x10, std::uint32_t(ms.y));
      } else {
        m_.w32(r + 0xc, std::uint32_t(ms.down_x));
        m_.w32(r + 0x10, std::uint32_t(ms.down_y));
        if (m_.r32(r + 0x1c) == 0) m_.w32(r + 0x1c, 1);
      }
      m_.w8(r, 1);
      if (presses != 0 || m_.r32(r + 0x1c) != 0) {
        m_.w8(r + 1, 1);
        if (m_.r8(r + 3) != 0) {
          const std::uint32_t t = m_.r32(r + 8);
          const bool twice = t + 0x18 < clock && t + 0x5a > clock;
          m_.w8(r + 2, twice ? 1 : 0);
          m_.w8(r + 3, twice ? 0 : 1);
        } else {
          m_.w8(r + 3, 1);
        }
        m_.w32(r + 8, clock);
      }
      return 0;
    }
    case 0x28500: return services_.key();
    // --- sound (the engine's own mixer; not connected yet: silent)
    // --- the engineering room inside combat
    case 0x6abeb: case 0x6ad1a: return services_.engineering();
    case 0x6aa01:  // the room kept open from combat closed (0x210df4 bits 0 and 1), the panel shown again
      m_.w8(m_.g(0x210df4), std::uint8_t(m_.r8(m_.g(0x210df4)) & 0xfc));
      m_.w8(m_.r32(m_.g(0x1896a0)), 1);
      return 1;
    // --- sounds
    case 0x21f54: return arg(0) ? services_.sound_load(text(arg(0))) : 0;
    case 0x22708: return arg(1) ? services_.sound_start(text(arg(1)), (arg(2) & 0xff) != 0, arg(4) & 0xffff) : 0;
    case 0x22350: services_.sound_play(arg(0), arg(1) & 0xffff); return 0;
    case 0x22474: services_.sound_stop(arg(0)); return 0;
    case 0x225b8: return services_.sound_playing(arg(0)) ? 1 : 0;
    case 0x221b8: services_.sound_free(arg(0)); return 0;
    case 0x22828: if (arg(0)) services_.music(text(arg(0)), (arg(1) & 0xff) != 0, arg(3) & 0xffff); return 0;
    case 0x22ce4: if ((arg(0) & 0xff) == 0) services_.music_stop(); return 0;
    case 0x234a4: services_.sound_service(); return 0;
    case 0x226b0: case 0xc0a56: return 0;
    // --- natives the ported code still reaches by address
    case 0x7a2cc: case 0x93831: case 0xb9dc8: case 0xba96c: {
      if (!scratch_base_) scratch(4);
      const std::uint32_t esp = native_stack_;
      native_stack_ -= 0x1000;
      if (a == 0x7a2cc) set_power_level(m_, *this, esp, std::int32_t(arg(0)));
      else if (a == 0x93831) shield_effect(m_, *this, arg(0), 0);
      else if (a == 0xb9dc8) load_texture(m_, *this, esp, arg(0), arg(1), arg(2));
      else release_model(m_, *this, arg(0));
      native_stack_ += 0x1000;
      return 0;
    }
    // --- the script layer (objects in the arena, scripts on the engine)
    case 0xa908e: {
      const std::int32_t id = std::int32_t(arg(0));
      if (id < 0 || id > 0x610000 || id == 0x10) return 0;
      for (const Placed& p : objects_)
        if (std::int32_t(m_.r32(p.at)) == id) return p.at;
      script::Object* o = services_.object(id);
      return o ? place_object(*o) : 0;
    }
    case 0xa8ae4: {
      for (std::size_t i = 0; i < objects_.size(); ++i)
        if (objects_[i].at == arg(0)) {
          sync_objects(false);
          script::Object* o = objects_[i].o;
          objects_.erase(objects_.begin() + std::ptrdiff_t(i));
          services_.release(*o);
          break;
        }
      return 0;
    }
    case 0xa5939: case 0xa27a7: case 0xa26ec: {
      const script::ConditionContext ctx = context(arg(0));
      sync_objects(false);
      std::uint32_t r = 0;
      if (a == 0xa5939) {
        auto it = images_.find(arg(1));
        r = it == images_.end() ? 0x8000 : services_.evaluate(ctx, *it->second);
      } else if (a == 0xa27a7) {
        auto it = result_lists_.find(arg(1));
        if (it != result_lists_.end()) r = services_.run_results(ctx, *it->second);
      } else {
        auto it = entry_lists_.find(arg(1));
        if (it != entry_lists_.end()) r = services_.run_entries(ctx, *it->second);
      }
      sync_objects(true);
      return r;
    }
    case 0xa92ee: {
      script::Object* self = nullptr;
      for (const Placed& p : objects_)
        if (p.at == arg(0)) self = p.o;
      sync_objects(false);
      const std::uint32_t r = services_.execute(self, std::uint8_t(arg(1)), std::int32_t(arg(2)), std::int32_t(arg(3)),
                                                std::int32_t(arg(4)), std::int32_t(arg(5)));
      sync_objects(true);
      return r;
    }
    // --- the bridge's viewer conversation, films, fades
    case 0x63278: {  // (with the one in the comm globals, object): talk on the viewer
      call(0x237a0, {0x7fff});
      std::uint8_t palette[0x300];
      m_.read(m_.g(0x20f6e8), palette, sizeof palette);
      if (arg(0) != 0) {  // 0x635fb
        const std::int32_t conv = std::int16_t(m_.r16(m_.g(0x211580))), sit = std::int16_t(m_.r16(m_.g(0x211582)));
        const std::string talk = "@95," + std::to_string(conv) + "," + std::to_string(sit);
        m_.w16(m_.g(0x211580), 0xffff);
        m_.w8(m_.g(0x211584), 0xff);
        sync_objects(false);
        services_.talk(std::int32_t(m_.r32(m_.g(0x21157c))), talk);
        sync_objects(true);
      } else {
        if (on_missing) on_missing(0x6372c, args);  // the other conversation (not reached from combat)
      }
      call(0x23940, {2, 3});
      m_.write(m_.g(0x20f6e8), palette, sizeof palette);
      if ((std::int32_t(m_.r32(m_.g(0x21157e))) >> 16) != -1) {
        const std::uint8_t request = m_.r8(m_.g(0x211584));
        if (request == 9) return 1;
        if (request == 10 || request == 0x10) {
          m_.w32(m_.g(0x167f8c), std::uint32_t(std::int32_t(m_.r32(m_.g(0x21157e))) >> 16));
          m_.w16(m_.g(0x211580), 0xffff);
          return 7;
        }
      }
      return 0;
    }
    case 0x19dc1: {  // (id, out): the film of that id from movie.map (else the first)
      if (!films_read_) {
        films_read_ = true;
        if (auto f = services_.game_file("movie.map"))
          if (auto list = parse_movie_map(*f, false))
            for (const MovieEntry& e : *list) films_.emplace_back(e.id, e.file);
      }
      std::string name = films_.empty() ? std::string() : films_[0].second;
      for (const auto& [id, file] : films_)
        if (id == std::int32_t(arg(0))) {
          name = file;
          break;
        }
      m_.write(arg(1), name.c_str(), name.size() + 1);
      return arg(1);
    }
    case 0x1a1c6: services_.film(text(arg(0))); return 0;
    case 0x1bdea: {  // (pictures): the pictures of the list (count 0x18a640, table 0x18a644) unloaded
      for (std::int32_t k = 0; k < std::int32_t(m_.r32(m_.g(0x18a640))); ++k) {
        const std::uint32_t p = m_.r32(m_.g(0x18a644) + 4 * std::uint32_t(k));
        if (m_.r32(p + 0x34) == 0) continue;
        call(0x279d0, {m_.r32(p + 0x34)});
        m_.w32(p + 0x34, 0);
        m_.w8(p + 0x14, std::uint8_t(m_.r8(p + 0x14) | 0x14));
      }
      return 0;
    }
    case 0x237a0:  // (volume): the music's master volume
      if (m_.r8(m_.g(0x189558)) != 0) {
        services_.mono(guest_format(m_, m_.g(0xf1957), args.data(), 1));
        services_.music_volume(arg(0) & 0xffff);
      }
      return 0;
    case 0x23940: {  // (mode, which): fades over 17 steps every 2 clock units, 1 in, else out; bit 0 the music, bit 1 the screen
      const std::uint32_t mode = arg(0), which = arg(1) & 0xff;
      if (which & 1) {
        m_.w32(m_.g(0x20f3dc), mode);
        m_.w32(m_.g(0x20f3e0), mode == 1 ? 0 : 0x11);
      }
      if (which & 2) {
        m_.w32(m_.g(0x15135c), mode);
        m_.w32(m_.g(0x20f3e4), mode == 1 ? 0 : 0x11);
      }
      std::uint32_t at = m_.r32(m_.g(0x159554));
      while (m_.r32(m_.g(0x15135c)) != 0 || m_.r32(m_.g(0x20f3dc)) != 0) {
        if (m_.r32(m_.g(0x15135c)) != 0 && m_.r32(m_.g(0x151358)) == 0) {  // 0x2388c: the screen's step
          std::int32_t level = std::int32_t(m_.r32(m_.g(0x20f3e4)));
          bool step = true;
          if (m_.r32(m_.g(0x15135c)) == 1) {
            level += 1;
            m_.w32(m_.g(0x20f3e4), std::uint32_t(level));
            if (level > 0x11) { m_.w32(m_.g(0x15135c), 0); step = false; }
          } else {
            level -= 1;
            m_.w32(m_.g(0x20f3e4), std::uint32_t(level));
            if (level < 0) { m_.w32(m_.g(0x15135c), 0); step = false; }
          }
          if (step) {
            for (std::uint32_t k = 0; k < 0x300; ++k)
              m_.w8(m_.g(0x20f3e8) + k, std::uint8_t(std::int32_t(m_.r8(m_.g(0x20f6e8) + k)) * level / 0x11));
            call(0x14874, {m_.g(0x20f3e8), 0x100, 0, 1});
          }
        }
        if (m_.r32(m_.g(0x20f3dc)) != 0) {  // 0x237d8: the music's step
          std::int32_t level = std::int32_t(m_.r32(m_.g(0x20f3e0)));
          if (m_.r8(m_.g(0x189558)) == 0) {
            m_.w32(m_.g(0x20f3dc), 0);
          } else {
            bool done = false;
            if (m_.r32(m_.g(0x20f3dc)) == 1) {
              if (++level > 0x11) done = true;
            } else if (--level < 0) {
              done = true;
            }
            if (done) {
              m_.w32(m_.g(0x20f3dc), 0);
            } else {
              const std::int32_t a = std::int32_t(m_.r32(m_.g(0x102ac4))), b = std::int32_t(m_.r32(m_.g(0x102ac0)));
              services_.music_volume(std::uint32_t(std::int16_t((a < b ? a : b) * level / 0x11)));
            }
          }
          m_.w32(m_.g(0x20f3e0), std::uint32_t(level));
        }
        if (m_.r32(m_.g(0x15135c)) == 0 && m_.r32(m_.g(0x20f3dc)) == 0) break;
        while (std::int32_t(at + 2) > std::int32_t(m_.r32(m_.g(0x159554)))) show_again();  // the clock goes on
        at += 2;
      }
      return 0;
    }
    case 0x9a660:  // waits for a key and returns it
      for (;;) {
        if (const std::uint32_t k = services_.key()) return k >> 16;
        show_again();
      }
    case 0x5b1f0: return 0;
    case 0x8e8c1: case 0x8ef28: {  // (ship): leaving the battle at warp
      if (!scratch_base_) scratch(4);
      const std::uint32_t esp = native_stack_;
      native_stack_ -= 0x2000;
      if (a == 0x8e8c1) warp_out(m_, *this, arg(0), esp);
      else autowarp_out(m_, *this, arg(0), esp);
      native_stack_ += 0x2000;
      return 0;
    }
    case 0x4f7ec: set_autowarp_place(m_, std::int32_t(arg(0))); return 0;
    case 0x330a9: m_.w8(m_.g(0x1041b0), std::uint8_t(arg(0))); return 0;  // the sprites' clear colour
    case 0x330b6: {  // (x, y, w, h, out, page): a rectangle of the back buffer copied out
      const std::int32_t x = std::int16_t(arg(0)), y = std::int16_t(arg(1)), w = std::int16_t(arg(2)), h = std::int16_t(arg(3));
      std::uint32_t out = arg(4);
      const std::uint32_t page = arg(5) * m_.r32(m_.g(0x105348));
      for (std::int32_t r = 0; r < h; ++r) {
        const std::uint32_t src = m_.r32(m_.g(0x150350) + 4 * std::uint32_t(y + r)) + page + std::uint32_t(x);
        for (std::int32_t c = 0; c < w; ++c) m_.w8(out++, m_.r8(src + std::uint32_t(c)));
      }
      return 0;
    }
    case 0x32b99: {  // (x, y, picture): words width, height, then the bytes, put as they are
      const std::int32_t x = std::int16_t(arg(0)), y = std::int16_t(arg(1));
      std::uint32_t src = arg(2);
      const std::uint32_t w = m_.r16(src), h = m_.r16(src + 2);
      src += 4;
      for (std::uint32_t r = 0; r < h; ++r) {
        const std::uint32_t dst = m_.r32(m_.g(0x150350) + 4 * (std::uint32_t(y) + r)) + std::uint32_t(x);
        for (std::uint32_t c = 0; c < w; ++c) m_.w8(dst + c, m_.r8(src++));
      }
      return 0;
    }
    case 0x978e4: {  // Esc in combat (with the tactics running, 0x210d95): the quit box, EXIT.MRG
      if (m_.r8(m_.g(0x210d95)) == 0) return 0;
      std::uint32_t done = 0, yes = 0;
      call(0x330a9, {0});
      // 0x97cc2: EXIT.MRG and its pictures (0x2113d8, table 0x2113dc)
      if (const std::uint32_t old = m_.r32(m_.g(0x2113d8))) call(0x279d0, {call(0x21b24, {old, 0})});
      m_.w32(m_.g(0x2113d8), 0);
      std::uint32_t mrg = call(0x279a8, {0x10, m_.g(0xfd407), 0xf6});
      if (mrg) mrg = call(0x21aa9, {mrg, m_.g(0xfd419)});
      m_.w32(m_.g(0x2113d8), mrg);
      const std::uint32_t count = std::uint32_t(std::int32_t(std::int16_t(call(0x42d80, {mrg}))));
      m_.w32(m_.g(0x2113dc), call(0x276ec, {count * 4, m_.g(0xfd434), m_.g(0xfd422), 0xfa}));
      for (std::uint32_t k = 0; k < count; ++k)
        m_.w32(m_.r32(m_.g(0x2113dc)) + 4 * k, call(0x21b52, {mrg, std::uint32_t(std::int32_t(std::int16_t(k)))}));
      const std::uint32_t pics = m_.r32(m_.g(0x2113dc));
      // the screen under the box kept
      const std::uint32_t under = call(0x276ec, {0x1d884, m_.g(0xfd3d6), m_.g(0xfd3c4), 0x66});
      call(0x330b6, {0x6e, 0x38, 0x1a4, 0x120, under + 4, 0});
      m_.w16(under, 0x1a4);
      m_.w16(under + 2, 0x120);
      call(0x14a94, {0x71, 0x3b, 0x20f, 0x155, 0});
      call(0x329bc, {0x140, 0xc8, m_.r32(pics)});
      call(0x345ba, {0x6e, 0x38, 0x212, 0x158});
      call(0x329bc, {0xce, 0x137, m_.r32(pics + 4)});
      call(0x345ba, {0x6a, 0x123, 0x133, 0x14b});
      call(0x329bc, {0x1b3, 0x137, m_.r32(pics + 0xc)});
      call(0x345ba, {0x178, 0x123, 0x1ee, 0x14b});
      auto show_box = [&] {
        shown_.resize(640 * 480);
        m_.read(m_.r32(m_.g(0x10534c)), shown_.data(), shown_.size());
        services_.present_box(shown_.data(), dac_, 0x6e, 0x38, 0x211, 0x157);
        tick();
      };
      show_box();
      while (m_.r32(call(0x28429, {})) != 0) {}  // the key let go
      const std::uint32_t mouse = scratch(0x30);
      call(0x27af4, {mouse});
      do {
        call(0x27bff, {mouse});
        if (m_.r32(call(0x28429, {})) == 0x1b) done = 1;
        if (m_.r8(mouse + 1) != 0) {
          const std::int32_t x = std::int32_t(m_.r32(mouse + 0xc)), y = std::int32_t(m_.r32(mouse + 0x10));
          auto lit = [&](std::uint32_t picture, std::uint32_t px, std::uint32_t x0, std::uint32_t x1) {
            call(0x329bc, {px, 0x137, m_.r32(pics + picture)});
            call(0x345ba, {x0, 0x123, x1, 0x14b});
            show_box();
          };
          if (x < 0x6e || x > 0x212 || y < 0x38 || y > 0x158) {  // outside the box: no
            lit(0x10, 0x1b3, 0x178, 0x1ee);
            done = 1;
            yes = 0;
          }
          if (x >= 0x6a && x <= 0x133 && y >= 0x123 && y <= 0x14b) {  // YES
            lit(8, 0xce, 0x6a, 0x133);
            done = 1;
            yes = 1;
          }
          if (x >= 0x178 && x <= 0x1ee && y >= 0x123 && y <= 0x14b) {  // NO
            lit(0x10, 0x1b3, 0x178, 0x1ee);
            done = 1;
            yes = 0;
          }
          const std::uint32_t until = m_.r32(m_.g(0x159554)) + 0x91;
          while (std::int32_t(m_.r32(m_.g(0x159554))) < std::int32_t(until)) show_box();
        }
        call(0x756a4, {});
        if (!done) show_box();
      } while (!done);
      // The key that closed the box is still in the record 0x20fb7c, where flight_keys would find it as its
      // next key and open the box again: read on until the record is empty.
      while (m_.r32(call(0x28429, {})) != 0) {}
      call(0x32b99, {0x6e, 0x38, under});
      call(0x345ba, {0x6e, 0x38, 0x212, 0x158});
      call(0x27714, {under, m_.g(0xfd3e0), 0xc9});
      if (const std::uint32_t old = m_.r32(m_.g(0x2113d8))) call(0x279d0, {call(0x21b24, {old, 0})});
      m_.w32(m_.g(0x2113d8), 0);
      call(0x330a9, {0xd});
      if (yes) {
        m_.w8(m_.g(0x20fc54), 1);
        services_.quit();  // 0x1422c(0, "Program terminated.")
      }
      return yes;
    }
    // --- the sprite windows
    case 0x23ce6: {  // (record, file name, flag): an actor for that sprite file
      if (!scene_) scene_ = std::make_unique<Scene>(services_);
      const int file = scene_->bank.load(text(arg(1)));
      if (file < 0) return arg(0);
      scene_->made.emplace_back(arg(0), away::make_actor(scene_->bank, file, std::int32_t(m_.r32(m_.g(0x159554)))));
      return arg(0);
    }
    case 0x2421e:  // (record, x, y): the window's anchor
      if (scene_)
        if (away::Actor* a = scene_->find(arg(0))) away::move_to(*a, std::int32_t(arg(1)), std::int32_t(arg(2)));
      return 0;
    case 0x97e30: {  // F1: the options screen; the clock it puts back holds the battle still
      if (services_.options_menu_offered()) {  // enhanced drawing: OpenAFU's menu
        if (!scratch_base_) scratch(4);
        const std::uint32_t esp = native_stack_;
        native_stack_ -= 0x2000;
        options_menu(m_, *this, esp, [this](const CombatOptionsInfo& info, CombatSettings& s) {
          return services_.options_menu(info, s);
        });
        native_stack_ += 0x2000;
      } else {
        run_native(a, args);
      }
      clock_base_ = m_.r32(m_.g(0x159554)) - std::uint32_t(std::uint64_t(services_.milliseconds()) * 728 / 10000) * 4;
      return 0;
    }
    case 0x124b8:  // (record, depth)
      if (scene_)
        if (away::Actor* a = scene_->find(arg(0))) a->depth = std::int32_t(arg(1));
      return 0;
    case 0x20d30: {  // (record): onto the window list
      if (!scene_) return 0;
      for (auto it = scene_->made.begin(); it != scene_->made.end(); ++it)
        if (it->first == arg(0)) {
          if (!scene_->have_background) {  // what the windows are drawn over
            scene_->room.background.resize(640 * 480);
            m_.read(m_.r32(m_.g(0x10534c)), scene_->room.background.data(), 640 * 480);
            scene_->have_background = true;
          }
          scene_->room.actors.push_back(std::move(it->second));
          scene_->listed.push_back(arg(0));
          scene_->made.erase(it);
          break;
        }
      return 0;
    }
    case 0x1be4d: {  // (list, flag): the windows updated and drawn into the back buffer
      if (!scene_ || scene_->listed.empty()) return 0;
      scene_->room.clock = std::int32_t(m_.r32(m_.g(0x159554)));
      away::update(scene_->room, scene_->bank);
      away::draw(scene_->room, scene_->bank, scene_->canvas);
      m_.write(m_.r32(m_.g(0x10534c)), scene_->canvas.pixels.data(), 640 * 480);
      call(0x345ba, {0, 0, 0x27f, 0x1df});
      return 0;
    }
    case 0x24090:  // (record): hidden
      if (scene_)
        if (away::Actor* a = scene_->find(arg(0))) away::hide(*a);
      return 0;
    case 0x240f2: {  // (record, flag): off the list; the record is returned to be freed
      if (!scene_) return arg(0);
      for (std::size_t k = 0; k < scene_->listed.size(); ++k)
        if (scene_->listed[k] == arg(0)) {
          scene_->listed.erase(scene_->listed.begin() + std::ptrdiff_t(k));
          scene_->room.actors.erase(scene_->room.actors.begin() + std::ptrdiff_t(k));
          break;
        }
      std::erase_if(scene_->made, [&](const auto& e) { return e.first == arg(0); });
      if (scene_->listed.empty()) scene_->have_background = false;
      return arg(0);
    }
    default: return run_native(a, args);
  }
}

std::uint32_t CombatHost::run_native(std::uint32_t a, const std::vector<std::uint32_t>& args) {
  if (!scratch_base_) scratch(4);
  const std::uint32_t esp = native_stack_;
  if (space_button(m_, *this, a, args.empty() ? 0 : args[0], esp)) return 0;
  native_stack_ -= 0x2000;
  const auto r = space_native(a, m_, *this, args, esp);
  native_stack_ += 0x2000;
  if (r) return std::uint32_t(*r);
  if (on_missing) on_missing(a, args);
  return 0;
}

}  // namespace afu::space
