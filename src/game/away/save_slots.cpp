// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/away/save_slots.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <charconv>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string_view>
#include <unordered_set>

#include "afu/sha256.h"

namespace afu::away {
namespace fs = std::filesystem;
namespace {
constexpr std::string_view prefix = "openafu-";
constexpr std::string_view suffix = ".sav";

fs::path companion(fs::path path) {
  path += ".afu";
  return path;
}

// Read only the label when listing slots. Verify the whole save before applying any state.
std::optional<SaveExtras> decode(const fs::path& path, std::span<const std::uint8_t> save) {
  std::ifstream in(companion(path), std::ios::binary | std::ios::ate);
  if (!in || in.tellg() > 1024 * 1024) return {};
  in.seekg(0);
  std::string magic, hash;
  SaveExtras e;
  if (!(in >> magic >> hash >> std::quoted(e.name)) || magic != "OpenAFU-1" || hash.size() != 64 ||
      e.name.size() > 30 || std::any_of(e.name.begin(), e.name.end(), [](unsigned char c) { return c < 32 || c > 126; }))
    return {};
  if (save.empty()) return e;
  if (hash != sha::sha256_hex(save.data(), save.size())) return {};
  std::size_t count;
  if (!(in >> e.person >> count) || count > 65536) return {};
  e.inventory.resize(count);
  for (auto& id : e.inventory)
    if (!(in >> id)) return {};
  if (!(in >> std::ws).eof()) {
    std::string tag;
    int speech, choice;
    if (!(in >> tag >> speech >> choice) || tag != "wide" || !(in >> std::ws).eof()) return {};
    if (speech >= -1728 && speech < 2368) e.speech_x = speech;
    if (choice >= -1728 && choice < 2368) e.choice_x = choice;
  }
  return e;
}

// Stage beside the target so a failed write never truncates a player's existing save.
bool replace_file(const fs::path& path, std::span<const std::uint8_t> bytes, std::string& why) {
  fs::path temp = path;
  temp += ".tmp";
  errno = 0;
  auto failed = [&](const char* what, const std::string& more) {
    const auto name = path.filename().u8string();
    why += (why.empty() ? "" : "; ") + std::string(name.begin(), name.end()) + " " + what + (more.empty() ? "" : " (" + more + ")");
  };
  std::ofstream out(temp, std::ios::binary | std::ios::trunc);
  if (!out) {
    failed("cannot be created", errno ? std::strerror(errno) : "");
    return false;
  }
  out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
  out.close();
  std::error_code ec;
  if (out) {
    fs::rename(temp, path, ec);
    if (!ec) return true;
    failed("cannot be replaced", ec.message());
  } else failed("cannot be written", errno ? std::strerror(errno) : "");
  fs::remove(temp, ec);
  return false;
}
}  // namespace

fs::path slot_path(const fs::path& dir, int number) {
  const std::string n = std::to_string(number);
  return dir / (number <= 9 ? "savegame." + n : std::string(prefix) + n + std::string(suffix));
}

std::vector<ExtraSlot> extra_slots(const fs::path& dir) {
  std::vector<ExtraSlot> result;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    const auto filename = it->path().filename().u8string();
    const std::string_view s(reinterpret_cast<const char*>(filename.data()), filename.size());
    if (!s.starts_with(prefix) || !s.ends_with(suffix) || s.size() <= prefix.size() + suffix.size()) continue;
    const auto digits = s.substr(prefix.size(), s.size() - prefix.size() - suffix.size());
    int n = 0;
    const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), n);
    std::error_code status;
    if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size() || digits.front() == '0' ||
        n < 10 || !it->is_regular_file(status)) continue;
    auto info = decode(it->path(), {});
    result.push_back({n, info && !info->name.empty() ? info->name : "Save Game " + std::to_string(n)});
  }
  std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.number < b.number; });
  return result;
}

std::optional<SaveExtras> read_extras(const fs::path& path, std::span<const std::uint8_t> save) {
  if (save.empty()) return {};
  return decode(path, save);
}

SaveResult write_slot(const fs::path& dir, int number, std::span<const std::uint8_t> save,
                      std::span<const std::uint8_t> index, const SaveExtras* extras, std::string* why) {
  std::string unused;
  std::string& reason = why ? *why : unused;
  std::error_code ec;
  fs::create_directories(dir, ec);
  const auto path = slot_path(dir, number);
  if (ec) reason = "the save folder cannot be made (" + ec.message() + ")";
  else if (number < 1 || save.empty() || (number <= 9 && index.size() != 279)) reason = "there is nothing right to write";
  if (!reason.empty() || !replace_file(path, save, reason)) return SaveResult::Failed;
  bool ok = number > 9 || replace_file(dir / "savegame.idx", index, reason);
  if (extras) {
    std::ostringstream out;
    out << "OpenAFU-1 " << sha::sha256_hex(save.data(), save.size()) << '\n'
        << std::quoted(extras->name) << '\n' << extras->person << ' ' << extras->inventory.size();
    for (auto id : extras->inventory) out << ' ' << id;
    out << '\n';
    if (extras->speech_x || extras->choice_x)
      out << "wide " << extras->speech_x.value_or(-4096) << ' ' << extras->choice_x.value_or(-4096) << '\n';
    const auto text = out.str();
    if (!replace_file(companion(path), {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}, reason)) ok = false;
  } else {
    fs::remove(companion(path), ec);
    if (ec) {
      ok = false;
      reason += (reason.empty() ? "" : "; ") + std::string("the old extra details cannot be removed (") + ec.message() + ")";
    }
  }
  return ok ? SaveResult::Saved : SaveResult::Incomplete;
}

void sync_inventory(std::vector<std::int32_t>& order, const std::vector<std::int32_t>& carried) {
  std::unordered_set<std::int32_t> remaining(carried.begin(), carried.end());
  // -1 marks an intentional gap in the enhanced inventory, never a DOS object.
  const bool arranged = std::find(order.begin(), order.end(), -1) != order.end();
  for (auto& id : order)
    if (!remaining.erase(id)) id = -1;
  if (!arranged) std::erase(order, -1);  // legacy dense order
  while (!order.empty() && order.back() == -1) order.pop_back();
  for (auto id : carried) {
    if (!remaining.erase(id)) continue;
    auto gap = std::find(order.begin(), order.end(), -1);
    if (gap == order.end()) order.push_back(id);
    else *gap = id;
  }
}
}  // namespace afu::away
