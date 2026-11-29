// SPDX-License-Identifier: GPL-3.0-or-later
// LE format reference: "LX - Linear eXecutable Module Format Description" (IBM, 1992); the
// LE variant used by DOS/4G has the same header and fixup layout for what is used here.
#include "afu/dos/le_loader.h"

#include <cstring>
#include <stdexcept>

namespace afu::dos {

namespace {

uint32_t u32(const std::vector<uint8_t>& d, size_t o) {
  if (o + 4 > d.size()) throw std::runtime_error("STTNG.OVL: truncated");
  uint32_t v;
  std::memcpy(&v, &d[o], 4);
  return v;
}
uint16_t u16(const std::vector<uint8_t>& d, size_t o) {
  if (o + 2 > d.size()) throw std::runtime_error("STTNG.OVL: truncated");
  return uint16_t(d[o] | d[o + 1] << 8);
}

// A bound DOS/4G program is "MZ stub (DOS/4G) + MZ stub (of the LE program) + LE".
// The LE header's data page offset counts from the second MZ header, whose word at
// 0x3C points to the LE header. Find that header.
size_t find_le(const std::vector<uint8_t>& d, size_t& mz) {
  for (size_t le = 0; le + 4 <= d.size(); le += 2) {
    if (d[le] != 'L' || d[le + 1] != 'E' || d[le + 2] != 0 || d[le + 3] != 0) continue;
    for (size_t m = 0; m < le; m += 2) {
      if (d[m] == 'M' && d[m + 1] == 'Z' && m + 0x40 <= d.size() && m + u32(d, m + 0x3c) == le) {
        mz = m;
        return le;
      }
    }
  }
  throw std::runtime_error("STTNG.OVL: no LE header found");
}

}  // namespace

LoadedProgram load_le(const std::vector<uint8_t>& d, machine::Memory& mem, uint32_t shift) {
  size_t mz = 0;
  const size_t le = find_le(d, mz);
  const uint32_t page_size = u32(d, le + 0x28);
  const uint32_t pages = u32(d, le + 0x14);
  const uint32_t last_page_bytes = u32(d, le + 0x2c);
  const uint32_t object_table = u32(d, le + 0x40);
  const uint32_t object_count = u32(d, le + 0x44);
  const uint32_t fixup_pages = u32(d, le + 0x68);
  const uint32_t fixup_records = u32(d, le + 0x6c);
  const size_t data_pages = mz + u32(d, le + 0x80);

  LoadedProgram prog;
  prog.shift = shift;
  struct Obj { uint32_t size, base, flags, first_page, page_count; };
  std::vector<Obj> objs;
  for (uint32_t k = 0; k < object_count; ++k) {
    size_t o = le + object_table + 24 * k;
    Obj ob{u32(d, o), u32(d, o + 4) + shift, u32(d, o + 8), u32(d, o + 12), u32(d, o + 16)};
    objs.push_back(ob);
    prog.objects.push_back({ob.base, ob.size, (ob.flags & 4) != 0});
    mem.map(ob.base, ob.size);
    for (uint32_t j = 0; j < ob.page_count; ++j) {
      uint32_t p = ob.first_page + j;  // 1-based page number
      size_t from = data_pages + size_t(p - 1) * page_size;
      uint32_t n = p == pages ? last_page_bytes : page_size;
      if (from + n > d.size()) throw std::runtime_error("STTNG.OVL: page outside the file");
      mem.write(ob.base + j * page_size, &d[from], n);
    }
  }

  // Fixups: for each page, a list of records "source type, flags, offset in page, target".
  for (const Obj& ob : objs) {
    for (uint32_t j = 0; j < ob.page_count; ++j) {
      uint32_t p = ob.first_page + j;
      size_t o = le + fixup_records + u32(d, le + fixup_pages + 4 * (p - 1));
      size_t end = le + fixup_records + u32(d, le + fixup_pages + 4 * p);
      while (o < end) {
        uint8_t src = d[o], flags = d[o + 1];
        o += 2;
        if (src & 0x20) throw std::runtime_error("STTNG.OVL: fixup source lists are not supported");
        if (flags & 3) throw std::runtime_error("STTNG.OVL: only internal fixups are supported");
        int16_t src_off = int16_t(u16(d, o));
        o += 2;
        uint32_t target_obj;
        if (flags & 0x40) { target_obj = u16(d, o); o += 2; } else { target_obj = d[o]; o += 1; }
        if (target_obj == 0 || target_obj > objs.size()) throw std::runtime_error("STTNG.OVL: bad fixup target");
        const int type = src & 0x0f;
        if (type == 2) { ++prog.fixups; continue; }  // 16-bit selector: nothing to patch in the flat model
        uint32_t target_off;
        if (flags & 0x10) { target_off = u32(d, o); o += 4; } else { target_off = u16(d, o); o += 2; }
        const uint32_t value = objs[target_obj - 1].base + target_off;
        const int64_t pos = int64_t(j) * page_size + src_off;  // may be negative: crosses into the previous page
        const uint32_t at = uint32_t(int64_t(ob.base) + pos);
        if (pos < 0 || uint64_t(pos) >= ob.size) continue;
        switch (type) {
          case 7: mem.write32(at, value); break;                    // 32-bit offset
          case 8: mem.write32(at, value - (at + 4)); break;         // 32-bit self-relative
          case 5: mem.write16(at, uint16_t(value)); break;          // 16-bit offset
          case 6:                                                   // 16:32 pointer
            mem.write32(at, value);
            mem.write16(at + 4, (objs[target_obj - 1].flags & 4) ? 0x08 : 0x10);
            break;
          default: throw std::runtime_error("STTNG.OVL: unsupported fixup type " + std::to_string(type));
        }
        ++prog.fixups;
      }
    }
  }

  const uint32_t eip_obj = u32(d, le + 0x18), eip = u32(d, le + 0x1c);
  const uint32_t esp_obj = u32(d, le + 0x20), esp = u32(d, le + 0x24);
  if (eip_obj == 0 || eip_obj > objs.size() || esp_obj == 0 || esp_obj > objs.size())
    throw std::runtime_error("STTNG.OVL: bad entry point");
  prog.entry = objs[eip_obj - 1].base + eip;
  prog.stack_top = objs[esp_obj - 1].base + esp;
  return prog;
}

}  // namespace afu::dos
