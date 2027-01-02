// The game's script system (the ported newobj/ code, afu/script/) running on the native away-team
// screen: objects are loaded from their o_XXXXXX.bst files, object setup (0xa7eac) creates their
// sprites and clickable areas in the Room, and events (look, use, talk, walk) run their scripts.
// Engine services the scripts call are implemented where the native engine has them; the others are
// recorded in `unhandled` (by name) so it is visible which ones a screen needs next.
#pragma once
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <map>

#include "afu/engineering/systems.h"
#include <optional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "afu/away/effects.h"
#include "afu/engineering/systems.h"
#include "afu/away/tricorder.h"
#include "afu/away/load.h"
#include "afu/away/savegame.h"
#include "afu/maps.h"
#include "afu/worldfiles.h"
#include "afu/conversation/store.h"
#include "afu/script/event.h"

namespace afu::away {

inline void w32_world(std::vector<std::uint8_t>& w, std::size_t at, std::int32_t v) { std::memcpy(&w[at], &v, 4); }

// A line someone says (TalkSay 0xafd5f, conversation lines 0x1e3d0): shown in a speech box.
struct Speech {
  std::int32_t speaker = -1;  // object id
  std::string text;
  std::int32_t voice[3] = {-1, -1, -1};
  std::string voice_file;     // the .vac file spoken with it (VoiceFileName 0xb04fb), empty: none
  // 0x1e3d0's last two arguments: the picture sets the speaker's own sprite on the screen plays while
  // the line is spoken (their mouth moving) and once it has been (0x1e0f6); -1: none. Conversation
  // lines pass the step's (0x9ac1c: 2 and 1 on the bridge), descriptions 0x1e and 0x20 (0xafd5f).
  std::int32_t talk_set = -1, done_set = -1;
};

// 0xb04fb: the voice file for a line. kind 0 (conversations), 'l' (descriptions), 't' (talk text),
// 'h' (advice); empty when b or c is -1.
std::string voice_file_name(int kind, std::int32_t who, std::int32_t a, std::int32_t b, std::int32_t c);

// Scripts run the way the original runs them: straight through, stopping inside a speech box or a
// choice until the player answers, while the screen keeps animating. Here a script runs on its own
// thread, and only one side (script or screen) runs at any moment: the script hands control back at
// every point where the original would let the screen go on (a box waiting for a click, waiting for
// an animation), so nothing is shared while both run.
class ScriptRunner {
 public:
  ScriptRunner();
  ~ScriptRunner();
  void post(std::function<void()> job);     // runs after the jobs before it
  void frame();                             // screen side: let the script go on until it waits again
  bool busy() const;  // a script is running or waiting to run
  // what the script waits for
  const Speech* line() const { return line_ ? &*line_ : nullptr; }
  const std::vector<std::string>* menu() const { return menu_.empty() ? nullptr : &menu_; }
  // a question box with buttons (0x1ffb2) the script waits on
  struct Ask {
    std::string text;
    std::vector<std::string> buttons;
    int x = 320, y = 200;
    std::int32_t icon = 0;  // icon.map id of the picture beside the text
  };
  const Ask* asked() const { return ask_ ? &*ask_ : nullptr; }
  void answer(int pick);                    // the player clicked the box / picked a choice
  // script side
  void wait_frame();
  void say(Speech s);
  int choose(std::vector<std::string> options);
  int request(Ask a);
  bool auto_answer = false;                 // tools: lines are recorded and the first choice is taken
  // Sweep (thread guard): a wait called from any thread but the script thread would hand the turn to
  // a script that is not waiting and freeze both. Such a wait is skipped (a box answers 0) and this is
  // called with what it was, so the front end can report it with a backtrace.
  std::function<void(const char* what)> on_wrong_thread;
  bool on_runner_thread() const;
  void* native_thread();                    // the script thread's handle (watchdog backtraces)
  std::vector<Speech> said;                 // every line, oldest first (tools)

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  bool active_ = false;
  std::optional<Speech> line_;
  std::vector<std::string> menu_;
  std::optional<Ask> ask_;
  int answer_ = -1;
  bool answered_ = false;
};

// A clickable area without a picture (0x1ae45), e.g. "TS-Control Panel".
struct ClickArea {
  std::int16_t left = 0, top = 0, right = 0, bottom = 0;
  std::int32_t depth = 0;
  std::int32_t object = -1;
  bool enabled = true;
};

class ScriptHost : public script::EventHost {
 public:
  ScriptHost(LoadedRoom& room, int world, int screen);
  ~ScriptHost();
  // Takes the game state from a save (0xae294): world fields, the diffs applied to every object as it
  // is loaded, the away team, the room and the other object lists, the conversation states.
  // Call before setup_screen. The room should have been built for s.sector / s.screen.
  void load_save(const SaveGame& s);
  // 0xa248e (start-up, from 0xaaa9c): world 0's screen 0 (the crew) and screen 0x70 (the inventory) loaded
  // and set up as 0xa1953 does; the crew but object 9 into list 0x74 (flag 0x20), the inventory into 0x84
  void load_crew_and_inventory();
  // 0xa1953's part for the crew left lying (list 0x78) on the current screen: their figures where they lay;
  // returns those who have come round meanwhile (to get up once the screen is set up, 0xa52f8)
  std::vector<script::Object*> place_downed_crew(bool from_save);
  void load_screen_objects(bool with_team);
  void load_screen_objects_now();
  // Loads the screen's objects (wWWSSobj.bst) and runs object setup on each, plus the crew.
  void setup_screen();
  void trace_crew(std::int32_t who = -1);
  // The object under (x, y): sprites and click areas from front to back; -1 none.
  std::int32_t object_at(int x, int y, bool use_without_item = false, bool holding = false);
  // Runs an event the way a click does (Execute 0xa92ee), on the script runner.
  void click(std::uint8_t event, std::int32_t object, std::int32_t who, int x, int y, std::int32_t other = -1, bool clear_queue = false);
  // A click as the away screen makes it (0x37f93): the event, then (0x371f5) the default line for
  // `line_event` if the object's lists said nothing. Use events adjust the status first: with an item
  // in hand | 2 (the tricorder: | 0x100000 and its sound unless 0x8000), without & ~2.
  void click_with_line(std::uint8_t event, std::int32_t object, std::int32_t who, int x, int y, std::int32_t other,
                       int line_event, std::int32_t item_in_hand, bool always = false, bool clear_queue = true);
  // 0x37f93: a click on the picture first drops what the current person still had queued
  // (EventQueueService(person, 2)); the item slots (0x3928c) do not
  // the last three voices (0x1683b4..: newest first) for the backspace key (0x9d4bc)
  std::array<std::string, 3> last_voices;
  // The same, run at once (tools); lines and choices go through `runner` with auto_answer.
  std::uint32_t click_event(std::uint8_t event, std::int32_t object, std::int32_t who, int x, int y, std::int32_t other = -1);
  // Screen change (0xa139a): the room is rebuilt for `screen` of the current world, the away team
  // placed at the entrance (world +0x28) or where they are, the screen's objects set up, and the
  // screen's start-up event run. Sets `screen_changed` (the front end rebuilds what it keeps of the room).
  void change_screen(int screen, int flag);
  // the screen's start-up event (w_XXstrt.bst), delayed one tick (part of 0xa139a with flag 0); the int
  // form looks the screen up (none when its record names no event)
  void screen_startup_event(int screen);
  void screen_startup_event(const afu::ScreenEntry& e);
  // A screen entered without a screen change (a mission start or a loaded save, 0xa139a with flag 1 and
  // 0xae294): the region states, the lists with the team placed (0xa1c49, not at the entrance), the
  // screen's objects, then the screen's record copied into the world and its advice timer
  void enter_screen(bool from_save);
  // The away mission starts (0x1319a after the transporter): the room built for world +0x24 / +0x20 with
  // no team in it; enters it as a screen change from no screen, the team at the entrance +0x38
  void start_mission();
  // the screen's record with a kept screen-info change applied (0xad6d4)
  std::optional<afu::ScreenEntry> screen_entry(int sector, int screen);
  bool stop_sound_bed = false;  // 0x22ce4(0) at a screen change: the front end stops the music / ambient
  // A screen result sent the away team to the ship (0xa139a with world +0x24 0 or 0x5f): the away
  // screen ends; world +0x20 says which room of the ship (0 bridge, 1 transporter, 10 holodeck)
  bool to_ship = false;
  // 0x12e8c: the away mission is over (`sector`: the mission's world). The room's objects are put
  // away, the team goes back to the crew (+0x74, healed), the kit goes back to the ship's equipment
  // (+0x84; the mission's own items marked as left on their world, screen 0xff); world +0x24 = 0x5f.
  void end_away_mission(int sector);
  // the handle the scripts use for actor `index` of the room
  static std::uint32_t sprite_handle(std::size_t index) { return 0x1000000u | std::uint32_t(index); }
  bool screen_changed = false;
  // the computer's readings (save block 0) and a tricorder screen a script asked for ("~n"):
  // the front end opens it and clears tricorder_pending when it is closed
  ComputerState computer;
  // 0x9d595f6: the record of conversation `index` (newest first) as text ("Name: line" per line);
  // empty when there is none
  std::string replay_text(int index);
  int replay_count() const { return int(conversations_.replay_list().size()); }  // 0x2b6da on 0x2114f0
  int tricorder_request = 0;
  bool tricorder_pending = false;
  // 0x3b38c a: bit 8 of +0x15 of the empty window 0x20fd28 (0x3bcf1 makes it in front of the away
  // screen's window 0x20fd34). With it set, WindowDispatchEvent (0x1aab0) passes no event but 8/9 on
  // to the windows behind, so the away screen gets no clicks, moves, keys or ticks (0x3bc6a: the
  // triggers); boxes opened later (lines, choices, the tricorder, the hail box) are in front and work
  bool keys_blocked = false;
  bool comm_enabled = true;    // 0x3b38c b (0x20fda1): the communicator button works
  bool closeup() const { return world_[0x5c] != 0; }
  // save block 1: the ship's astrogation state (ast_stat.dat layout); null without a save
  std::vector<std::uint8_t>* astro_block() { return save_ ? &save_->blocks[1] : nullptr; }
  // a world field (the ship side: +0x34 the mission, the beam-down place)
  std::int32_t world_i32(std::size_t at) const { std::int32_t v; std::memcpy(&v, &world_[at], 4); return v; }
  void set_world_i32(std::size_t at, std::int32_t v) { w32_world(world_, at, v); }  // world +0x5c: a close-up screen (no walk mode)
  bool panel_changed = false;
  // The phaser beam being drawn (0xab55e); drawn by the room among the actors.
  PhaserBeam phaser;
  bool tng_transporter = false;
  bool tv_beam_sounds = false;  // the original's two transporter sounds the other way round
  // Sounds the engine plays itself (phaser, transporter): the front end plays and clears them.
  std::vector<std::string> sounds_to_play;
  void f36f51(bool update);  // 0x36f51: the current person; one out of the team is replaced (with update: the next one)
  void set_current_person(std::int32_t who);  // 0x3bcf1 / 0xae294
  std::int32_t current_person() const { return current_person_; }  // 0x20fda4 (scripts writing world +8 do not change it)
  std::int32_t selected_crew() const { std::int32_t v; std::memcpy(&v, &world_[8], 4); return v; }   // the carried items or the panel changed (the front end rebuilds it)
  // The player picked a crew member (world +8 speaker, +0x10 current character).
  void select(std::int32_t who);
  // The phaser bar's setting (0x38a00): world +0x18 = 0 stun (slots 0-3), 1 low, 2 medium, 3 high.
  void set_phaser_slot(int slot) { phaser_bar_slot = slot; w32_world(world_, 0x18, slot < 4 ? 0 : slot < 8 ? 1 : slot < 12 ? 2 : 3); }
  int phaser_bar_slot = 0;
  std::vector<std::uint8_t> movie_seen;  // save block 2 (0x19d0a): a byte per movie.map entry, 1 once played
  std::int16_t choice_pos[2] = {400, 300}, speech_pos[2] = {100, 300};  // loader ids 0 and 1, written on save  // 0x20fdc8, saved in block 8
  // Call every tick after the room's update: walks that ended run the events waiting for them.
  void tick();
  // On the ship (the bridge 0x61ae7) the ship side's triggers run every 25 ticks, the away side's never.
  bool ship_side = false;
  bool ship_hold = false;  // another room of the ship is up (holodeck, transporter): the bridge's ticks stop
  int bridge_ticks = 0;  // 0x160a8c

  ScriptRunner runner;
  bool tracing = false;
  std::string dist_trace_;
  std::vector<std::string> trace;          // engine calls, when tracing
  std::set<std::string> unhandled;         // engine services called but not connected yet ("where: details")
  // Each new UNHANDLED case as it happens (the front end writes it to openafu.log at once, so a
  // run that freezes afterwards still has it). Any thread; one side runs at a time.
  std::function<void(const std::string&)> on_report;
  void report(const char* where, const std::string& details) override;
  // Sweep self-checks (AFU_CHECK=1): each broken rule as "<rule>: <ids>" (empty: all hold).
  std::vector<std::string> self_check();
  // Sweep driver: every loaded object as one line "id where kind flags x y name lists=u/g/l/t
  // trans=id" (where: team, down (0x78), item (carried), screen (this screen), off); and the game
  // state as text (world, team, lists, region states, each object's flags / screen / place / phaser)
  // for comparing a save with its reload.
  std::vector<std::string> sweep_objects();
  std::string state_dump(bool with_places);
  std::vector<ClickArea> areas;
  std::string object_name(std::int32_t id);

  // ---- script::EventHost
  script::Object* object_find(std::int32_t id) override;
  script::Object* object_find_loaded(std::int32_t id) override;
  script::Object* current_character() override;
  std::int32_t current_screen() override { return screen_; }
  bool in_away_team(const script::Object& o) override;
  bool is_stunned(const script::Object& o) override;
  std::vector<script::Object*> objects_for_position_test() override;
  std::uint32_t random(std::uint32_t n) override;
  void walk_to(const script::ConditionContext& ctx, std::int32_t x, std::int32_t y) override;
  void tricorder_sound() override {  // tricordr.rac, unless it is still playing
    if (!r_.room.sounds) return;
    if (tricorder_sound_ && r_.room.sounds->playing(tricorder_sound_)) return;
    if (tricorder_sound_) r_.room.sounds->free(tricorder_sound_);
    tricorder_sound_ = r_.room.sounds->play_file("tricordr.rac", 0, 0x7fff);
  }
  std::uint32_t tricorder_sound_ = 0;
  bool world_flag0() override { return world_[0] != 0; }
  std::int32_t world_field8() override;
  std::int32_t now() override { return r_.room.clock; }
  void f3fa61(int kind, std::int32_t x, std::int32_t y, std::int32_t& out_field_c4, std::int32_t& out_value) override;
  void f24749(std::uint32_t sprite, std::int32_t value) override;
  void sprite_move(std::uint32_t sprite, std::int32_t x, std::int32_t y) override;
  void f124b8(std::uint32_t sprite, std::int32_t value) override;
  // An autowarp the scripts order (ExecAlter on the Enterprise): 0x4f7ec finds the place by its code in
  // table 0x159f38 (0x210344: sector, system, planet, kind, index); 0x210350 asks for it, 0x210354 the speed
  std::array<std::int16_t, 5> autowarp_target{};
  std::int32_t autowarp_pending = 0;
  std::int32_t autowarp_speed = 0;
  // the warp-out films (0x46566): how many the game shows (0x159ebc, loader id 4) and 0x21066c, set by a
  // script (general result 1000): the next warp shows a new one
  int warp_films = 1;
  // The original keeps 0x21066c in memory only. Our beam-up is a save and a load, and most missions set it
  // just before the beam-up, so save_file counts the film that is due, and this takes it back after
  // load_save: the last film counted was never shown. The original reads such a save as it is.
  void restore_warp_film(std::span<const MovieEntry> movies);
  // the Enterprise's systems (save block 7, engineer/*.cpp); none until a save is loaded
  std::optional<engineering::ShipSystems> ship;
  bool warp_film_new = false;
  void set_time(std::int32_t code) override;
  void set_global_210350(std::int32_t v) override { autowarp_pending = v; }
  void set_global_210354(std::int32_t v) override { autowarp_speed = v; }
  // What the ship's room loop returns from its polls (-1 none): 0x104 astrogation for an autowarp
  // (0x61ae7), (world +0x28 << 8) | 0xfe the end of the game (world +0x20 = 0xfe)
  int ship_result = -1;
  bool in_astro = false;    // astrogation polls every 16 passes (0x437d3) instead of the bridge's 25
  bool astro_poll = false;  // set by such a poll: the caller engages a waiting autowarp, or re-aims one
  int astro_ticks = 0;
  // newobj/result.cpp 0xa28e6: a ship (not the Enterprise) moving through the galaxy (list 0x2115cc,
  // newest first; not saved)
  struct Travel {
    std::int32_t id, start, duration;
    std::int32_t from[3], to[3];
  };
  std::vector<Travel> travels;
  void queue_travel(std::int32_t id, std::int32_t start, std::int32_t duration, const std::int32_t from[3], const std::int32_t to[3]) override {
    Travel t{id, start, duration, {from[0], from[1], from[2]}, {to[0], to[1], to[2]}};
    travels.insert(travels.begin(), t);
  }
  // 0xa7cad (on the ship, each pass): moves the travelling ships; the first that has arrived is put at its
  // destination and dropped, and that ends the pass
  void travel_tick(std::int32_t clock);
  void object_get(script::Object& o) override { script::object_get_impl(*this, o); }
  void object_drop(script::Object& o) override { script::object_drop_impl(*this, o); }
  void object_activate(script::Object& o) override { script::object_activate_impl(*this, o); }
  void object_deactivate(script::Object& o) override { script::object_deactivate_impl(*this, o); }
  void execute(script::Object* self, int event, std::int32_t a, std::int32_t b, std::int32_t x, std::int32_t y) override {
    execute_event(self, std::uint8_t(event), a, b, x, y);
  }
  void f56c2(script::Object& o) override { script::object_f56c2_impl(*this, o); }
  void f56a3() override {}
  void f570c(script::Object& o) override { script::object_f570c_impl(*this, o); }
  void f57ad(script::Object& o) override { script::object_f57ad_impl(*this, o); }
  bool timed_contains(script::Object& o) override { return list_contains(0xa8, o); }
  void timed_add(script::Object& o) override { list_append(0xa8, o); }
  void timed_remove(script::Object& o) override { list_remove(0xa8, o); }
  void f5fcf2() override { ship_picture_changed = true; }  // 0x5fcf2: the bridge redraws the viewer
  bool ship_picture_changed = false;
  void f24090(std::uint32_t sprite) override;
  void f20d30(std::uint32_t sprite) override;
  void f24492(std::uint32_t sprite, std::int32_t value) override;
  // 0x1e3d0 / 0x1e0f6: the sprite that says a line of `who`'s on the screen (0 none): the
  // conversation's speaker sprite (0x2114dc) when it shows `who` (< 0x10), else `who`'s own sprite when
  // it is a screen sprite (+0xec == 1) whose script set flag bit 1 (sprite +0x3c)
  std::uint32_t speaking_sprite(std::int32_t who);
  // 0x61c20: a bridge crew member's sprite is theirs (object +0xe8, +0xec = 1, sprite +0xa4 = the
  // object); 0x6231d(1): when the bridge goes, an object still showing it gets 0 and -1 back
  void bind_sprite(std::int32_t object, int actor_index);
  void unbind_sprite(std::int32_t object, int actor_index);
  // 0x1e3d0 / 0x1e0f6: picture set `set` (when >= 0) on that sprite while it is shown (+0x38 bit 1)
  void speaker_plays(std::uint32_t sprite, std::int32_t set);
  void wait_for_sprite(std::uint32_t sprite, std::int32_t anim) override;
  void talk(std::int32_t world, script::Object& self, std::int32_t speaker, const char* text, std::int32_t a, std::int32_t b, std::int32_t c) override;
  void faaf8e(std::int32_t who, script::Object& o) override;
  void fabe6a(script::Object& o) override { flush_object(o); }  // 0xabe6a
  script::Object* object_from_sprite(std::uint32_t sprite) override;
  std::vector<script::Object*> away_team() override { return list_objects(0x7c); }
  std::vector<script::Object*> room_objects() override { return list_objects(0x78); }
  std::int32_t current_sector() override { return world_number_; }
  std::uint32_t rand_b1b57() override;
  void seed(std::uint32_t state) { rand_ = state; }  // srand (0x1319a, with the time)
  std::int32_t f275d0(std::uint32_t sprite) override;
  void damage(script::Object& o, std::int32_t slot, std::int8_t amount) override;
  void fab55e(script::Object* shooter, script::Object& target) override;
  void fa5415(script::Object& o) override;
  void fa52f8(script::Object& o, int flag) override;
  void fa7eac(script::Object& o) override { script::object_setup_impl(*this, o); }
  std::int32_t fad7e4(std::int32_t id) override;                // 0xad7e4: the screen a moved object went to, -1 none
  void fad1a8(std::int32_t id) override;                        // 0xad1a8: forget that move
  void fad301(script::Object& o, std::int32_t screen) override; // 0xad301: the object goes to that screen
  void f62be4(const std::vector<std::uint32_t>& sprites, int out, int quick) override;
  // 0x23940(1 in / 2 out, bits: 1 music, 2 screen): fades in 17 steps every 2 clock units (the
  // screen's palette 0x2388c, the music's volume 0x237d8); a new screen's palette ends a fade out
  void f23940(int direction, int what) override;
  int screen_fade = 17, music_fade = 17;  // 0..17
  void f3f7b5(std::int32_t screen, std::int32_t entrance, std::int32_t index, std::int32_t& x, std::int32_t& y) override;
  void remove_from_away_team(script::Object& o) override { list_remove(0x7c, o); }
  void remove_from_room(script::Object& o) override { list_remove(0x78, o); }
  void remove_from_list_a4(script::Object& o) override { list_remove(0xa4, o); }
  void remove_from_list_74(script::Object& o) override { list_append(0x74, o); }
  void dispose_sprite(std::uint32_t sprite) override;
  [[noreturn]] void fatal(const char* message) override;
  std::span<std::uint8_t> world_bytes() override { return world_; }
  std::int32_t leader_id() override { return leader_; }
  // list 0x21154c: the world's screens' start-up records (36 bytes, as ScreenLoadWorld builds them from
  // w_XXstrt.bst), changed in place by results
  std::array<std::uint8_t, 36>* screen_info(std::int32_t id) override;
  std::map<std::int32_t, std::array<std::uint8_t, 36>> screen_infos_;
  std::int32_t screen_infos_sector_ = -999;
  void f3c405(script::Object& o, std::int16_t x, std::int16_t y) override;
  void wait_game_ticks(std::int32_t ticks) override { wait_clock(ticks); }  // (GameClock units: 0xa40ec waits until GameClock passes +0x61)
  void f24d94(std::uint32_t sprite) override;
  // 0x3b38c: the away screen's input off (a != 0) / on (a == 0); the communicator on/off (b); -1 leaves it
  void f3b38c(std::int32_t a, std::int32_t b) override {
    if (a != -1) keys_blocked = a != 0;
    if (b != -1) comm_enabled = b != 0;
  }
  void f3ccc4(std::int32_t advice, std::int32_t time) override { advice_timer(advice, time); }
  void fad435(std::span<std::uint8_t> info) override;  // 0xad435: a screen's changed info kept as a diff (type 0x10)
  void fad6d4(std::span<std::uint8_t> info) override;  // 0xad6d4: the kept info for that screen
  // --- saving (newobj/diff.cpp; adminmnu.cpp 0x10265) ---
  // The diff list (0x2115d8): the loaded save's, then changed as the game goes on.
  SaveDiff* diff_find(std::int32_t id, std::uint32_t type);                  // DiffFind 0xad84a
  void diff_remove(SaveDiff* d);                                             // 0xac6e5
  SaveDiff& diff_add(std::int32_t id, std::uint32_t type, std::size_t size); // 0xabd08 + 0xac665
  void flush_object(script::Object& o);                                      // 0xabe6a
  // The save file as the original writes it now (block 6 by 0xad94e, 3 by 0x3ff9c, 4 by 0x9d98f,
  // 8 by 0x9e025; the others as loaded).
  std::vector<std::uint8_t> save_file();
  std::optional<std::vector<std::uint8_t>> sensor_block;  // the bridge's sensor records (block 5) when it has them
  // 0xa8ae4: an object of the screen being left (not carried) keeps its changes as diffs and is
  // forgotten; it is read again from its file (with the diffs) when needed. Kept alive until no
  // script runs (a running script may still hold it, as in the original, which frees it anyway).
  void unload_object(script::Object& o);
  std::vector<std::unique_ptr<script::Object>> unloaded_;
  // 0x2114dc, the conversation's speaker sprite (0x9ac1c): the screen result to world 0 clears it so
  // that the end of the conversation does not put a sprite of the screen left back into its animation
  void set_global_2114dc(std::int32_t v) override { conversations_.speaker.sprite = v; }
  // 0x3ff40 / 0x3ff6e: the walk region with that id (0x3fe32) on or off in this screen's record (0x3fe9e)
  void f3ff40(std::int32_t id) override { set_region_state(id, 1); }
  void f3ff6e(std::int32_t id) override { set_region_state(id, 0); }
  void set_region_state(std::int32_t id, std::uint8_t on);
  void f24b72(std::uint32_t sprite, std::uint32_t count, std::span<std::uint8_t> path) override {
    if (Actor* a = actor(sprite)) set_path(*r_.bank, *a, path, int(count));
  }
  std::array<std::uint8_t, 0x20>* trigger_find(std::int32_t id) override;  // 0xa6885
  void start_conversation(std::int32_t world, std::int32_t number, std::int32_t situation, std::int32_t response, std::int8_t value) override;
  std::int32_t global_i32(std::uint32_t address) override;
  // a film (general +0x14, 0x19ec1: movie.map id); the window plays it (blocking, as the original)
  void f19ec1(std::int32_t id) override {
    if (on_film) on_film(id);
    else note("f19ec1");
  }
  std::function<void(std::int32_t)> on_film;
  bool movies_on = true;  // 0x18955b (sttng.ini Movies=)
  void f148f8() override { note("f148f8"); }
  void f345ba(std::int32_t, std::int32_t, std::int32_t, std::int32_t) override {}
  void f14964() override { note("f14964"); }
  void f23b58(std::int32_t id) override;  // 0x23b58 PlayAnimationAndWait: a sound of table 0x102f88, Esc stops it
  bool escape_pressed = false;            // set by the front end, cleared when read
  void set_flag_21066c() override { warp_film_new = true; }
  void f505e4(std::int32_t idx) override;  // 0x505e4: a system of table 0x15a178 gets the story mark (charted |= 0x10)
  void f628e0(std::int32_t n) override { wait_clock(n * 0x123); }  // 0x628e0 WaitTicksWithUi
  void f76c9() override;  // 0xa76c9: every running timer trigger (type 1) starts its count again
  // general result 7000: 0x6ed42(0, 0x100e, 1) then 0x70173: every unit of the ship repaired
  void f6ed42(std::int32_t, std::int32_t, std::int32_t) override {}
  void f70173() override;
  // astro/computer.cpp with table 0x15a1f6: 0x5732a the computer learns the reading of that library entry,
  // 0x572f8 / 0x572c9 the entry's "new" bit on / off
  void f5732a(std::int32_t, std::int32_t idx) override;
  void f572f8(std::int32_t, std::int32_t idx) override;
  void f572c9(std::int32_t, std::int32_t idx) override;
  std::span<std::uint8_t> comm_globals() override { return comm_; }
  // 0xb09df: "@a,b" (an optional leading '1' skipped): a up to the comma, b up to a space or the end (atoi)
  void fb09df(const char* s, std::int32_t& a, std::int32_t& b) override {
    std::string first, second;
    if (*s == '1') ++s;
    if (*s == '@') {
      ++s;
      while (*s && *s != ',') first += *s++;
      if (*s) ++s;
      while (*s && *s != ' ') second += *s++;
    }
    a = std::atoi(first.c_str());
    b = std::atoi(second.c_str());
  }
  void f659b0() override;  // bridge/speeches.cpp: the hail box
  // sensor records added since the screen last looked (0x652ec: title, text, kind)
  struct NewRecord { std::string title, text; int kind = 1; };
  std::vector<NewRecord> new_records;
  // ExecChoice 0xa4d91: the requester 0x1ffb2 at (x, y) with the title, the two buttons and the icon;
  // the button picked (0 or 1)
  std::int16_t choice_dialog(std::int32_t x, std::int32_t y, const char* title, const char* option0, const char* option1, std::int32_t icon) override {
    ScriptRunner::Ask a;
    a.text = title;
    a.buttons = {option0};
    if (option1 && *option1) a.buttons.push_back(option1);
    a.x = x;
    a.y = y;
    a.icon = icon;
    return std::int16_t(runner.request(a));
  }
  void f1be4d_after_choice() override {}
  bool list_contains(std::size_t list, script::Object& o) override;
  void list_remove(std::size_t list, script::Object& o) override;
  void list_push_front(std::size_t list, script::Object& o) override;
  void list_append(std::size_t list, script::Object& o) override;
  void f3986f(std::int32_t) override { panel_changed = true; }   // 0x3986f: an item's icon added to the panel
  void f39be9(std::int32_t id) override {  // 0x39be9: an item's icon taken off the panel (dropped or deactivated);
    panel_changed = true;                   // the hand lets go of it if it was the item in hand (front end)
    items_off_panel.push_back(id);
  }
  std::vector<std::int32_t> items_off_panel;
  void queue_event(script::Object& o, int event) override { script::process_queue(*this, &o, event); }
  script::EventState& events() override { return events_; }
  void set_leader_id(std::int32_t id) override { leader_ = id; }
  // 0x3db6a (objects/awaycurs.cpp): an outermost Execute arms the wait pointer (1: due 100 clock units
  // later, 0: off); while it runs, every sound service (2) after that time shows the next of the 15
  // waitcurs.dat pictures, 100 units apart. A speech box or choice taken before it shows disarms it.
  void f3db6a(int on) override;
  void wait_pointer_service();       // 0x3db6a(2), from the screen's sound service while a script runs
  void wait_pointer_box();           // 0x3d791(1) around a box: disarms unless already shown
  std::int32_t wait_due = 0;
  bool wait_shown = false;
  int wait_picture = 0;              // 0x20fde4, kept from one use to the next
  std::uint32_t run_list(const script::ConditionContext& ctx, script::Object& owner, int list) override;
  void delay(script::ConditionContext& ctx, int queue) override { script::delay_event(*this, ctx, queue); }
  bool walk_start(script::Object& who, std::int16_t& x, std::int16_t& y) override;
  void faced6(script::Object& o) override;  // 0xaced6
  std::vector<script::Object*> list_objects(std::size_t list) override;
  void fa139a(std::int32_t screen, int flag) override { change_screen(screen, flag); }
  void f3b13f() override { panel_changed = true; }               // 0x3b13f: the away-team panel redrawn
  bool f3fa61_r(int kind, std::int32_t x, std::int32_t y, std::int32_t& out_field_c4, std::int32_t* out_value) override;
  std::uint32_t sprite_create(std::int16_t bitmap) override;
  void sprite_set_bounds(std::uint32_t, std::int16_t, std::int16_t, std::int16_t, std::int16_t) override {}
  std::uint32_t region_create(std::int16_t left, std::int16_t top, std::int16_t right, std::int16_t bottom) override;
  void region_disable(std::uint32_t region) override;
  void dispose_region(std::uint32_t region) override;
  void sprite_set_owner(std::uint32_t sprite, script::Object& o) override;
  std::uint32_t execute_event(script::Object* self, std::uint8_t event, std::int32_t who, std::int32_t other, std::int32_t x, std::int32_t y) override {
    return script::execute_event_impl(*this, self, event, who, other, x, y);
  }

 private:
  void note(const char* what) { report("host", what); }
  // 0x3ccc4 (the advice part): the advice the crew gives when talked to (-1 none, -2 none either)
  void set_advice(std::int32_t advice) {
    if (advice == -1) return;
    advice_ = advice >= 0 ? advice : -1;
  }
  std::int32_t advice_ = -1;
  std::int32_t advice_period_ = 0, advice_due_ = 0;  // 0x20fdd0 (seconds), 0x20fdd4
 public:
  const int* difficulty = nullptr;  // 0x18955c (the pause menu's difficulty), owned by the platform
 private:
  void advice_timer(std::int32_t advice, std::int32_t time);  // 0x3ccc4
  int advice_time_from_file();                                // 0x3cfa9's time line, -1 none
  std::vector<std::string> advice_lines() const;              // w%03da000.dat, one string per line
  std::size_t advice_block(const std::vector<std::string>& lines) const;  // 0x3ce9a: index of the time line
  void team_tick();                                           // 0x37263 (states, stun recovery) and 0x3d1f6
  // triggers (newobj/trigger.cpp): TRIGGER.DAT records (first 0x20 bytes kept), states from the save;
  // the away screen checks those of context 1 every tick (0x3bc6a -> 0xa64e4(1))
  struct Trigger {
    std::array<std::uint8_t, 0x20> d{};
    std::array<std::uint8_t, 8> more{};  // +0x20..+0x27 of a distance trigger (type 2)
  };
  std::vector<Trigger> triggers_;
  bool triggers_loaded_ = false;
  void load_triggers();
  void trigger_tick(int mode = 1);
  bool distance_test(const Trigger& t);
  bool ship_travelling() const;                                  // astro +0xc
  bool ship_at_planet(std::int32_t x, std::int32_t y, std::int32_t z) const;  // 0x5060d
  int trigger_mode_ = 1;            // 0xa7611: the side whose timers run (1 away, 0 ship)
  std::int32_t trigger_paused_ = 0;  // when the other side's timers stopped
  void apply_screen_advice();
  void arrive_on_screen(int sector, int screen, int flag, const std::optional<afu::ScreenEntry>& before);
  void put_away_screen(int sector, int old_screen);                         // 0xa2360
  void place_list(std::size_t list, bool no_team, bool at_entrance, int index);  // 0xa1c49
  void show_screen_text(const std::string& token);  // 0xb0644 ("^n")
  // What a translation wrote beside its text's box (place and colour): the next text clears it, as the box is cleared.
  std::vector<std::pair<std::size_t, int>> screen_text_beside_;
  std::vector<std::string> screen_texts_;  // world +0xe8: the lines kept (saved, said again on loading)
  int lying_screen(script::Object& o);  // the screen a member out of the team is kept on
  void cut_walk(Actor& a);  // 0x24d94
  void action_squares();  // 0x37263 (1)
  std::unordered_map<std::int32_t, std::uint32_t> walk_cuts_;  // per object: walks cut (a posted arrival then lapses)
  void apply_screen_entry(const afu::ScreenEntry& e);                            // world +0x3c..+0x5f (0xa139a)
  void owner_follows_sprite(Actor& a);  // 0x24f2f after an animation start
  std::uint32_t cry_sound_ = 0;  // 0x210750: the sound 0x43197 last played (a falling crew member's cry)
  void wait_clock(std::int32_t units);            // the script waits while the screen runs
  bool entrance_place(int screen, int slot, int pos, int& x, int& y);
  void fall(Actor& a, script::Object& o, int slot);  // 0xab260
  void wait_sound(std::uint32_t h);  // until the sound has played, then frees it
  std::vector<sprite::Picture> blast_;  // phaser.anm (0x41f14)
  WatcomRand beam_rand_;
  bool advise(std::int32_t speaker, int level, bool speak = true);   // TalkSay's '!' branch; false: nothing to say
  static const char* default_text(int event, std::int32_t who, std::uint32_t status);
  void log(const char* what, std::uint32_t sprite, std::int32_t a = 0, std::int32_t b = 0);
  void run_conversation(int world, int number, int situation, int who);
  class Conv;
  friend class Conv;
  std::unique_ptr<Conv> conv_host_;
  ConversationStore conversations_;
  Actor* actor(std::uint32_t sprite);
  ClickArea* area(std::uint32_t handle);
  LoadedRoom& r_;
  int world_number_, screen_;
  std::vector<std::uint8_t> world_ = std::vector<std::uint8_t>(0x100);
  std::vector<std::uint8_t> comm_ = std::vector<std::uint8_t>(9);
  std::map<std::int32_t, std::unique_ptr<script::Object>> objects_;
 public:
  std::vector<script::Object*> loaded_objects() { std::vector<script::Object*> v; for (auto& [k, o] : objects_) v.push_back(o.get()); return v; }
 private:
  std::map<std::int32_t, std::vector<Description>> descriptions_;
  std::map<std::size_t, std::vector<script::Object*>> lists_;
  script::EventState events_;
  std::int32_t leader_ = 1;
  std::int32_t current_person_ = 0;  // 0x20fda4
  std::optional<SaveGame> save_;
  std::vector<RegionRecord> region_records_;
  void apply_region_states();
  void apply_diff(script::Object& o);
  std::uint32_t rand_ = 1;
};

}  // namespace afu::away
