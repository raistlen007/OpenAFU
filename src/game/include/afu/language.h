// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "afu/bitmaps.h"
#include "afu/outline_font.h"
#include "afu/subtitles.h"
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace afu::language {

// Loaded once before starting the script thread. Only presentation uses the
// translated strings. The script records and save data stay in their original encoding.
struct Pack {
  std::filesystem::path text_dir, voice_dir;
  std::unordered_map<std::string, std::string> messages;
  std::unordered_map<std::string, std::string> own;  // OpenAFU's own (own_texts.cpp), for what the pack lacks
  std::string language;                              // from the files' headers: "de"
  unsigned rejected = 0;
  std::shared_ptr<const OutlineFonts> letters;  // the pack's own .ttf or .otf: what Latin-1 lacks (null: it has none)
  bool all_latin = false;                       // its language has Latin letters beyond Latin-1 (Polish): all come from that font
  std::string missing;                          // the first characters (UTF-8) for which entries were rejected
  void load(const std::filesystem::path& root, std::string text_id, std::string voice_id);
  std::string get(const std::string& source, std::string_view context = {}) const;
  std::filesystem::path resource(std::string name) const;
  // The subtitles for a film ("teaser.fvf"), in the fonts' encoding; empty if the pack has none.
  std::vector<Subtitle> subtitles(const std::string& film) const;
};
extern Pack pack;
// The texts OpenAFU translates itself: (context, text), and the translations for a language ("de").
std::vector<std::pair<std::string, std::string>> own_text_list();
std::unordered_map<std::string, std::string> own_texts(std::string_view language);
std::string action(const std::string& verb, const std::string& item,
                   const std::string& prep = {}, const std::string& target = {});
// The game's encoding (afu/letters.h) from UTF-8. False, and `s` unchanged, if it has characters that cannot be shown.
bool to_game(std::string& s, const OutlineFonts* letters, std::string* missing = nullptr);
std::string to_utf8(const std::string& game);
std::optional<Font> font(std::span<const std::uint8_t> bytes);
}  // namespace afu::language
