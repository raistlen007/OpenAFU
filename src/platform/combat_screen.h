// SPDX-License-Identifier: GPL-3.0-or-later
// Space combat (room 7) in the game (openafu): the native combat (afu/space) on an arena made for the
// battle. It runs on a thread of its own that takes turns with the main loop (never both at once):
// combat runs until it has a frame to show or needs something only the engine around it has (the
// engineering room, a conversation on the viewer, a film), then waits while the main loop shows the
// frame, gathers the mouse and keys, or runs that room or conversation with its own code, and
// carries on. Combat's script calls go to the away engine's ScriptHost (on combat's turn).
#pragma once
#include "afu/sprite/render.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "afu/away/script_host.h"
#include "afu/space/arena.h"
#include "afu/space/gpu_capture.h"
#include "afu/space/help.h"

// The PC keyboard's scan code (set 1) for SDL's key position; 0 for keys the game does not know.
std::uint8_t combat_scan_code(SDL_Scancode s);

// The engine's sound mixer as combat uses it (lib/sounds.cpp): handles nonzero, volumes 0..0x7fff.
class CombatSounds {
 public:
  virtual ~CombatSounds() = default;
  virtual std::uint32_t load(const std::string& name, bool loop) = 0;  // not started
  virtual void play(std::uint32_t h, int volume) = 0;                    // from the start
  virtual void stop(std::uint32_t h) = 0;
  virtual bool playing(std::uint32_t h) = 0;
  virtual void free(std::uint32_t h) = 0;
  virtual void music(const std::string& name, bool loop, int volume) = 0;  // the sound bed
  virtual void music_stop() = 0;
  virtual void music_level(int level) = 0;  // 0..17 (the fades)
  virtual void service() = 0;               // repeating sounds kept going
};

struct CombatScreenIo {
  CombatSounds* sounds = nullptr;  // none: combat is silent
  std::vector<std::filesystem::path> folders;  // the game's files
  std::filesystem::path save_root;             // the folder holding "savegame" (options.dat)
  afu::away::ScriptHost* host = nullptr;
  std::function<void(const std::string&)> log;  // what happened (the log file)
  std::function<std::uint64_t()> ticks;          // milliseconds (the engine's timer)
  bool gpu = false;  // record the 3D for the graphics card (enhanced drawing): scene()
};

class CombatSession {
 public:
  // What combat waits for when it hands the turn back.
  enum class Wait {
    Frame,         // a frame to show (frame())
    Engineering,   // the engineering room (combat's ENGINEERING button); answer 0 bridge, 7 back, 0x1fe lost
    Conversation,  // talk on the viewer with talk_object() (0x63278); answer when it is over
    Film,          // the film film_name(); answer when it is over
    Options,       // F1 with enhanced drawing: OpenAFU's menu over the paused battle (options_*); resume
                   // after each change, and when it has closed (set_options_open(false))
    Done,          // combat left to room()
  };

  // Throws std::runtime_error when combat cannot start (no program).
  CombatSession(CombatScreenIo io, afu::space::CombatState& state, const std::vector<std::uint8_t>& program);
  ~CombatSession();  // a battle still running is stopped (the window closed)
  CombatSession(const CombatSession&) = delete;
  CombatSession& operator=(const CombatSession&) = delete;

  // Combat's turn: runs until it waits again. After Done, room() and error() say how it ended.
  Wait resume();
  // The answer to what combat waited for (Engineering, Conversation, Film), before the next resume.
  void answer(std::uint32_t value) { answer_ = value; }

  // The main loop's input, between turns: mouse (in 640×480 coordinates) and keys.
  void event(const SDL_Event& e);
  bool wide = false;
  int station_page() const;
  void pointer(afu::sprite::Canvas& c, int x, int y) const;
  void pointer(afu::sprite::Canvas& c) const;  // where the battle has it
  const std::vector<std::uint8_t>& indexed() const { return indexed_; }

  const std::vector<std::uint32_t>& frame() const { return rgb_; }  // 640×480 XRGB
  bool battle_frame() const { return battle_frame_; }
  // The quit box is open: the battle stands still, and the mouse belongs to the box. With `wide`, frame(), scene()
  // and indexed() stay the battle's last, and draw_box puts the box over it.
  bool box() const { return box_open_; }
  void draw_box(afu::sprite::Canvas& c) const;
  const std::string& background() const { return background_; }  // the screen's full-screen picture (lower case)
  // The Tactical console is on the screen (spc00a.pic behind it). Not while the game shows another
  // full-screen picture: the bridge viewer as the ship goes to warp (cheap.pic), engineering, the library.
  bool console() const { return background_.empty() || background_ == "spc00a.pic"; }
  // With io.gpu: the frame's 3D for the graphics card (null when this frame has none), and the colours
  // of frame() (0x00RRGGBB) it is drawn with.
  const afu::space::CapturedFrame* scene() const { return has_scene_ ? &scene_ : nullptr; }
  const std::uint32_t* palette() const { return palette_; }  // true: rendered combat frame (0x2769f); false: UI/fade wait
  std::int32_t talk_object() const { return talk_object_; }
  const std::string& talk_text() const { return talk_text_; }  // "@95,conversation,situation"
  const std::string& film_name() const { return film_; }
  // The F1 menu (Wait::Options): what it shows, and the battle's settings it changes.
  const afu::space::CombatOptionsInfo& options_info() const { return options_info_; }
  afu::space::CombatSettings& options_settings() { return options_settings_; }
  void set_options_open(bool open) { options_open_ = open; }
  std::uint32_t clock() const;  // the game clock (0x159554) as combat has it
  int room() const { return room_; }  // after Done: 0 bridge, 9 engineering, ...; -1 stopped
  const std::string& error() const { return error_; }
  bool quit() const { return quit_; }  // the player chose to leave the game (room() is -1)

  class Services;  // the CombatServices combat calls (on its thread)

 private:
  friend class Services;
  static int thread_main(void* self);
  void run();
  void yield(Wait w);  // combat's side: hands the turn to the main loop until resumed

  CombatScreenIo io_;
  afu::space::CombatState& state_;
  const std::vector<std::uint8_t>& program_;
  std::unique_ptr<afu::space::ArenaMem> arena_;
  std::unique_ptr<Services> services_;
  std::unique_ptr<afu::space::CombatHost> host_;
  SDL_Thread* thread_ = nullptr;
  SDL_Mutex* mutex_ = nullptr;
  SDL_Condition* cond_ = nullptr;
  std::string background_;
  bool combat_turn_ = false, finished_ = false, stopping_ = false, quit_ = false, battle_frame_ = true, box_open_ = false;
  std::vector<std::uint8_t> battle_, box_pixels_, battle_over_;  // the battle's last frame; the frame with the box
  int box_[4] = {};  // x0, y0, x1, y1 (inclusive)
  Wait waiting_ = Wait::Frame;
  std::uint32_t answer_ = 0;
  int room_ = -1;
  std::string error_;
  std::int32_t talk_object_ = -1;
  std::string talk_text_;
  std::string film_;
  afu::space::CombatOptionsInfo options_info_;
  afu::space::CombatSettings options_settings_;
  bool options_open_ = false;
  std::vector<std::uint32_t> rgb_;
  std::vector<std::uint8_t> indexed_;
  std::uint32_t palette_[256] = {};
  std::unique_ptr<afu::space::GpuCapture> capture_;
  afu::space::CapturedFrame scene_, pending_scene_;
  bool has_scene_ = false, has_pending_scene_ = false;
  // input since combat last looked
  afu::space::MouseState mouse_;
  std::deque<std::uint32_t> keys_;
  // tests: AFU_COMBATCLICK="ms,x,y;..." clicks at those times of the battle; AFU_COMBATSHOTS="prefix:ms,..."
  // saves prefix_<ms>.bmp then; AFU_COMBATKEYS="ms,scan,char;..." presses a key (hex scan code and
  // character, as the keyboard gives them)
  std::vector<std::array<int, 3>> clicks_, test_keys_;
  int up_at_ = -1, up_x_ = 0, up_y_ = 0;
  std::vector<int> shots_;
  std::string shots_prefix_;
  std::uint64_t start_ = 0;
  void test_input();
  void test_shots();

 public:
  // Tests (AFU_COMBATCLICK, AFU_COMBATKEYS): their events go to `sink` while one is set (the F1 menu)
  // instead of to combat; poll_tests() delivers those that are due (resume() does too).
  void set_test_sink(std::function<void(const SDL_Event&)> sink) { test_sink_ = std::move(sink); }
  void poll_tests() { test_input(); }

 private:
  std::function<void(const SDL_Event&)> test_sink_;
};
