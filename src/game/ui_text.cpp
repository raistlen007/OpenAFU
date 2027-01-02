// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/ui_text.h"

#include <algorithm>
#include <vector>

#include "afu/language.h"
#include "afu/letters.h"
#include "afu/tactical_text.h"

namespace afu::language {
namespace {

const Pack* chosen_pack = nullptr;

void replace(std::string& s, std::string_view name, const std::string& value) {
  if (const auto at = s.find(name); at != s.npos) s.replace(at, name.size(), value);
}

}  // namespace

void ui_pack(const Pack* chosen) { chosen_pack = chosen; }

std::string ui(const std::string& text, std::initializer_list<std::pair<std::string_view, std::string>> values) {
  const Pack& from = chosen_pack ? *chosen_pack : pack;
  std::string out = text;
  if (!from.messages.empty()) {  // (only this context: "ON" or "BACK" may mean something else in the game)
    const std::string key = "launcher\004" + text;
    if (const auto it = from.messages.find(key); it != from.messages.end()) out = to_utf8(it->second);
    else if (const auto own = from.own.find(key); own != from.own.end()) out = to_utf8(own->second);
  }
  for (const auto& [name, value] : values) replace(out, name, value);
  return out;
}

std::string ui_battle(const std::string& text) {
  const std::string shown = tactical(text);
  return shown == text ? text : to_utf8(shown);
}

std::string ui_counted(const std::string& text) {
  std::string known;
  std::vector<std::string> numbers;
  for (std::size_t k = 0; k < text.size();) {
    std::size_t to = k;
    while (to < text.size() && text[to] >= '0' && text[to] <= '9') ++to;
    if (to == k) { known += text[k++]; continue; }
    numbers.push_back(text.substr(k, to - k));
    known += "{" + std::to_string(numbers.size()) + "}";
    k = to;
  }
  std::string out = ui(known);
  if (out == known) return ui(text);
  for (std::size_t k = 0; k < numbers.size(); ++k) replace(out, "{" + std::to_string(k + 1) + "}", numbers[k]);
  return out;
}

std::string ui_source(const std::string& report) {
  if (std::string whole = ui(report); whole != report) return whole;
  struct Known { std::string_view begin; const char* text; };
  static constexpr Known kBegins[] = {
      {"nothing found at ", "nothing found at {path}"}, {"CD image ", "CD image {path}"}, {"folder ", "folder {path}"},
      {"program ", "program {path}"}, {"cannot open ", "cannot open {path}"}};
  std::string out;
  for (std::size_t at = 0; at <= report.size();) {  // "folder ... + STTNG.DIR made from STTNG.ZIP"
    const std::size_t end = std::min(report.find(" + ", at), report.size());
    const std::string part = report.substr(at, end - at);
    std::string shown = ui(part);
    if (shown == part)
      for (const Known& k : kBegins)
        if (part.starts_with(k.begin)) { shown = ui(k.text, {{"{path}", part.substr(k.begin.size())}}); break; }
    if (shown == part)  // "game.cue: not a readable CD image"
      if (const auto colon = part.rfind(": "); colon != part.npos) shown = part.substr(0, colon + 2) + ui(part.substr(colon + 2));
    out += (at ? " + " : "") + shown;
    at = end + 3;
  }
  return out;
}

std::string game_letters(const std::string& utf8) {
  std::string out = utf8;
  if (to_game(out, pack.letters.get())) return out;
  out.clear();  // a path's letters, for instance: what there is of it
  for (std::size_t at = 0; at < utf8.size();) {
    std::string one;
    append_utf8(one, next_utf8(utf8, at));
    if (to_game(one, pack.letters.get())) out += one;
  }
  return out;
}

const OutlineFonts* ui_outline() { return (chosen_pack ? *chosen_pack : pack).letters.get(); }

std::string upper_utf8(std::string s) {
  std::string out;
  for (std::size_t at = 0; at < s.size();) append_utf8(out, to_capital(next_utf8(s, at)));
  return out;
}

void chop_utf8(std::string& s) {
  while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80) s.pop_back();
  if (!s.empty()) s.pop_back();
}

}  // namespace afu::language
