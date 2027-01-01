// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace afu::away {

struct SaveExtras {
  std::string name;
  std::int32_t person = -1;
  std::vector<std::int32_t> inventory;  // carried object IDs, -1 for a free slot
  std::optional<int> speech_x, choice_x;  // enhanced positions relative to the room
};

// 0 is New Game, 1..9 belong to the original. Extra numbers need not be contiguous.
struct ExtraSlot {
  int number;
  std::string name;
};
std::filesystem::path slot_path(const std::filesystem::path& dir, int number);
std::vector<ExtraSlot> extra_slots(const std::filesystem::path& dir);
std::optional<SaveExtras> read_extras(const std::filesystem::path& path, std::span<const std::uint8_t> save);

// Write the original bytes unchanged. A companion file failure is reported separately.
enum class SaveResult { Failed, Incomplete, Saved };
SaveResult write_slot(const std::filesystem::path& dir, int number, std::span<const std::uint8_t> save,
                      std::span<const std::uint8_t> index, const SaveExtras* extras,
                      std::string* why = nullptr);  // (why not, or why not whole: for the log)

// Keep carried items in their arranged slots. Fill gaps first in pickup order.
void sync_inventory(std::vector<std::int32_t>& order, const std::vector<std::int32_t>& carried);

}  // namespace afu::away
