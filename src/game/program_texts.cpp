// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/program_texts.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

#include "afu/astro/planets.h"
#include "afu/chart_text.h"
#include "afu/le_image.h"

namespace afu {
namespace {

struct Text {
  std::uint32_t at;
  std::string text;
};
struct Program {
  LeObject data;
  std::vector<Text> texts;  // those the program points at, in order
  std::vector<std::string> plain;

  int find(std::string_view text, int from = 0) const {
    for (int k = std::max(0, from); k < int(plain.size()); ++k) if (plain[std::size_t(k)] == text) return k;
    return -1;
  }
};

bool text_byte(std::uint8_t c) { return (c >= 0x20 && c < 0x7f) || (c >= 0x80 && c <= 0xa8) || c == 0xe1 || c == '\t' || c == '\n' || c == '\r'; }

Program load(const std::vector<std::uint8_t>& file) {
  Program p;
  LeImage image;
  try {
    image = relocate_le(file, 0);
  } catch (const std::exception&) {
    return p;
  }
  for (LeObject& o : image.objects) if (!o.code) { p.data = std::move(o); break; }
  const auto& b = p.data.bytes;
  std::vector<std::uint32_t> pointed;
  for (const LeFixup& f : image.pointers) if (f.value >= p.data.base && f.value - p.data.base < b.size()) pointed.push_back(f.value - p.data.base);
  std::sort(pointed.begin(), pointed.end());
  std::size_t end = 0;  // of the last text: a pointer into it is not another one
  for (const std::uint32_t at : pointed) {
    if (at < end) continue;
    std::size_t to = at;
    while (to < b.size() && text_byte(b[to])) ++to;
    if (to >= b.size() || b[to] != 0 || to - at < 2) continue;
    p.texts.push_back({p.data.base + at, std::string(b.begin() + std::ptrdiff_t(at), b.begin() + std::ptrdiff_t(to))});
    end = to;
  }
  for (const Text& t : p.texts) p.plain.push_back(t.text);
  return p;
}

// What packs know: found as the first `text` after the first `after` (empty: from the start).
struct Want {
  const char* context;
  const char* id;
  const char* text;  // as in the program; null: the same as the id
  const char* after;
};
constexpr const char* kBridge = "SECTOR: ";
constexpr const char* kChart = "SEE INFO:";
constexpr const char* kShip = "100% OPERATIONAL";
constexpr const char* kAlien = "Alien vessel";
constexpr const char* kKeys = "ERROR: Duplicates not allowed.";
constexpr Want kWants[] = {
    {"", "Start new game", nullptr, ""}, {"", "Quit game", nullptr, ""}, {"", "Select sound volume", nullptr, ""},
    {"", "Game paused", nullptr, ""}, {"", "Select game to load", nullptr, ""}, {"", "Select slot to save", nullptr, ""},
    {"", "Press Enter to save", nullptr, ""},
    {"", "Phaser on low setting", nullptr, ""}, {"", "Phaser on medium setting", nullptr, ""}, {"", "Phaser on high setting", nullptr, ""},
    {"contact", "Do you wish to contact the ship?", nullptr, ""}, {"contact", "Hail", nullptr, "Phaser on high setting"},
    {"contact", "Ignore", nullptr, "Phaser on high setting"},
    {"", "The room is empty.", nullptr, ""}, {"", "There is no response to our hail", nullptr, ""},
    {"", "SECTOR:", "SECTOR: ", ""}, {"", "LY:", "LY:%5.1f", kBridge}, {"", "WARP:", "WARP: %.1f", kBridge}, {"", "IMPL:", "IMPL: %.1f", kBridge},
    {"", "DEST:", "DEST: ", kBridge}, {"", "ARR:", "ARR: ", kBridge},
    {"", "Previous conversation", nullptr, kBridge}, {"", "Conversation", "Conversation %d", kBridge}, {"", "No records", nullptr, kBridge},
    {"", "Conf. Lounge", nullptr, kBridge}, {"", "Turbolift", nullptr, kBridge}, {"", "Comms", nullptr, kBridge}, {"", "Tactical", nullptr, kBridge},
    {"", "Astrogation", nullptr, kBridge}, {"", "Computer", nullptr, kBridge}, {"", "Talk to Riker", nullptr, kBridge},
    {"", "Talk to Troi", nullptr, kBridge}, {"", "Talk to Data", nullptr, kBridge}, {"", "Talk to Worf", nullptr, kBridge},
    {"", "Replay Conv", nullptr, kBridge}, {"", "Transporter", nullptr, kBridge}, {"", "Engineering", nullptr, kBridge}, {"", "Holodeck", nullptr, kBridge},
    {"", "Received Hail", nullptr, kBridge}, {"", "Bridge", nullptr, "Received Hail"},
    {"chart", "STARS", nullptr, kChart}, {"chart", "GRID", nullptr, kChart}, {"chart", "FEDERATION", nullptr, kChart}, {"chart", "ROMULAN", nullptr, kChart},
    {"chart", "NEUTRAL", nullptr, kChart}, {"chart", "NEBULA", nullptr, kChart}, {"chart", "NONALIGNED", nullptr, kChart},
    {"chart", "INHABITED", nullptr, kChart}, {"chart", "STARBASES", nullptr, kChart}, {"chart", "ACCESSING ASTROGATION CHARTS", nullptr, kChart},
    {"chart", "NO PLANETS", nullptr, kChart}, {"chart", "UNCHARTED", nullptr, kChart}, {"chart", "UNSCANNED STAR SYSTEM", nullptr, kChart},
    {"chart", "This sector is aligned with the Federation.", nullptr, kChart}, {"chart", "This sector is aligned with the Romulans.", nullptr, kChart},
    {"chart", "This sector is nonaligned.", nullptr, kChart}, {"chart", "This sector is in the Z'Tarnis Nebula.", nullptr, kChart},
    {"chart", "This sector is in the neutral zone.", nullptr, kChart},
    {"engineering", "minutes to repair", "%3.4f minutes to repair", ""}, {"engineering", "100% OPERATIONAL", nullptr, ""},
    {"engineering", "torps", nullptr, kShip}, {"engineering", "loaded", nullptr, kShip}, {"engineering", "sec", nullptr, "loaded"},
    {"engineering", "Shields", nullptr, kShip}, {"engineering", "Repair", nullptr, kShip}, {"engineering", "Power", nullptr, kShip},
    {"engineering", "Nacelles", nullptr, kShip}, {"engineering", "Dorsal Fore", nullptr, kShip}, {"engineering", "Ventral Fore", nullptr, kShip},
    {"engineering", "Dorsal Aft", nullptr, kShip}, {"engineering", "Ventral Aft", nullptr, kShip}, {"engineering", "Port", nullptr, kShip},
    {"engineering", "Starboard", nullptr, kShip}, {"engineering", "Engineering", nullptr, kShip}, {"engineering", "Lateral", nullptr, kShip},
    {"engineering", "Sensors", nullptr, kShip}, {"engineering", "Saucer Lateral", nullptr, kShip}, {"engineering", "Long Range", nullptr, kShip},
    {"engineering", "E.Hull Lateral", nullptr, kShip}, {"engineering", "Lwr Platform", nullptr, kShip}, {"engineering", "Aft Lateral", nullptr, kShip},
    {"engineering", "Phasers", nullptr, kShip}, {"engineering", "Torpedoes", nullptr, kShip}, {"engineering", "Loaded", nullptr, kShip},
    {"engineering", "Dorsal", nullptr, kShip}, {"engineering", "Ventral", nullptr, kShip}, {"engineering", "Forward", nullptr, kShip},
    {"engineering", "Aft", nullptr, kShip}, {"engineering", "Total", nullptr, kShip}, {"engineering", "Tractor Beams", nullptr, kShip},
    {"engineering", "Computer Cores", nullptr, kShip}, {"engineering", "Main", nullptr, kShip}, {"engineering", "Life Support", nullptr, kShip},
    {"engineering", "Port Warp", nullptr, kShip}, {"engineering", "Stb. Warp", nullptr, kShip}, {"engineering", "Main Impulse", nullptr, kShip},
    {"engineering", "Port Impulse", nullptr, kShip}, {"engineering", "Stb. Impulse", nullptr, kShip}, {"engineering", "EPS Pwr Grid", nullptr, kShip},
    {"engineering", "Matter/Antimatter Reactor", nullptr, kShip}, {"engineering", "Reactor Output", nullptr, kShip},
    {"engineering", "Fusion Reactors", nullptr, kShip},
    // Tactical (tactical_text.h): the messages' values become the placeholders
    {"tactical", "Shield {unit} holding at {power}", "Shield %s holding at %4.2f", ""},
    {"tactical", "Shield {unit} penetrated.", "Shield %s penetrated.", ""},
    {"tactical", "Unit {unit} damaged", "Unit %s damaged", ""},
    {"tactical", "Photon torpedo penetrated {unit}", "Photon torpedo penetrated %s\n", ""},
    {"tactical", "Photon penetration of deck {deck}.", "Photon penetration of deck %d.", ""},
    {"tactical", "Photon penetration of ship core.", nullptr, ""},
    {"tactical", "Weapon blast was ineffective.", nullptr, ""},
    {"tactical", "Unit {unit} damaged by photon blast.", "Unit %s damaged by photon blast.", ""},
    {"tactical", "Photon torpedo repelled by {unit}", "Photon torpedo repelled by %s\n", ""},
    {"tactical", "Unit {unit} damaged by concussion.", "Unit %s damaged by concussion.", ""},
    {"tactical", "Shields temporarily offline", nullptr, ""},
    {"tactical", "Phasers offline", nullptr, ""},
    {"tactical", "All major systems offline", nullptr, ""},
    {"tactical", "Warp reactor down", nullptr, ""},
    {"tactical", "Fusion reactor down", nullptr, ""},
    {"tactical", "Time Paused", nullptr, ""},
    {"tactical", "Engaging self-destruct mechanism.", nullptr, ""},
    {"tactical", "Shields raised to 100%", nullptr, ""},
    {"tactical", "SHIP DESTROYED", nullptr, ""},
    {"tactical", "7 seconds until detonation", nullptr, ""},
    {"tactical", "5 seconds until detonation", nullptr, ""},
    {"tactical", "3 seconds until detonation", nullptr, ""},
    {"tactical", "1 seconds until detonation", nullptr, ""},
    {"tactical", "Engaging auto-defenses.", nullptr, ""},
    {"tactical", "Collision Imminent", nullptr, ""},
    {"tactical", "Alien vessel", nullptr, ""},
    {"tactical", "Pwr: {power} MW", "Pwr: %3.2f MW", ""},
    {"tactical", "Chodak Warship", nullptr, kAlien},
    {"tactical", "Romulan Warbird", nullptr, kAlien},
    {"tactical", "Federation Galaxy Class", nullptr, kAlien},
    {"tactical", "Klingon Bird of Prey", nullptr, kAlien},
    {"tactical", "Chodak Probe", nullptr, kAlien},
    {"tactical", "Ferengi Transport", nullptr, kAlien},
    {"tactical", "Federation Starbase", nullptr, kAlien},
    {"tactical", "Garidian Warbird", nullptr, kAlien},
    {"tactical", "Garidian Shuttle", nullptr, kAlien},
    {"tactical", "Nacelle Port", nullptr, kAlien},
    {"tactical", "Nacelle Stb", nullptr, kAlien},
    {"tactical", "High", nullptr, kAlien},
    {"tactical", "Medium", nullptr, kAlien},
    {"tactical", "Low", nullptr, kAlien},
    {"tactical", "On", nullptr, kAlien},
    {"tactical", "Off", nullptr, kAlien},
    {"tactical", "ERROR: F1 cannot be reassigned.", nullptr, ""},
    {"tactical", "ERROR: ESC cannot be reassigned.", nullptr, ""},
    {"tactical", "ERROR: Duplicates not allowed.", nullptr, ""},
    {"tactical", "Gouraud Shading On", nullptr, ""},
    {"tactical", "Texture Mapping On", nullptr, ""},
    {"tactical", "Gouraud Shading Off", nullptr, ""},
    {"tactical", "Texture Mapping Off", nullptr, ""},
    {"tactical", "Up", nullptr, kKeys},
    {"tactical", "Down", nullptr, kKeys},
    {"tactical", "Left", nullptr, kKeys},
    {"tactical", "Right", nullptr, kKeys},
    {"tactical", "Home", nullptr, kKeys},
    {"tactical", "PgUp", nullptr, kKeys},
    {"tactical", "Plus", nullptr, kKeys},
    {"tactical", "Minus", nullptr, kKeys},
    {"tactical", "Enter", nullptr, kKeys},
    {"tactical", "Slash", nullptr, kKeys},
    {"tactical", "Star", nullptr, kKeys},
    {"tactical", "Ins", nullptr, kKeys},
    {"tactical", "Del", nullptr, kKeys},
    {"tactical", "Tab", nullptr, kKeys},
    {"tactical", "End", nullptr, kKeys},
    {"tactical", "PgDn", nullptr, kKeys},
    {"tactical", "Period", nullptr, kKeys},
    {"tactical", "Space", nullptr, kKeys},
    {"tactical", "Pitch Down", nullptr, ""},
    {"tactical", "Pitch Up", nullptr, "Pitch Down"},
    {"tactical", "Roll Left", nullptr, "Pitch Down"},
    {"tactical", "Roll Right", nullptr, "Pitch Down"},
    {"tactical", "Yaw Left", nullptr, "Pitch Down"},
    {"tactical", "Yaw Right", nullptr, "Pitch Down"},
    {"tactical", "Accel", nullptr, "Pitch Down"},
    {"tactical", "Decel", nullptr, "Pitch Down"},
    {"tactical", "Stop", nullptr, "Pitch Down"},
    {"tactical", "Phaser", nullptr, "Pitch Down"},
    {"tactical", "Torpedo", nullptr, "Pitch Down"},
    {"tactical", "View", nullptr, "Pitch Down"},
    {"tactical", "Camera", nullptr, "Pitch Down"},
    {"tactical", "Target", nullptr, "Pitch Down"},
    {"tactical", "Zoom in", nullptr, "Pitch Down"},
    {"tactical", "Zoom out", nullptr, "Pitch Down"},
};

constexpr const char* kUnits[] = {"Deepspace Station", "subspace communications relay", "navigational & scanning buoy", "Starbase", "Outpost"};

// The charts' sentences from the parts the program puts together: "#13" is the 14th text of that part of the program.
struct Sentence {
  const char* id;
  const char* german;
  const char* french;
};
constexpr Sentence kSentences[] = {
    {"This is a class {class} star with an absolute magnitude of {magnitude}.", "#13 {class} #15 {magnitude}.", "#13 #15 {class} #16 {magnitude}."},
    {"This is a class {class} white dwarf with an absolute magnitude of {magnitude}.", "#14 {class} #15 {magnitude}.", "#13 #14 {class} #16 {magnitude}."},
    {"It belongs to a binary star system, with a class {class} sister star of absolute magnitude {magnitude}.", "#16 {class} #17 {magnitude}.",
     "#17 {class} #19 {magnitude}."},
    {"This star is currently unscanned.", "#18", "#20"},
    {"It possesses no planets.", "#19", "#21"},
    {"It possesses 1 planet, which is known to be uninhabited.", "#20 #22", "#22 #24"},
    {"It possesses 1 planet, which is known to be inhabited.", "#20 #23", "#22 #25"},
    {"It possesses {count} planets, neither of which is known to be inhabited.", "#42 {count} #21 #43 #27", "#44 {count} #23 #26"},
    {"It possesses {count} planets, none of which is known to be inhabited.", "#42 {count} #21 #24 #27", "#44 {count} #23 #26"},
    {"It possesses {count} planets, both of which are known to be inhabited.", "#42 {count} #21 #25 #28", "#44 {count} #23 #27 #30"},
    {"It possesses {count} planets, all of which are known to be inhabited.", "#42 {count} #21 #26 #28", "#44 {count} #23 #28 #30"},
    {"It possesses {count} planets, {inhabited} of which is known to be inhabited.", "#42 {count} #21 von denen {inhabited} #27", "#44 {count} #23 {inhabited} #29"},
    {"It possesses {count} planets, {inhabited} of which are known to be inhabited.", "#42 {count} #21 von denen {inhabited} #28", "#44 {count} #23 {inhabited} #30"},
    {"{place} orbits this system.", "{place} #29", "{place} #31"},
    {"This star system has an asteroid belt.", "#30", "#32"},
    {"This is a class {class} moon.", "#31 {class}.", "#33 {class}."},
    {"This is a Federation {unit}.", "{unit} #33", "#35 {unit}."},
    {"Current status of this unit is: Fully Operational.", "#34", "#36"},
    {"Current status of this unit is: Operational -- Awaiting Resupply.", "#35 #37", "#37 #39"},
    {"Current status of this unit is: Partially Operational.", "#35 #38", "#37 #40"},
    {"Current status of this unit is: Non-operational.", "#35 #39", "#37 #41"},
    {"Current status of this unit is: Unknown -- contact lost.  stardate 46254.5.", "#35 #40 #41", "#37 #42 #43"},
    {"Relay destroyed by Romulan fleet.", "#44", "#46"},
    {"Outpost destroyed by Romulan fleet.", "#45", "#47"},
    {"Federation Outpost destroyed by alien invasion force.", "#46", "#48"},
    {"{place}: Gravity, Radiation, & Subspace Distortion danger -- avoid!", "{place}#0 #1", "{place}#0 #1"},
    {"{place}: Reduced sensor range, Hull Erosion danger -- use caution -- possible systems damage in high-gradient areas.", "{place}#2 #3 #4", "{place}: #2 #3 #4"},
    {"{place}: Subspace Distortion danger -- use warp drive with care -- strong warp drive stress, possible coil failure.", "{place}#5 #6 #7", "{place}#5 #6 #7"},
    {"{place}: Extreme Radiation & Subspace Distortion danger -- avoid !", "{place}#8 #9", "{place}#8 #9"},
    {"Known zone of influence: {count} light-year", "#10 {count} #11", "#10 {count} #11"},
    {"Known zone of influence: {count} light-years", "#10 {count} #12", "#10 {count} #12"},
};

// The charts' parts: from the sprite library's last text to the film the program names next.
std::vector<std::string> sentence_parts(const Program& p) {
  const int end = p.find("ROMVADE.FVF");
  int first = end;
  while (first > 0 && p.plain[std::size_t(first - 1)] != "..\\lib\\sprite.cpp") --first;
  if (first <= 0) return {};
  return {p.plain.begin() + first, p.plain.begin() + end};
}

std::string build(std::string_view recipe, const std::vector<std::string>& parts) {
  std::string joined;
  for (std::size_t k = 0; k < recipe.size(); ++k) {
    if (recipe[k] != '#') { joined += recipe[k]; continue; }
    std::size_t n = 0;
    while (k + 1 < recipe.size() && recipe[k + 1] >= '0' && recipe[k + 1] <= '9') n = n * 10 + std::size_t(recipe[++k] - '0');
    if (n < parts.size()) joined += parts[n];
  }
  std::string out;
  for (const char c : joined) if (c != ' ' || (!out.empty() && out.back() != ' ')) out += c;
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

std::string trimmed(std::string s) {
  if (s.rfind('%', 0) == 0) s.erase(0, std::min(s.find(' '), s.size()));  // "%3.4f minutes to repair"
  if (const auto format = s.find('%'); format != s.npos && format + 1 < s.size() && s[format + 1] != ' ') s.resize(format);
  while (!s.empty() && s.back() == ' ') s.pop_back();
  while (!s.empty() && s.front() == ' ') s.erase(0, 1);
  return s;
}

// The German charts' font has its capital umlauts in the places of ] and \.
std::string chart_letters(std::string s) {
  auto capital = [&](std::size_t k) { return k < s.size() && s[k] >= 'A' && s[k] <= 'Z'; };
  for (std::size_t k = 1; k + 1 < s.size(); ++k)
    if ((s[k] == ']' || s[k] == '\\') && capital(k - 1) && capital(k + 1)) s[k] = s[k] == ']' ? '\x99' : '\x8e';
  return s;
}

// "Unit %s damaged" as "Unit {unit} damaged": the values in the order of the English message's placeholders.
std::string message(std::string s, std::string_view id) {
  std::string out;
  for (std::size_t k = 0; k < s.size(); ++k) {
    std::size_t to = k + 1;
    while (s[k] == '%' && to < s.size() && ((s[to] >= '0' && s[to] <= '9') || s[to] == '.')) ++to;
    if (s[k] == '%' && to < s.size() && (s[to] == 's' || s[to] == 'd' || s[to] == 'f')) {
      const std::size_t open = id.find('{'), close = id.find('}');
      if (open == id.npos || close == id.npos) return {};
      out += id.substr(open, close + 1 - open);
      id.remove_prefix(close + 1);
      k = to;
    } else if (s[k] != '\n' && s[k] != ' ') {
      out += s[k];
    } else if (!out.empty() && out.back() != ' ') {
      out += ' ';
    }
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return id.find('{') == id.npos ? out : std::string();
}

GameText label(const std::string& context, std::string text, const std::string& id) {
  return {context == "action" ? "actions.po" : "interface.po", std::move(text), context, {}, "STTNG.OVL:" + context + ":" + id, {}, {}};
}

// The units of the Enterprise and of the other ships, for the templates: in Engineering and in the battle messages.
constexpr const char* kShipUnits[] = {
    "Dorsal fore shield", "Ventral fore shield", "Nacelle port shield", "Lateral shield", "Nacelle starboard shield", "Engineering hull shield",
    "Dorsal aft shield", "Ventral aft shield", "Lateral sensor", "Long range sensor", "E. hull lateral sensor", "Lower platform sensor",
    "Aft lateral sensor", "Dorsal phaser array", "Ventral phaser array", "Fore phaser array", "Aft phaser array", "Port phaser array",
    "Starboard phaser array", "Fore torpedo", "Aft torpedo", "Main tractor", "Fore tractor", "Life support", "Engineering computer core",
    "Port computer core", "Starboard computer core", "Port warp engine", "Starboard warp engine", "Main impulse engine", "Port impulse engine",
    "Starboard impulse engine", "Eps power grid", "Fusion reactor", "Matter/antimatter reactor", "Fore shield", "Port shield", "Dorsal shield",
    "Aft shield", "Starboard shield", "Ventral shield", "Short range sensor", "Forward phaser array", "aft phaser array", "Main tractor array",
    "Computer core", "Warp engines", "Impulse engines", "Batteries", "Matter/Antimatter reactor",
};

// The Enterprise's units (0x162a28, 35) and those of the other ships (0x163f7c, 20): records of 0x9c bytes, each a
// name of up to 32 bytes and then numbers, which are the same in every release.
constexpr std::size_t kUnitSize = 0x9c, kUnitName = 0x20;
std::size_t find_units(const std::vector<std::uint8_t>& b, const std::uint8_t* like, std::size_t count) {
  for (std::size_t at = 0; at + kUnitSize * count <= b.size(); ++at) {
    bool same = true;
    for (std::size_t k = 0; same && k < 4; ++k)
      same = std::memcmp(&b[at + k * kUnitSize + kUnitName], like + k * kUnitSize + kUnitName, kUnitSize - kUnitName) == 0;
    if (same) return at;
  }
  return b.size();
}
std::string unit_name(const std::vector<std::uint8_t>& b, std::size_t at) {
  std::string s;
  for (std::size_t k = 0; k < kUnitName && b[at + k]; ++k) s += char(b[at + k]);
  return s;
}

}  // namespace

std::vector<int> pair_texts(const std::vector<std::string>& a, const std::vector<std::string>& b) {
  std::vector<int> pair(a.size(), -1);
  std::unordered_map<std::string_view, std::vector<int>> where;
  for (std::size_t k = 0; k < b.size(); ++k) where[b[k]].push_back(int(k));
  struct Range { int a0, a1, b0, b1; };
  std::vector<Range> open{{0, int(a.size()), 0, int(b.size())}};
  std::vector<int> run(b.size() + 1), before(b.size() + 1);
  while (!open.empty()) {
    const Range r = open.back();
    open.pop_back();
    if (r.a0 >= r.a1 || r.b0 >= r.b1) continue;
    // the longest run of texts that are the same in both
    int best = 0, best_a = 0, best_b = 0;
    std::fill(before.begin(), before.end(), 0);
    for (int i = r.a0; i < r.a1; ++i) {
      std::fill(run.begin(), run.end(), 0);
      if (const auto it = where.find(a[std::size_t(i)]); it != where.end())
        for (const int j : it->second) {
          if (j < r.b0 || j >= r.b1) continue;
          const int n = run[std::size_t(j) + 1] = before[std::size_t(j)] + 1;
          if (n > best) { best = n; best_a = i - n + 1; best_b = j - n + 1; }
        }
      std::swap(run, before);
    }
    if (best == 0) {
      if (r.a1 - r.a0 == r.b1 - r.b0)
        for (int k = 0; k < r.a1 - r.a0; ++k) pair[std::size_t(r.a0 + k)] = r.b0 + k;
      continue;
    }
    for (int k = 0; k < best; ++k) pair[std::size_t(best_a + k)] = best_b + k;
    open.push_back({r.a0, best_a, r.b0, best_b});
    open.push_back({best_a + best, r.a1, best_b + best, r.b1});
  }
  return pair;
}

std::vector<GameText> program_text_list() {
  std::vector<GameText> out;
  for (const Want& w : kWants) out.push_back(label(w.context, w.id, w.id));
  for (const char* s : language::chart_sentences()) out.push_back(label("chart", s, s));
  for (const char* s : astro::planet_texts()) out.push_back(label("chart", s, s));
  for (const char* s : kUnits) out.push_back(label("chart", s, s));
  for (const char* s : kShipUnits) out.push_back(label("engineering", s, s));
  return out;
}

ProgramTexts pair_program_texts(const std::vector<std::uint8_t>& english, const std::vector<std::uint8_t>& other) {
  ProgramTexts out;
  const Program a = load(english), b = load(other);
  if (a.texts.empty() || b.texts.empty()) return out;
  const std::vector<int> pair = pair_texts(a.plain, b.plain);
  auto put = [&](const std::string& context, const std::string& id, std::string text) {
    if (text.empty()) { ++out.missing; return; }
    out.original.push_back(label(context, id, id));
    out.translated.push_back(label(context, std::move(text), id));
  };
  auto there = [&](std::string_view text, std::string_view after) {
    const int k = a.find(text, after.empty() ? 0 : a.find(after) + 1);
    const int j = k < 0 ? -1 : pair[std::size_t(k)];
    return j < 0 ? std::string() : b.plain[std::size_t(j)];
  };
  for (const Want& w : kWants) {
    if (std::string_view(w.context) == "tactical") {
      put(w.context, w.id, message(there(w.text ? w.text : w.id, w.after), w.id));
      continue;
    }
    std::string text = trimmed(there(w.text ? w.text : w.id, w.after));
    put(w.context, w.id, std::string_view(w.context) == "chart" ? chart_letters(std::move(text)) : std::move(text));
  }
  if (const std::string sector = trimmed(there("Sector ", "")); !sector.empty()) put("chart", "Sector {sector}", sector + " {sector}");
  for (const char* s : astro::planet_texts()) put("chart", s, trimmed(there(s, "")));

  const std::vector<std::string> parts = sentence_parts(b);
  const bool german = parts.size() == 47 && parts[13].rfind("Dies ist", 0) == 0, french = parts.size() == 49 && parts[13].rfind("C'est", 0) == 0;
  for (const Sentence& s : kSentences) put("chart", s.id, german ? build(s.german, parts) : french ? build(s.french, parts) : std::string());

  // the stations' kinds are the last five of their part, whatever that release has before them
  const int last = a.find("Outpost");
  if (last >= 4 && last + 1 < int(pair.size()) && pair[std::size_t(last + 1)] >= 5)
    for (int k = 0; k < 5; ++k) put("chart", kUnits[k], b.plain[std::size_t(pair[std::size_t(last + 1)] - 5 + k)]);

  // The status line. The German program puts the verb last.
  const bool to = b.find("Zu %s %s") >= 0, with = b.find("Mit %s %s") >= 0;
  auto action = [&](const char* id, const std::string& verb, const char* word, bool use) {
    put("action", std::string(id) + " {item}", verb.empty() ? verb : use ? std::string(word) + " {item} " + verb : verb + " {item}");
  };
  action("Look at", there("Look at", ""), "", false);
  action("Walk to", there("Walk to", ""), "Zu", to);
  action("Talk to", there("Talk to", ""), "Mit", with);
  const std::string use = there("Use", "Talk to"), on = there("on", "Use");
  action("Use", use, "", false);
  put("action", "Use {item} on {target}", use.empty() || on.empty() ? std::string() : use + " {item} " + on + " {target}");

  auto units = [&](std::string_view first, std::size_t count) {
    const auto& d = a.data.bytes;
    const std::string name(first.data(), first.size() + 1);  // with its zero
    const std::size_t at = std::size_t(std::search(d.begin(), d.end(), name.begin(), name.end()) - d.begin());
    if (at + kUnitSize * count > d.size()) return;
    const std::size_t same = find_units(b.data.bytes, &d[at], count);
    if (same >= b.data.bytes.size()) return;
    std::map<std::string, std::string> meant;
    std::set<std::string> twice;  // one name for two units (the German "Unterer Schild"): neither is taken
    for (std::size_t k = 0; k < count; ++k) {
      const auto [it, fresh] = meant.emplace(unit_name(b.data.bytes, same + k * kUnitSize), unit_name(d, at + k * kUnitSize));
      if (!fresh && it->second != unit_name(d, at + k * kUnitSize)) twice.insert(it->first);
    }
    for (std::size_t k = 0; k < count; ++k)
      if (const std::string text = unit_name(b.data.bytes, same + k * kUnitSize); !twice.contains(text))
        put("engineering", unit_name(d, at + k * kUnitSize), text);
  };
  units("Dorsal fore shield", 35);
  units("Fore shield", 20);
  return out;
}

}  // namespace afu
