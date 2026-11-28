// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/options.h"

namespace afu {
namespace {
std::uint32_t rd(std::span<const std::uint8_t> f, std::size_t at) {
  return static_cast<std::uint32_t>(f[at]) | static_cast<std::uint32_t>(f[at + 1]) << 8 | static_cast<std::uint32_t>(f[at + 2]) << 16 |
         static_cast<std::uint32_t>(f[at + 3]) << 24;
}
void wr(std::vector<std::uint8_t>& out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
}  // namespace

std::optional<Options> parse_options(std::span<const std::uint8_t> f) {
  if (f.size() < kOptionsFileSize) return std::nullopt;
  if (rd(f, 0) != kOptionsMagic || rd(f, kOptionsFileSize - 4) != kOptionsMagic) return std::nullopt;
  Options o;
  o.g211488 = static_cast<std::int32_t>(rd(f, 4));
  o.g168384 = static_cast<std::int32_t>(rd(f, 8));
  o.g21148c = static_cast<std::int32_t>(rd(f, 12));
  o.g211484 = static_cast<std::int32_t>(rd(f, 16));
  for (std::size_t i = 0; i < 16; ++i) o.g211404[i] = static_cast<std::int32_t>(rd(f, 20 + 4 * i));
  return o;
}

std::vector<std::uint8_t> serialize_options(const Options& o) {
  std::vector<std::uint8_t> out;
  wr(out, kOptionsMagic);
  wr(out, static_cast<std::uint32_t>(o.g211488));
  wr(out, static_cast<std::uint32_t>(o.g168384));
  wr(out, static_cast<std::uint32_t>(o.g21148c));
  wr(out, static_cast<std::uint32_t>(o.g211484));
  for (std::int32_t v : o.g211404) wr(out, static_cast<std::uint32_t>(v));
  wr(out, kOptionsMagic);
  return out;
}

}  // namespace afu
