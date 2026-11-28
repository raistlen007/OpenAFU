// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace afu {

// Reads a whole file. Returns nullopt if it cannot be opened.
std::optional<std::vector<std::uint8_t>> read_file(const std::filesystem::path& path);

}  // namespace afu
