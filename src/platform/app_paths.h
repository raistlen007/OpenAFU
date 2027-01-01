// SPDX-License-Identifier: GPL-3.0-or-later
// Where OpenAFU finds what it ships with and where it keeps the player's files.
#pragma once

#include <filesystem>

namespace afu::platform {

// What comes with the program (the Enhancements folder). Windows and Linux: the program's own folder.
// macOS: Contents/Resources of the app, which must never be written to.
std::filesystem::path program_folder();

// The player's own files: openafu.ini, openafu.log, save, languages, textures. Windows and Linux: the program's
// own folder. macOS: ~/Library/Application Support/OpenAFU (made when it is missing), because an app's folder can
// be read-only and a change inside it breaks its signature. AFU_USERDIR (tests) names another folder.
std::filesystem::path user_folder();

// Language packs that come with the program, put where the player's own are (only where the two folders differ).
// Files the player has changed since are kept.
void bring_language_packs();

}  // namespace afu::platform
