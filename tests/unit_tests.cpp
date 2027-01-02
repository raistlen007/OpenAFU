// SPDX-License-Identifier: GPL-3.0-or-later
// Tests that need no game files.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "afu/astro/astro.h"
#include "afu/audio.h"
#include "afu/away/ambient.h"
#include "afu/away/script_host.h"
#include "afu/background.h"
#include "afu/bridge/bridge.h"
#include "afu/conversation/store.h"
#include "afu/game.h"
#include "afu/palette.h"
#include "afu/script/condition.h"
#include "afu/script/layout.h"
#include "afu/script/results.h"
#include "afu/sha256.h"
#include "afu/space/host.h"
#include "afu/space/program.h"
#include "afu/space/tactics.h"
#include "afu/sprite/layers.h"
#include "afu/away/speech.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

// Issue 55: maneuvers that refer to the ship's target when it has none read address 0x110, 0x12c or 0x190.
static void test_tactics_without_target() {
  using namespace afu::space;
  struct Quiet : Fallback {
    std::uint32_t call(std::uint32_t, std::initializer_list<std::uint32_t>) override { return 0; }
  } f;
  ArenaMem m;
  m.map(0xf0000, 0x200000);   // the program's globals
  m.map(0x400000, 0x10000);
  const std::uint32_t ship = 0x401000, a = 0x402000, esp = 0x408000;
  m.w32(m.g(0x210d9c), ship);
  m.w32(ship + 0x15, 2u << 24);  // the player's
  auto record = [&](std::uint32_t w0, std::uint32_t w1, std::uint32_t w2, std::uint32_t w3) {
    m.w32(a, w0), m.w32(a + 4, w1), m.w32(a + 8, w2), m.w32(a + 0xc, w3);
  };
  bool stopped = false;
  std::uint8_t met = 1;
  auto unmet = [&](std::uint32_t fn) {
    met = 1;
    tactic_condition(m, f, fn, a, met, esp);
    return met == 0;
  };
  try {
    record(4, 0x7f000000, 0, 0);
    CHECK(unmet(0x80be4));  // nearer than a very large distance
    for (const std::uint32_t who : {0x18u, 0x1au, std::uint32_t(-0x18)}) {
      record(0, who, 2, 0);
      CHECK(unmet(0x809d1));  // speed
      record(1, who, 0, 2);
      CHECK(unmet(0x7ff9c));  // position
      record(2, 0xb, who, 0);
      CHECK(unmet(0x80700));  // turn rate
      m.w8(ship + 0x1c4, 1);
      record(1, who, 0, 10);
      CHECK(tactic_command(m, f, 0x7ec6f, a, esp) && m.r8(ship + 0x1c4) == 0);  // go to it: nowhere to go
      m.wf(ship + 0x12c, 5.0f);
      CHECK(tactic_command(m, f, 0x7ea1b, a, esp) && m.rf(ship + 0x12c) == 5.0f);
      m.wf(ship + 0x160, 7.0f);
      record(10, 0xb, who, 0);
      CHECK(tactic_command(m, f, 0x7efc6, a, esp) && m.rf(ship + 0x160) == 7.0f);
      m.wf(ship + 0x190, 300.0f);
      record(0, who, 10, 0);
      CHECK(tactic_command(m, f, 0x7e85f, a, esp) && m.rf(ship + 0x190) == 300.0f);  // its speed
    }
    for (const std::uint32_t weapon : {0x10u, 0x11u}) {
      record(weapon, 0, 0, 0);
      CHECK(tactic_command(m, f, 0x7f653, a, esp));
    }
    // with a target, as before
    const std::uint32_t enemy = 0x404000;
    m.w32(m.g(0x210da0), enemy);
    m.wf(enemy + 0x190, 120.0f);
    record(0, 0x18, 10, 0);
    CHECK(tactic_command(m, f, 0x7e85f, a, esp) && m.rf(ship + 0x190) == 120.0f);
    m.wf(a, 0), m.w32(a, 4), m.wf(a + 4, 100.0f);
    CHECK(!unmet(0x80be4));
  } catch (const ArenaFault&) {
    stopped = true;
  }
  CHECK(!stopped);
}

static void test_crew_recovery() {
  using namespace afu::away;
  LoadedRoom room;
  struct Host : ScriptHost {
    using ScriptHost::ScriptHost;
    afu::script::Object crew;
    afu::script::Object* object_find(std::int32_t id) override {
      return id == 3 ? &crew : nullptr;
    }
  } host(room, 5, 4);
  host.runner.auto_answer = true;
  auto& crew = host.crew;
  crew.m[0] = 3;
  crew.m[0xc4] = 35;  // saved on a disappearing tile, now on the platform
  room.room.regions.push_back({18, 1, {{250,350,225}, {400,350,225}, {400,390,225}, {250,390,225}}, {}});
  auto& actor = room.room.actors.emplace_back();
  actor.crew = true;
  actor.object = 3;
  actor.obj_x = 300;
  actor.obj_y = 376;
  host.setup_screen();
  CHECK(afu::script::rd_i32(crew.m, 0xc4) == 18);
  room.room.actors.clear();  // exercise recovery without sprite files

  auto& ph = crew.phaser.emplace();
  ph[6] = ph[7] = 10;
  ph[9] = 2;
  // The log must distinguish a stale region from the floor under the crew member.
  crew.m[0xc4] = 35;
  host.trace_crew(3);
  CHECK(!host.trace.empty() && host.trace.back().find("at=300,376 region=35 floor=18 health=10/10") != std::string::npos);
  CHECK(afu::script::rd_i32(crew.m, 0xc4) == 35);
  crew.m[0xc4] = 18;
  auto check_save = [&](int health, int stunned) {
    const auto saved = parse_savegame(host.save_file());
    CHECK(saved);
    if (!saved) return;
    const auto* diff = find_diff(*saved, 3, 4, saved->sector);
    CHECK(diff && diff->rec[0x13] == health && diff->rec[0x16] == stunned);
  };
  host.damage(crew, -1, 9);
  host.fa5415(crew);
  check_save(1, 1);
  room.room.clock += 0x110e;
  host.tick();
  check_save(2, 1);
  room.room.clock += 0x110e;
  host.tick();
  CHECK(host.in_away_team(crew));
  check_save(3, 0);
  host.end_away_mission(5);
  check_save(10, 0);

  // Beam up while still down. A subsequent stun must still take effect.
  host.list_remove(0x74, crew);
  host.list_append(0x7c, crew);
  host.damage(crew, -1, 9);
  host.fa5415(crew);
  host.end_away_mission(5);
  check_save(10, 0);
  host.damage(crew, -1, 9);
  CHECK(ph[10] == 1);
}

// A mission's end asks for a new warp film just before the beam-up, which saves and loads (issue 44).
static void test_warp_film_over_beam_up() {
  using namespace afu::away;
  const std::vector<afu::MovieEntry> movies{{21, "warpout1.fvf", ""}, {22, "WARPOUT2.FVF", ""}, {23, "warpout3.fvf", ""}};
  LoadedRoom room;
  ScriptHost host(room, 5, 4);
  SaveGame start;
  start.blocks[2] = {1, 0, 0};
  start.blocks[8] = {4, 0, 0, 0, 1, 0xff, 0xff, 0xff, 0xff};
  auto reload = [&](ScriptHost& from, ScriptHost& to) {
    const auto saved = parse_savegame(from.save_file());
    CHECK(saved);
    if (saved) to.load_save(*saved);
    to.restore_warp_film(movies);
  };
  host.load_save(start);
  host.restore_warp_film(movies);
  CHECK(host.warp_films == 1 && !host.warp_film_new);
  host.set_flag_21066c();
  LoadedRoom ship_room, later_room, last_room, new_room;
  ScriptHost ship(ship_room, 0x5f, 0), later(later_room, 0x5f, 0), last(last_room, 0x5f, 0), fresh(new_room, 0x5f, 0);
  reload(host, ship);
  CHECK(ship.warp_films == 1 && ship.warp_film_new);
  reload(ship, later);  // saved and loaded again before the next warp
  CHECK(later.warp_films == 1 && later.warp_film_new);
  later.warp_films = 2;  // shown
  later.warp_film_new = false;
  later.movie_seen[1] = 1;
  reload(later, last);
  CHECK(last.warp_films == 2 && !last.warp_film_new);
  start.blocks[2] = {0, 0, 0};  // a new game has seen none
  fresh.load_save(start);
  fresh.restore_warp_film(movies);
  CHECK(fresh.warp_films == 1 && !fresh.warp_film_new);
}

// A minimal bound LE with the German object sizes and one data page. No game files needed.
static void test_combat_program() {
  using namespace afu::space;
  constexpr std::uint32_t le = 0x40, table = le + 0x90, page = 0x200, size = 0x78000;
  std::vector<std::uint8_t> file(page + size);
  auto word = [&](std::size_t at, std::uint32_t v) { std::memcpy(file.data() + at, &v, 4); };
  word(0, 0x5a4d);  // MZ
  word(0x3c, le);
  word(le, 0x454c);
  word(le + 0x14, 1);
  word(le + 0x18, 1);
  word(le + 0x20, 2);
  word(le + 0x28, size);
  word(le + 0x2c, size);
  word(le + 0x40, table - le);
  word(le + 0x44, 2);
  word(le + 0x68, 0x100);  // empty fixup table
  word(le + 0x80, page);
  word(table, 0xd794a);
  word(table + 4, 0x10000);
  word(table + 8, 4);
  word(table + 24, 0x1816f0);
  word(table + 28, 0xf0000);
  word(table + 36, 1);
  word(table + 40, 1);
  word(page + 0x158adc - 0xf0000, 0x42);  // German clock
  std::memset(file.data() + page + 0x8209, 'X', 22);  // longer than the 15-byte English message
  word(page + 0x168344 - 2688 + 4 - 0xf0000, 0x7ff0000 + 0xfdc10);  // the second action's name, as loaded
  std::memset(file.data() + page + 0xfdc10 - 0xf0000, 'Y', 30);
  CHECK(program_release(file).starts_with("German"));
  const auto program = combat_program(file, 0x7ff0000);
  CHECK(program.image.objects.at(1).base == 0x80e0000);
  CHECK(program.image.objects.at(1).bytes.at(0x159554 - 0xf0000) == 0x42);
  bool found = false;
  for (const auto& t : program.literals)
    if (t.original == 0xf7e5f) found = t.text == std::string(22, 'X');
  CHECK(found);
  CHECK(program.pointed.size() == 1 && program.pointed[0].original == 0x168348 && program.pointed[0].text == std::string(30, 'Y'));
  word(table, 0xd794b);  // same file length, unknown layout
  CHECK(program_release(file).starts_with("unknown"));
  bool rejected = false;
  try {
    combat_program(file, 0);
  } catch (const std::runtime_error&) {
    rejected = true;
  }
  CHECK(rejected);
}

// The sky of a viewer picture: painted stars belong to it, a ship and its dark places do not.
static void test_viewer_sky() {
  constexpr int w = 640, h = 364;
  std::vector<std::uint8_t> picture(w * h, 0), opening(w * h, 0);
  for (int y = 40; y < 300; ++y)
    for (int x = 60; x < 580; ++x) opening[std::size_t(y * w + x)] = 255;
  for (int y = 100; y < 160; ++y)
    for (int x = 200; x < 300; ++x)
      if (y < 120 || y >= 140 || x < 230 || x >= 270) picture[std::size_t(y * w + x)] = 1;  // a ship with a dark window
  picture[std::size_t(200 * w + 400)] = picture[std::size_t(200 * w + 401)] = 1;          // a star
  afu::FullPalette colours{};
  colours[1] = {200, 200, 200};
  const auto sky = afu::bridge::viewer_sky(picture, colours, opening);
  CHECK(sky.size() == std::size_t(w * h));
  if (sky.size() != std::size_t(w * h)) return;
  auto at = [&](int x, int y) { return int(sky[std::size_t(y * w + x)]); };
  CHECK(at(400, 200) == 255 && at(100, 250) == 255);  // the star and the empty sky
  CHECK(at(210, 110) == 0 && at(250, 130) == 0);      // the ship and its window
  CHECK(at(20, 20) == 0);                             // the frame around the viewer
  CHECK(afu::bridge::viewer_sky({}, colours, opening).empty());
}

int main() {
  test_tactics_without_target();
  test_viewer_sky();
  test_combat_program();
  test_crew_recovery();
  test_warp_film_over_beam_up();
  {
    using namespace afu::sprite;
    using Transport = afu::away::Actor::Transport;
    Transport in{100,false,true}, out{100,true,true};
    for (const auto& beam : {in,out,Transport{100,false},Transport{100,true}}) {
      CHECK(beam.sample(100,1).progress == 0);
      CHECK(beam.sample(260,1).opacity == (beam.out ? 1.f : 0.f));
      CHECK(beam.sample(391,1).seconds == 1.f);
      // First game ticks at or after the main fade and residual glitter.
      const int finish_ms = beam.has_sound ? (beam.out ? 4445 : 4815) : 2495;
      const auto tick_at = [&](int ms) { return beam.start + (ms*291 + 999)/1000; };
      const int last = tick_at(finish_ms);
      const int end = tick_at(finish_ms - (beam.has_sound ? 1000 : 650));
      CHECK(beam.sample(end-1,1).progress < 1);
      CHECK(beam.sample(end,1).opacity == (beam.out ? 0.f : 1.f));
      CHECK(beam.sample(end,1).tail < .01f);
      CHECK(beam.sample(last-1,1).tail < 1);
      CHECK(beam.sample(last,1).tail == 1);
      for (int tick=101; tick<=last; ++tick) {
        const auto a = beam.sample(tick,1), b = beam.sample(tick-1,1);
        CHECK(a.progress >= b.progress && a.progress-b.progress < .005f);
        CHECK(a.opacity == (beam.out ? 1.f-a.progress : a.progress));
        CHECK(a.tail >= b.tail && (a.tail == 0 || a.progress == 1));
      }
    }
    ScaledPicture person{{34,118,{}},303*512,140*512,256,0,0,640,480,in.sample(490,1)};
    for (int width : {1920,2560}) {
      auto view = Layout::fit(width,1080);
      auto pads = ShipView::fit(view,true);
      SpriteProjection box(person,view,{},pads);
      CHECK(box.y.end+ pads.top <= pads.edge_y(289));
      CHECK(box.x.first < pads.width/2 && box.x.end > pads.width/2);
      const int centre = (pads.width/2-box.x.first)*box.x.step + box.x.offset;
      CHECK(std::abs(centre-17*box.x.pitch) <= box.x.step);
    }
  }

  {
    using namespace afu::sprite;
    // Cargo uses crew speed, but its beam only covers the sprite plus
    // the local glow. A different speed reference must not move the beam.
    auto view = Layout::fit(3440,1412);
    auto away = AwayView::fit(view);
    ScaledPicture cargo{{120,36,{}},250*512,269*512,256,0,0,640,480};
    SpriteProjection plain(cargo,view,away);
    afu::away::Actor::Transport fx{0,false,false,144};
    cargo.beam = fx.sample(90,1);
    SpriteProjection beam(cargo,view,away);
    CHECK(cargo.beam.reference_height == 144);
    CHECK(beam.y.first < plain.y.first && beam.y.first >= (269-8)*away.height/400);
    cargo.beam.reference_height = 0;
    SpriteProjection local(cargo,view,away);
    CHECK(beam.y.first == local.y.first && beam.y.end == local.y.end);
    CHECK(beam.y.end > plain.y.end && beam.y.end <= away.height);
    CHECK(beam.y.offset+(plain.y.first-beam.y.first)*beam.y.step == plain.y.offset);
    CHECK(beam.x.offset+(plain.x.first-beam.x.first)*beam.x.step == plain.x.offset);
    CHECK(cargo.beam.seconds == (afu::away::Actor::Transport{0,false}.sample(90,1).seconds));

    // Panel messages use the room transform, unlike the pointer and dialogue.
    afu::away::Room room;
    afu::away::SpriteBank bank(std::vector<std::filesystem::path>{});
    Canvas canvas;
    Layers layers;
    room.background.resize(640*480);
    room.screen_text.assign(640*480,-1);
    room.screen_text[100*640+175] = 0x8f;
    layers.begin(canvas,view,room.background,true);
    afu::away::draw(room,bank,canvas,&layers);
    CHECK(layers.actors[100*640+175] == 0x90);
    CHECK(layers.ui[100*layers.width()+view.pad+175] == 0);
    canvas.put(175,100,5);
    CHECK(layers.ui[100*layers.width()+view.pad+175] == 6);
  }

  // SHA-256 of "abc"
  const std::uint8_t abc[3] = {'a', 'b', 'c'};
  CHECK(sha::sha256_hex(abc, 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  {
    using namespace afu::sprite;
    const Layout wide = Layout::fit(2520, 1080);
    CHECK(wide.pad == 240 && wide.x == 540 && wide.w == 1440);
    CHECK(wide.game_x(540) == 0 && wide.game_x(0) == -240 && wide.game_y(540) == 240);
    CHECK(wide.contains(-240, 0) && wide.contains(879, 479) && !wide.contains(880, 479));
    CHECK(!wide.room(-1, 120) && !wide.room(640, 100));
    CHECK(wide.bounds(Layout::Area::Right).place(950, 100) == 780);
    CHECK(wide.bounds(Layout::Area::Left).place(-1, 100) == -100);
    CHECK(wide.bounds(Layout::Area::Room).place(-120, 200) == 0);
    CHECK(Layout::fit(1920, 1080).pad == 106 && Layout::fit(1920, 1080, false).pad == 0);
    CHECK(Layout::fit(640, 960).y == 240 && Layout::fit(640, 960).game_y(240) == 0);
    CHECK(Layout::fit(1280, 960).pad == 0 && Layout::fit(0, 0).pad == 0);
    // Side controls on: 16:10 and 3:2 windows get the 16:9 layout, centred. Others stay as they are.
    for (const auto& [w, h] : {std::pair{1920, 1200}, {2560, 1600}, {1280, 800}, {3456, 2234}, {2256, 1504}, {1680, 1050}, {1366, 800}}) {
      const Layout low = Layout::fit(w, h, true, true);
      CHECK(low.pad >= Layout::kControlsPad && low.pad < 200 && low.y > 0 && std::abs(h - low.h - 2 * low.y) <= 1);
      CHECK(AwayView::fit(low) && ShipView::fit(low, false) && low.game_y(float(low.y)) == 0);
      CHECK(Layout::fit(w, h).pad < Layout::kControlsPad && Layout::fit(w, h, false, true).pad == 0);
    }
    for (const auto& [w, h] : {std::pair{1920, 1080}, {1366, 768}, {3440, 1440}, {1280, 960}, {1280, 1024}, {640, 960}}) {
      const Layout a = Layout::fit(w, h), b = Layout::fit(w, h, true, true);
      CHECK(a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h && a.pad == b.pad);
    }
    using View = afu::sprite::AwayView;
    CHECK(!View::fit(Layout::fit(640, 480)) && !View::fit(Layout::fit(1920, 1080, false)));
    const auto compact = View::fit(Layout::fit(1280, 720));
    CHECK(compact.panel == 64 && compact.left == 64 && compact.width == 1152);
    CHECK(compact.pixel(63, 719).area == View::Area::Side && compact.pixel(63, 719).y == 719);
    CHECK(compact.pixel(64, 719).area == View::Area::Room && compact.pixel(64, 719).y == 399);
    CHECK(compact.pixel(1215, 0).x == 639 && compact.pixel(1216, 0).x == 64);
    const auto full = View::fit(wide);
    CHECK(full.wide() && full.width == 1728 && full.strip == 396);
    CHECK(full.locate(wide, -100, 240).area == View::Area::Side);
    CHECK(full.locate(wide, -60, 240).area == View::Area::Room);
    CHECK(full.locate(wide, 320, 479).y == 399);
    // Panels on their way out: the left one half gone, the right one gone. The room does not move.
    auto moved = compact;
    moved.slide[0] = 32;
    moved.slide[1] = 64;
    CHECK(moved.pixel(0, 0).x == 32 && moved.pixel(31, 0).x == 63 && moved.pixel(32, 0).area == View::Area::Outside);
    CHECK(moved.pixel(64, 719).area == View::Area::Room && moved.pixel(1215, 0).x == 639);
    CHECK(moved.pixel(1216, 0).area == View::Area::Outside && moved.pixel(1279, 0).area == View::Area::Outside);
    CHECK(full.margin(wide, -100) == 0 && full.margin(wide, -60) == -1 && full.margin(wide, 740) == 1 && View{}.margin(wide, -100) == -1);
    Canvas canvas;
    Layers layers;
    layers.begin(canvas, wide, canvas.pixels);
    canvas.put(0, 0, 0);
    canvas.put(1, 0, 255);
    canvas.put(-1, 0, 6);
    CHECK(layers.actors[0] == 1 && layers.actors[1] == 256 && layers.actors[2] == 0);
    layers.interface(canvas);
    canvas.put(-240, 0, 77);
    canvas.put(-241, 0, 33);
    canvas.put(879, 479, 19);
    canvas.put(0, 0, 13);
    CHECK(layers.ui.front() == 78 && layers.ui.back() == 20 && layers.ui[240] == 14);
    CHECK(canvas.pixels[0] == 13 && layers.actors[0] == 1 && layers.background[0] == 0);
    canvas.invert(-240, 0);
    CHECK(layers.ui.front() == 179);
    // The same choice hit regions work left and right of the room.
    afu::away::SpeechArt art;
    art.dialog.resize(17);
    art.font.first = art.font.last = 'A';
    art.font.type = 1;
    art.font.height = 1;
    art.font.glyphs.push_back({8, std::vector<std::uint8_t>(8, 7)});
    for (int x : {-180, 680}) {
      auto box = afu::away::layout_choices(art, {"AAAA", "AAAA"}, 0, 40);
      box.x = x;
      afu::away::draw_choice_box(canvas, art, nullptr, box, x + 17, 65);
      CHECK(afu::away::choice_box_press(box, x + 17, 65) == 0);
      CHECK(afu::away::choice_box_press(box, x + 17, 105) == 1);
      CHECK(afu::away::choice_box_press(box, 320, 105) == -1);
      CHECK(layers.ui[std::size_t(64 * layers.width() + wide.pad + x + 16)] == 8);
    }
    layers.replace(canvas);
    CHECK(layers.ui.front() == 0 && layers.actors[0] == 0 && layers.background[0] == 13);
    layers.begin(canvas, Layout{}, canvas.pixels);
    layers.interface(canvas);
    CHECK(layers.width() == 640 && canvas.pad == 0);
  }

  {
    using namespace afu::sprite;
    Canvas original, enhanced;
    Layers layers;
    const auto view = Layout::fit(3440,1440);
    layers.begin(enhanced,view,enhanced.pixels,true);
    Picture p{4,4,{3,4,13,6, 7,8,9,10, 0,1,2,3, 4,5,6,255}};
    auto paint = [&](Canvas& c) {
      c.put(0,0,255);
      draw_scaled(c,p,0,0,128);
      c.put(1,0,0);  // foreground with the same colour as the background
      draw_scaled(c,p,1,0,128);
      c.put(2,1,255);
    };
    paint(original);
    paint(enhanced);
    CHECK(original.pixels == enhanced.pixels);
    CHECK(layers.scaled.size() == 2 && layers.scaled.front().image.pixels == p.pixels);
    CHECK(layers.actors[0] == 256 && layers.actors[1] == 257 && layers.actors[642] == 768);
    SpriteProjection full(layers.scaled.front(),view,AwayView::fit(view));
    CHECK(full.x.first == 0 && full.x.end == 8 && full.y.end == 8);
    CHECK(full.x.pitch > full.x.step && full.y.pitch > full.y.step);
    SpriteProjection small(layers.scaled.front(),Layout{},{});
    CHECK(small.x.pitch*2 == small.x.step && small.y.end == 2);
    layers.interface(enhanced);
    enhanced.put(0,0,255);
    CHECK(layers.ui[view.pad] == 256 && !enhanced.scaled);
    layers.replace(enhanced);
    CHECK(layers.scaled.empty());
    layers.begin(enhanced,view,original.pixels,true);
    enhanced.clip_left = 1;
    enhanced.clip_bottom = 1;
    draw_scaled(enhanced,p,0,0,128);
    SpriteProjection clipped(layers.scaled.front(),view,{});
    CHECK(clipped.x.first == 3 && clipped.y.end == 3);
    layers.begin(enhanced,Layout{},original.pixels);
    enhanced.clip_left = 0;
    enhanced.clip_bottom = 479;
    draw_scaled(enhanced,p,0,0,128);
    CHECK(layers.scaled.empty() && layers.actors[0] == 4);

    // Body and secondary animation use their own bottom-centre anchors.
    struct Frames : PictureSource {
      Picture main{7,9,std::vector<std::uint8_t>(63,1)};
      Picture part{5,5,std::vector<std::uint8_t>(25,2)};
      const Picture* picture(std::uint32_t id) override { return id == 1 ? &main : &part; }
    } frames;
    std::vector<std::uint8_t> state(spr::kSize);
    state[spr::kFlags] = spr::kVisible | spr::kScaled | spr::kSecondary;
    state[spr::kScale] = 192;
    state[spr::kFrame] = 2;
    state[spr::kMarkFrame] = 1;
    state[spr::kFrameW] = 7;
    state[spr::kFrameH] = 9;
    state[spr::kShownW] = 5;
    state[spr::kShownH] = 7;
    state[spr::kSecW] = state[spr::kSecH] = 5;
    state[spr::kX] = 42;
    state[spr::kY] = 50;
    state[spr::kSecX] = 41;
    state[spr::kSecY] = 48;
    layers.begin(enhanced,view,original.pixels,true);
    CHECK(draw_sprite(enhanced,state,frames));
    CHECK(layers.scaled.size() == 2);
    CHECK(layers.scaled[0].x == 42*512-7*192 && layers.scaled[0].y == 50*512-9*384);
    CHECK(layers.scaled[1].x == 41*512-5*192 && layers.scaled[1].y == 48*512-5*384);
  }

  {
    using namespace afu::away;
    SpeechArt art;
    art.dialog.resize(31);
    art.font.first = ' ';
    art.font.last = 'Z';
    art.font.height = 16;
    art.font.type = 1;
    art.font.glyphs.resize('Z' - ' ' + 1, {8, std::vector<std::uint8_t>(128, 7)});
    afu::sprite::Canvas canvas;
    const std::vector<std::string> replies(12, std::string(50, 'A') + " " + std::string(40, 'B'));
    auto classic = layout_choices(art, replies, 400, 300);
    CHECK(choice_shortcut(classic, 1) == -1);
    draw_choice_box(canvas, art, nullptr, classic, 0, 0);
    CHECK(classic.down_enabled);
    scroll_choices(classic, 1);
    CHECK(classic.first_line == 0);
    auto view = layout_choices(art, replies, 0, 0, kViewscreenArea);
    CHECK(view.area && view.x == 63 && view.y == 386);
    for (int pad : {0, 106, 240}) {
      auto box = layout_expanded_choices(art, replies, 400, 300, pad);
      CHECK(box.x >= -pad && box.x + box.width <= 640 + pad);
      CHECK(box.y >= 0 && box.y + box.height <= 480);
      CHECK(box.lines[0].size() == (pad ? 1 : 2));
      CHECK(!box.overhang());
      draw_choice_box(canvas, art, nullptr, box, -1, -1);
      CHECK(!box.down_enabled && !box.up_enabled && box.regions.size() == replies.size());
      CHECK(choice_shortcut(box, 1) == 0 && choice_shortcut(box, 0) == 9);
      CHECK(choice_shortcut(box, 10) == -1 && choice_shortcut(box, -1) == -1);
      for (const auto& r : box.regions) {
        CHECK(choice_box_press(box, r[0], r[1]) == r[4]);
        CHECK(choice_box_press(box, r[2], r[3]) == r[4]);
        CHECK(r[3] < 480 && r[1] >= 0);
      }
      CHECK(choice_box_press(box, box.x, box.y) == -1);
    }
    auto short_list = layout_expanded_choices(art, {"YES", "NO"}, 10, 20, 0);
    CHECK(choice_shortcut(short_list, 3) == -1 && choice_shortcut(short_list, 0) == -1);
    CHECK(short_list.width < 160 && short_list.height < 100);
    std::vector<std::string> many(28, "A");
    auto exact = layout_expanded_choices(art, many, 400, 300, 0);
    CHECK(!exact.overhang() && exact.height == 480);
    many.emplace_back(100, 'B');
    auto box = layout_expanded_choices(art, many, 400, 300, 0);
    auto draw = [&] { draw_choice_box(canvas, art, nullptr, box, -1, -1); };
    draw();
    CHECK(!box.up_enabled && box.down_enabled && box.down[2] < 640);
    CHECK(choice_box_press(box, box.down[0], box.down[1]) == -2);
    draw();
    CHECK(box.regions.front()[4] == 1 && box.up_enabled);
    CHECK(choice_box_press(box, box.up[0], box.up[1]) == -2);
    scroll_choices(box, 0.5f);
    CHECK(box.expanded->first == 0);
    scroll_choices(box, 0.5f);
    CHECK(box.expanded->first == 1);
    scroll_choices(box, 100);
    draw();
    CHECK(!box.down_enabled && box.up_enabled && box.regions.back()[4] == 28);
    const auto last = box.regions.back();
    CHECK(choice_box_press(box, last[0], last[3]) == 28);
    scroll_choices(box, -100);
    draw();
    CHECK(!box.up_enabled && box.regions.front()[4] == 0);
    // A resize can remove the scrollbar or keep the same reply at the top.
    many = std::vector<std::string>(16, replies.front());
    auto narrow = layout_expanded_choices(art, many, 400, 300, 0, 2);
    CHECK(narrow.overhang() && narrow.expanded->first == 4);
    auto wide = layout_expanded_choices(art, many, 400, 300, 240, 2);
    CHECK(!wide.overhang() && wide.expanded->first == 0);
  }

  afu::Game g;
  g.tick();
  CHECK(g.ticks() == 1);

  // Palette: 6-bit values scale by 4.
  std::vector<std::uint8_t> pal(384, 0);
  pal[0] = 63; pal[1] = 1; pal[2] = 0;
  auto p = afu::parse_half_palette(pal);
  CHECK(p && (*p)[0].r == 252 && (*p)[0].g == 4 && (*p)[0].b == 0);
  CHECK(!afu::parse_half_palette(std::span<const std::uint8_t>(pal.data(), 383)));

  // Audio: a zero byte decodes to two samples; the first is the low nibble.
  const std::uint8_t one[1] = {0x00};
  auto a = afu::decode_audio(one, 1);
  CHECK(a.samples.size() == 2);
  // nibble 0 from state (0, step 7): diff = 7>>3 = 0 -> sample 0
  CHECK(a.samples[0] == 0);
  CHECK(!afu::decode_audio_by_extension(one, ".wav"));
  CHECK(afu::decode_audio_by_extension(one, ".RAC")->channels == 2);

  // A repeating sound: no jump from its end to where it goes on, and the rest untouched.
  for (std::size_t from : {std::size_t(0), std::size_t(5000)}) {
    afu::AudioClip hum;
    hum.channels = 2;
    for (int i = 0; i < 20000; ++i) {
      const double t = i * 0.02;
      hum.samples.push_back(std::int16_t(9000 * std::sin(t + 1)));
      hum.samples.push_back(std::int16_t(9000 * std::cos(t)));
    }
    const auto before = hum.samples;
    const std::size_t again = afu::smooth_loop(hum, from);
    CHECK(again == (from ? from : 1024) && hum.samples.size() == before.size());
    CHECK(std::equal(before.begin(), before.begin() + 2 * (20000 - 1024), hum.samples.begin()));
    for (std::size_t c = 0; c < 2; ++c) {
      CHECK(hum.samples[2 * 19999 + c] == before[2 * (again - 1) + c]);
      for (std::size_t i = 20000 - 1025; i < 19999; ++i)
        CHECK(std::abs(hum.samples[2 * (i + 1) + c] - hum.samples[2 * i + c]) < 400);
    }
  }
  afu::AudioClip tiny;
  tiny.samples = {1, 2, 3};
  CHECK(afu::smooth_loop(tiny, 1) == 1 && afu::smooth_loop(tiny, 9) == 0 && tiny.samples[2] == 3);
  CHECK(afu::away::ambient_sound(4, 2, false).loop_from == 0x3160);  // lbbigfar.rac (0x3b791)

  // Background: unsupported size is rejected.
  std::vector<std::uint8_t> small(100, 0);
  afu::HalfPalette gp{};
  CHECK(!afu::parse_background(small, gp));

  // B3: evaluate_condition HowClose passes full ConditionContext to walk_to, and ScriptHost::walk_to queues the action.
  {
    afu::away::LoadedRoom lr;
    lr.room.background.assign(640 * 480, 1);
    afu::away::ScriptHost sh(lr, 4, 10);
    sh.runner.auto_answer = true;

    afu::script::Object target, actor;
    std::int32_t tid = 0x40101, aid = 5, tx = 400, ty = 200, ax = 100, ay = 200;
    std::memcpy(&target.m[afu::script::obj::kId], &tid, 4);
    std::memcpy(&target.m[afu::script::obj::kWorldX], &tx, 4);
    std::memcpy(&target.m[afu::script::obj::kWorldY], &ty, 4);
    std::memcpy(&actor.m[afu::script::obj::kId], &aid, 4);
    std::memcpy(&actor.m[afu::script::obj::kWorldX], &ax, 4);
    std::memcpy(&actor.m[afu::script::obj::kWorldY], &ay, 4);

    afu::script::ConditionContext ctx;
    ctx.self = &target;
    ctx.event = afu::script::kUse;
    ctx.who = aid;
    ctx.other = 0x7001;
    ctx.x = tx;
    ctx.y = ty;
    sh.walk_to(ctx, tx, ty);
    CHECK(sh.events().queue0.size() == 1);
    if (!sh.events().queue0.empty()) {
      const auto& q = sh.events().queue0.front().ctx;
      CHECK(q.self == &target && q.event == afu::script::kUse && q.who == aid && q.other == 0x7001);
    }

    // B2: ^n console text must not open a speech dialog box.
    sh.talk(4, target, 5, "^0", -1, -1, -1);
    CHECK(sh.runner.said.empty());

    // Mask sprite (kWinFlags2 & 2) must be ignored by object_at (0x37607).
    afu::away::Actor mask_actor;
    mask_actor.s[afu::sprite::spr::kFlags] = afu::sprite::spr::kVisible;
    mask_actor.s[afu::sprite::spr::kWinFlags2] = 2;  // SETF 0x20: non-clickable mask
    std::int16_t mx = 100, my = 100, mw = 60, mh = 60;
    std::memcpy(&mask_actor.s[afu::sprite::spr::kX], &mx, 2);
    std::memcpy(&mask_actor.s[afu::sprite::spr::kY], &my, 2);
    std::memcpy(&mask_actor.s[afu::sprite::spr::kShownW], &mw, 2);
    std::memcpy(&mask_actor.s[afu::sprite::spr::kShownH], &mh, 2);
    lr.room.actors.push_back(mask_actor);
    const std::uint32_t mhnd = afu::away::ScriptHost::sprite_handle(lr.room.actors.size() - 1);
    afu::script::Object mask_obj;
    std::int32_t mid = 0x40210, sk = 1, neg1 = -1;
    std::memcpy(&mask_obj.m[afu::script::obj::kId], &mid, 4);
    mask_obj.m[afu::script::obj::kScreen] = 10;
    std::memcpy(&mask_obj.m[0x1c], &neg1, 4);
    std::memcpy(&mask_obj.m[0x20], &neg1, 4);
    std::memcpy(&mask_obj.m[0x3e], &mw, 2);
    std::memcpy(&mask_obj.m[0x40], &mh, 2);
    std::memcpy(&mask_obj.m[0xe8], &mhnd, 4);
    std::memcpy(&mask_obj.m[0xec], &sk, 4);
    sh.list_append(0x90, mask_obj);
    CHECK(sh.object_at(100, 80) == -1);
    lr.room.actors.back().s[afu::sprite::spr::kWinFlags2] = 0;
    CHECK(sh.object_at(100, 80) == mid);
    // Non-sprite shooter (e.g. Chodak probe 'gun port', 0x4060d): fab55e (0xab55e / 0x41b53)
    // must still fire the beam and play c_phaser.mac rather than returning early when sprite == 0.
    struct MockSounds final : afu::away::SoundPlayer {
      std::vector<std::string> played;
      std::uint32_t play_file(const std::string& name, int, int) override {
        played.push_back(name);
        return std::uint32_t(played.size());
      }
      std::uint32_t from_data(std::vector<std::uint8_t>, const std::string&) override { return 0; }
      void free(std::uint32_t) override {}
      std::string name(std::uint32_t) override { return {}; }
      void rewind(std::uint32_t) override {}
      void play(std::uint32_t, int) override {}
      bool playing(std::uint32_t) override { return false; }
    } mock_sounds;
    lr.room.sounds = &mock_sounds;

    afu::script::Object gun_port;
    std::int32_t gid = 0x4060d, gx = 150, gy = 186, zero = 0;
    std::int16_t neg1_16 = -1;
    std::memcpy(&gun_port.m[afu::script::obj::kId], &gid, 4);
    std::memcpy(&gun_port.m[afu::script::obj::kWorldX], &gx, 4);
    std::memcpy(&gun_port.m[afu::script::obj::kWorldY], &gy, 4);
    std::memcpy(&gun_port.m[0x1c], &neg1, 4);
    std::memcpy(&gun_port.m[0x20], &neg1, 4);
    std::memcpy(&gun_port.m[0x3e], &neg1_16, 2);
    std::memcpy(&gun_port.m[0x40], &neg1_16, 2);
    std::memcpy(&gun_port.m[0xe8], &zero, 4);
    std::memcpy(&gun_port.m[0xec], &zero, 4);

    sh.runner.auto_answer = false;
    bool beam_seen = false;
    int max_stage = -1;
    sh.runner.post([&] { sh.fab55e(&gun_port, actor); });
    for (int step = 0; step < 300 && sh.runner.busy(); ++step) {
      lr.room.clock += 4;
      sh.runner.frame();
      if (sh.phaser.on) {
        beam_seen = true;
        if (sh.phaser.stage > max_stage) max_stage = sh.phaser.stage;
      }
    }
    CHECK(!sh.runner.busy());
    CHECK(beam_seen && max_stage == 15);
    CHECK(sh.phaser.x1 == gx && sh.phaser.y1 == gy);
    CHECK(sh.phaser.x0 == ax && sh.phaser.y0 == ay);
    CHECK(mock_sounds.played.size() == 1 && mock_sounds.played[0] == "c_phaser.mac");
    lr.room.sounds = nullptr;
  }

  // Non-BSON sprites (MASK / STAT, e.g. vwlabwrl.spr, vwlabfin.spr, vwstarba.spr): earlier COMP frames
  // persist on screen when subsequent smaller delta COMP frames draw over them, and clear when hidden.
  {
    // Build a minimal 2-frame MASK sprite in memory:
    // Header "TRPS" (12B), MASK (8B), COMP#0 4x4 colour 0x22 (kind 1), POSN(10,10), TIME(16),
    // COMP#1 2x2 colour 0x44 (kind 1), POSN(10,10), PAUS (8B).
    auto append_u32 = [](std::vector<std::uint8_t>& b, std::uint32_t v) {
      for (int i = 0; i < 4; ++i) b.push_back(std::uint8_t(v >> (8 * i)));
    };
    auto append_tag = [&](std::vector<std::uint8_t>& b, const char (&t)[5], std::uint32_t len) {
      b.push_back(std::uint8_t(t[3]));
      b.push_back(std::uint8_t(t[2]));
      b.push_back(std::uint8_t(t[1]));
      b.push_back(std::uint8_t(t[0]));
      append_u32(b, len);
    };
    // Kind-1 packed run: top 6 bits = 62 (111110), next 8 bits = colour, next 8 bits = count-1 (22 bits total).
    auto append_solid_comp = [&](std::vector<std::uint8_t>& b, int w, int h, std::uint8_t col) {
      std::vector<std::uint8_t> packed;
      append_u32(packed, (1u << 16) | 0x0du);  // kind = 1, key = 0x0d
      std::uint64_t bitbuf = 0;
      int bitcnt = 0;
      for (int row = 0; row < h; ++row) {
        const std::uint32_t code = (62u << 16) | (std::uint32_t(col) << 8) | std::uint32_t(w - 1);
        bitbuf = (bitbuf << 22) | code;
        bitcnt += 22;
        while (bitcnt >= 8) {
          bitcnt -= 8;
          packed.push_back(std::uint8_t((bitbuf >> bitcnt) & 0xff));
        }
      }
      if (bitcnt > 0) packed.push_back(std::uint8_t((bitbuf << (8 - bitcnt)) & 0xff));
      while ((packed.size() % 4) != 0) packed.push_back(0);
      append_tag(b, "COMP", std::uint32_t(16 + packed.size()));
      append_u32(b, std::uint32_t(w));
      append_u32(b, std::uint32_t(h));
      b.insert(b.end(), packed.begin(), packed.end());
    };

    std::vector<std::uint8_t> spr_bytes;
    append_tag(spr_bytes, "SPRT", 0);
    append_u32(spr_bytes, 0);
    append_tag(spr_bytes, "MASK", 8);
    append_solid_comp(spr_bytes, 4, 4, 0x22);
    append_tag(spr_bytes, "POSN", 16);
    append_u32(spr_bytes, 10);
    append_u32(spr_bytes, 10);
    append_tag(spr_bytes, "TIME", 12);
    append_u32(spr_bytes, 16);  // 1 tick
    append_solid_comp(spr_bytes, 2, 2, 0x44);
    append_tag(spr_bytes, "POSN", 16);
    append_u32(spr_bytes, 10);
    append_u32(spr_bytes, 10);
    append_tag(spr_bytes, "PAUS", 8);

    afu::away::SpriteBank bank([&](const std::string&) -> std::optional<std::vector<std::uint8_t>> { return spr_bytes; });
    const int fid = bank.load("testmask.spr");
    CHECK(fid == 0);
    afu::away::Room room;
    room.background.assign(640 * 480, 0);
    room.actors.push_back(afu::away::make_actor(bank, fid, 0));
    CHECK(!room.actors[0].bson);

    afu::sprite::Canvas canvas;
    afu::away::update(room, bank);  // Frame 0: 4x4 at (10,10) -> x=[8..11], y=[6..9] = 0x22
    afu::away::draw(room, bank, canvas);
    CHECK(canvas.pixels[6 * 640 + 8] == 0x22 && canvas.pixels[9 * 640 + 9] == 0x22);

    room.clock += 4;
    afu::away::update(room, bank);  // Frame 1: 2x2 at (10,10) -> x=[9..10], y=[8..9] = 0x44
    afu::away::draw(room, bank, canvas);
    // Outer pixel from Frame 0 (8,6) must remain 0x22, while inner pixel from Frame 1 (9,8) becomes 0x44!
    CHECK(canvas.pixels[6 * 640 + 8] == 0x22);
    CHECK(canvas.pixels[8 * 640 + 9] == 0x44);

    afu::away::hide(room.actors[0]);
    CHECK(room.actors[0].retained.empty());
  }

  // Conversation results when Picard (object ID 0) speaks without an executing object (e.g. Shanok viewscreen
  // conversation 95,11,0 at Horst III): ConvRunContext::has_self distinguishes Picard (id 0) from no self,
  // and execute_alter's immediate "1@..." talk token invokes talk on Picard rather than dereferencing null.
  {
    struct PicardConvHost final : afu::ConversationHost {
      afu::ConvObject picard{0, 0x20, 0, 0, 0, 0, 0};
      bool ran = false;
      afu::ConvRunContext got{};
      std::vector<std::uint8_t> file(std::int8_t, std::int8_t) override { return {}; }
      afu::ConvObject* find_object(int id) override { return id == 0 ? &picard : nullptr; }
      bool in_away_team(const afu::ConvObject* o) override { return o != nullptr; }
      void run_results(const afu::ConvRunContext& c, const std::vector<afu::ResultBlock>&) override {
        ran = true;
        got = c;
      }
    } ch;

    afu::ConversationStore store;
    afu::ConvEntry entry;
    entry.conv.world = 95;
    entry.conv.number = 11;
    afu::ConvSituation sit;
    sit.state_count = 1;
    sit.states = {2};
    afu::ConvResponse resp;
    resp.id = 0;
    resp.text = "Bad news.";
    resp.who_can_say = 1u << 0;  // Picard (0)
    resp.f1c = -1;
    resp.f34 = -1;
    afu::Result dummy_res;
    dummy_res.type = 0x1107;
    dummy_res.image.assign(0xc8, 0xff);
    dummy_res.image[0x0b] = 0;
    dummy_res.image[0x0c] = 0;
    std::int32_t target_id = 0x5f0121;
    std::memcpy(&dummy_res.image[0x14], &target_id, 4);
    std::uint16_t zero16 = 0;
    std::memcpy(&dummy_res.image[0x18], &zero16, 2);
    dummy_res.image[0x1f] = 0;
    dummy_res.image[0x38] = 0;
    const char talk_tok[] = "1@11,3";
    std::memcpy(&dummy_res.image[0x4c], talk_tok, sizeof talk_tok);
    resp.results.push_back(afu::ResultBlock{std::nullopt, {dummy_res}});
    sit.responses.push_back(resp);
    entry.conv.situations.push_back(sit);

    bool flag = true;
    CHECK(afu::conversation_step(store, ch, entry, 0, 0, flag) == -1);
    CHECK(ch.ran && ch.got.has_self && ch.got.self_id == 0 && ch.got.who == 0);

    // Also verify who == -1 with no executing_object sets has_self == false, and execute_alter is null-safe.
    entry.conv.situations[0].states[0] = 2;
    entry.conv.situations[0].responses[0].who_can_say = 0xffffffffu;
    entry.conv.situations[0].responses[0].text.clear();
    ch.ran = false;
    flag = true;
    CHECK(afu::conversation_step(store, ch, entry, 0, -1, flag) == -1);
    CHECK(ch.ran && !ch.got.has_self && ch.got.self_id == 0);

    // Run the Alter record through ScriptHost with Picard (id 0) as ctx.self.
    afu::away::LoadedRoom lr;
    lr.room.background.assign(640 * 480, 0);
    afu::script::Object picard_obj, shanok_obj;
    // ScriptHost finds objects in its loaded table (or the game files), not in the display lists, so the test
    // host hands out its two objects directly
    struct TestHost final : afu::away::ScriptHost {
      using ScriptHost::ScriptHost;
      afu::script::Object* picard = nullptr;
      afu::script::Object* shanok = nullptr;
      afu::script::Object* object_find(std::int32_t id) override {
        if (id == 0) return picard;
        if (id == 0x5f0121) return shanok;
        return ScriptHost::object_find(id);
      }
    } sh(lr, 0x5f, 0);
    sh.picard = &picard_obj;
    sh.shanok = &shanok_obj;
    sh.runner.auto_answer = true;
    std::int32_t pid = 0;
    std::memcpy(&picard_obj.m[afu::script::obj::kId], &pid, 4);
    std::memcpy(&shanok_obj.m[afu::script::obj::kId], &target_id, 4);
    sh.list_append(0x74, picard_obj);
    sh.list_append(0x90, shanok_obj);

    afu::script::ConditionContext sctx;
    sctx.self = &picard_obj;
    sctx.who = 0;
    CHECK(afu::script::execute_alter(sh, sctx, dummy_res.image) == 0);
    sctx.self = nullptr;
    CHECK(afu::script::execute_alter(sh, sctx, dummy_res.image) == 0);
  }

  // Astrogation open_astro / autowarp target preservation (0x4828f / 0x60823):
  // Selection with sector == -1 preserves previous selection, while a valid autowarp target overrides it.
  {
    afu::astro::Universe u;
    u.sectors.resize(512);
    for (int i = 0; i < 512; ++i) u.sectors[std::size_t(i)].index = i;
    afu::astro::StarSystem horst_sys{};
    horst_sys.id = 10;
    horst_sys.kind = 0x20;
    horst_sys.x = 106; horst_sys.y = 84; horst_sys.z = 99;
    u.sectors[293].systems.push_back(horst_sys);
    afu::astro::StarSystem cymkoe_sys{};
    cymkoe_sys.id = 11;
    cymkoe_sys.kind = 0x20;
    cymkoe_sys.x = 92; cymkoe_sys.y = 76; cymkoe_sys.z = 56;
    u.sectors[156].systems.push_back(cymkoe_sys);

    std::vector<std::uint8_t> block(0x1d00, 0);
    std::int32_t sx = 90, sy = 90, sz = 90;
    std::memcpy(&block[0x14], &sx, 4);
    std::memcpy(&block[0x18], &sy, 4);
    std::memcpy(&block[0x1c], &sz, 4);
    block[0x25c + (0x2102d4 - 0x210258)] = 1;  // fresh
    block[0x6e2 + 10 * 2] = 0x1d;
    block[0x6e2 + 11 * 2] = 0x1d;
    std::vector<std::uint8_t> bg(640 * 480, 0);
    std::vector<afu::IndexedBitmap> pics(0x60);
    afu::astro::Astro astro;

    afu::astro::Selection horst;
    horst.sector = 293; horst.system = 0;
    CHECK(afu::astro::open_astro(astro, u, block, bg, pics, 100, &horst));
    afu::astro::start_autowarp(astro, 500);
    CHECK(afu::astro::astro_engage(astro, 200));
    afu::astro::close_astro(astro);

    std::int32_t dx = 0, dy = 0, dz = 0;
    std::memcpy(&dx, &block[0x2c], 4);
    std::memcpy(&dy, &block[0x30], 4);
    std::memcpy(&dz, &block[0x34], 4);
    CHECK(dx == 106 && dy == 84 && dz == 99);

    // param_1 == -1 (Selection::sector == -1) keeps the previous Horst selection.
    afu::astro::Selection none;
    CHECK(afu::astro::open_astro(astro, u, block, bg, pics, 300, &none));
    CHECK(astro.sel.sector == 293 && astro.sel.system == 0);
    afu::astro::close_astro(astro);

    // Pending autowarp target (Cymkoe) replaces Horst and engages course to (92, 76, 56).
    afu::astro::Selection cymkoe;
    cymkoe.sector = 156; cymkoe.system = 0;
    CHECK(afu::astro::open_astro(astro, u, block, bg, pics, 400, &cymkoe));
    afu::astro::start_autowarp(astro, 700);
    CHECK(afu::astro::astro_engage(astro, 500));
    afu::astro::close_astro(astro);
    std::memcpy(&dx, &block[0x2c], 4);
    std::memcpy(&dy, &block[0x30], 4);
    std::memcpy(&dz, &block[0x34], 4);
    CHECK(dx == 92 && dy == 76 && dz == 56);

    // Back into astrogation under way: the distance to the remembered selection is measured on opening
    // (0x4828f -> 0x49e6a), so a faster speed and ENGAGE take effect instead of only beeping.
    CHECK(afu::astro::open_astro(astro, u, block, bg, pics, 600, nullptr));
    CHECK(astro.sel.sector == 156 && astro.sel.system == 0);
    CHECK(astro.travel > 0);
    CHECK(afu::astro::astro_press(astro, 515, 60, 610) == 0);    // COURSE
    CHECK(afu::astro::astro_press(astro, 510, 105, 900) == 0);   // speed up: 7.0 -> 7.1
    CHECK(afu::astro::astro_press(astro, 500, 175, 950) == 4);   // ENGAGE
    std::int32_t ship_speed = 0;
    std::memcpy(&ship_speed, &block[0x10], 4);
    CHECK(ship_speed == 710);
    afu::astro::close_astro(astro);
  }

  // Arriving at a starbase inside a star system asks for trigger 8 (docking and repairs, 0x4fe29); an outpost,
  // a planet or the system itself asks for trigger 10 (standard orbit).
  {
    afu::astro::Universe u;
    u.sectors.resize(512);
    for (int i = 0; i < 512; ++i) u.sectors[std::size_t(i)].index = i;
    for (int k = 0; k < 2; ++k) {
      afu::astro::SpecialPlace place;
      place.kind = k == 0 ? 0x83 : 0x84;
      place.name = k == 0 ? "Starbase" : "Outpost";
      place.sector = 89;
      place.system = k;
      u.places_b.push_back(place);
      afu::astro::StarSystem system{};
      system.id = std::int16_t(10 + k);
      system.kind = 0x20;
      system.seed = 1;
      system.x = 25 + k; system.y = 65; system.z = 25;
      system.flags = k == 0 ? 0xc : 4;
      system.place_kind = place.kind;
      system.place = k;
      u.sectors[89].systems.push_back(system);
    }
    const std::vector<std::uint8_t> bg(640 * 480, 0);
    const std::vector<afu::IndexedBitmap> pics(0x60);
    auto arrive = [&](int system, int planet, int special) {
      std::vector<std::uint8_t> block(0x1d00, 0);
      const std::int32_t from = 90;
      for (std::size_t at : {0x14, 0x18, 0x1c}) std::memcpy(&block[at], &from, 4);
      block[0x25c + (0x2102d4 - 0x210258)] = 1;  // fresh
      block[0x6e2 + 10 * 2] = block[0x6e2 + 11 * 2] = 1;  // charted
      afu::astro::Astro astro;
      afu::astro::Selection to;
      to.sector = 89;
      to.system = std::int16_t(system);
      to.planet = std::int16_t(planet);
      to.special = std::int16_t(special);
      CHECK(afu::astro::open_astro(astro, u, block, bg, pics, 100, &to));
      afu::astro::start_autowarp(astro, 500);
      CHECK(afu::astro::astro_engage(astro, 200));
      afu::astro::close_astro(astro);
      CHECK(afu::astro::travel_tick(block, 201) == 0);  // under way
      return afu::astro::travel_tick(block, 200 + 100000000);
    };
    CHECK(arrive(0, 0, 0) == 8);
    CHECK(arrive(0, 0, -1) == 10);
    CHECK(arrive(0, -1, -1) == 10);
    CHECK(arrive(1, 0, 0) == 10);
  }

  // A screen change replaces only the screen's part of the room (0xa139a): the session's hooks, clock and
  // random state stay. (The sprites' link to their objects was once lost on every screen change.)
  {
    afu::away::Room room;
    int owner_calls = 0, palette_calls = 0;
    room.owner = [&](std::int32_t) { ++owner_calls; return std::span<std::uint8_t>(); };
    room.on_palette = [&](std::uint32_t) { ++palette_calls; };
    room.overlay = [](afu::sprite::Canvas&) {};
    room.clock = 1234;
    room.rand_state = 99;
    room.actors.resize(3);
    afu::away::Room next;
    next.actors.resize(5);
    next.background.assign(10, 7);
    room.take_screen(std::move(next));
    CHECK(room.actors.size() == 5 && room.background.size() == 10);
    CHECK(room.clock == 1234 && room.rand_state == 99);
    CHECK(room.owner && room.on_palette && !room.overlay);
    room.owner(1);
    room.on_palette(0);
    CHECK(owner_calls == 1 && palette_calls == 1);

    // ... and the old screen's sprites are destroyed as by 0x240f2: their sounds unloaded
    struct Sounds : afu::away::SoundPlayer {
      std::vector<std::uint32_t> freed;
      std::uint32_t play_file(const std::string&, int, int) override { return 0; }
      std::uint32_t from_data(std::vector<std::uint8_t>, const std::string&) override { return 0; }
      void free(std::uint32_t h) override { freed.push_back(h); }
      std::string name(std::uint32_t) override { return {}; }
      void rewind(std::uint32_t) override {}
      void play(std::uint32_t, int) override {}
      bool playing(std::uint32_t) override { return false; }
    } sounds;
    room.sounds = &sounds;
    const std::uint32_t hum = 7;
    std::memcpy(&room.actors[2].s[afu::sprite::spr::kSound], &hum, 4);
    room.take_screen(afu::away::Room());
    CHECK(sounds.freed.size() == 1 && sounds.freed[0] == 7);
    CHECK(room.sounds == &sounds && room.actors.empty());
  }

  if (failures) return 1;
  std::puts("ok");
  return 0;
}
