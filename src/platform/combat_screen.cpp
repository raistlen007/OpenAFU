// SPDX-License-Identifier: GPL-3.0-or-later
#include "combat_screen.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "afu/away/load.h"
#include "afu/script/condition.h"
#include "afu/script/results.h"
#include "afu/space/setup.h"

namespace fs = std::filesystem;

namespace {

struct Stopped {};  // the battle is stopped from outside (the window closed)

// The PC keyboard's scan codes (set 1, as the BIOS gives them) for SDL's key positions.
std::uint8_t scan_code(SDL_Scancode s) {
  static const std::uint8_t kLetters[26] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                            0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
  if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) return kLetters[s - SDL_SCANCODE_A];
  if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_0) return std::uint8_t(0x02 + (s - SDL_SCANCODE_1));
  if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F10) return std::uint8_t(0x3b + (s - SDL_SCANCODE_F1));
  switch (s) {
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 0x1c;
    case SDL_SCANCODE_ESCAPE: return 0x01;
    case SDL_SCANCODE_BACKSPACE: return 0x0e;
    case SDL_SCANCODE_TAB: return 0x0f;
    case SDL_SCANCODE_SPACE: return 0x39;
    case SDL_SCANCODE_MINUS: return 0x0c;
    case SDL_SCANCODE_EQUALS: return 0x0d;
    case SDL_SCANCODE_LEFTBRACKET: return 0x1a;
    case SDL_SCANCODE_RIGHTBRACKET: return 0x1b;
    case SDL_SCANCODE_BACKSLASH: return 0x2b;
    case SDL_SCANCODE_SEMICOLON: return 0x27;
    case SDL_SCANCODE_APOSTROPHE: return 0x28;
    case SDL_SCANCODE_GRAVE: return 0x29;
    case SDL_SCANCODE_COMMA: return 0x33;
    case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_SLASH: case SDL_SCANCODE_KP_DIVIDE: return 0x35;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
    case SDL_SCANCODE_F11: return 0x57;
    case SDL_SCANCODE_F12: return 0x58;
    case SDL_SCANCODE_INSERT: case SDL_SCANCODE_KP_0: return 0x52;
    case SDL_SCANCODE_HOME: case SDL_SCANCODE_KP_7: return 0x47;
    case SDL_SCANCODE_PAGEUP: case SDL_SCANCODE_KP_9: return 0x49;
    case SDL_SCANCODE_DELETE: case SDL_SCANCODE_KP_PERIOD: return 0x53;
    case SDL_SCANCODE_END: case SDL_SCANCODE_KP_1: return 0x4f;
    case SDL_SCANCODE_PAGEDOWN: case SDL_SCANCODE_KP_3: return 0x51;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_KP_6: return 0x4d;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_KP_4: return 0x4b;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_KP_2: return 0x50;
    case SDL_SCANCODE_UP: case SDL_SCANCODE_KP_8: return 0x48;
    case SDL_SCANCODE_KP_5: return 0x4c;
    case SDL_SCANCODE_KP_MINUS: return 0x4a;
    case SDL_SCANCODE_KP_PLUS: return 0x4e;
    default: return 0;
  }
}

}  // namespace

std::uint8_t combat_scan_code(SDL_Scancode s) { return scan_code(s); }

namespace {

// The character the BIOS gives with a key (0 for keys without one).
std::uint8_t key_char(const SDL_KeyboardEvent& k) {
  const SDL_Scancode s = k.scancode;
  const bool numpad_digit = s >= SDL_SCANCODE_KP_1 && s <= SDL_SCANCODE_KP_PERIOD;
  if (numpad_digit && !(k.mod & SDL_KMOD_NUM)) return 0;  // without Num Lock the keypad moves
  switch (s) {
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 0x0d;
    case SDL_SCANCODE_ESCAPE: return 0x1b;
    case SDL_SCANCODE_BACKSPACE: return 0x08;
    case SDL_SCANCODE_TAB: return 0x09;
    default: break;
  }
  const SDL_Keycode c = SDL_GetKeyFromScancode(s, k.mod, false);
  if (c >= 0x20 && c < 0x7f) {
    if ((k.mod & SDL_KMOD_CTRL) && std::isalpha(int(c))) return std::uint8_t(std::tolower(int(c)) - 'a' + 1);
    if (k.mod & SDL_KMOD_ALT) return 0;
    return std::uint8_t(c);
  }
  return 0;
}

// The game's own pointer: a white arrow with a black outline.
void draw_pointer(std::vector<std::uint8_t>& frame, int mx, int my, std::uint8_t white, std::uint8_t black,
                  afu::sprite::Canvas* wide=nullptr) {
  static const char* kArrow[16] = {"WW", "WBW", "WBBW", "WBBBW", "WBBBBW", "WBBBBBW", "WBBBBBBW", "WBBBBBBBW",
                                   "WBBBBBBBBW", "WBBBBBWWWWW", "WBBWBBW", "WBW.WBBW", "WW..WBBW", ".....WBBW",
                                   ".....WBBW", "......WWW"};
  for (int y = 0; y < 16; ++y)
    for (int x = 0; kArrow[y][x]; ++x) {
      const int px = mx + x, py = my + y;
      if (kArrow[y][x] == '.') continue;
      if (wide) { wide->put(px,py,kArrow[y][x]=='W'?white:black); continue; }
      if (px < 0 || py < 0 || px >= 640 || py >= 480) continue;
      frame[std::size_t(py * 640 + px)] = kArrow[y][x] == 'W' ? white : black;
    }
}

}  // namespace

class CombatSession::Services final : public afu::space::CombatServices {
  static std::string base(const std::string& name) {  // a file name without the game's folder
    const auto k = name.find_last_of("\\/");
    return k == std::string::npos ? name : name.substr(k + 1);
  }

 public:
  explicit Services(CombatSession& s) : s_(s) {}

  std::optional<std::vector<std::uint8_t>> game_file(const std::string& name) override {
    std::string base = name;
    if (auto k = base.find_last_of("\\/"); k != std::string::npos) base = base.substr(k + 1);
    auto f = afu::away::find_game_file(s_.io_.folders, base);
    if (!f && s_.io_.log) s_.io_.log("combat: no game file " + name);
    return f;
  }
  std::optional<std::vector<std::uint8_t>> save_file(const std::string& name) override {
    std::string rel = name;
    if (rel.rfind(".\\", 0) == 0) rel = rel.substr(2);
    std::replace(rel.begin(), rel.end(), '\\', '/');
    std::ifstream in(s_.io_.save_root / fs::u8path(rel), std::ios::binary);
    if (!in) return std::nullopt;
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
  }
  bool write_save_file(const std::string& name, const std::vector<std::uint8_t>& bytes) override {
    std::string rel = name;
    if (rel.rfind(".\\", 0) == 0) rel = rel.substr(2);
    std::replace(rel.begin(), rel.end(), '\\', '/');
    const fs::path path = s_.io_.save_root / fs::u8path(rel);
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (s_.io_.log) s_.io_.log("combat: wrote " + rel);
    return bool(out);
  }
  bool options_menu_offered() override { return s_.io_.gpu; }
  bool options_menu(const afu::space::CombatOptionsInfo& info, afu::space::CombatSettings& settings) override {
    s_.options_info_ = info;
    s_.options_settings_ = settings;
    s_.options_open_ = true;
    s_.yield(Wait::Options);
    settings = s_.options_settings_;
    return s_.options_open_;
  }
  void show_frame(const std::uint8_t* pixels, const std::uint8_t* palette, bool battle) {
    frame_.assign(pixels, pixels + 640 * 480);
    if ((s_.wide && battle) || (s_.host_ && s_.host_->background == "cheap.pic")) s_.indexed_ = frame_;
    if (!(s_.wide && battle)) draw_pointer(frame_, s_.mouse_.x, s_.mouse_.y, 0x8f, 0x80);
    s_.rgb_.resize(640 * 480);
    auto full = [](int v) { return std::uint32_t(v * 4 + v / 16); };  // the DAC's 6-bit levels at full range
    for (int k = 0; k < 256; ++k) {
      const std::uint8_t* c = palette + k * 3;
      s_.palette_[k] = full(c[0] & 63) << 16 | full(c[1] & 63) << 8 | full(c[2] & 63);
    }
    for (std::size_t i = 0; i < s_.rgb_.size(); ++i) s_.rgb_[i] = s_.palette_[frame_[i]];
    // enhanced drawing: the frame's 3D, with the pointer among what is drawn over it
    s_.has_scene_ = battle && s_.has_pending_scene_;
    s_.has_pending_scene_ = false;
    if (s_.has_scene_) {
      s_.scene_ = std::move(s_.pending_scene_);
      s_.battle_over_ = s_.scene_.over;
      for (std::size_t i = 0; i < frame_.size(); ++i)
        if (frame_[i] != pixels[i]) s_.scene_.over[i] = 1;
    }
    s_.battle_frame_ = battle;
    s_.box_open_ = false;
    if (battle) {
      s_.battle_.assign(pixels, pixels + 640 * 480);
      if (!s_.has_scene_) s_.battle_over_.clear();
    }
    if (s_.host_ && s_.host_->background != s_.background_) {  // what the screen shows (in the log)
      s_.background_ = s_.host_->background;
      if (s_.io_.log) s_.io_.log("combat: screen picture " + s_.background_);
    }
    s_.yield(Wait::Frame);
  }
  void present(const std::uint8_t* pixels, const std::uint8_t* palette) override { show_frame(pixels, palette, true); }
  void scene(afu::space::CapturedFrame&& frame) override {
    s_.pending_scene_ = std::move(frame);
    s_.has_pending_scene_ = true;
  }
  void present_wait(const std::uint8_t* pixels, const std::uint8_t* palette) override { show_frame(pixels, palette, false); }
  void present_box(const std::uint8_t* pixels, const std::uint8_t* palette, int x0, int y0, int x1, int y1) override {
    if (s_.battle_.size() != 640 * 480) return present_wait(pixels, palette);
    s_.box_pixels_.assign(pixels, pixels + 640 * 480);
    s_.box_[0] = x0, s_.box_[1] = y0, s_.box_[2] = x1, s_.box_[3] = y1;
    // The wide station is drawn from the battle's last frame and the box put over it (draw_box). Otherwise the
    // box and the pointer are part of the frame, over its 3D.
    frame_ = s_.wide ? s_.battle_ : s_.box_pixels_;
    if (s_.wide) s_.indexed_ = frame_;
    else draw_pointer(frame_, s_.mouse_.x, s_.mouse_.y, 0x8f, 0x80);
    s_.has_scene_ = s_.battle_over_.size() == frame_.size();
    if (s_.has_scene_) s_.scene_.over = s_.battle_over_;
    for (int y = 0; y < 480; ++y)
      for (int x = 0; x < 640; ++x) {
        const std::size_t i = std::size_t(y * 640 + x);
        s_.rgb_[i] = s_.palette_[frame_[i]];
        if (s_.has_scene_ && !s_.wide && ((x >= x0 && x <= x1 && y >= y0 && y <= y1) || frame_[i] != s_.battle_[i])) s_.scene_.over[i] = 1;
      }
    s_.battle_frame_ = s_.box_open_ = true;
    s_.yield(Wait::Frame);
  }
  // the original's debug lines (its monochrome screen): in the log only when AFU_MONO is set
  void mono(const std::string& text) override {
    static const bool on = SDL_getenv("AFU_MONO") != nullptr;
    if (on && s_.io_.log) s_.io_.log("combat: " + text);
  }
  std::uint32_t milliseconds() override { return std::uint32_t(s_.io_.ticks() - s_.start_); }

  afu::space::MouseState mouse() override {
    afu::space::MouseState ms = s_.mouse_;
    s_.mouse_.left_downs = s_.mouse_.right_downs = s_.mouse_.left_ups = s_.mouse_.right_ups = 0;
    return ms;
  }
  std::uint32_t key() override {
    if (s_.keys_.empty()) return 0;
    const std::uint32_t k = s_.keys_.front();
    s_.keys_.pop_front();
    return k;
  }

  afu::script::Object* object(std::int32_t id) override { return s_.io_.host->object_find(id); }
  std::uint32_t evaluate(const afu::script::ConditionContext& ctx, afu::RecordImage& condition) override {
    return afu::script::evaluate_condition(*s_.io_.host, ctx, condition);
  }
  std::uint32_t run_results(const afu::script::ConditionContext& ctx, std::vector<afu::Result>& results) override {
    return afu::script::run_results(ctx, results, [&](const afu::script::ConditionContext& c, afu::Result& r) {
      return afu::script::execute_result(*s_.io_.host, c, r);
    });
  }
  std::uint32_t run_entries(const afu::script::ConditionContext& ctx, std::vector<afu::script::Entry>& entries) override {
    return afu::script::run_entries(*s_.io_.host, ctx, entries, [&](const afu::script::ConditionContext& c, afu::Result& r) {
      return afu::script::execute_result(*s_.io_.host, c, r);
    });
  }
  std::uint32_t execute(afu::script::Object* self, std::uint8_t event, std::int32_t who, std::int32_t other, std::int32_t x,
                        std::int32_t y) override {
    return s_.io_.host->execute_event(self, event, who, other, x, y);
  }
  std::uint8_t* comm_globals() override { return s_.io_.host->comm_globals().data(); }
  std::span<std::uint8_t> world() override { return s_.io_.host->world_bytes(); }

  // 0x6abeb: the engineering room, the engine's own (the main loop runs it); combat waits
  std::uint32_t engineering() override {
    afu::space::read_ship(*s_.arena_, *s_.state_.ship);
    s_.answer_ = 7;
    s_.yield(Wait::Engineering);
    afu::space::write_ship(*s_.arena_, *s_.host_, *s_.state_.ship);
    return s_.answer_;
  }
  // 0x635fb: talk with `object` on the viewer (the main loop runs the conversation)
  void talk(std::int32_t object, const std::string& text) override {
    s_.talk_object_ = object;
    s_.talk_text_ = text;
    s_.yield(Wait::Conversation);
  }
  std::uint32_t sound_load(const std::string& name) override {
    return s_.io_.sounds ? s_.io_.sounds->load(base(name), false) : 0;
  }
  std::uint32_t sound_start(const std::string& name, bool loop, std::uint32_t volume) override {
    if (!s_.io_.sounds) return 0;
    const std::uint32_t h = s_.io_.sounds->load(base(name), loop);
    if (h) s_.io_.sounds->play(h, int(volume));
    return h;
  }
  void sound_play(std::uint32_t h, std::uint32_t volume) override { if (s_.io_.sounds && h) s_.io_.sounds->play(h, int(volume)); }
  void sound_stop(std::uint32_t h) override { if (s_.io_.sounds && h) s_.io_.sounds->stop(h); }
  bool sound_playing(std::uint32_t h) override { return s_.io_.sounds && h && s_.io_.sounds->playing(h); }
  void sound_free(std::uint32_t h) override { if (s_.io_.sounds && h) s_.io_.sounds->free(h); }
  void music(const std::string& name, bool loop, std::uint32_t volume) override {
    if (s_.io_.sounds) s_.io_.sounds->music(base(name), loop, int(volume));
  }
  void music_stop() override { if (s_.io_.sounds) s_.io_.sounds->music_stop(); }
  void sound_service() override { if (s_.io_.sounds) s_.io_.sounds->service(); }
  // 0x237a0 / 0x237d8: the music's volume (the fades step it by 17ths of the lower of the two volumes)
  void music_volume(std::uint32_t volume) override {
    if (!s_.io_.sounds) return;
    const int full = std::max(1, std::min(s_.state_.effects_volume, s_.state_.music_volume));
    s_.io_.sounds->music_level(std::clamp(int(volume) * 17 / full, 0, 17));
  }
  // the quit box's YES: the battle stops and the program ends
  void quit() override {
    s_.quit_ = true;
    throw Stopped{};
  }
  // 0x1a1c6: a film
  void film(const std::string& name) override {
    s_.film_ = name;
    s_.yield(Wait::Film);
  }

 private:
  CombatSession& s_;
  std::vector<std::uint8_t> frame_;
};

CombatSession::CombatSession(CombatScreenIo io, afu::space::CombatState& state, const std::vector<std::uint8_t>& program)
    : io_(std::move(io)), state_(state), program_(program) {
  if (program_.empty()) throw std::runtime_error("STTNG.OVL was not found among the game's files");
  start_ = io_.ticks();
  if (const char* c = SDL_getenv("AFU_COMBATCLICK"))
    for (const char* p = c; *p;) {
      int ms = 0, x = 0, y = 0;
      if (std::sscanf(p, "%d,%d,%d", &ms, &x, &y) == 3) clicks_.push_back({ms, x, y});
      const char* q = std::strchr(p, ';');
      if (!q) break;
      p = q + 1;
    }
  if (const char* c = SDL_getenv("AFU_COMBATKEYS"))
    for (const char* p = c; *p;) {
      int ms = 0, scan = 0, ch = 0;
      if (std::sscanf(p, "%d,%x,%x", &ms, &scan, &ch) == 3) test_keys_.push_back({ms, scan, ch});
      const char* q = std::strchr(p, ';');
      if (!q) break;
      p = q + 1;
    }
  if (const char* c = SDL_getenv("AFU_COMBATSHOTS")) {
    const std::string v = c;
    const auto colon = v.find(':');
    shots_prefix_ = v.substr(0, colon);
    for (const char* p = c + colon + 1; colon != std::string::npos && *p;) {
      shots_.push_back(std::atoi(p));
      const char* q = std::strchr(p, ',');
      if (!q) break;
      p = q + 1;
    }
  }
  if (io_.gpu) {  // enhanced drawing: the 3D recorded for the graphics card
    capture_ = std::make_unique<afu::space::GpuCapture>();
    afu::space::GpuCapture::active = capture_.get();
  }
  arena_ = std::make_unique<afu::space::ArenaMem>();
  services_ = std::make_unique<Services>(*this);
  host_ = std::make_unique<afu::space::CombatHost>(*arena_, *services_);
  host_->on_note = [this](const std::string& t) {
    if (io_.log) io_.log("combat: " + t);
  };
  host_->on_missing = [this](std::uint32_t a, const std::vector<std::uint32_t>&) {
    if (io_.log) {
      char t[64];
      std::snprintf(t, sizeof t, "combat: routine %x not supplied", a);
      io_.log(t);
    }
  };
  mutex_ = SDL_CreateMutex();
  cond_ = SDL_CreateCondition();
  // combat's own stack: the ported code keeps the original's call depth, with large frames in places
  SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, reinterpret_cast<void*>(&CombatSession::thread_main));
  SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, "combat");
  SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, this);
  SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 64 * 1024 * 1024);
  thread_ = SDL_CreateThreadWithProperties(props);
  SDL_DestroyProperties(props);
  if (!thread_ && capture_) afu::space::GpuCapture::active = nullptr;
  if (!thread_) throw std::runtime_error(std::string("combat could not start: ") + SDL_GetError());
}

CombatSession::~CombatSession() {
  if (thread_) {
    if (!finished_) {
      stopping_ = true;
      while (!finished_) resume();
    }
    SDL_WaitThread(thread_, nullptr);
  }
  if (cond_) SDL_DestroyCondition(cond_);
  if (mutex_) SDL_DestroyMutex(mutex_);
  if (capture_ && afu::space::GpuCapture::active == capture_.get()) afu::space::GpuCapture::active = nullptr;
}

int CombatSession::thread_main(void* self) {
  auto* s = static_cast<CombatSession*>(self);
  SDL_LockMutex(s->mutex_);
  while (!s->combat_turn_) SDL_WaitCondition(s->cond_, s->mutex_);
  SDL_UnlockMutex(s->mutex_);
  s->run();
  SDL_LockMutex(s->mutex_);
  s->finished_ = true;
  s->waiting_ = Wait::Done;
  s->combat_turn_ = false;
  SDL_BroadcastCondition(s->cond_);
  SDL_UnlockMutex(s->mutex_);
  return 0;
}

void CombatSession::run() {
  // finish() reads the world and communications globals back into the game. A rejected
  // program has no arena, and a partially built arena has no valid state to return.
  bool ready = false;
  try {
    if (stopping_) throw Stopped{};
    afu::space::build_arena(*arena_, *host_, program_, state_);
    ready = true;
    room_ = int(afu::space::combat_room(*arena_, *host_, afu::space::kCombatEsp));
    host_->finish();
    afu::space::read_back(*arena_, state_);
  } catch (Stopped&) {
    if (ready) host_->finish();
    room_ = -1;
  } catch (afu::space::ArenaFault& f) {
    if (ready) host_->finish();
    char t[96];
    std::snprintf(t, sizeof t, "memory %08x outside the arena (%s)", f.address, f.write ? "write" : "read");
    error_ = t;
    room_ = 0;
  } catch (const std::exception& e) {
    if (ready) host_->finish();
    error_ = e.what();
    room_ = 0;
  }
}

void CombatSession::yield(Wait w) {
  SDL_LockMutex(mutex_);
  waiting_ = w;
  combat_turn_ = false;
  SDL_BroadcastCondition(cond_);
  while (!combat_turn_) SDL_WaitCondition(cond_, mutex_);
  SDL_UnlockMutex(mutex_);
  if (stopping_) throw Stopped{};
}

CombatSession::Wait CombatSession::resume() {
  if (finished_) return Wait::Done;
  test_input();
  SDL_LockMutex(mutex_);
  combat_turn_ = true;
  SDL_BroadcastCondition(cond_);
  while (combat_turn_) SDL_WaitCondition(cond_, mutex_);
  const Wait w = waiting_;
  SDL_UnlockMutex(mutex_);
  if (w == Wait::Frame) test_shots();
  return w;
}

std::uint32_t CombatSession::clock() const { return arena_->r32(arena_->g(0x159554)); }

void CombatSession::pointer(afu::sprite::Canvas& c,int x,int y) const {
  draw_pointer(c.pixels,x,y,0x8f,0x80,&c);
}
void CombatSession::pointer(afu::sprite::Canvas& c) const { pointer(c, mouse_.x, mouse_.y); }

void CombatSession::draw_box(afu::sprite::Canvas& c) const {
  for (int y = box_[1]; y <= box_[3]; ++y)
    for (int x = box_[0]; x <= box_[2]; ++x) c.put(x, y, box_pixels_[std::size_t(y * 640 + x)]);
}

int CombatSession::station_page() const {
  const auto screen = arena_->r32(arena_->g(0x1896a4));
  return int(arena_->r32(arena_->g(0x210e18))) | (screen && !arena_->r8(screen+0x74) ? 8 : 0);
}

void CombatSession::event(const SDL_Event& e) {
  switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION:
      mouse_.x = std::clamp(int(e.motion.x), 0, 639);
      mouse_.y = std::clamp(int(e.motion.y), 0, 479);
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
      const bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
      mouse_.x = std::clamp(int(e.button.x), 0, 639);
      mouse_.y = std::clamp(int(e.button.y), 0, 479);
      const std::uint32_t bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 0;
      if (!bit) break;
      if (down) {
        mouse_.buttons |= bit;
        (bit == 1 ? mouse_.left_downs : mouse_.right_downs)++;
        mouse_.down_x = mouse_.x;
        mouse_.down_y = mouse_.y;
      } else {
        mouse_.buttons &= ~bit;
        (bit == 1 ? mouse_.left_ups : mouse_.right_ups)++;
      }
      break;
    }
    case SDL_EVENT_KEY_DOWN: {
      const std::uint8_t scan = scan_code(e.key.scancode);
      if (scan == 0 || (scan == 1 && e.key.repeat)) break;  // (Esc held down opens or closes the quit box once)
      std::uint32_t shift = 0;
      if (e.key.mod & SDL_KMOD_RSHIFT) shift |= 1;
      if (e.key.mod & SDL_KMOD_LSHIFT) shift |= 2;
      if (e.key.mod & SDL_KMOD_CTRL) shift |= 4;
      if (e.key.mod & SDL_KMOD_ALT) shift |= 8;
      const std::uint32_t packed = (std::uint32_t(scan) << 8 | key_char(e.key)) << 16 | shift;
      // Drop duplicate OS auto-repeat events already waiting in the queue so releasing a turn key stops promptly
      if (e.key.repeat && std::find(keys_.begin(), keys_.end(), packed) != keys_.end()) break;
      if (keys_.size() < 16) keys_.push_back(packed);
      break;
    }
    default: break;
  }
}

void CombatSession::test_input() {
  const int now = int(io_.ticks() - start_);
  auto deliver = [&](SDL_Event& e) {
    if (test_sink_) test_sink_(e);
    else event(e);
  };
  for (auto& c : clicks_) {
    if (c[0] < 0 || now < c[0]) continue;
    SDL_Event d{};
    d.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    d.button.button = SDL_BUTTON_LEFT;
    d.button.down = true;
    d.button.x = float(c[1]);
    d.button.y = float(c[2]);
    deliver(d);
    static const int hold = SDL_getenv("AFU_CLICKHOLD") ? std::atoi(SDL_getenv("AFU_CLICKHOLD")) : 100;  // (slow test machines)
    up_at_ = now + hold;
    up_x_ = c[1];
    up_y_ = c[2];
    c[0] = -1;
  }
  for (auto& k : test_keys_) {
    if (k[0] < 0 || now < k[0]) continue;
    k[0] = -1;
    if (!test_sink_) {
      if (keys_.size() < 16) keys_.push_back(std::uint32_t((k[1] & 0xff) << 8 | (k[2] & 0xff)) << 16);
      continue;
    }
    SDL_Event d{};  // the menu: SDL's key for the scan code
    d.type = SDL_EVENT_KEY_DOWN;
    d.key.down = true;
    for (int sc = 1; sc < SDL_SCANCODE_COUNT; ++sc)
      if (scan_code(SDL_Scancode(sc)) == (k[1] & 0xff)) {
        d.key.scancode = SDL_Scancode(sc);
        break;
      }
    deliver(d);
  }
  if (up_at_ >= 0 && now >= up_at_) {
    SDL_Event u{};
    u.type = SDL_EVENT_MOUSE_BUTTON_UP;
    u.button.button = SDL_BUTTON_LEFT;
    u.button.x = float(up_x_);
    u.button.y = float(up_y_);
    deliver(u);
    up_at_ = -1;
  }
}

void CombatSession::test_shots() {
  const int now = int(io_.ticks() - start_);
  for (auto it = shots_.begin(); it != shots_.end();)
    if (*it <= now && rgb_.size() == 640 * 480) {
      if (SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb_.data(), 640 * 4)) {
        SDL_SaveBMP(surf, (shots_prefix_ + "_" + std::to_string(*it) + ".bmp").c_str());
        SDL_DestroySurface(surf);
      }
      it = shots_.erase(it);
    } else {
      ++it;
    }
}
