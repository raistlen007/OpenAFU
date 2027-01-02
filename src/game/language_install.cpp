// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/language_install.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <map>

#include "afu/language.h"

namespace afu::language {
namespace fs = std::filesystem;
namespace {

constexpr const char* kTexts[] = {"dialogue.po", "interface.po", "actions.po", "captions.po"};
constexpr const char* kFolders[] = {"graphics", "fonts", "voices", "films"};

std::string lower_extension(const fs::path& p) {
  const auto u = p.extension().u8string();
  std::string s(u.begin(), u.end());
  for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
  return s;
}

// A folder name the game accepts (language.cpp) that is not in use.
std::string free_id(const fs::path& languages, std::string wanted) {
  std::string id;
  for (const char c : wanted)
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') id += c;
  id.resize(std::min<std::size_t>(id.size(), 48));
  if (id.empty() || id == "original") id = "pack";
  std::error_code ec;
  std::string out = id;
  for (int n = 2; fs::exists(languages / out, ec); ++n) out = id + "-" + std::to_string(n);
  return out;
}

Installed failed(const fs::path& made, std::string why) {
  std::error_code ec;
  if (!made.empty()) fs::remove_all(made, ec);  // (only ever the folder created here)
  return {{}, std::move(why)};
}

}  // namespace

bool is_pack(const fs::path& folder) {
  std::error_code ec;
  for (const char* name : kTexts) if (fs::is_regular_file(folder / name, ec)) return true;
  for (const char* name : kFolders)
    if (fs::is_directory(folder / name, ec))
      for (const auto& e : fs::directory_iterator(folder / name, ec)) {
        const std::string ext = lower_extension(e.path());
        for (const char* known : {".mrg", ".spr", ".ast", ".img", ".pic", ".rm", ".scr", ".fon", ".wav", ".vac", ".srt"}) if (ext == known) return true;
      }
  return false;
}

Installed install_pack(const fs::path& folder, const fs::path& languages) {
  std::error_code ec;
  if (!is_pack(folder)) return failed({}, "This folder holds no language pack.");
  if (fs::equivalent(fs::absolute(folder / "", ec).parent_path().parent_path(), languages, ec))
    return failed({}, "This pack is already installed.");
  const auto name = fs::absolute(folder / "", ec).parent_path().filename().u8string();
  const std::string id = free_id(languages, std::string(name.begin(), name.end()));
  const fs::path to = languages / id;
  if (!fs::create_directories(to, ec)) return failed({}, "The languages folder cannot be written to.");
  auto copy = [&](const fs::path& from, const fs::path& dir) {
    fs::copy_file(from, dir / from.filename(), ec);
    return !ec;
  };
  // only what a pack can hold: nothing else in the folder is taken over
  for (const char* file : {"dialogue.po", "interface.po", "actions.po", "captions.po", "README.md", "README.txt", "LICENSE", "LICENSE.txt"})
    if (fs::is_regular_file(folder / file, ec) && !copy(folder / file, to)) return failed(to, "The pack could not be copied.");
  for (const char* sub : kFolders) {
    if (!fs::is_directory(folder / sub, ec)) continue;
    fs::create_directories(to / sub, ec);
    for (const auto& e : fs::directory_iterator(folder / sub, ec)) {
      const std::string ext = lower_extension(e.path());
      const bool known = std::string_view(sub) == "fonts" ? ext == ".fon" || ext == ".ttf" || ext == ".otf" || ext == ".ttc" || ext == ".txt" : std::string_view(sub) == "voices" ? ext == ".wav" || ext == ".vac"
                         : std::string_view(sub) == "films" ? ext == ".srt"
                         : ext == ".mrg" || ext == ".spr" || ext == ".ast" || ext == ".img" || ext == ".pic" || ext == ".rm" || ext == ".scr";
      std::error_code e2;
      if (known && e.is_regular_file(e2) && !copy(e.path(), to / sub)) return failed(to, "The pack could not be copied.");
    }
    if (ec) return failed(to, "The pack could not be copied.");
  }
  Pack pack;
  pack.load(languages, id, "original");
  Installed out{id, {}, false, fs::is_directory(to / "voices", ec)};
  out.text = !pack.messages.empty() || fs::is_directory(to / "graphics", ec) || fs::is_directory(to / "fonts", ec) || fs::is_directory(to / "films", ec);
  if (!out.text && !out.voices) return failed(to, "The pack has no translations that can be used.");
  out.message = std::to_string(pack.messages.size()) + " translations installed.";
  if (pack.rejected) out.message += " " + std::to_string(pack.rejected) + " entries cannot be used and stay in the original language.";
  return out;
}

std::string guess_language(const std::vector<GameText>& texts) {
  static const std::map<std::string, std::vector<std::string>> kWords = {
      {"en", {"the", "and", "you", "is", "this", "have", "are", "with"}},
      {"de", {"der", "und", "ich", "ist", "nicht", "das", "wir", "sie"}},
      {"fr", {"les", "est", "vous", "nous", "une", "pas", "dans", "cette"}},
      {"es", {"los", "que", "una", "para", "por", "est\xa0", "con", "las"}},
      {"it", {"che", "di", "una", "sono", "per", "della", "il", "questo"}}};
  std::map<std::string, std::size_t> count;
  std::size_t words = 0;
  for (const GameText& t : texts) {
    if (t.file != "dialogue.po") continue;
    std::string word;
    for (std::size_t i = 0; i <= t.text.size(); ++i) {
      const char c = i < t.text.size() ? t.text[i] : ' ';
      if ((c >= 'a' && c <= 'z') || (c & 0x80)) { word += c; continue; }
      if (c >= 'A' && c <= 'Z') { word += char(c + 32); continue; }
      if (word.empty()) continue;
      ++words;
      for (const auto& [id, list] : kWords)
        if (std::find(list.begin(), list.end(), word) != list.end()) ++count[id];
      word.clear();
    }
  }
  std::string best;
  std::size_t most = 0, second = 0;
  for (const auto& [id, n] : count) {
    if (n > most) { second = most; most = n; best = id; }
    else second = std::max(second, n);
  }
  return most * 20 > words && most > second + second / 2 ? best : std::string();
}

Installed install_translation(const std::vector<GameText>& original, const std::vector<GameText>& translated, const fs::path& languages, const ProgramTexts& labels, const PackAssets& assets) {
  if (guess_language(original) != "en") return failed({}, "The game selected in the launcher must be the English release.");
  const std::string language = guess_language(translated);
  if (language == "en") return failed({}, "This is the English release too. Choose a translated one.");
  ImportReport report;
  auto files = import_translation(original, translated, language.empty() ? "und" : language, report);
  if (report.translated * 2 < report.places) return failed({}, "Too few of its texts belong to those of your game: no pack was made.");
  // labels a release keeps in its program ("Look at", the pause menu): from the example pack for that language,
  // then from the program itself
  if (!language.empty())
    for (auto& [name, po] : files) {
      if (name == "dialogue.po") continue;
      std::ifstream in(languages / (language + "-sample") / name, std::ios::binary);
      const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
      if (const auto sample = parse_po(text)) keep_translations(po, *sample);
    }
  ImportReport label_report;
  for (const auto& [name, po] : import_translation(labels.original, labels.translated, language.empty() ? "und" : language, label_report))
    keep_translations(files[name], po);
  const std::string id = free_id(languages, language.empty() ? "imported" : language);
  const fs::path to = languages / id;
  std::error_code ec;
  if (!fs::create_directories(to, ec)) return failed({}, "The languages folder cannot be written to.");
  std::string lines;
  for (const auto& l : report.lines) lines += l + "\n";
  for (const auto& l : assets.lines) lines += l + "\n";
  auto save = [&](const std::string& name, const std::string& text) {
    std::ofstream out(to / name, std::ios::binary);
    out << text;
    out.close();
    return bool(out);
  };
  for (const auto& [name, po] : files) if (!save(name, write_po(po))) return failed(to, "The pack could not be written.");
  if (!write_assets(to, assets.files)) return failed(to, "The pack could not be written.");
  if (!save("import-report.txt", lines)) return failed(to, "The pack could not be written.");
  Pack pack;
  pack.load(languages, id, "original");
  if (pack.messages.empty()) return failed(to, "The pack could not be read back.");
  std::string done = std::to_string(pack.messages.size()) + " translations";
  if (assets.pictures) done += ", " + std::to_string(assets.pictures) + " picture files";
  if (assets.films) done += ", " + std::to_string(assets.films) + " film subtitles";
  return {id, done + " are ready.", true, false};
}

}  // namespace afu::language
