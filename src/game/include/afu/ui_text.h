// SPDX-License-Identifier: GPL-3.0-or-later
// The texts of OpenAFU's own screens (the launcher, combat's F1 menu, messages) in the language pack's words:
// context "launcher". Everything here returns UTF-8, which those screens draw.
#pragma once
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace afu { class OutlineFonts; }

namespace afu::language {

struct Pack;

// The pack these texts come from. The launcher follows the pack chosen there; null: the one the game uses.
void ui_pack(const Pack* chosen);
// The text in the pack's words, or as it is; then each placeholder ("{path}") with its value.
std::string ui(const std::string& text, std::initializer_list<std::pair<std::string_view, std::string>> values = {});
// A text of the battle, such as the name of a key (tactical_text.h).
std::string ui_battle(const std::string& text);
// A message with numbers, known as "{1} translations, {2} picture files are ready.".
std::string ui_counted(const std::string& text);
// What was found of the game, or why it cannot be used (dos::GameFiles::detect).
std::string ui_source(const std::string& report);

std::string game_letters(const std::string& utf8);  // for the game's own fonts; without what they cannot show
const OutlineFonts* ui_outline();                  // the font of the pack the launcher and menus speak; may be null
std::string upper_utf8(std::string text);  // of Latin, Greek and Cyrillic
void chop_utf8(std::string& text);         // without its last character

}  // namespace afu::language
