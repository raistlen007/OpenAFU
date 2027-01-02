// SPDX-License-Identifier: GPL-3.0-or-later
// The native combat host: the ported combat (room 7, 0x80e90) works on an arena laid out like the
// original's memory (space::Mem) and calls the original's platform layer by address (Fallback).
// Here both are supplied natively: ArenaMem holds the program's globals at their addresses (plus
// the load shift), a heap and a stack; CombatHost answers the platform calls (memory, files,
// text, screen, input, sound, the script layer) with the services the engine around it gives.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "afu/records.h"
#include "afu/script/condition.h"
#include "afu/script/object.h"
#include "afu/space/gpu_capture.h"
#include "afu/space/help.h"
#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// An access outside the arena's mapped pages.
struct ArenaFault {
  std::uint32_t address;
  bool write;
};

class ArenaMem final : public Mem {
 public:
  static constexpr std::uint32_t kPage = 4096;
  ArenaMem();
  void map(std::uint32_t address, std::uint32_t size);
  bool mapped(std::uint32_t address) const { return table_[address >> 12] != nullptr; }
  std::uint8_t r8(std::uint32_t a) override {
    if (trace) note_read(a, 1);
    return *at(a, false);
  }
  void w8(std::uint32_t a, std::uint8_t v) override {
    if (trace) note_write(a, 1);
    if (a - watch < 4) watched();
    *at(a, true) = v;
  }
  // Debugging: writes to [watch, watch + 4) call watched().
  std::uint32_t watch = 0xffffffff;
  static void watched();
  static void read_watched();  // the first read of [watch, watch + 4) while tracing
  // Debugging: bytes read before anything wrote them (address → value then).
  bool trace = false;
  std::map<std::uint32_t, std::uint8_t> inputs;
  void note_read(std::uint32_t a, std::size_t n);
  void note_write(std::uint32_t a, std::size_t n);
  std::map<std::uint32_t, std::vector<bool>> written_;
  std::uint32_t r32(std::uint32_t a) override;
  // No stack history here: an uninitialised local reads as non-zero (the original's always held
  // something its callees left).
  std::uint32_t stale32(std::uint32_t a) override {
    const std::uint32_t v = r32(a);
    return v != 0 ? v : 0xcccccccc;
  }
  void w32(std::uint32_t a, std::uint32_t v) override;
  void read(std::uint32_t a, void* out, std::size_t n);
  void write(std::uint32_t a, const void* in, std::size_t n);
  void fill(std::uint32_t a, std::uint8_t v, std::size_t n);

 private:
  std::uint8_t* at(std::uint32_t a, bool write) {
    std::uint8_t* p = table_[a >> 12];
    if (!p) throw ArenaFault{a, write};
    return p + (a & (kPage - 1));
  }
  std::vector<std::uint8_t*> table_;
  std::vector<std::unique_ptr<std::uint8_t[]>> pages_;
};

// The mouse since the last look: where it is, its buttons, and the presses and releases between.
struct MouseState {
  std::int32_t x = 320, y = 240;
  std::uint32_t buttons = 0;  // bit 0 left, bit 1 right
  std::uint32_t left_downs = 0, right_downs = 0, left_ups = 0, right_ups = 0;
  std::int32_t down_x = 320, down_y = 240;  // where the last press was
};

// What the engine around combat supplies.
class CombatServices {
 public:
  // The mouse (counts since the previous call) and the next key: (scan code << 8 | character) << 16
  // | shift state, 0 when none.
  virtual MouseState mouse() { return {}; }
  virtual std::uint32_t key() { return 0; }
  virtual ~CombatServices() = default;
  // A game file by its DOS name ("OBJECT\\ENTPRISE.3DV", any case); nullopt if there is none.
  virtual std::optional<std::vector<std::uint8_t>> game_file(const std::string& name) = 0;
  // A file in the player's save folder ("savegame\\options.dat"); nullopt if there is none.
  virtual std::optional<std::vector<std::uint8_t>> save_file(const std::string& name) = 0;
  // A file of the save folder written whole (the options file, 0x9a277); false if it cannot be.
  virtual bool write_save_file(const std::string& name, const std::vector<std::uint8_t>& bytes) {
    (void)name;
    (void)bytes;
    return false;
  }
  // F1 in combat with enhanced drawing: OpenAFU's own options menu instead of the original's screen
  // (space::options_menu). Called once per frame while it is open, the battle paused: shows the menu
  // with `settings`, which it changes as the player does; false when the menu has closed. Not offered
  // (classic drawing: the original's screen) when options_menu_offered() is false.
  virtual bool options_menu_offered() { return false; }
  virtual bool options_menu(const CombatOptionsInfo& info, CombatSettings& settings) {
    (void)info;
    (void)settings;
    return false;
  }
  // A finished frame: 640×480 palette indices and the 256-colour palette (6-bit VGA values).
  virtual void present(const std::uint8_t* pixels, const std::uint8_t* palette) = 0;
  // Enhanced drawing (GpuCapture::active): the 3D of the frame that present() shows next.
  virtual void scene(CapturedFrame&& frame) { (void)frame; }
  // Re-showing the current frame while waiting (quit box, fades: show_again).
  virtual void present_wait(const std::uint8_t* pixels, const std::uint8_t* palette) { present(pixels, palette); }
  // The quit box (pixels x0..x1 and y0..y1 of the frame, inclusive) over the battle, which stands still under it.
  virtual void present_box(const std::uint8_t* pixels, const std::uint8_t* palette, int x0, int y0, int x1, int y1) {
    (void)x0, (void)y0, (void)x1, (void)y1;
    present_wait(pixels, palette);
  }
  // Debug text the original printed on its monochrome screen.
  virtual void mono(const std::string& text) { (void)text; }
  // Milliseconds since the battle began (the game clock 0x159554 follows it: 72.8 Hz, by 4).
  virtual std::uint32_t milliseconds() = 0;

  // The script layer. Objects stay the engine's; the host copies them into the arena while the
  // battle runs and copies the changes back before every script call and at the end.
  virtual script::Object* object(std::int32_t id) { (void)id; return nullptr; }       // 0xa908e
  virtual void release(script::Object& o) { (void)o; }                                // 0xa8ae4
  virtual std::uint32_t evaluate(const script::ConditionContext& ctx, RecordImage& condition) {  // 0xa5939
    (void)ctx; (void)condition;
    return 0x8000;
  }
  virtual std::uint32_t run_results(const script::ConditionContext& ctx, std::vector<Result>& results) {  // 0xa27a7
    (void)ctx; (void)results;
    return 0;
  }
  virtual std::uint32_t run_entries(const script::ConditionContext& ctx, std::vector<script::Entry>& entries) {  // 0xa26ec
    (void)ctx; (void)entries;
    return 0;
  }
  virtual std::uint32_t execute(script::Object* self, std::uint8_t event, std::int32_t who, std::int32_t other,
                                std::int32_t x, std::int32_t y) {  // 0xa92ee
    (void)self; (void)event; (void)who; (void)other; (void)x; (void)y;
    return 0;
  }
  // The 9 bytes at 0x21157c the scripts' screen and communicate results leave for combat.
  virtual std::uint8_t* comm_globals() { return nullptr; }
  // The world record (0x2115b8, 0xec bytes) the scripts read and change; empty when there is none.
  virtual std::span<std::uint8_t> world() { return {}; }
  // The engineering room from combat's ENGINEERING button (0x6abeb, its loop 0x6ad1a): runs it until
  // the player leaves; 0 to the bridge, 7 back to combat, (n << 8) | 0xfe the game ends. The arena's
  // Enterprise is the engine's to change meanwhile (space::read_ship / write_ship).
  virtual std::uint32_t engineering() { return 7; }
  // A conversation on the viewer (0x63278 → 0x635fb): `object` talks, `text` "@95,conv,situation"
  // (the comm globals already cleared). Returns when the conversation is over.
  virtual void talk(std::int32_t object, const std::string& text) { (void)object; (void)text; }
  // A film by its file name (0x1a1c6); returns when it is over.
  virtual void film(const std::string& name) { (void)name; }
  // The player chose to leave the game (the quit box in combat, 0x978e4's YES).
  virtual void quit() {}
  // Sounds (lib/sounds.cpp): handles are nonzero, 0 none. Volumes 0..0x7fff.
  virtual std::uint32_t sound_load(const std::string& name) { (void)name; return 0; }  // 0x21f54: loaded, not started
  virtual std::uint32_t sound_start(const std::string& name, bool loop, std::uint32_t volume) {  // 0x22708: loaded and started
    (void)name; (void)loop; (void)volume;
    return 0;
  }
  virtual void sound_play(std::uint32_t h, std::uint32_t volume) { (void)h; (void)volume; }  // 0x22350: from the start
  virtual void sound_stop(std::uint32_t h) { (void)h; }                                    // 0x22474
  virtual bool sound_playing(std::uint32_t h) { (void)h; return false; }                  // 0x225b8
  virtual void sound_free(std::uint32_t h) { (void)h; }                                    // 0x221b8
  virtual void music(const std::string& name, bool loop, std::uint32_t volume) { (void)name; (void)loop; (void)volume; }  // 0x22828
  virtual void music_stop() {}     // 0x22ce4(0)
  virtual void sound_service() {}  // 0x234a4: keeps repeating sounds going
  // The music's master volume (0x237a0 → the sound driver).
  virtual void music_volume(std::uint32_t volume) { (void)volume; }
};

// Watcom printf over the arena: `fmt` and the arguments as the original pushed them (a double
// takes two). Returns the text.
std::string guest_format(Mem& m, std::uint32_t fmt, const std::uint32_t* args, std::size_t count);

class CombatHost final : public Fallback {
 public:
  CombatHost(ArenaMem& m, CombatServices& services);
  ~CombatHost();
  std::uint32_t call(std::uint32_t original, std::initializer_list<std::uint32_t> args) override;
  // A native by its original address (the space natives, the panel buttons); 0 and on_missing if none.
  std::uint32_t run_native(std::uint32_t original, const std::vector<std::uint32_t>& args);

  std::optional<std::vector<std::uint8_t>> game_file(const std::string& name) { return services_.game_file(name); }

  // The heap the host allocates from (zero-filled, never reused within a battle).
  std::uint32_t alloc(std::uint32_t size);
  void free(std::uint32_t p);
  // Routines the host does not supply yet are reported here (address, arguments); the result is 0.
  std::function<void(std::uint32_t, const std::vector<std::uint32_t>&)> on_missing;
  // Every call (for tracing).
  std::function<void(std::uint32_t, const std::vector<std::uint32_t>&)> on_call;
  // The full-screen picture last loaded into the back buffer (0x1499c), lower case: "spc00a.pic" behind
  // the Tactical console, others (cheap.pic: the bridge viewer as the ship goes to warp) when the game
  // shows something else. Enhanced drawing's wide Tactical station is only right over the console.
  std::string background;
  // Lines about the battle's decisions (Fallback::note), for openafu.log.
  std::function<void(const std::string&)> on_note;
  void note(const std::string& text) override { if (on_note) on_note(text); }

 public:
  // Copies every object between the engine and the arena (to_arena: the engine's values in).
  void sync_objects(bool to_arena);
  // The battle is over: the objects' last values back to the engine, the arena copies dropped.
  void finish();

 private:
  std::string text(std::uint32_t p);  // a NUL-terminated string in the arena
  std::uint32_t place_object(script::Object& o);
  std::uint32_t place_entries(std::vector<script::Entry>& list);
  std::uint32_t place_results(std::vector<Result>& list);
  std::uint32_t place_image(RecordImage& image);
  script::ConditionContext context(std::uint32_t event);
  struct Placed { script::Object* o; std::uint32_t at, phaser; };
  std::vector<Placed> objects_;
  std::uint8_t dac_[768] = {};  // the VGA palette shown
  std::vector<std::uint8_t> shown_;  // the picture on the screen (the back buffer as last shown)
  // the screen as it is with the DAC as it is now (while the original waits on the clock)
  void show_again();
  // the sprite windows (0x23ce6 and relatives): actors by their records' addresses, drawn by 0x1be4d
  struct Scene;
  std::unique_ptr<Scene> scene_;
  std::vector<std::pair<std::int32_t, std::string>> films_;  // movie.map (0x19dc1), read when first needed
  bool films_read_ = false;
  std::uint32_t clock_base_ = 0;
  bool clock_started_ = false;
  void tick();
  std::uint32_t scratch(std::uint32_t size);
  std::uint32_t scratch_base_ = 0, scratch_top_ = 0;
  // The stack the natives the host runs itself get (their frames lie below it).
  std::uint32_t native_stack_ = 0x2ffe0000;
  std::map<std::uint32_t, std::vector<script::Entry>*> entry_lists_;
  std::map<std::uint32_t, std::vector<Result>*> result_lists_;
  std::map<std::uint32_t, RecordImage*> images_;
  ArenaMem& m_;
  CombatServices& services_;
  std::uint32_t heap_ = 0x30000000, heap_end_ = 0x30000000;
  // The 3D library's one open file (0x9a7ed): its bytes and position.
  std::vector<std::uint8_t> file_;
  std::size_t file_pos_ = 0;
  bool file_open_ = false;
  // stdio files (0xb0d1e): handle → bytes and position.
  struct Stream { std::vector<std::uint8_t> bytes; std::size_t pos = 0; bool writing = false; std::string name; };
  std::vector<Stream> streams_;
};

}  // namespace afu::space
