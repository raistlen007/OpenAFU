#include "afu/records.h"

#include "afu/conversation.h"

#include <cstdio>
#include <utility>

#include <cstring>

namespace afu {
namespace {

struct Op {
  enum Kind : std::uint8_t { Const, Copy, Sext16, Sext8, Byte255IsMinus1, CString, U16OneIsFFFF, U16ZeroIsFFFF, CommandKind, TrimName };
  Kind kind;
  std::uint16_t file, mem, len;  // Const: file = value
};
struct Layout {
  std::uint16_t type, body_size, image_size;
  const Op* ops;
  std::size_t count;
};
#include "records_table.inc"

void put_i32(RecordImage& m, std::size_t at, std::int32_t v) {
  for (int i = 0; i < 4; ++i) m[at + i] = static_cast<std::uint8_t>(static_cast<std::uint32_t>(v) >> (8 * i));
}
std::int16_t get_i16(std::span<const std::uint8_t> b, std::size_t at) {
  return static_cast<std::int16_t>(b[at] | b[at + 1] << 8);
}

struct Reader {
  std::span<const std::uint8_t> d;
  std::size_t p = 0;
  bool ok = true;
  std::uint16_t peek16() { if (p + 2 > d.size()) { ok = false; return 0; } return static_cast<std::uint16_t>(d[p] | d[p + 1] << 8); }
  std::uint16_t u16() { auto v = peek16(); p += 2; return v; }
  // length-prefixed body; returns its span and records it in the flat list
  std::span<const std::uint8_t> body(std::uint16_t type, ObjectFile& out) {
    std::int16_t len = static_cast<std::int16_t>(u16());
    if (!ok || len < 0 || p + static_cast<std::size_t>(len) > d.size()) { ok = false; return {}; }
    auto s = d.subspan(p, static_cast<std::size_t>(len));
    out.flat.push_back({type, static_cast<std::uint32_t>(p), static_cast<std::uint32_t>(len)});
    p += static_cast<std::size_t>(len);
    return s;
  }
};

bool is_repeating(std::uint16_t t) { return t == 0x1107 || t == 0x1108 || t == 0x1109 || t == 0x1114 || t == 0x1116; }

bool read_record(Reader& r, ObjectFile& out, ResultBlock& block, int depth);

// The dispatcher's body; see read_record.
bool read_record_unsorted(Reader& r, ObjectFile& out, ResultBlock& block, int depth) {
  if (depth > 8) return false;
  std::uint16_t type = r.u16();
  if (!r.ok) return false;
  auto add = [&](std::span<const std::uint8_t> body) -> Result* {
    auto img = decode_record(type, body);
    if (!img) return nullptr;
    block.results.push_back({type, std::move(*img), {}, {}});
    return &block.results.back();
  };
  if (type == 0x1106) {
    auto img = decode_record(type, r.body(type, out));
    if (!r.ok || !img) return false;
    block.condition = std::move(*img);
    return true;
  }
  if (is_repeating(type)) {
    for (;;) {
      auto b = r.body(type, out);
      if (!r.ok || !add(b)) return false;
      std::uint16_t next = r.u16();  // the original only checks for the terminator here
      if (!r.ok) return false;
      if (next == 0x1125) return true;
    }
  }
  switch (type) {
    case 0x1110: case 0x1111: case 0x1113: case 0x1115: case 0x1117: {
      auto b = r.body(type, out);
      return r.ok && add(b);
    }
    case 0x1118: {
      auto b = r.body(type, out);
      if (!r.ok || !add(b)) return false;
      std::size_t idx = block.results.size() - 1;
      while (r.peek16() != 0x1125) {
        if (!r.ok) return false;
        std::uint16_t tag = r.u16();
        if (tag != 0x1126 && tag != 0x1127) return false;  // "Unknown choice type"
        ResultBlock sub;
        if (!read_record(r, out, sub, depth + 1)) return false;
        if (sub.condition) return false;                    // "Wasn't expecting a condition."
        (tag == 0x1126 ? block.results[idx].choice_a : block.results[idx].choice_b) = std::move(sub.results);
      }
      r.u16();
      return r.ok;
    }
    case 0x1119: case 0x1120: case 0x1121: case 0x1122:
      // Present in the original dispatcher but unused by the shipped data; bodies carry nothing we need yet.
      r.body(type, out);
      if (r.ok && type != 0x1120) block.results.push_back({type, {}, {}, {}});
      return r.ok;
    default:
      return false;  // "Bad record"
  }
}

// Mirrors the original dispatcher at 0x9e2d1: reads one record (or one run of a repeating type) into `block`, then, as
// the original does after every record, sorts the block's results by the signed byte at +0x0a of their structures
// (0x2b8eb with the comparison at 0x9e294). The sort is an exchange sort, reproduced exactly because it is not stable.
bool read_record(Reader& r, ObjectFile& out, ResultBlock& block, int depth) {
  if (!read_record_unsorted(r, out, block, depth)) return false;
  auto key = [](const Result& x) { return x.image.size() > 0x0a ? static_cast<std::int8_t>(x.image[0x0a]) : std::int8_t{0}; };
  auto& v = block.results;
  for (std::size_t i = 0; i < v.size(); ++i)
    for (std::size_t j = i + 1; j < v.size(); ++j)
      if (key(v[i]) > key(v[j])) std::swap(v[i], v[j]);
  return true;
}

// Mirrors the original list reader at 0x9e983: a count byte, then that many entries, each "begin" record (its own body
// ignored), results up to the end-of-entry record. A negative count would make the original loop for ever.
bool read_result_list(Reader& r, ObjectFile& out, std::vector<ResultBlock>& list) {
  if (r.p >= r.d.size()) return false;
  const int count = static_cast<std::int8_t>(r.d[r.p++]);
  if (count < 0) return false;
  for (int i = 0; i < count; ++i) {
    if (r.u16() != 0x1124 || !r.ok) return false;  // "bad result record"
    r.body(0x1124, out);
    ResultBlock block;
    while (r.peek16() != 0x1123) {
      if (!r.ok || !read_record(r, out, block, 0)) return false;
    }
    r.u16();
    list.push_back(std::move(block));
  }
  return r.ok;
}

}  // namespace

std::optional<RecordImage> decode_record(std::uint16_t type, std::span<const std::uint8_t> b) {
  const Layout* lay = nullptr;
  for (const Layout& l : kLayouts) if (l.type == type) lay = &l;
  if (!lay || b.size() != lay->body_size) return std::nullopt;
  RecordImage m(lay->image_size, 0);
  for (std::size_t i = 0; i < lay->count; ++i) {
    const Op& op = lay->ops[i];
    switch (op.kind) {
      case Op::Const: m[op.mem] = static_cast<std::uint8_t>(op.file); break;
      case Op::Copy: std::memcpy(&m[op.mem], &b[op.file], op.len); break;
      case Op::Sext16: put_i32(m, op.mem, get_i16(b, op.file)); break;
      case Op::Sext8: put_i32(m, op.mem, static_cast<std::int8_t>(b[op.file])); break;
      case Op::Byte255IsMinus1: put_i32(m, op.mem, b[op.file] == 0xFF ? -1 : b[op.file]); break;
      case Op::CString:  // strcpy
        for (std::size_t j = 0;; ++j) {
          if (op.file + j >= b.size() || op.mem + j >= m.size()) return std::nullopt;
          m[op.mem + j] = b[op.file + j];
          if (!b[op.file + j]) break;
        }
        break;
      case Op::U16OneIsFFFF:
      case Op::U16ZeroIsFFFF: {
        std::int16_t v = get_i16(b, op.file);
        bool none = op.kind == Op::U16OneIsFFFF ? v == 1 : v == 0;
        m[op.mem] = none ? 0xFF : b[op.file];
        m[op.mem + 1] = none ? 0xFF : b[op.file + 1];
        break;
      }
      case Op::CommandKind: {  // file command codes 2..6 -> internal 2,1,4,5,0; anything else is fatal in the original
        static constexpr int map[] = {2, 1, 4, 5, 0};
        if (b[op.file] < 2 || b[op.file] > 6) return std::nullopt;
        m[op.mem] = static_cast<std::uint8_t>(map[b[op.file] - 2]);
        break;
      }
      case Op::TrimName:  // object header: cut a trailing " - x -" style suffix off the name at +0x5c
        if (m[0xbe] == '-') {
          std::size_t p = 0xbd;
          while (p > 0x5c && m[p] != '-') --p;
          --p;
          while (p > 0x5c && m[p] != '-') --p;
          --p;
          while (m[p] == ' ' && p > 0x5c) --p;
          m[p] = 0;
        }
        break;
    }
  }
  return m;
}

std::optional<ObjectFile> parse_object_file(std::span<const std::uint8_t> file) {
  Reader r{file};
  ObjectFile out;
  if (r.u16() != 0x1100 || !r.ok) return std::nullopt;  // "Bad header"
  auto hdr = decode_record(0x1100, r.body(0x1100, out));
  if (!r.ok || !hdr) return std::nullopt;
  out.header = std::move(*hdr);
  while (r.p < file.size()) {
    std::uint16_t type = r.u16();
    if (!r.ok) return std::nullopt;
    if (type == 0x1101) {
      for (;;) {
        auto b = r.body(0x1101, out);
        if (!r.ok || b.size() != 0xa5) return std::nullopt;
        Description d;
        d.image.assign(0xb4, 0);
        std::memcpy(d.image.data(), b.data(), 0xa5);
        std::memset(&d.image[0xa8], 0xFF, 10);
        if (r.peek16() == 0x1140) {
          r.u16();
          auto v = r.body(0x1140, out);
          if (!r.ok || v.size() < 10) return std::nullopt;
          std::memcpy(&d.image[0xa8], v.data(), 10);
        }
        out.descriptions.push_back(std::move(d));
        if (r.peek16() == 0x1125) { r.u16(); break; }
        if (r.u16() != 0x1101 || !r.ok) return std::nullopt;  // "Confused record description"
      }
    } else if (type >= 0x1102 && type <= 0x1105) {
      if (!read_result_list(r, out, out.lists[type - 0x1102])) return std::nullopt;
    } else {
      return std::nullopt;  // "Unknown record"
    }
    if (!r.ok) return std::nullopt;
  }
  return out;
}

std::optional<PhaserData> parse_phaser_file(std::span<const std::uint8_t> file) {
  if (file.size() < 4) return std::nullopt;
  const std::uint16_t magic = static_cast<std::uint16_t>(file[0] | file[1] << 8);
  if (magic != 0x1139) return std::nullopt;  // "Bad phaser record"
  const int len = get_i16(file, 2);
  // The original also clears file bytes 20..31 and reads the header from the first 18 bytes, so the header body must cover them.
  if (len < 0x1c || file.size() < 4 + static_cast<std::size_t>(len)) return std::nullopt;
  PhaserData d;
  auto& m = d.image;
  std::memcpy(&m[0], &file[4], 4);
  std::memcpy(&m[4], &file[8], 2);
  m[6] = m[7] = file[10];
  m[8] = m[9] = file[12];
  m[10] = 0;
  m[0xb] = file[16];
  m[0xc] = file[17];
  m[0xd] = file[14];
  m[0xe] = file[15];
  Reader r{file};
  ObjectFile scratch;
  r.p = 4 + static_cast<std::size_t>(len);
  while (r.p < file.size()) {
    const std::uint16_t tag = r.u16();
    if (!r.ok) return std::nullopt;
    std::vector<ResultBlock>* list = tag == 0x1136 ? &d.stun : tag == 0x1137 ? &d.gtp : tag == 0x1138 ? &d.kill : nullptr;
    if (!list) return std::nullopt;        // "Unknown phaser record"
    if (!list->empty()) return std::nullopt;  // "unexpected stun/gtp/kill record" (a repeated section)
    if (!read_result_list(r, scratch, *list)) return std::nullopt;
  }
  return d;
}

std::string conversation_file_name(std::int8_t world, std::int8_t number) {
  char b[32];
  std::snprintf(b, sizeof b, "w%03xc%03d.bst", static_cast<unsigned>(static_cast<int>(world)), static_cast<int>(number));
  return b;
}

bool load_conversation(Conversation& conv, std::span<const std::uint8_t> f, bool initial) {
  constexpr std::size_t kResponseRecord = 0x13a;  // tag included; the record has no length word
  auto have = [&](std::size_t at, std::size_t n) { return at + n <= f.size(); };
  auto u16 = [&](std::size_t at) { return static_cast<std::uint16_t>(f[at] | f[at + 1] << 8); };
  auto i16 = [&](std::size_t at) { return static_cast<std::int16_t>(u16(at)); };
  auto i32 = [&](std::size_t at) { std::int32_t v; std::memcpy(&v, &f[at], 4); return v; };
  auto cstr = [&](std::size_t at, std::string& out) {
    out.clear();
    for (; at < f.size() && f[at]; ++at) out.push_back(static_cast<char>(f[at]));
    return at < f.size();
  };
  int sit = -1;  // the original's situation index is not set before the first response record
  auto current = [&]() -> ConvResponse* {
    if (sit < 0 || conv.situations[static_cast<std::size_t>(sit)].responses.empty()) return nullptr;
    return &conv.situations[static_cast<std::size_t>(sit)].responses.front();
  };
  // A run of same-tagged, length-prefixed bodies closed by 0x1125. `body(at)` gets the offset of the length word.
  auto run = [&](std::size_t& p, std::uint16_t tag, std::size_t need, auto body) {
    std::size_t q = p + 2;
    for (;;) {
      if (!have(q, need)) return false;
      const int len = i16(q);
      if (!body(q)) return false;
      if (len < 0) return false;
      const std::size_t next = q + 2 + static_cast<std::size_t>(len);
      if (!have(next, 2)) return false;
      const std::uint16_t t = u16(next);
      if (t == 0x1125) { p = next + 2; return true; }
      if (t != tag) return false;  // "Confused whocansay / changeact / textlist"
      q = next + 2;
    }
  };

  std::size_t p = 0;
  for (;;) {
    if (!have(p, 2)) return false;
    const std::uint16_t tag = u16(p);
    if (tag == 0x1125) {
      // Two end marks in a row, or the end of the file, finish the load.
      if (have(p + 2, 2) && u16(p + 2) == 0x1125) return true;
      p += 2;
      if (p >= f.size()) return true;
    } else if (tag == 0x1128) {
      if (!have(p, kResponseRecord)) return false;
      sit = i16(p + 2);
      const int id = i16(p + 4);
      if (sit < 0 || id < 0) return false;
      if (static_cast<int>(conv.situations.size()) <= sit) conv.situations.resize(static_cast<std::size_t>(sit) + 1);
      ConvSituation& s = conv.situations[static_cast<std::size_t>(sit)];
      if (s.state_count <= id) {
        std::vector<std::uint8_t> grown(static_cast<std::size_t>(id) + 1, 0);
        if (s.has_states) std::memcpy(grown.data(), s.states.data(), static_cast<std::size_t>(s.state_count));
        s.states = std::move(grown);
        s.has_states = true;
        s.state_count = static_cast<std::int16_t>(id + 1);
      }
      if (initial) {
        if (!s.has_states) return false;  // null pointer in the original
        s.states[static_cast<std::size_t>(id)] = f[p + 0x105];
      }
      ConvResponse r;
      r.id = id;
      cstr(p + 6, r.text);
      r.f08 = i32(p + 0x130);
      r.f0c = i32(p + 0x134);
      r.f10 = u16(p + 0x138);
      r.f18 = i16(p + 0x10a);
      r.f1c = i16(p + 0x10c);
      r.f34 = i32(p + 0x122);
      r.f38 = i16(p + 0x126);
      s.responses.insert(s.responses.begin(), std::move(r));
      p += kResponseRecord;
    } else if (tag == 0x1129) {
      ConvResponse* r = current();
      if (!r) return false;
      if (!run(p, tag, 6, [&](std::size_t q) {
            const std::int32_t who = i32(q + 2);
            if (who == 0x10) r->who_can_say = 0xffffffff;
            else r->who_can_say |= 1u << (static_cast<std::uint32_t>(who) & 0x1f);
            return true;
          }))
        return false;
    } else if (tag >= 0x1130 && tag <= 0x1133) {
      ConvResponse* r = current();
      if (!r) return false;
      auto& list = r->changes[tag - 0x1130];
      if (!run(p, tag, 6, [&](std::size_t q) { list.insert(list.begin(), ConvChange{u16(q + 2), u16(q + 4)}); return true; })) return false;
    } else if (tag == 0x1134) {
      ConvResponse* r = current();
      if (!r) return false;
      if (!run(p, tag, 0x10f, [&](std::size_t q) {
            ConvText t;
            if (!cstr(q + 2, t.text)) return false;
            t.f04 = i32(q + 0x105);
            t.f08 = i32(q + 0x109);
            t.f0c = i16(q + 0x10d);
            r->texts.push_back(std::move(t));
            return true;
          }))
        return false;
    } else if (tag == 0x1135) {
      ConvResponse* r = current();
      if (!r) return false;
      Reader rd{f};
      rd.p = p + 2;
      ObjectFile scratch;
      std::vector<ResultBlock> list;
      if (!read_result_list(rd, scratch, list)) return false;
      r->results = std::move(list);  // the original overwrites the pointer
      p = rd.p;
    } else {
      return false;  // "Unknown record"
    }
  }
}

}  // namespace afu
