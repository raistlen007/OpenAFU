// SPDX-License-Identifier: GPL-3.0-or-later
#include "app_paths.h"

#include <SDL3/SDL.h>

#include <string>
#include <system_error>

namespace afu::platform {
namespace fs = std::filesystem;
namespace {

fs::path from_utf8(const char* s) {
  const std::string t = s;
  return fs::path(std::u8string(t.begin(), t.end()));
}

fs::path find_user_folder() {
  fs::path folder;
  if (const char* dir = SDL_getenv("AFU_USERDIR"); dir && *dir) folder = from_utf8(dir);
#ifdef __APPLE__
  else if (char* pref = SDL_GetPrefPath(nullptr, "OpenAFU")) {
    folder = from_utf8(pref);
    SDL_free(pref);
  }
#endif
  if (folder.empty()) return program_folder();
  std::error_code ec;
  fs::create_directories(folder, ec);
  if (ec) SDL_Log("The folder for settings and saves could not be made: %s", ec.message().c_str());
  return folder;
}

}  // namespace

fs::path program_folder() {
  const char* base = SDL_GetBasePath();  // owned by SDL
  return base ? from_utf8(base) : fs::current_path();
}

fs::path user_folder() {
  static const fs::path folder = find_user_folder();
  return folder;
}

void bring_language_packs() {
  std::error_code ec;
  const fs::path from = program_folder() / "languages", to = user_folder() / "languages";
  if (!fs::is_directory(from, ec) || fs::equivalent(program_folder(), user_folder(), ec)) return;
  fs::create_directories(to, ec);
  if (!ec) fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::update_existing, ec);
  if (ec) SDL_Log("The language packs could not be copied: %s", ec.message().c_str());
}

}  // namespace afu::platform
