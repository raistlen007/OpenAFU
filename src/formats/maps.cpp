// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/maps.h"

#include <cstring>

namespace afu {
namespace {

// The engine's file loader returns the file followed by the file's own name and a zero byte; the line scanners
// can run into that tail when the last line has no newline. Reading beyond it hits unrelated memory in the
// original, so it is reported as a failure.
class Text {
 public:
  Text(std::span<const std::uint8_t> file, const char* name) : size_(file.size()), buf_(file.begin(), file.end()) {
    buf_.insert(buf_.end(), name, name + std::strlen(name) + 1);
  }
  std::size_t data_size() const { return size_; }
  std::uint8_t at(std::size_t i) {
    if (i >= buf_.size()) { overrun = true; return 0; }
    return buf_[i];
  }
  static bool space(std::uint8_t c) { return c == ' ' || (c >= 9 && c <= 13); }
  void skip_space(std::size_t& i) { while (space(at(i)) && !overrun) ++i; }
  void skip_non_space(std::size_t& i) { while (!space(at(i)) && !overrun) ++i; }
  // strchr(p, '\n'): the position of the next newline, or npos when the terminating zero comes first.
  std::size_t next_newline(std::size_t i) {
    for (; i < buf_.size(); ++i) {
      if (buf_[i] == '\n') return i;
      if (buf_[i] == 0) return npos;
    }
    return npos;
  }
  static constexpr std::size_t npos = static_cast<std::size_t>(-1);
  bool overrun = false;

 private:
  std::size_t size_;
  std::vector<std::uint8_t> buf_;
};

bool is_hex(std::uint8_t c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
unsigned hex_val(std::uint8_t c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; }

// sscanf("%x") with ISO C behaviour: leading white space, optional sign, optional 0x, hex digits.
bool scan_hex(Text& t, std::size_t& i, std::uint32_t& out) {
  std::size_t p = i;
  t.skip_space(p);
  if (t.overrun || t.at(p) == 0) return false;
  bool neg = false;
  if (t.at(p) == '+' || t.at(p) == '-') { neg = t.at(p) == '-'; ++p; }
  if (t.at(p) == '0' && (t.at(p + 1) == 'x' || t.at(p + 1) == 'X') && is_hex(t.at(p + 2))) p += 2;
  if (!is_hex(t.at(p))) return false;
  std::uint32_t v = 0;
  while (is_hex(t.at(p))) v = (v << 4) | hex_val(t.at(p++));
  out = neg ? 0u - v : v;
  i = p;
  return true;
}

// sscanf("%s"): leading white space, then the non-white-space run.
bool scan_word(Text& t, std::size_t& i, std::string& out) {
  std::size_t p = i;
  t.skip_space(p);
  if (t.overrun || t.at(p) == 0) return false;
  out.clear();
  while (t.at(p) != 0 && !Text::space(t.at(p))) out.push_back(static_cast<char>(t.at(p++)));
  i = p;
  return true;
}

std::int32_t atoi_at(Text& t, std::size_t i) {
  t.skip_space(i);
  bool neg = false;
  if (t.at(i) == '+' || t.at(i) == '-') { neg = t.at(i) == '-'; ++i; }
  std::uint32_t v = 0;
  while (t.at(i) >= '0' && t.at(i) <= '9') v = v * 10 + (t.at(i++) - '0');
  return static_cast<std::int32_t>(neg ? 0u - v : v);
}

std::nullopt_t fail(std::string* error) {
  if (error) *error = "text scanner ran past the end of the file buffer (undefined in the original)";
  return std::nullopt;
}

// The first pass of all three loaders: visit each line that is not a comment. `body(pos)` is called with the line
// start. `check_ctrl_z` is the 0x1a end-of-file test that phaser.map and movie.map have and icon.map lacks.
template <typename F>
void each_line(Text& t, bool check_ctrl_z, F body) {
  std::size_t p = 0;
  do {
    if (t.at(p) != '#') body(p);
    if (t.overrun) return;
    std::size_t q = t.next_newline(p);
    if (q == Text::npos) return;
    p = q + 1;
    if (check_ctrl_z && t.at(p) == 0x1a) return;
  } while (p < t.data_size());
}

}  // namespace

std::optional<std::vector<std::uint32_t>> parse_phaser_map(std::span<const std::uint8_t> file, std::string* error) {
  Text t(file, "phaser.map");
  // Pass 1 counts the lines. Its scan target is a variable that pass 2 reuses: a line that does not parse leaves the
  // value before it. Pass 1 also shifts that variable right by 16 bits (arithmetic) after every line, so what pass 2
  // inherits is the high half of the last value.
  std::uint32_t last = 0;
  std::size_t count = 0;
  each_line(t, true, [&](std::size_t p) {
    std::size_t i = p;
    std::uint32_t v;
    if (scan_hex(t, i, v)) last = v;
    last = static_cast<std::uint32_t>(static_cast<std::int32_t>(last) >> 16);
    ++count;
  });
  if (t.overrun) return fail(error);
  std::vector<std::uint32_t> ids;
  if (count == 0) return ids;
  std::size_t p = 0;
  while (ids.size() < count) {
    if (t.at(p) != '#') {
      std::size_t i = p;
      std::uint32_t v;
      if (scan_hex(t, i, v)) last = v;
      ids.push_back(last);
    }
    if (t.overrun) return fail(error);
    if (ids.size() >= count) break;
    const std::size_t q = t.next_newline(p);
    if (q == Text::npos) return fail(error);  // the original would follow a null pointer
    p = q + 1;
  }
  return ids;
}

std::optional<std::vector<IconEntry>> parse_icon_map(std::span<const std::uint8_t> file, std::string* error) {
  Text t(file, "icon.map");
  // Pass 1 counts the lines; pass 2 scans "%lx %s" into each. A line that does not parse leaves zero and an empty name.
  std::size_t count = 0;
  each_line(t, false, [&](std::size_t) { ++count; });
  if (t.overrun) return fail(error);
  std::vector<IconEntry> out;
  std::size_t p = 0;
  while (out.size() < count) {
    if (t.at(p) != '#') {
      std::size_t i = p;
      IconEntry e;
      if (scan_hex(t, i, e.id)) scan_word(t, i, e.name);
      out.push_back(std::move(e));
    }
    if (t.overrun) return fail(error);
    if (out.size() >= count) break;
    const std::size_t q = t.next_newline(p);
    if (q == Text::npos) return fail(error);
    p = q + 1;
  }
  return out;
}

std::optional<std::vector<MovieEntry>> parse_movie_map(std::span<const std::uint8_t> file, bool flag, std::string* error) {
  Text t(file, "movie.map");
  // Pass 1 walks the fields only to size the string pool, but its walk can run off the buffer; reproduce it.
  std::size_t count = 0;
  each_line(t, true, [&](std::size_t p) {
    std::size_t q = p;
    t.skip_space(q); t.skip_non_space(q); t.skip_space(q); t.skip_non_space(q); t.skip_space(q);
    while (!t.overrun && t.at(q) != 0x0d && t.at(q) != 0x0a) ++q;
    ++count;
  });
  if (t.overrun) return fail(error);
  std::vector<MovieEntry> out;
  std::size_t p = 0;
  while (out.size() < count) {
    if (t.at(p) != '#') {
      MovieEntry e;
      e.flag = flag;
      std::size_t q = p;
      t.skip_space(q);
      e.id = atoi_at(t, q);
      t.skip_non_space(q); t.skip_space(q);
      while (!t.overrun && !Text::space(t.at(q))) e.file.push_back(static_cast<char>(t.at(q++)));
      t.skip_space(q);
      while (!t.overrun && t.at(q) != 0x0d && t.at(q) != 0x0a) e.comment.push_back(static_cast<char>(t.at(q++)));
      out.push_back(std::move(e));
    }
    if (t.overrun) return fail(error);
    if (out.size() >= count) break;
    const std::size_t q = t.next_newline(p);
    if (q == Text::npos) return fail(error);
    p = q + 1;
  }
  return out;
}

}  // namespace afu
