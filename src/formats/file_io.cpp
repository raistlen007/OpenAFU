// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/file_io.h"

#include <fstream>
#include <iterator>

namespace afu {

std::optional<std::vector<std::uint8_t>> read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
}

}  // namespace afu
