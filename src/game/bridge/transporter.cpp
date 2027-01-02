// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/bridge/transporter.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "afu/away/load.h"
#include "afu/away/panel.h"
#include "afu/away/speech.h"

namespace afu::bridge {
namespace {

namespace spr = sprite::spr;
using away::Actor;

std::int16_t r16(std::span<const std::uint8_t> s, std::size_t at) { std::int16_t v; std::memcpy(&v, &s[at], 2); return v; }
std::int32_t r32(std::span<const std::uint8_t> s, std::size_t at) { std::int32_t v; std::memcpy(&v, &s[at], 4); return v; }
void w16(std::span<std::uint8_t> s, std::size_t at, int v) { const std::int16_t x = std::int16_t(v); std::memcpy(&s[at], &x, 2); }
std::int32_t shown(std::span<const std::uint8_t> s, std::size_t at) {
  const std::int32_t v = r16(s, at);
  return (s[spr::kFlags] & spr::kScaled) ? (v * r32(s, spr::kScale) + 0x80) >> 8 : v;
}

// 0x160f6c: the pads' click boxes (x, y, 0x32 x 0x91), where the crew stand (+8, +0xc) and their size (+0x10)
struct PadData { int x, y, sx, sy, size; };
constexpr PadData kPads[4] = {{225, 85, 250, 231, 240}, {378, 85, 404, 231, 240}, {276, 87, 300, 229, 236}, {327, 87, 348, 229, 236}};
// 0x161324: the crew's walking sprites by object id; 0x16125c: their "ready" voices (fe09%04x.vac)
constexpr const char* kCrewSprites[9] = {"Picard.spt", "Riker.spt", "Data.spt", "Troi.spt", "Worf.spt",
                                         "Crusher.spt", "Laforge.spt", "fedmale.spt", "fedfmale.spt"};
constexpr int kCrewVoices[9] = {0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xbc, 0xbb};
// 0x161280: the rows' tops (five rows and the end)
constexpr int kRows[6] = {300, 323, 346, 369, 392, 415};
// 0x161298 / 0x1612ac: the kit slots' left edges (four left of the arrows, four right)
constexpr int kKitX[10] = {71, 125, 179, 233, 286, 357, 411, 465, 519, 572};
int kit_x(int slot) { return slot < 4 ? kKitX[slot] : kKitX[slot + 1]; }
// 0x1612c0: where each mission's place is on the map (mission 0 and 1: nowhere)
constexpr int kTargets[9][2] = {{418, 415}, {418, 415}, {213, 339}, {272, 343}, {104, 356}, {302, 373}, {213, 339}, {177, 326}, {302, 373}};

struct Box { int x0, y0, x1, y1; };
bool inside(const Box& b, int x, int y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }
// 0x688b0: the lower window's parts (its children are placed from (0, 0x120))
constexpr Box kListUp{0xd2, 0x167, 0x101, 0x17e}, kListDown{0xd2, 0x17f, 0x101, 0x196};
constexpr Box kShowLists{7, 0x12c, 0x34, 0x16b}, kShowMap{7, 0x167, 0x34, 0x1a6};
constexpr Box kIconBox{0xd0, 0x125, 0x104, 0x159}, kIconCover{0xcb, 0x127, 0xff, 0x158};
constexpr Box kLever{0x1a2, 0x123, 0x21e, 0x197};
constexpr Box kKit{0x47, 0x1a8, 0x23a, 0x1d7};
constexpr Box kKitLeft{0x129, 0x1a8, 0x140, 0x1dc}, kKitRight{0x141, 0x1a8, 0x15a, 0x1dc};
Box crew_row(int k) { return {0x107, k * 0x17 + 0x12c, 399, k * 0x17 + 0x142}; }
Box equip_row(int k) { return {0x3c, k * 0x17 + 0x12c, 0xc4, k * 0x17 + 0x142}; }

constexpr std::int32_t kIconDepth = 1 << 30;
constexpr int kNever = -(1 << 30);
constexpr std::uint8_t kClear = 0x80;  // ClearRows' colour

void show(Actor& a) { a.s[spr::kFlags] |= spr::kVisible; }
bool visible(const Actor& a) { return a.s[spr::kFlags] & spr::kVisible; }
bool walking(const Actor& a) { return a.path.has_value(); }  // 0x3cc3c

void fill(sprite::Canvas& c, int x0, int y0, int x1, int y1, std::uint8_t v) {  // ClearRows (inclusive)
  for (int y = std::max(0, y0); y <= std::min(479, y1); ++y)
    for (int x = std::max(0, x0); x <= std::min(639, x1); ++x) c.put(x, y, v);
}

void sound(Transporter& t, away::LoadedRoom& r, const char* name, int volume = 0x7fff) {
  if (!r.room.sounds) return;
  if (const std::uint32_t h = r.room.sounds->play_file(name, 0, volume)) t.sounds.push_back(h);
}

int new_actor(Transporter& t, away::LoadedRoom& r, const std::string& file) {
  const int f = r.bank->load(file);
  if (f < 0) return -1;
  t.stage.actors.push_back(away::make_actor(*r.bank, f, r.room.clock));
  return int(t.stage.actors.size()) - 1;
}

int icon_for(Transporter& t, away::LoadedRoom& r, std::int32_t id) {  // 0x23ce6(0x1cb23(id), 0), hidden
  const std::string file = away::icon_file(r, id);
  const int f = r.bank->load(file);
  if (f < 0) return -1;
  Actor a = away::make_actor(*r.bank, f, r.room.clock);
  away::start_animation(*r.bank, a, 0x4e);
  a.depth = kIconDepth;  // drawn on their own, not with the room's sprites
  t.stage.actors.push_back(std::move(a));
  return int(t.stage.actors.size()) - 1;
}

std::string fit(const Font& f, std::string s) {  // 0x6a0f9: shortened until narrower than 0x96
  while (!s.empty() && away::text_width(f, s) >= 0x96) pop_letter(s);
  return s;
}

// ---------------------------------------------------------------- moving things between the lists

void equip_to_kit(Transporter& t, int index, bool player) {  // 0x662a2
  if (index < 0 || index >= int(t.equip.size())) return;
  t.kit_top = std::max(0, int(t.kit.size()) - 8);
  const TransporterItem item = t.equip[std::size_t(index)];
  if (player) {
    if (item.id == 0x7004) t.med_tricorder = true;
    else if (item.id == 0x7000) t.med_kit = true;
  }
  t.equip.erase(t.equip.begin() + index);
  t.kit.push_back(item);
  const int n = int(t.equip.size());
  if (n <= t.equip_top + 4) t.equip_top = std::max(0, n - 5);
  if (n <= t.equip_sel) t.equip_sel = n - 1;
  if (n == 0) t.drag_index = t.crew_top;
}

void kit_to_equip(Transporter& t, int index, bool player) {  // 0x66442
  if (index < 0 || index >= int(t.kit.size())) return;
  t.kit_top = std::max(0, int(t.kit.size()) - 10);
  const TransporterItem item = t.kit[std::size_t(index)];
  if (player) {
    if (item.id == 0x7004) t.med_tricorder = true;
    else if (item.id == 0x7000) t.med_kit = true;
  }
  t.equip.push_back(item);
  t.kit.erase(t.kit.begin() + index);
}

void equip_id_to_kit(Transporter& t, std::int32_t id) {  // 0x663e5
  for (std::size_t k = 0; k < t.equip.size(); ++k)
    if (t.equip[k].id == id) return equip_to_kit(t, int(k), false);
}
void kit_id_to_equip(Transporter& t, std::int32_t id) {  // 0x66541
  for (std::size_t k = 0; k < t.kit.size(); ++k)
    if (t.kit[k].id == id) return kit_to_equip(t, int(k), false);
}

void crew_to_pad(Transporter& t, away::LoadedRoom& r, int index, int pad) {  // 0x6659e
  if (index < 0 || index >= int(t.crew.size()) || pad < 0 || pad > 3) return;
  const TransporterItem item = t.crew[std::size_t(index)];
  t.crew.erase(t.crew.begin() + index);
  t.team.push_back(item);
  const int n = int(t.crew.size());
  if (n <= t.crew_top + 4) t.crew_top = std::max(0, n - 5);
  if (n <= t.crew_sel) t.crew_sel = n - 1;
  TransporterPad& p = t.pads[std::size_t(pad)];
  p.on = item.id;
  p.walking_in = false;
  if (t.mission != 6 && item.id >= 0 && item.id < 9) {
    const int a = new_actor(t, r, kCrewSprites[item.id]);
    p.actor = a;
    if (a >= 0) {
      Actor& s = t.stage.actors[std::size_t(a)];
      away::move_to(s, kPads[pad].sx, kPads[pad].sy);
      away::set_size(s, kPads[pad].size);
      away::start_animation(*r.bank, s, 0x18);
      s.depth = -kPads[pad].sy;
    }
  }
  if (item.id == 5) {  // Crusher takes her medical kit unless the player moved it
    if (!t.med_tricorder) equip_id_to_kit(t, 0x7004);
    if (!t.med_kit) equip_id_to_kit(t, 0x7000);
  }
}

void pad_to_crew(Transporter& t, int pad) {  // 0x6678a
  TransporterPad& p = t.pads[std::size_t(pad)];
  const std::int32_t id = p.on != -1 ? p.on : p.leaving;
  for (std::size_t k = 0; k < t.team.size(); ++k)
    if (t.team[k].id == id) {
      t.crew.push_back(t.team[k]);
      t.team.erase(t.team.begin() + std::ptrdiff_t(k));
      break;
    }
  p.on = p.leaving = -1;
  p.walking_in = false;
  if (p.actor >= 0) away::hide(t.stage.actors[std::size_t(p.actor)]);
  p.actor = -1;
  if (id == 5) {
    if (!t.med_tricorder) kit_id_to_equip(t, 0x7004);
    if (!t.med_kit) kit_id_to_equip(t, 0x7000);
  }
}

// ---------------------------------------------------------------- the door and walking

void open_door(Transporter& t, away::LoadedRoom& r) {  // 0x66154 (the wait is done by the callers)
  if (t.door_state == 1 || t.door < 0) return;
  away::start_animation(*r.bank, t.stage.actors[std::size_t(t.door)], 1);
  sound(t, r, "dooropen.rac", 0x7fff / 2);
  t.door_state = 1;
}
void close_door(Transporter& t, away::LoadedRoom& r) {  // 0x661f2
  if (t.door_state == 3 || t.door < 0) return;
  away::start_animation(*r.bank, t.stage.actors[std::size_t(t.door)], 3);
  sound(t, r, "doorclos.mac", 0x7fff / 2);
  t.door_state = 3;
}
bool door_moving(const Transporter& t) {
  return t.door >= 0 && !(t.stage.actors[std::size_t(t.door)].s[spr::kFlags] & spr::kStopped);
}

void start_path(Actor& a, away::SpriteBank& bank, std::vector<away::PathPoint> pts) {  // 0x24b72 (mode 0)
  if (pts.size() < 2) return;
  away::Path p;
  std::span<std::uint8_t> s = a.s;
  p.x = std::int16_t(r16(s, spr::kX) - shown(s, spr::kHotX));
  p.y = std::int16_t(r16(s, spr::kY) - shown(s, spr::kHotY));
  p.points = std::move(pts);
  p.index = 1;
  p.points[0].x = p.x;
  p.points[0].y = p.y;
  p.points[0].size = std::int16_t(r32(s, spr::kScale));
  a.path = std::move(p);
  away::start_animation(bank, a, a.path->points[1].direction);
}

void begin_walk_in(Transporter& t, away::LoadedRoom& r, int pad) {  // 0x66995(pad, 1) once the door is open
  TransporterPad& p = t.pads[std::size_t(pad)];
  if (p.actor < 0) return;
  const bool right = pad == 1 || pad == 3;
  const int d3 = right ? 3 : 0, d45 = right ? 3 : 9;
  const int mx = (kPads[pad].sx - 326) / 2 + 326, my = (kPads[pad].sy - 243) / 2 + 243 - 5;
  start_path(t.stage.actors[std::size_t(p.actor)], *r.bank,
             {{38, 289, 0, 0, 256}, {290, 277, 3, 0, 256}, {326, 248, 3, 0, 256}, {326, 243, std::int16_t(d3), 0, 256},
              {mx, my, std::int16_t(d45), 0, 244}, {kPads[pad].sx, kPads[pad].sy, std::int16_t(d45), 0, std::int16_t(kPads[pad].size)}});
  p.walking_in = true;
}

void walk_in(Transporter& t, away::LoadedRoom& r, int pad) {  // 0x66995(pad, 1)
  TransporterPad& p = t.pads[std::size_t(pad)];
  if (p.actor < 0) return;
  away::move_to(t.stage.actors[std::size_t(p.actor)], 38, 289);
  p.walking_in = true;
  if (t.door_state != 1) {
    open_door(t, r);
    t.walk_queue.push_back(pad);
  } else if (door_moving(t)) {
    t.walk_queue.push_back(pad);
  } else {
    begin_walk_in(t, r, pad);
  }
}

void walk_off(Transporter& t, away::LoadedRoom& r, int pad) {  // 0x66995(pad, 0)
  TransporterPad& p = t.pads[std::size_t(pad)];
  if (p.actor < 0) return;
  Actor& a = t.stage.actors[std::size_t(p.actor)];
  away::start_animation(*r.bank, a, 0);
  away::move_to(a, kPads[pad].sx, kPads[pad].sy);
  const std::int16_t d1 = (pad == 1 || pad == 3) ? 9 : 3;
  start_path(a, *r.bank, {{kPads[pad].sx, kPads[pad].sy, 0, 0, std::int16_t(kPads[pad].size)}, {326, 248, d1, 0, 244},
                          {290, 277, 9, 0, 256}, {38, 289, 9, 0, 256}});
}

// ---------------------------------------------------------------- the map

void show_map(Transporter& t, away::LoadedRoom& r, bool on, bool clicked) {  // 0x68355
  if (clicked) sound(t, r, "level21.mac");
  if (t.scan_sound && r.room.sounds) r.room.sounds->free(t.scan_sound);
  t.scan_sound = 0;
  t.map = on;
  if (!on) {
    for (int a : {t.beam_h, t.beam_v, t.blip, t.tmaps})
      if (a >= 0) away::hide(t.stage.actors[std::size_t(a)]);
    return;
  }
  const int m = std::clamp(t.mission == -1 ? 0 : t.mission, 0, 8);
  if (t.tmaps < 0) {
    t.tmaps = new_actor(t, r, "tmaps.spr");
    t.beam_v = new_actor(t, r, "beamvert.spr");
    t.beam_h = new_actor(t, r, "beamhori.spr");
    t.blip = new_actor(t, r, "tranblip.spr");
    if (t.tmaps >= 0) t.stage.actors[std::size_t(t.tmaps)].depth = -1005;  // SetField10AndFlag
    if (t.blip >= 0) t.stage.actors[std::size_t(t.blip)].depth = -1006;
    for (int a : {t.beam_h, t.beam_v})
      if (a >= 0) {
        t.stage.actors[std::size_t(a)].depth = -1007;
        away::start_animation(*r.bank, t.stage.actors[std::size_t(a)], 0);
      }
  }
  for (int a : {t.blip, t.beam_v, t.beam_h})
    if (a >= 0) away::hide(t.stage.actors[std::size_t(a)]);
  if (t.beam_h >= 0) {
    Actor& a = t.stage.actors[std::size_t(t.beam_h)];
    away::start_animation(*r.bank, a, 0);
    away::move_to(a, 0xeb, 0x129);
    show(a);
  }
  if (t.beam_v >= 0) {
    Actor& a = t.stage.actors[std::size_t(t.beam_v)];
    away::start_animation(*r.bank, a, 0);
    away::move_to(a, 0x33, 0x19e);
    show(a);
  }
  if (t.tmaps >= 0) {
    Actor& a = t.stage.actors[std::size_t(t.tmaps)];
    away::start_animation(*r.bank, a, m);
    show(a);
  }
  t.y_done = t.x_done = false;
  t.scan_y = 0x129;
  t.scan_x = 0x33;
  t.target_x = kTargets[m][0];
  t.target_y = kTargets[m][1];
  t.scan_due = r.room.clock;
  if (r.room.sounds) t.scan_sound = r.room.sounds->play_file("scann.mac", 0, 0x7fff / 3);
  if (t.target_y == kTargets[0][1]) t.voice_start = "fe0900b0.vac";
}

}  // namespace

// ---------------------------------------------------------------- opening and closing

bool open_transporter(Transporter& t, away::LoadedRoom& r, const std::vector<std::int32_t>& crew,
                      const std::vector<std::int32_t>& equipment, int mission, int difficulty, const TransporterIo& io) {
  t = Transporter{};
  if (auto f = away::find_game_file(r.folders, "transp.mrg"))
    if (auto p = parse_mrg(*f)) t.pics = std::move(*p);
  if (t.pics.size() < 0x12) return false;
  t.stage.clock = r.room.clock;
  t.stage.sounds = r.room.sounds;
  t.mission = mission;
  t.name_of = io.name;
  t.health_of = io.health;
  t.difficulty = difficulty;
  for (std::int32_t id : equipment) t.equip.push_back({id, icon_for(t, r, id)});  // 0x6a163
  for (std::int32_t id : crew) t.crew.push_back({id, icon_for(t, r, id)});
  // 0x688b0: the doors (tdoor.spr in front of everything, trnsdoor.spr the one that opens)
  t.tdoor = new_actor(t, r, "tdoor.spr");
  if (t.tdoor >= 0) {
    away::start_animation(*r.bank, t.stage.actors[std::size_t(t.tdoor)], 0);
    t.stage.actors[std::size_t(t.tdoor)].depth = -1000;
  }
  t.door = new_actor(t, r, "trnsdoor.spr");
  if (t.door >= 0) {
    away::start_animation(*r.bank, t.stage.actors[std::size_t(t.door)], 0);
  }
  t.open = true;
  show_map(t, r, true, false);
  // 0x6a559: the phaser and the tricorder always go; with somewhere to go, the mission's crew and kit
  equip_id_to_kit(t, 0x7003);
  equip_id_to_kit(t, 0x7001);
  t.locations = !(mission == -1 || mission == 0);
  if (t.locations && difficulty != 2) {
    for (std::int32_t id : mission_kit(mission).crew) t.auto_crew.push_back(id);
    t.auto_energize = difficulty == 0;
  }
  return true;
}

std::vector<away::Actor> transporter_pad_sprites(Transporter& t) {
  std::vector<away::Actor> out;
  for (const auto& p : t.pads)
    if (p.on != -1 && p.actor >= 0) {
      out.push_back(t.stage.actors[std::size_t(p.actor)]);
      away::hide(t.stage.actors[std::size_t(p.actor)]);
    }
  return out;
}

TransporterLists close_transporter(Transporter& t, away::LoadedRoom& r) {
  TransporterLists out;
  for (const auto& i : t.crew) out.crew.push_back(i.id);
  for (const auto& i : t.team) {
    out.team.push_back(i.id);
    int pad = -1;
    for (int k = 0; k < 4; ++k)
      if (t.pads[std::size_t(k)].on == i.id && t.pads[std::size_t(k)].actor >= 0) pad = k;
    out.team_pads.push_back(pad);
  }
  for (const auto& i : t.kit) out.kit.push_back(i.id);
  for (const auto& i : t.equip) out.equipment.push_back(i.id);
  if (r.room.sounds) {
    if (t.scan_sound) r.room.sounds->free(t.scan_sound);
    for (std::uint32_t h : t.sounds) r.room.sounds->free(h);
  }
  t.scan_sound = 0;
  t.sounds.clear();
  t.open = false;
  return out;
}

// 0x16119c: each mission's crew (difficulty 0 and 1 put them on the pads) and kit (+0x14)
const MissionKit& mission_kit(int mission) {
  static const MissionKit kKits[8] = {
      {{}, {}},
      {{0, 2, 6, 7}, {0x7004, 0x50114, 0x50116, 0x2010c, 0x20112, 0x2012a, 0x20404, 0x20405, 0x20a1b, 0x20a1a, 0x2120a}},
      {{2, 4, 3, 5}, {0x7000, 0x7004, 0x3050c, 0x30414, 0x30418, 0x30419, 0x30417, 0x30100, 0x30617, 0x30612, 0x30618,
                      0x3070e, 0x3070f, 0x30711, 0x30719, 0x30806, 0x30807, 0x30808, 0x30809, 0x30426, 0x30427, 0x30428}},
      {{1, 4, 5, 6}, {0x7000, 0x7004, 0x40701, 0x40704, 0x40705, 0x40708, 0x40709, 0x4070a}},
      {{1, 2, 3, 6}, {0x50d06, 0x50d07, 0x50d08, 0x50d09, 0x50d0a, 0x50d0b, 0x50d0c, 0x50d0d, 0x5050b, 0x5060d,
                      0x5060e, 0x5060f, 0x5044a, 0x5044b, 0x5044c, 0x5044d, 0x5090f, 0x50114, 0x50116}},
      {{0, 2, 4, 8}, {}},
      {{0, 2, 6, 3}, {0x50114, 0x50116}},
      {{0, 2, 4, 3}, {0x50d06, 0x50d07, 0x50d08, 0x50d09, 0x50d0a, 0x50d0b, 0x50d0c, 0x50d0d, 0x5050b, 0x5060d,
                      0x5060e, 0x5060f, 0x5044a, 0x5044b, 0x5044c, 0x5044d, 0x5090f, 0x50114, 0x50116}},
  };
  static const MissionKit kNone;
  return mission >= 1 && mission <= 8 ? kKits[mission - 1] : kNone;
}

namespace {

bool busy(const Transporter& t) {
  return !t.auto_crew.empty() || t.auto_pad >= 0 || t.voice_pad >= 0 || t.door_menu != 0 || t.energize_y >= 0 ||
         t.result >= 0;
}

std::array<int, 4> box_of(const Actor& a) {  // the sprite's box on the screen (x0, y0, x1, y1)
  const int w = r16(a.s, spr::kShownW), h = r16(a.s, spr::kShownH);
  const int x = r16(a.s, spr::kX) - w / 2, y = r16(a.s, spr::kY) - h;
  return {x, y, x + w - 1, y + h - 1};
}
bool on_sprite(const Transporter& t, int a, int x, int y) {
  if (a < 0) return false;
  const Actor& s = t.stage.actors[std::size_t(a)];
  if (!visible(s)) return false;
  const auto b = box_of(s);
  return x >= b[0] && x <= b[2] && y >= b[1] && y <= b[3];
}

void arrows_off(const Transporter& t, bool& up, bool& down) {  // 0x66bdd
  const int sel = t.focus == 0x10b ? t.crew_sel : t.equip_sel;
  const int n = int(t.focus == 0x10b ? t.crew.size() : t.equip.size());
  if (sel == 0) {
    up = true;
    down = n < 2;
  } else {
    up = false;
    down = n - 1 == sel;
  }
}

void scroll_up(Transporter& t, away::LoadedRoom& r) {  // 0x67015
  bool click = false;
  if (t.focus == 0x10b) {
    if (t.crew_sel == t.crew_top) {
      if (t.crew_top > 0) { click = true; --t.crew_sel; --t.crew_top; }
    } else { click = true; --t.crew_sel; }
  } else {
    if (t.equip.empty()) { t.focus = 0x10b; return; }
    if (t.equip_sel == t.equip_top) {
      if (t.equip_top > 0) { click = true; --t.equip_sel; --t.equip_top; }
    } else { click = true; --t.equip_sel; }
  }
  if (click) sound(t, r, "softbop.mac");
}

void scroll_down(Transporter& t, away::LoadedRoom& r) {  // 0x670f8
  bool click = false;
  if (t.focus == 0x10b) {
    const int n = int(t.crew.size());
    if (t.crew_top + 4 == t.crew_sel) {
      if (t.crew_sel < n - 1) { click = true; ++t.crew_sel; ++t.crew_top; }
    } else if (t.crew_sel < n - 1) { click = true; ++t.crew_sel; }
  } else {
    if (t.equip.empty()) { t.focus = 0x10b; return; }
    const int n = int(t.equip.size());
    if (t.equip_top + 4 == t.equip_sel) {
      if (t.equip_sel < n - 1) { click = true; ++t.equip_sel; ++t.equip_top; }
    } else if (t.equip_sel < n - 1) { click = true; ++t.equip_sel; }
  }
  if (click) sound(t, r, "softbop.mac");
}

void begin_drag(Transporter& t, int kind, int index, int x, int y) {
  t.drag_kind = kind;
  t.drag_index = index;
  t.press_x = x;
  t.press_y = y;
  t.drag_shown = false;
}

void crew_press(Transporter& t, away::LoadedRoom& r, int row, int x, int y, const TransporterIo& io) {  // 0x67569
  if (row < 0 || row >= int(t.crew.size())) return;
  sound(t, r, "beep14.mac");
  t.focus = 0x10b;
  if (r.room.clock - t.click_crew < 0x7d) {
    for (int k = 0; k < 4; ++k)
      if (t.pads[std::size_t(k)].on == -1 && t.pads[std::size_t(k)].leaving == -1) {
        const int index = t.crew_top + row;
        if (index < int(t.crew.size())) {
          const std::int32_t id = t.crew[std::size_t(index)].id;
          char name[16];
          std::snprintf(name, sizeof name, "fe09%04x.vac", id >= 0 && id < 9 ? kCrewVoices[id] : 0);
          if (io.voice) io.voice(name);
          t.voice_pad = k;  // 0x43197(name, 1): stepping on once the voice is over
          t.voice_index = index;
        }
        break;
      }
    t.click_crew = kNever;
  } else {
    if (t.crew_top + row < int(t.crew.size())) t.crew_sel = t.crew_top + row;
    begin_drag(t, 0, t.crew_top + row, x, y);
    t.click_crew = r.room.clock;
  }
}

void equip_press(Transporter& t, away::LoadedRoom& r, int row, int x, int y) {  // 0x67449
  if (row < 0 || row >= int(t.equip.size())) return;
  sound(t, r, "beep14.mac");
  t.focus = 0x32;
  if (r.room.clock - t.click_equip < 0x7d) {
    if (!t.equip.empty()) equip_to_kit(t, t.equip_top + row, true);
    t.click_equip = kNever;
  } else {
    if (t.equip_top + row < int(t.equip.size())) t.equip_sel = t.equip_top + row;
    begin_drag(t, 1, t.equip_top + row, x, y);
    t.click_equip = r.room.clock;
  }
}

void pad_press(Transporter& t, away::LoadedRoom& r, int pad, int x, int y) {  // 0x677bf
  TransporterPad& p = t.pads[std::size_t(pad)];
  if (p.on == -1) return;
  if (r.room.clock - t.click_pad < 0x7d) {
    if (p.actor < 0 || !walking(t.stage.actors[std::size_t(p.actor)])) {
      walk_off(t, r, pad);
      p.leaving = p.on;
      p.on = -1;
    }
    t.click_pad = kNever;
  } else {
    begin_drag(t, 2, pad, x, y);
    t.click_pad = r.room.clock;
  }
}

void kit_press(Transporter& t, away::LoadedRoom& r, int x, int y) {  // 0x678c0
  int slot = -1;
  for (int k = 0; k < 4; ++k)
    if (kKitX[k] <= x && x < kKitX[k + 1]) slot = k;
  for (int k = 0; k < 4; ++k)
    if (kKitX[k + 5] <= x && x < kKitX[k + 6]) slot = k + 4;
  if (slot == -1 || slot >= int(t.kit.size())) return;
  sound(t, r, "beep14.mac");
  if (r.room.clock - t.click_kit < 0x7d) {
    kit_to_equip(t, t.kit_top + slot, true);
    t.click_kit = kNever;
  } else {
    begin_drag(t, 3, slot, x, y);
    t.click_kit = r.room.clock;
  }
}

std::int32_t dragged_id(const Transporter& t) {
  auto nth = [&](const std::vector<TransporterItem>& v) { return t.drag_index >= 0 && t.drag_index < int(v.size()) ? v[std::size_t(t.drag_index)].id : -1; };
  switch (t.drag_kind) {
    case 0: return nth(t.crew);
    case 1: return nth(t.equip);
    case 2: return t.drag_index >= 0 && t.drag_index < 4 ? t.pads[std::size_t(t.drag_index)].on : -1;
    case 3: return nth(t.kit);
  }
  return -1;
}

void health_bar(sprite::Canvas& c, int x, int y, int health, int stun) {  // 0x36e54
  for (int band = 0; band < 25; ++band) {
    const int threshold = 100 - (band * 2 * 100) / 50;
    for (int k = 0; k < 5; ++k) {
      std::uint8_t v;
      if (health < threshold) v = 132;
      else if (stun < threshold) v = 196;
      else v = (k == 0 || k == 4) ? 162 : 163;
      c.put(x + k, y + band * 2, v);
      c.put(x + k, y + 1 + band * 2, 128);
    }
  }
}

void draw_at(sprite::Canvas& c, away::LoadedRoom& r, Actor& a, int x, int y) {
  away::move_to(a, x, y);
  show(a);
  sprite::draw_sprite(c, a.s, *r.bank);
}

}  // namespace

void transporter_tick(Transporter& t, away::LoadedRoom& r, const TransporterIo& io) {
  if (!t.open) return;
  t.stage.clock = r.room.clock;
  away::update(t.stage, *r.bank);
  if (r.room.sounds)
    std::erase_if(t.sounds, [&](std::uint32_t h) {
      if (r.room.sounds->playing(h)) return false;
      r.room.sounds->free(h);
      return true;
    });
  if (!t.voice_start.empty()) {
    if (io.voice) io.voice(t.voice_start);
    t.voice_start.clear();
  }
  // the crew member said he is ready: on the pad, walking in from the door (0x67569)
  if (t.voice_pad >= 0 && !(io.voice_busy && io.voice_busy())) {
    const int pad = t.voice_pad;
    t.voice_pad = -1;
    crew_to_pad(t, r, t.voice_index, pad);
    walk_in(t, r, pad);
  }
  // 0x6a559: the mission's crew on the pads (shown as each walks in, after 20 pictures of the one before)
  if (!t.auto_crew.empty() && t.auto_pad < 0 && t.auto_last == -1) {
    int pad = 0;
    for (std::int32_t id : t.auto_crew)
      for (std::size_t k = 0; k < t.crew.size(); ++k)
        if (t.crew[k].id == id) {
          crew_to_pad(t, r, int(k), pad);
          if (t.pads[std::size_t(pad)].actor >= 0) {
            away::hide(t.stage.actors[std::size_t(t.pads[std::size_t(pad)].actor)]);
            ++pad;
          }
          break;
        }
    t.auto_crew.clear();
    for (int k = 0; k < pad; ++k) t.auto_crew.push_back(k);
    t.auto_last = 0;
    if (t.auto_crew.empty()) t.auto_last = -2;
  }
  if (t.auto_pad >= 0) {
    const TransporterPad& p = t.pads[std::size_t(t.auto_pad)];
    const Actor* a = p.actor >= 0 ? &t.stage.actors[std::size_t(p.actor)] : nullptr;
    const int frames = a ? r32(a->s, spr::kFrameCount) : 0;
    if (!a) t.auto_pad = -1;
    else if (std::find(t.walk_queue.begin(), t.walk_queue.end(), t.auto_pad) != t.walk_queue.end()) {
      // still waiting at the door for it to open: the next one waits too (the 20 pictures count from
      // when this one starts walking)
    } else if (frames != t.auto_frames) {
      t.auto_frames = frames;
      if (t.auto_last > 0x13 || !walking(*a)) t.auto_pad = -1;
      ++t.auto_last;
    }
  }
  if (t.auto_pad < 0 && t.auto_last >= 0 && !t.auto_crew.empty()) {
    t.auto_pad = t.auto_crew.front();
    t.auto_crew.erase(t.auto_crew.begin());
    const TransporterPad& p = t.pads[std::size_t(t.auto_pad)];
    show(t.stage.actors[std::size_t(p.actor)]);
    walk_in(t, r, t.auto_pad);
    t.auto_frames = -1;
    t.auto_last = 0;
  } else if (t.auto_pad < 0 && (t.auto_last >= 0 || t.auto_last == -2) && t.auto_crew.empty()) {
    for (std::int32_t id : mission_kit(t.mission).kit)
      for (std::size_t k = 0; k < t.equip.size(); ++k)
        if (t.equip[k].id == id) {
          equip_to_kit(t, int(k), true);
          break;
        }
    t.auto_last = -3;
  }
  // 0x69ae4: before the sliders go up, everyone on the pads has stopped walking (the last one may
  // still be on the way when 0x6a559 lets the next one go)
  bool still_walking = !t.walk_queue.empty();
  for (const auto& p : t.pads)
    if (p.actor >= 0 && walking(t.stage.actors[std::size_t(p.actor)])) still_walking = true;
  if (t.auto_energize && t.auto_last == -3 && !still_walking &&
      (!t.map || (t.blip >= 0 && visible(t.stage.actors[std::size_t(t.blip)])))) {
    t.auto_energize = false;
    bool anyone = false;
    for (const auto& p : t.pads) anyone |= p.on != -1;
    if (anyone) {
      t.energize_y = 0x18c;
      t.energize_due = r.room.clock + 3;
      if (r.room.sounds) t.energize_sound = r.room.sounds->play_file("trnscnfm.rac", 0, 0x7fff);
    }
  }
  // walkers waiting for the door
  if (!t.walk_queue.empty() && t.door_state == 1 && !door_moving(t)) {
    for (int p : t.walk_queue) begin_walk_in(t, r, p);
    t.walk_queue.clear();
  }
  // 0x668f5: arrived on the pad (standing), or off it (back in the list)
  for (int k = 0; k < 4; ++k) {
    TransporterPad& p = t.pads[std::size_t(k)];
    if (p.actor < 0) continue;
    Actor& a = t.stage.actors[std::size_t(p.actor)];
    if (walking(a) || std::find(t.walk_queue.begin(), t.walk_queue.end(), k) != t.walk_queue.end()) continue;
    if (p.on != -1) {
      if (p.walking_in) {
        p.walking_in = false;
        away::start_animation(*r.bank, a, 0x18);
      }
    } else if (p.leaving != -1) {
      pad_to_crew(t, k);
    }
  }
  // 0x6810a: the scan
  if (t.map && t.tmaps >= 0 && visible(t.stage.actors[std::size_t(t.tmaps)]) && t.scan_due < r.room.clock) {
    bool found = false;
    Actor* h = t.beam_h >= 0 ? &t.stage.actors[std::size_t(t.beam_h)] : nullptr;
    Actor* v = t.beam_v >= 0 ? &t.stage.actors[std::size_t(t.beam_v)] : nullptr;
    if (t.scan_y < t.target_y) {
      if (h) away::move_to(*h, 0xeb, t.scan_y);
      t.scan_y += 2;
    } else if (kTargets[0][1] == t.target_y) {
      t.scan_y = 0x129;
    } else {
      if (!t.y_done) {
        if (h) away::move_to(*h, 0xeb, t.target_y);
        t.y_done = true;
        if (t.x_done) found = true;
      }
      if (t.scan_x < t.target_x) {
        if (v) away::move_to(*v, t.scan_x, 0x19e);
        t.scan_x += 3;
      } else if (!t.x_done) {
        if (v) away::move_to(*v, t.target_x, 0x19e);
        t.x_done = true;
        if (t.y_done) found = true;
      }
    }
    t.scan_due = r.room.clock + 0x14;
    if (found && t.blip >= 0) {
      Actor& b = t.stage.actors[std::size_t(t.blip)];
      away::move_to(b, t.target_x, t.target_y + 0x12);
      show(b);
      away::start_animation(*r.bank, b, 1);
      if (t.scan_sound && r.room.sounds) r.room.sounds->free(t.scan_sound);
      t.scan_sound = 0;
      if (io.voice) io.voice("fe0900b3.vac");
    }
  }
  if (t.map && t.scan_sound && r.room.sounds && !r.room.sounds->playing(t.scan_sound)) {  // scann.mac loops
    r.room.sounds->free(t.scan_sound);
    t.scan_sound = r.room.sounds->play_file("scann.mac", 0, 0x7fff / 3);
  }
  // 0x66098: the door opens for anyone near it and closes after them
  if (t.door_menu == 0) {
    int want = 3;
    for (const auto& p : t.pads) {
      if (p.actor < 0) continue;
      const Actor& a = t.stage.actors[std::size_t(p.actor)];
      const int x = r16(a.s, spr::kX);
      if (p.on == -1) {
        if (walking(a) && x < 0xc6) want = 1;
      } else if (x < 0x94) {
        want = 1;
      }
    }
    if (want == 1) open_door(t, r);
    else close_door(t, r);
  }
  // the door's menu: after the door opens; leaving after it closes
  if (t.door_menu == 1 && !door_moving(t)) t.door_menu = 2;
  if (t.door_menu == 3 && !door_moving(t)) {
    t.door_menu = 0;
    if (t.menu_value != -2) t.result = t.menu_value;
  }
  // 0x6955c: the sliders go up, then the beam
  if (t.energize_y >= 0 && t.energize_y > 0x124 && t.energize_due < r.room.clock) {
    t.energize_y -= 3;
    if (t.energize_y < 0x169 && 0x15a < t.energize_y) t.energize_y = 0x15a;
    t.energize_due = r.room.clock + 3;
  }
  if (t.energize_y >= 0 && t.energize_y <= 0x124 && !(t.energize_sound && r.room.sounds && r.room.sounds->playing(t.energize_sound)))
    t.result = 0xb;
}

bool draw_transporter(sprite::Canvas& canvas, Transporter& t, away::LoadedRoom& r, const Font& blue, const Font& white,
                      int mouse_x, int mouse_y) {
  if (!t.open) return false;
  auto blit = [&](int n, int x, int y) {
    if (n >= 0 && n < int(t.pics.size())) away::blit(canvas, t.pics[std::size_t(n)], x, y);
  };
  blit(t.map ? 0xe : 0xf, 7, 0x12c);  // 0x68355: the two buttons, the lit one for what shows
  blit(t.map ? 0x11 : 0x10, 7, 0x167);
  if (!t.map) {  // 0x66bdd
    fill(canvas, 0xcf, 0x126, 0x104, 0x159, kClear);
    for (int k = 0; k < 5; ++k) {
      fill(canvas, 0x32, kRows[k], 199, kRows[k + 1] - 2, kClear);
      const int i = t.equip_top + k;
      if (k < int(t.equip.size()) && i >= 0 && i < int(t.equip.size())) {
        const bool lit = i == t.equip_sel && t.focus == 0x32;
        const Font& f = lit ? white : blue;
        if (lit && t.equip[std::size_t(i)].icon >= 0) draw_at(canvas, r, t.stage.actors[std::size_t(t.equip[std::size_t(i)].icon)], 0xeb, 0x159);
        away::draw_text(canvas, f, 0x37, kRows[k] + 5, fit(f, t.name_of ? t.name_of(t.equip[std::size_t(i)].id) : std::string()));
      }
    }
    for (int k = 0; k < 5; ++k) {
      fill(canvas, 0x10b, kRows[k], 0x1a0, kRows[k + 1] - 2, kClear);
      const int i = t.crew_top + k;
      if (k < int(t.crew.size()) && i >= 0 && i < int(t.crew.size())) {
        const bool lit = i == t.crew_sel && t.focus == 0x10b;
        const Font& f = lit ? white : blue;
        if (lit) {
          if (t.crew[std::size_t(i)].icon >= 0) draw_at(canvas, r, t.stage.actors[std::size_t(t.crew[std::size_t(i)].icon)], 0xe7, 0x159);
          int health = 0, stun = 0;
          if (t.health_of && t.health_of(t.crew[std::size_t(i)].id, health, stun)) health_bar(canvas, 0xff, 0x126, health, stun);
        }
        away::draw_text(canvas, f, 0x110, kRows[k] + 5, fit(f, t.name_of ? t.name_of(t.crew[std::size_t(i)].id) : std::string()));
      }
    }
    arrows_off(t, t.up_off, t.down_off);
  }
  blit(t.up_off ? 2 : t.pressed == 0 ? 1 : 0, 0xd2, 0x167);
  blit(t.down_off ? 5 : t.pressed == 1 ? 4 : 3, 0xd2, 0x17f);
  // 0x6720d: the kit
  for (int s = 0; s < 8; ++s) {
    blit(0xd, kit_x(s), 0x1a8);
    const int i = t.kit_top + s;
    if (i < int(t.kit.size()) && t.kit[std::size_t(i)].icon >= 0)
      draw_at(canvas, r, t.stage.actors[std::size_t(t.kit[std::size_t(i)].icon)], kit_x(s) + 0x1a, 0x1d8);
  }
  const bool left_off = t.kit_top == 0, right_off = !(t.kit_top < int(t.kit.size()) - 8);
  blit(left_off ? 8 : t.pressed == 2 ? 7 : 6, 0x129, 0x1a8);
  blit(right_off ? 11 : t.pressed == 3 ? 10 : 9, 0x141, 0x1a8);
  if (t.energize_y >= 0)
    for (int k = 0; k < 3; ++k) blit(0xc, 0x1a6 + k * 0x2e, t.energize_y);
  // the room's sprites, far to near
  std::vector<Actor*> order;
  for (Actor& a : t.stage.actors)
    if (a.depth != kIconDepth && visible(a)) order.push_back(&a);
  std::stable_sort(order.begin(), order.end(), [](const Actor* x, const Actor* y) { return x->depth > y->depth; });
  for (Actor* a : order) sprite::draw_sprite(canvas, a->s, *r.bank);
  // 0x3d89d: the dragged thing's icon is the pointer
  if (t.drag_shown && t.drag_icon >= 0) {
    Actor a = t.stage.actors[std::size_t(t.drag_icon)];
    const int w = r16(a.s, spr::kShownW), h = r16(a.s, spr::kShownH);
    const int mx = r16(a.s, spr::kMposX), my = r16(a.s, spr::kMposY);
    const int hx = mx ? mx : w / 2, hy = my ? my : h / 2;
    w16(a.s, spr::kX, mouse_x - hx + w / 2);
    w16(a.s, spr::kY, mouse_y - hy + h);
    show(a);
    sprite::draw_sprite(canvas, a.s, *r.bank);
    return true;
  }
  return false;
}

bool transporter_lit_pointer(const Transporter& t, int x, int y) {
  if (!t.open) return false;
  if (t.map && on_sprite(t, t.tmaps, x, y)) return false;
  if (inside(kLever, x, y)) return true;  // 0x67e6e events 6 / 7
  if (y >= 0x120) return false;
  for (int k = 0; k < 4; ++k)
    if (x >= kPads[k].x && x <= kPads[k].x + 0x32 && y >= kPads[k].y && y <= kPads[k].y + 0x91) return false;
  return on_sprite(t, t.door, x, y);  // 0x66058
}

void transporter_press(Transporter& t, away::LoadedRoom& r, int x, int y, const TransporterIo& io) {
  if (!t.open || busy(t)) return;
  if (t.map && on_sprite(t, t.tmaps, x, y)) return;  // 0x6830c: the map takes the click
  if (y < 0x120) {
    for (int k = 0; k < 4; ++k)
      if (x >= kPads[k].x && x <= kPads[k].x + 0x32 && y >= kPads[k].y && y <= kPads[k].y + 0x91) return pad_press(t, r, k, x, y);
    if (on_sprite(t, t.door, x, y)) {  // 0x68036: the door opens, then its menu
      open_door(t, r);
      t.door_menu = 1;
    }
    return;
  }
  if (inside(kShowLists, x, y)) return show_map(t, r, false, true);
  if (inside(kShowMap, x, y)) return show_map(t, r, true, true);
  for (int k = 0; k < 5; ++k) {
    if (inside(crew_row(k), x, y)) return crew_press(t, r, k, x, y, io);
    if (inside(equip_row(k), x, y)) return equip_press(t, r, k, x, y);
  }
  if (inside(kIconBox, x, y) && !inside(kIconCover, x, y)) {  // 0x6773f
    if (t.focus == 0x10b) crew_press(t, r, t.crew_sel - t.crew_top, x, y, io);
    else if (t.focus == 0x32) equip_press(t, r, t.equip_sel - t.equip_top, x, y);
    return;
  }
  if (inside(kListUp, x, y)) {
    if (!t.up_off) { t.pressed = 0; scroll_up(t, r); }
    return;
  }
  if (inside(kListDown, x, y)) {
    if (!t.down_off) { t.pressed = 1; scroll_down(t, r); }
    return;
  }
  if (inside(kLever, x, y)) {
    t.lever_y = y;
    return;
  }
  if (inside(kKitLeft, x, y)) {  // 0x673b8
    if (t.kit_top > 0) { t.pressed = 2; sound(t, r, "softbop.mac"); --t.kit_top; }
    return;
  }
  if (inside(kKitRight, x, y)) {  // 0x673fd
    if (t.kit_top < int(t.kit.size()) - 8) { t.pressed = 3; sound(t, r, "softbop.mac"); ++t.kit_top; }
    return;
  }
  if (inside(kKit, x, y)) kit_press(t, r, x, y);
}

void transporter_move(Transporter& t, away::LoadedRoom& r, int x, int y, bool held) {
  if (!t.open) return;
  (void)held;
  // 0x67e6e: the sliders pushed more than 20 pixels with someone on the pads
  if (t.lever_y != -1) {
    if (!inside(kLever, x, y)) {
      t.lever_y = -1;
    } else if (t.locations && !busy(t) &&
               (!t.map || (t.blip >= 0 && visible(t.stage.actors[std::size_t(t.blip)]))) && std::abs(t.lever_y - y) > 0x14) {
      bool moving = false, anyone = false;
      for (const auto& p : t.pads)
        if (p.on != -1) {
          anyone = true;
          if (p.actor >= 0 && walking(t.stage.actors[std::size_t(p.actor)])) moving = true;
        }
      if (anyone && !moving) {
        t.lever_y = -1;
        t.energize_y = 0x18c;
        t.energize_due = r.room.clock + 3;
        if (r.room.sounds) t.energize_sound = r.room.sounds->play_file("trnscnfm.rac", 0, 0x7fff);
      }
    }
  }
  // 0x67a19: moved more than 15 pixels: the icon follows the pointer
  if (t.drag_index != -1 && t.press_x != -1 && !t.drag_shown && !t.map &&
      (std::abs(t.press_x - x) > 0xf || std::abs(t.press_y - y) > 0xf)) {
    const std::int32_t id = dragged_id(t);
    if (id != -1) {
      const int f = r.bank->load(away::icon_file(r, id));
      if (f >= 0) {
        Actor a = away::make_actor(*r.bank, f, r.room.clock);
        away::start_animation(*r.bank, a, 0x4e);
        a.depth = kIconDepth;
        if (t.drag_icon >= 0) t.stage.actors[std::size_t(t.drag_icon)] = std::move(a);
        else {
          t.stage.actors.push_back(std::move(a));
          t.drag_icon = int(t.stage.actors.size()) - 1;
        }
      }
    }
    t.drag_shown = true;
  }
}

void transporter_release(Transporter& t, away::LoadedRoom& r, int x, int y) {  // 0x67a19, event 4
  if (!t.open) return;
  t.pressed = -1;
  if (t.drag_index == -1) return;
  bool done = false;
  int pad = 0;
  for (; pad < 4; ++pad)
    if (kPads[pad].x < x && x < kPads[pad].x + 0x32 && kPads[pad].y < y && y < kPads[pad].y + 0x91) break;
  if (pad < 4) {
    if (t.drag_kind != 0) {
      done = true;
    } else {
      auto empty = [&](int k) { return t.pads[std::size_t(k)].on == -1 && t.pads[std::size_t(k)].leaving == -1; };
      int to = empty(pad) ? pad : -1;
      for (int k = 0; to < 0 && k < 4; ++k)
        if (empty(k)) to = k;
      if (to >= 0) {
        crew_to_pad(t, r, t.drag_index, to);
        done = true;
      }
    }
  }
  if (!done) {
    if (x < 0x33 || x > 0x1a0 || y < 0x12d || y > 0x19d) {  // outside the lists: into the kit
      if (kKit.x0 < x && x < kKit.x1 && kKit.y0 < y && y < kKit.y1 && t.drag_kind == 1) equip_to_kit(t, t.drag_index, true);
    } else if (t.drag_kind == 2) {  // onto the lists: off the pad, or out of the kit
      if (t.pads[std::size_t(t.drag_index)].on != -1) pad_to_crew(t, t.drag_index);
    } else if (t.drag_kind == 3) {
      kit_to_equip(t, t.kit_top + t.drag_index, true);
    }
  }
  t.drag_index = -1;
  t.press_x = t.press_y = -1;
  t.drag_shown = false;
  (void)r;
}

bool transporter_ready(const Transporter& t) {
  if (!t.open || busy(t) || t.auto_energize || !t.walk_queue.empty()) return false;
  for (const auto& p : t.pads)
    if (p.walking_in || p.leaving != -1 || (p.actor >= 0 && walking(t.stage.actors[p.actor]))) return false;
  return true;
}

void transporter_assign(Transporter& t, away::LoadedRoom& r, int pad, int id) {
  if (!transporter_ready(t) || pad < 0 || pad >= 4) return;
  auto& selected = t.pads[pad];
  if (id < 0) {
    if (selected.on >= 0) pad_to_crew(t,pad);
    return;
  }
  if (selected.on == id) return;
  for (int k = 0; k < 4; ++k) {
    if (t.pads[k].on != id) continue;
    // Swapping positions doesn't change the team or Crusher's medical equipment.
    std::swap(selected,t.pads[k]);
    for (int i : {pad,k}) {
      if (t.pads[i].actor < 0) continue;
      auto& actor = t.stage.actors[t.pads[i].actor];
      away::move_to(actor,kPads[i].sx,kPads[i].sy);
      away::set_size(actor,kPads[i].size);
      actor.depth = -kPads[i].sy;
    }
    return;
  }
  for (int i = 0; i < int(t.crew.size()); ++i) {
    if (t.crew[i].id != id) continue;
    if (selected.on >= 0) pad_to_crew(t,pad);
    crew_to_pad(t,r,i,pad);
    sound(t,r,"beep14.mac");
    return;
  }
}

void transporter_transfer(Transporter& t, away::LoadedRoom& r, bool take, int id) {
  if (!transporter_ready(t)) return;
  const auto& source = take ? t.equip : t.kit;
  for (int i = 0; i < int(source.size()); ++i) {
    if (source[i].id != id) continue;
    if (take) equip_to_kit(t,i,true);
    else kit_to_equip(t,i,true);
    sound(t,r,"beep14.mac");
    return;
  }
}

void transporter_menu_done(Transporter& t, away::LoadedRoom& r, int value) {  // 0x68036 after the menu
  if (value == -3) value = -2;
  close_door(t, r);
  t.menu_value = value;
  t.door_menu = 3;
}

}  // namespace afu::bridge
