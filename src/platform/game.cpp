// SPDX-License-Identifier: GPL-3.0-or-later
// OpenAFU: the game, running in OpenAFU's own engine (no original program code). It started as the
// away-team screen and now runs the whole game. On the away-team screen the panel's action buttons select look, use, talk, walk; clicking in the picture
// then walks there, or looks at / uses / talks to what is under the cursor, running the game's own
// scripts (lines are shown in a box; click to go on; choices are picked by clicking one).
// 1-9 select a member of the away team.
// away_save=<number, or path to savegame.N> in openafu.ini (or AFU_SAVE) starts from that save of the
// original (a number: save\\savegame\\savegame.N next to this program).
// F11: borderless full screen. Esc: quit.
//
// Game files: the "data=" folders of openafu.ini next to this program, or the folders given on the
// command line. Screen: "away=<world>,<screen>" in openafu.ini (default 5,9: the Gatekeeper).
#ifndef AFU_VERSION
#define AFU_VERSION "dev"
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <functional>
#include "afu/language.h"
#include "language_export.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#include <sstream>
#include <iterator>
#include <map>
#include <mutex>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include "afu/away/load.h"
#include "afu/away/new_game.h"
#include "afu/away/panel.h"
#include "afu/away/side_controls.h"
#include "afu/audio.h"
#include "afu/engineering/screen.h"
#include "afu/away/ambient.h"
#include "afu/away/savegame.h"
#include "afu/away/save_slots.h"
#include "afu/away/script_host.h"
#include "afu/away/speech.h"
#include "afu/away/tricorder.h"
#include "afu/away/pause_menu.h"
#include "afu/maps.h"
#include "afu/enhance/image_io.h"
#include "film_player.h"
#include "film_subtitles.h"
#include "app_paths.h"
#include "log_file.h"
#include "watchdog.h"
#include "combat_screen.h"
#include "display.h"
#include "options_menu.h"
#include "afu/space/program.h"
#include "source_picker.h"
#include "window_state.h"
#include "afu/bridge/bridge.h"
#include "afu/bridge/computer.h"
#include "afu/bridge/transporter.h"
#include "afu/bridge/ship_console.h"
#include "afu/bridge/stations.h"
#include "afu/astro/astro.h"
#include "afu/script/layout.h"
#include "afu/worldfiles.h"
#include "afu/ui_text.h"
#include "build_info.h"

namespace fs = std::filesystem;
using afu::platform::log_line;
using afu::platform::log_once;
using afu::platform::log_plain;

namespace {
// tests: AFU_SPEED=n runs the game n times faster than real time (its timer and the tests' times)
Uint64 test_ticks() {
  static const double speed = [] {
    const char* v = SDL_getenv("AFU_SPEED");
    return v ? std::max(1.0, std::atof(v)) : 1.0;
  }();
  return Uint64(double(SDL_GetTicks()) * speed);
}
// the beam-down / beam-up states go through a temp file named for this process (two copies of the game, or the
// sweep's parallel runs, each read their own)
long process_id() {
#ifdef _WIN32
  return long(_getpid());
#else
  return long(getpid());
#endif
}
}  // namespace

namespace {

// Normalize replacement recordings to the format used by the voice stream,
// including replay and the shared sound player used by Tactical.
std::optional<afu::AudioClip> load_clip(const std::vector<fs::path>& folders, const std::string& name) {
  const auto dot = name.rfind('.');
  const std::string ext = dot == name.npos ? ".mac" : name.substr(dot);
  if (!afu::language::pack.voice_dir.empty() && SDL_strcasecmp(ext.c_str(), ".vac") == 0) {
    auto file = afu::language::pack.resource(name.substr(0, dot) + ".wav");
    if (!file.empty()) {
      auto utf8 = file.u8string();
      SDL_AudioSpec src{}, dst{SDL_AUDIO_S16, 1, 22050};
      Uint8 *buf = nullptr, *converted = nullptr;
      Uint32 len = 0;
      int count = 0;
      afu::AudioClip result;
      if (SDL_LoadWAV(reinterpret_cast<const char*>(utf8.c_str()), &src, &buf, &len) &&
          len > 0 && len <= 64000000 && src.freq >= 8000 &&
          SDL_ConvertAudioSamples(&src, buf, int(len), &dst, &converted, &count) && count > 1) {
        result.samples.resize(count / 2);
        std::memcpy(result.samples.data(), converted, result.samples.size() * 2);
      }
      SDL_free(buf);
      SDL_free(converted);
      if (!result.samples.empty()) return result;
      log_once("the language pack's recording " + afu::platform::path_text(file.filename()) + " cannot be used (" + SDL_GetError() +
               "); the original one is played");
    }
  }
  auto data = afu::away::find_game_file(folders, name);
  if (!data) return std::nullopt;
  return afu::decode_audio_by_extension(*data, ext);
}

// The sprites' sounds (.mac/.vac files or sound data inside the sprite), each on its own stream.
class SdlSounds : public afu::away::SoundPlayer {
 public:
  SdlSounds(SDL_AudioDeviceID device, std::vector<fs::path> folders) : device_(device), folders_(std::move(folders)) {}
  ~SdlSounds() override {
    for (auto& [h, s] : sounds_) if (s.stream) SDL_DestroyAudioStream(s.stream);
    if (bed_stream_) SDL_DestroyAudioStream(bed_stream_);
  }
  std::uint32_t play_file(const std::string& name, int, int volume) override {
    auto clip = load_clip(folders_, name);
    if (!clip) return missing(name);
    const std::uint32_t h = add(name, std::move(*clip));
    play(h, volume);
    return h;
  }
  // loaded, not started (0x21f54); `loop`: it repeats once started
  std::uint32_t load(const std::string& name, bool loop) {
    auto clip = load_clip(folders_, name);
    if (!clip) return missing(name);
    const std::uint32_t h = add(name, std::move(*clip));
    if (loop) make_loop(sounds_[h]);
    return h;
  }
  std::uint32_t from_data(std::vector<std::uint8_t> block, const std::string& name) override {
    // 0x239d8: +8 volume in percent, +0x10 rate, ADPCM from +0x14 (length - 0x1c)
    if (block.size() < 0x1c) return 0;
    std::int32_t percent, rate, mode;
    std::memcpy(&percent, &block[8], 4);
    std::memcpy(&mode, &block[0xc], 4);
    std::memcpy(&rate, &block[0x10], 4);
    const std::size_t n = block.size() - 0x1c;
    afu::AudioClip clip = afu::decode_audio(std::span<const std::uint8_t>(block.data() + 0x14, n), 1);
    if (rate > 4000 && rate < 50000) clip.sample_rate = rate;
    const std::uint32_t h = add(name, std::move(clip));
    sounds_[h].percent = percent;
    if (mode != 0) make_loop(sounds_[h]);  // 0x239d8: mode 6 (repeating) instead of 3
    play(h, 0x7fff);  // 0x239d8 puts it on the playing list at once (state 1, SoundQueueService)
    return h;
  }
  void free(std::uint32_t h) override {
    auto it = sounds_.find(h);
    if (it == sounds_.end()) return;
    if (it->second.stream) SDL_DestroyAudioStream(it->second.stream);
    sounds_.erase(it);
  }
  std::string name(std::uint32_t h) override { auto it = sounds_.find(h); return it == sounds_.end() ? std::string() : it->second.name; }
  void rewind(std::uint32_t h) override {
    if (auto it = sounds_.find(h); it != sounds_.end() && it->second.stream) { SDL_ClearAudioStream(it->second.stream); it->second.started = false; }
  }
  void play(std::uint32_t h, int volume) override {
    auto it = sounds_.find(h);
    if (it == sounds_.end() || !it->second.stream) return;
    Sound& s = it->second;
    SDL_ClearAudioStream(s.stream);
    // 0x239d8 / 0x2322c: the voice's volume is ((percent * 0x7fff) / 100 * volume) / 0x7fff, and the
    // sound driver takes its low 16 bits as a signed level. A sprite sound marked above 100 % (the
    // Frigis door, 932 %) so wraps: the original plays that one at -0.68 (measured in afu-dos-run),
    // not 9.3 times too loud. A negative level turns the wave over.
    const std::int32_t level = (s.percent * 0x7fff / 100) * volume / 0x7fff;
    const std::int16_t level16 = std::int16_t(std::uint16_t(std::uint32_t(level) & 0xffff));
    if ((level16 < 0) != s.inverted) {
      for (std::int16_t& v : s.clip.samples) v = std::int16_t(v == -32768 ? 32767 : -v);
      s.inverted = level16 < 0;
    }
    SDL_SetAudioStreamGain(s.stream, float(level16 < 0 ? -int(level16) : int(level16)) / 32767.0f * effects_gain);
    SDL_PutAudioStreamData(s.stream, s.clip.samples.data(), int(s.clip.samples.size() * 2));
    // the converter keeps the last samples back for its filter until told the data has ended: without
    // this the stream never empties (a 22050 Hz sound on a 48000 Hz device) and the sound never ends
    if (!s.loop) SDL_FlushAudioStream(s.stream);
    s.started = true;
  }
  bool playing(std::uint32_t h) override {
    auto it = sounds_.find(h);
    return it != sounds_.end() && it->second.stream && SDL_GetAudioStreamQueued(it->second.stream) > 0;
  }

  // The sound bed (0x22828's single channel): mission music once, then the screen's ambient, looped:
  // after its end it goes on from frame `from` (0x22828's third argument).
  void set_bed(const std::string& file, int volume, bool loop, int from = 0) {
    if (file == bed_name_ && bed_playing()) return;
    bed_name_ = file;
    bed_loop_ = loop;
    bed_from_ = from;
    bed_again_ = 0;
    bed_.samples.clear();
    if (!bed_stream_) {
      const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 22050};
      bed_stream_ = SDL_CreateAudioStream(&spec, nullptr);
      if (!bed_stream_ || (device_ && !SDL_BindAudioStream(device_, bed_stream_)))
        log_once(std::string("music cannot be played: ") + SDL_GetError());
    }
    if (!bed_stream_) return;
    SDL_ClearAudioStream(bed_stream_);
    auto f = afu::away::find_game_file(folders_, file);
    if (!f) {
      if (!file.empty()) missing(file);
      return;
    }
    auto clip = afu::decode_audio_by_extension(*f, ".rac");
    if (!clip || clip->samples.empty()) return void(missing(file));
    bed_ = std::move(*clip);
    if (bed_.channels == 1) {  // the stream is stereo
      std::vector<std::int16_t> st;
      for (std::int16_t v : bed_.samples) { st.push_back(v); st.push_back(v); }
      bed_.samples = std::move(st);
      bed_.channels = 2;
    }
    if (loop) bed_again_ = loop_start(bed_, std::size_t(std::max(0, from)));
    bed_volume_ = float(volume) / 32767.0f;
    SDL_SetAudioStreamGain(bed_stream_, bed_volume_ * float(bed_level_) / 17.0f * music_gain);
    SDL_PutAudioStreamData(bed_stream_, bed_.samples.data(), int(bed_.samples.size() * 2));
    // Flush non-looping beds (mission intro music) so SDL3's resampler drains and bed_playing()
    // becomes false when the track ends, allowing the room's looping ambient sound to start.
    if (!loop) SDL_FlushAudioStream(bed_stream_);
  }
  bool bed_playing() const { return bed_stream_ && SDL_GetAudioStreamQueued(bed_stream_) > 0; }
  // 0x237d8: the music's volume times level / 17
  void bed_fade(int level) {
    if (!bed_stream_ || level == bed_level_) return;
    bed_level_ = level;
    SDL_SetAudioStreamGain(bed_stream_, bed_volume_ * float(level) / 17.0f * music_gain);
  }
  // the pause menu's sound levels (0x102ac4 voices and effects, 0x102ac0 music)
  float effects_gain = 1.0f, music_gain = 1.0f;
  float bed_volume_ = 1.0f;
  void set_music_gain(float g) {
    music_gain = g;
    if (bed_stream_) SDL_SetAudioStreamGain(bed_stream_, bed_volume_ * float(bed_level_) / 17.0f * music_gain);
  }
  int bed_level_ = 17;
  const std::string& bed_name() const { return bed_name_; }
  // 0x22ce4(0) / (1): the pause menu and films stop the sound bed and start it again afterwards
  void stop_bed() {
    if (!bed_stream_ || bed_name_.empty()) return;
    stopped_bed_ = bed_name_;
    stopped_loop_ = bed_loop_;
    stopped_from_ = bed_from_;
    stopped_volume_ = int(bed_volume_ * 32767.0f);
    SDL_ClearAudioStream(bed_stream_);
    bed_loop_ = false;
    bed_.samples.clear();
  }
  void restart_bed() {
    if (stopped_bed_.empty()) return;
    const std::string name = stopped_bed_;
    stopped_bed_.clear();
    bed_name_.clear();
    set_bed(name, stopped_volume_, stopped_loop_, stopped_from_);
  }
  std::string stopped_bed_;
  bool stopped_loop_ = false;
  int stopped_volume_ = 0x7fff, stopped_from_ = 0;
  bool smooth_loops = false;  // the enhancement: repeating sounds blend over their seam (set before they start)
  void service() {  // keeps the repeating sounds and a looping bed going
    for (auto& [h, snd] : sounds_)
      if (snd.loop && snd.started && snd.stream && !snd.clip.samples.empty() && SDL_GetAudioStreamQueued(snd.stream) < int(snd.clip.samples.size()))
        put_again(snd.stream, snd.clip, snd.again);
    if (bed_loop_ && bed_stream_ && !bed_.samples.empty() && SDL_GetAudioStreamQueued(bed_stream_) < int(bed_.samples.size()))
      put_again(bed_stream_, bed_, bed_again_);
  }

 private:
  struct Sound { std::string name; afu::AudioClip clip; SDL_AudioStream* stream = nullptr; int percent = 100; bool loop = false; bool started = false; bool inverted = false; std::size_t again = 0; };
  // The sample a repeating clip goes on from after its end, for the frame the game names.
  std::size_t loop_start(afu::AudioClip& clip, std::size_t frame) const {
    const std::size_t channels = std::size_t(std::max(1, clip.channels));
    if (smooth_loops) frame = afu::smooth_loop(clip, frame);
    return frame * channels < clip.samples.size() ? frame * channels : 0;
  }
  void make_loop(Sound& s) {
    s.loop = true;
    s.again = loop_start(s.clip, 0);
  }
  static void put_again(SDL_AudioStream* stream, const afu::AudioClip& clip, std::size_t again) {
    SDL_PutAudioStreamData(stream, clip.samples.data() + again, int((clip.samples.size() - again) * 2));
  }
  std::uint32_t add(const std::string& name, afu::AudioClip clip) {
    const SDL_AudioSpec spec{SDL_AUDIO_S16, clip.channels, clip.sample_rate};
    Sound s{name, std::move(clip), SDL_CreateAudioStream(&spec, nullptr)};
    if (!s.stream || (device_ && !SDL_BindAudioStream(device_, s.stream)))
      log_once("sound " + name + " cannot be played: " + SDL_GetError());
    const std::uint32_t h = next_++;
    sounds_[h] = std::move(s);
    return h;
  }
  static std::uint32_t missing(const std::string& name) {
    log_once("sound " + name + ": not found in the game's files, or damaged");
    return 0;
  }
  SDL_AudioDeviceID device_;
  std::vector<fs::path> folders_;
  SDL_AudioStream* bed_stream_ = nullptr;
  afu::AudioClip bed_;
  std::string bed_name_;
  bool bed_loop_ = false;
  int bed_from_ = 0;           // as asked for (frames)
  std::size_t bed_again_ = 0;  // where it goes on from (samples)
  std::map<std::uint32_t, Sound> sounds_;
  std::uint32_t next_ = 1;
};

}  // namespace

std::int32_t r32o(const std::vector<std::uint8_t>& m, std::size_t at) {
  std::int32_t v = 0;
  if (at + 4 <= m.size()) std::memcpy(&v, &m[at], 4);
  return v;
}

// What stays from one game to the next when the pause menu loads a save: the window, the sound
// devices and the menu's settings.
struct Shared {
  bool sdl = false;
  SDL_Window* window = nullptr;
  afu::platform::Display display;            // the window's drawing: classic or enhanced (3d-rendering-plan.md)
  afu::platform::WindowState launcher_window, game_window;
  fs::path window_ini;
  afu::platform::GraphicsSettings graphics;  // graphics= in openafu.ini, chosen in the launcher
  SDL_AudioStream* voice = nullptr;
  SDL_AudioDeviceID sound_device = 0;
  fs::path next_save;     // the save the menu chose
  bool text_on = true;    // 0x102abc
  int effects_volume = 0x7fff, music_volume = 0x7fff;  // 0x102ac4, 0x102ac0
  int difficulty = 0;     // 0x18955c
  int eng_difficulty = -1; // 0x161360: the difficulty engineering last set its delegate from
  int ship_room = -1;     // the next session (a ship save) starts in this room of the ship (world +0x20)
  bool beam_down = false; // the next session starts with the away team beaming in (0x1319a after 0x696db = 0xb)
  bool movies_on = true;  // 0x18955b, openafu.ini movies=on|off
  bool started = false;   // the start films have been shown
  Uint64 test_start = 0;  // tests: AFU_CLICK / AFU_SHOTS times count from the first start
  int sessions = 0;       // sessions run so far (a beam-up or a load starts another)
  afu::space::CombatState combat;   // what lasts from battle to battle (P +0x75, 0x16642c)
  std::vector<std::uint8_t> program;  // STTNG.OVL: combat's arena starts from its globals
  std::shared_ptr<afu::dos::GameFiles> game;  // the player's copy of the game (game= in openafu.ini)
};
Shared g;
constexpr int kReload = 2;

// What SDL and the update check report goes to openafu.log. SDL's own output attaches to the console the
// program was started from, where it lands behind the prompt that is already back (Windows).
void SDLCALL log_message(void*, int category, SDL_LogPriority priority, const char* message) {
#ifndef _WIN32
  SDL_GetDefaultLogOutputFunction()(nullptr, category, priority, message);
#else
  (void)category, (void)priority;
#endif
  log_line(message);
}

// combat's sounds on the mixer
class CombatSoundsOn final : public CombatSounds {
 public:
  explicit CombatSoundsOn(SdlSounds& s) : s_(s) {}
  std::uint32_t load(const std::string& name, bool loop) override { return s_.load(name, loop); }
  void play(std::uint32_t h, int volume) override { s_.play(h, volume); }
  void stop(std::uint32_t h) override { s_.rewind(h); }
  bool playing(std::uint32_t h) override { return s_.playing(h); }
  void free(std::uint32_t h) override { s_.free(h); }
  void music(const std::string& name, bool loop, int volume) override { s_.set_bed(name, volume, loop); }
  void music_stop() override { s_.set_bed("", 0, false); }
  void music_level(int level) override { s_.bed_fade(level); }
  void service() override { s_.service(); }

 private:
  SdlSounds& s_;
};

#if !defined(_WIN32) && !defined(__APPLE__)
extern "C" const unsigned char afu_window_icon[];  // assets/openafu-icon.png
extern "C" const unsigned int afu_window_icon_size;
#endif

// On Windows SDL takes the icon from the program's resources (openafu.rc); a Mac app has its own
// (openafu.icns). Without an icon the game still runs.
static void set_window_icon([[maybe_unused]] SDL_Window* window) {
#if !defined(_WIN32) && !defined(__APPLE__)
  int w = 0, h = 0;
  std::vector<std::uint8_t> rgba;
  if (!afu::enhance::decode_image({afu_window_icon, afu_window_icon + afu_window_icon_size}, w, h, rgba)) return;
  if (SDL_Surface* icon = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, rgba.data(), w * 4)) {
    SDL_SetWindowIcon(window, icon);
    SDL_DestroySurface(icon);
  }
#endif
}

// The window (640 x 480 game pictures scaled into it); made once, by the launcher or the first session.
static void make_window(const std::string& title) {
  if (g.window) return;
  g.display.open(title);
  g.window = g.display.window();
  if (g.window) set_window_icon(g.window);
}

// Without a screen there is nothing to play on: said, logged, and the program ends. False, for the caller to return.
static bool cannot_start(const std::string& why) {
  log_line("FATAL " + why);
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU", afu::language::ui("OpenAFU cannot start: {why}", {{"{why}", why}}).c_str(), nullptr);
  return false;
}

static fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
static std::string to_utf8(const fs::path& p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }

// Settings into openafu.ini beside the program, after its game= line, in place of the lines `mine` says are theirs;
// the file's other lines are kept.
template <typename Mine>
static void remember_lines(const std::vector<std::string>& settings, Mine mine) {
  const fs::path ini = afu::platform::user_folder() / "openafu.ini";
  std::vector<std::string> lines;
  if (std::ifstream in(ini); in)
    for (std::string line; std::getline(in, line);) {
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
      if (!mine(line)) lines.push_back(line);
    }
  std::size_t at = 0;
  for (std::size_t k = 0; k < lines.size(); ++k)
    if (lines[k].rfind("game=", 0) == 0) at = k + 1;
  lines.insert(lines.begin() + std::ptrdiff_t(at), settings.begin(), settings.end());
  std::string text;
  for (const auto& l : lines) text += l + "\n";
  afu::platform::write_settings(ini, text);
}

// The drawing settings (from the launcher or combat's F1 menu).
static void remember_graphics() { remember_lines(g.graphics.lines(), afu::platform::GraphicsSettings::is_setting); }

// The pause menu's settings, which the original kept in its sttng.ini (Dialogs, Advice, VolSound, VolMusic).
static std::vector<std::string> menu_lines() {
  return {std::string("text=") + (g.text_on ? "on" : "off"), "difficulty=" + std::to_string(g.difficulty),
          "effectsvolume=" + std::to_string(g.effects_volume), "musicvolume=" + std::to_string(g.music_volume)};
}
static bool is_menu_line(const std::string& l) {
  return l.starts_with("text=") || l.starts_with("difficulty=") || l.starts_with("effectsvolume=") || l.starts_with("musicvolume=");
}
static void read_menu_line(const std::string& l) {
  auto number = [&](int most) { return std::clamp(std::atoi(l.c_str() + l.find('=') + 1), 0, most); };
  if (l.starts_with("text=")) g.text_on = l != "text=off";
  else if (l.starts_with("difficulty=") && !SDL_getenv("AFU_DIFFICULTY")) g.difficulty = number(2);
  else if (l.starts_with("effectsvolume=")) g.effects_volume = number(0x7fff);
  else if (l.starts_with("musicvolume=")) g.music_volume = number(0x7fff);
}

// Where the game's files come from, and how the game is drawn. Developers list folders in openafu.ini ("data="
// lines, read by each session). Players pick their copy of the game (a folder, CD drive or CD image) and the
// The saves the launcher's LOAD GAME offers: every slot whose file the game can start from (the same test
// as the pause menu's Load, 0x10081), with the names of savegame.idx and of OpenAFU's extra slots, newest
// first.
static std::vector<afu::platform::SavedGame> launcher_saves(const fs::path& dir) {
  using afu::platform::SavedGame;
  std::vector<SavedGame> out;
  auto read_bytes = [](const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  std::vector<std::pair<int, std::string>> slots;
  const auto idx = read_bytes(dir / "savegame.idx");
  for (int k = 1; k <= 9; ++k) {
    std::string name = "Save Game " + std::to_string(k);
    if (idx.size() >= 0x117) {
      const char* p = reinterpret_cast<const char*>(idx.data()) + (k - 1) * 0x1f;
      name = std::string(p, strnlen(p, 0x1f));
    }
    slots.emplace_back(k, name);
  }
  for (const auto& e : afu::away::extra_slots(dir)) slots.emplace_back(e.number, e.name);
  for (const auto& [number, name] : slots) {
    const fs::path path = afu::away::slot_path(dir, number);
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) continue;
    const auto parsed = afu::away::parse_savegame(read_bytes(path));
    if (!parsed || ((parsed->sector < 0 || parsed->sector >= 0x10) && parsed->sector != 0x5f)) continue;
    SavedGame sg;
    sg.number = number;
    sg.name = name.empty() ? "Save Game " + std::to_string(number) : name;
    const auto written = fs::last_write_time(path, ec);
    if (!ec) {
      const auto when = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
          written - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
      const std::time_t t = std::chrono::system_clock::to_time_t(when);
      sg.stamp = static_cast<long long>(t);
      if (const std::tm* local = std::localtime(&t)) {
        static const char* months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
        char text[48];
        std::snprintf(text, sizeof text, "%d %s %d   %02d:%02d", local->tm_mday, months[local->tm_mon], local->tm_year + 1900,
                      local->tm_hour, local->tm_min);
        sg.when = text;
      }
    }
    out.push_back(std::move(sg));
  }
  std::stable_sort(out.begin(), out.end(), [](const SavedGame& a, const SavedGame& b) { return a.stamp > b.stamp; });
  return out;
}

// drawing (classic or enhanced) in the launcher, shown on every start; they are remembered as "game=" and
// "graphics=" in openafu.ini. Tests and sweeps pass the launcher with launcher=off or AFU_NO_LAUNCHER (when
// the remembered copy works). False if the player closed the launcher.
static bool choose_game(bool exporting) {
  const fs::path base = afu::platform::user_folder();
  const fs::path ini = base / "openafu.ini";
  g.window_ini = ini;
  std::vector<std::string> lines;
  std::string picked, text_id = "original", voice_id = "original";
  bool developer = false, skip = SDL_getenv("AFU_NO_LAUNCHER") != nullptr;
  if (std::ifstream in(ini); in)
    for (std::string line; std::getline(in, line);) {
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
      if (line.rfind("data=", 0) == 0) developer = true;
      if (line.rfind("game=", 0) == 0) picked = line.substr(5);
      if (line.starts_with("language=")) text_id = line.substr(9);
      if (line.starts_with("voices=")) voice_id = line.substr(7);
      if (line == "launcher=off") skip = true;
      if (line.starts_with("launcherwindow=")) g.launcher_window = afu::platform::WindowState::parse(line.substr(15));
      if (line.starts_with("gamewindow=")) g.game_window = afu::platform::WindowState::parse(line.substr(11));
      g.graphics.read_line(line);
      lines.push_back(line);
    }
  g.graphics.after_reading();
  if (const char* id = SDL_getenv("AFU_LANGUAGE")) text_id = id;
  if (const char* id = SDL_getenv("AFU_VOICES")) voice_id = id;
  if (!exporting) {
    afu::platform::bring_language_packs();
    afu::language::pack.load(base / "languages", text_id, voice_id);
  }
  if (developer && !exporting) return true;
  std::string problem;
  if (!picked.empty()) {
    std::string report;
    g.game = afu::dos::GameFiles::detect(from_utf8(picked), report);
    if (!g.game) log_line("the game copy used before could not be used: " + picked + ": " + report);
    if (!g.game) problem = afu::language::ui("The game copy used before ({path}) could not be used: {why}",
                                              {{"{path}", picked}, {"{why}", afu::language::ui_source(report)}});
  }
  if (exporting) return bool(g.game);
  if (!g.game || !skip) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return cannot_start(std::string("no video: ") + SDL_GetError());
    make_window(std::string("OpenAFU ") + AFU_VERSION);
    if (!g.window || !g.display.launcher_renderer()) return cannot_start(std::string("no window: ") + SDL_GetError());
    g.launcher_window.start(g.window, true);
    log_line("launcher");
    afu::platform::LauncherChoice choice;
    choice.game = g.game;
    choice.picked = from_utf8(picked);
    choice.graphics = g.graphics;
    std::error_code lang_error;
    for (const auto& entry : fs::directory_iterator(base / "languages", lang_error)) {
      const auto dir = entry.path();
      const auto id = to_utf8(dir.filename());
      if (id == "original" || id.size() > 64 ||
          id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != id.npos) continue;
      if (fs::is_regular_file(dir / "captions.po", lang_error) || fs::is_regular_file(dir / "dialogue.po", lang_error) || fs::is_regular_file(dir / "interface.po", lang_error) ||
          fs::is_regular_file(dir / "actions.po", lang_error) || fs::is_directory(dir / "graphics", lang_error) ||
          fs::is_directory(dir / "fonts", lang_error) || fs::is_directory(dir / "films", lang_error)) choice.text_packs.push_back(id);
      if (fs::is_directory(dir / "voices", lang_error)) choice.voice_packs.push_back(id);
    }
    std::sort(choice.text_packs.begin()+1, choice.text_packs.end());
    std::sort(choice.voice_packs.begin()+1, choice.voice_packs.end());
    if (std::find(choice.text_packs.begin(), choice.text_packs.end(), text_id) == choice.text_packs.end()) text_id = "original";
    if (std::find(choice.voice_packs.begin(), choice.voice_packs.end(), voice_id) == choice.voice_packs.end()) voice_id = "original";
    choice.language = text_id;
    choice.voices = voice_id;
    choice.languages_dir = base / "languages";
    {
      fs::path save_dir = base / "save" / "savegame";  // (as session() finds it)
      if (const char* d = SDL_getenv("AFU_SAVEDIR")) save_dir = fs::u8path(d);
      choice.saves = launcher_saves(save_dir);
      log_line("launcher: " + std::to_string(choice.saves.size()) + " saved games to offer");
    }
    const std::string gl_problem = g.display.gl_available() ? "" : g.display.gl_problem();
    if (!afu::platform::run_launcher(g.window, g.display.launcher_renderer(), problem, gl_problem, choice)) {
      g.launcher_window.finish(ini, "launcherwindow");
      g.display.close();
      g.window = nullptr;
      SDL_Quit();
      return false;
    }
    // remember the choices, keeping the other settings (written only when something changed)
    const bool new_copy = choice.game != g.game;
    const bool new_graphics = choice.graphics.lines() != g.graphics.lines() ||
                              std::none_of(lines.begin(), lines.end(), afu::platform::GraphicsSettings::is_setting);
    g.game = choice.game;
    if (g.display.gl_available() || !choice.graphics.enhanced) g.graphics = choice.graphics;
    const bool language_changed = choice.language != text_id || choice.voices != voice_id;
    if (language_changed) afu::language::pack.load(base / "languages", choice.language, choice.voices);
    if (new_copy || new_graphics || language_changed) {
      std::ostringstream out;
      out << "game=" << to_utf8(new_copy ? choice.picked : from_utf8(picked)) << "\n";
      for (const auto& l : g.graphics.lines()) out << l << "\n";
      if (language_changed) {
        out << "language=" << (choice.language.empty() ? "original" : choice.language) << "\n";
        out << "voices=" << (choice.voices.empty() ? "original" : choice.voices) << "\n";
      }
      for (const auto& l : lines) {
        if (language_changed && (l.starts_with("language=") || l.starts_with("voices="))) continue;
        if (l.rfind("game=", 0) != 0 && !afu::platform::GraphicsSettings::is_setting(l)) out << l << "\n";
      }
      afu::platform::write_settings(ini, out.str());
    }
    g.launcher_window.finish(ini, "launcherwindow");
    if (choice.load > 0) {
      // LOAD GAME: the first session starts from that save, as after the pause menu's Load (0x10081):
      // the opening films and the title are not shown
      fs::path save_dir = base / "save" / "savegame";
      if (const char* d = SDL_getenv("AFU_SAVEDIR")) save_dir = fs::u8path(d);
      g.next_save = afu::away::slot_path(save_dir, choice.load);
      g.started = true;
    }
  }
  std::shared_ptr<afu::dos::GameFiles> game = g.game;
  afu::away::set_game_file_source([game](const std::string& name) { return game->resource(name); });
  return true;
}

static int session(int argc, char** argv) {
  std::vector<fs::path> folders;
  int world = 5, screen = 9;
  fs::path save_path;  // away_save= in openafu.ini, or AFU_SAVE: start from an original save
  std::vector<std::string> start_films;  // play_film= in openafu.ini: films shown before the away screen
  bool startup_on = true;                // startup=off in openafu.ini: straight to the away screen
  const fs::path base = afu::platform::user_folder();
  if (std::ifstream ini(base / "openafu.ini"); ini) {
    for (std::string line; std::getline(ini, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (g.sessions == 0) read_menu_line(line);
      if (line.rfind("data=", 0) == 0) folders.emplace_back(fs::u8path(line.substr(5)));
      if (line.rfind("away=", 0) == 0) std::sscanf(line.c_str() + 5, "%d,%d", &world, &screen);
      if (line.rfind("away_save=", 0) == 0) save_path = fs::u8path(line.substr(10));
      if (line.rfind("play_film=", 0) == 0) start_films.push_back(line.substr(10));
      if (line.rfind("startup=", 0) == 0) startup_on = line.substr(8) != "off" && line.substr(8) != "OFF";
      if (line.rfind("movies=", 0) == 0) g.movies_on = line.substr(7) != "off" && line.substr(7) != "OFF";
    }
  }
  for (int i = 1; i < argc; ++i) folders.emplace_back(fs::u8path(argv[i]));

  using namespace afu::away;
  if (const char* sp = SDL_getenv("AFU_SAVE")) save_path = fs::u8path(sp);
  // the save game folder (savegame.0 .. savegame.9, savegame.idx): save\savegame next to this program
  fs::path save_dir = base / "save" / "savegame";
  if (const char* d = SDL_getenv("AFU_SAVEDIR")) save_dir = fs::u8path(d);
  bool temp_save = false;
  if (!g.next_save.empty()) {
    save_path = g.next_save;
    temp_save = save_path.filename().string().rfind("openafu-beam", 0) == 0;
  }
  g.next_save.clear();
  // "away_save=2": save number 2 in the save\savegame folder next to this program
  if (const std::string n = save_path.string(); !n.empty() && n.find_first_not_of("0123456789") == std::string::npos)
    save_path = save_dir / ("savegame." + n);
  // The start of a game (main/sttng.cpp 0x13c2e -> main/shiploop.cpp 0x1319a): with no save named, the
  // first session is a new game: savegame.0 (the state the original writes when it first runs,
  // SaveGame(-1)) on the bridge with its title, and the menu over it when there are saved games
  bool title_start = false;
  if (save_path.empty() && !g.started) {
    std::error_code ec;
    if (!fs::exists(save_dir / "savegame.0", ec)) {
      // 0x1319a: on the first run there is no savegame.0 yet; the new-game state is written first
      // (SaveGame(-1)), at the game clock of that moment (it counts from the start, 291 a second)
      std::string why;
      const auto bytes = afu::away::build_new_game(folders, std::int32_t(SDL_GetTicks() * 291 / 1000), g.difficulty, &why);
      bool written = false;
      if (!bytes.empty()) {
        fs::create_directories(save_dir, ec);
        std::ofstream out(save_dir / "savegame.0", std::ios::binary);
        written = out && out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
      }
      if (written) {
        log_line("new game: wrote save\\savegame\\savegame.0 (" + std::to_string(bytes.size()) + " bytes)");
      } else {
        log_line("new game: could not write savegame.0: " + (why.empty() ? "nothing can be written in " + afu::platform::path_text(save_dir) : why));
      }
    }
    if (fs::exists(save_dir / "savegame.0", ec)) {
      save_path = save_dir / "savegame.0";
      title_start = true;
    }
  }
  std::optional<SaveGame> save;
  std::optional<SaveExtras> extras;
  std::vector<CrewSpot> crew = {{kRiker, 203, 265}, {kData, 553, 109}, {kTroi, 569, 109}, {kLaForge, 583, 107}};
  if (!save_path.empty()) {
    std::vector<std::uint8_t> bytes;
    {
      std::ifstream in(save_path, std::ios::binary);
      bytes.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    if (temp_save) {  // (read once)
      std::error_code ec;
      fs::remove(save_path, ec);
    }
    save = parse_savegame(bytes);
    log_line("save " + afu::platform::path_text(save_path.filename()) + ": " + std::to_string(bytes.size()) + " bytes" +
             (bytes.empty() ? ", cannot be read" : save ? "" : ", not a saved game or damaged"));
    if (save && !temp_save && !title_start && g.graphics.enhanced &&
        (g.graphics.remember_crew || g.graphics.remember_items || g.graphics.wide_canvas))
      extras = read_extras(save_path, bytes);
    if (save && SDL_getenv("AFU_SAVEINFO")) {
      std::fprintf(stderr, "save sector %d screen %d mission %d lists 7c %zu 78 %zu a4 %zu:", save->sector, save->screen, save->world34, save->objects[0].size(), save->objects[1].size(), save->objects[2].size());
      for (const auto& rec : save->objects[1]) { std::int32_t id; std::memcpy(&id, &rec[0], 4); std::fprintf(stderr, " %x", unsigned(id)); }
      std::fprintf(stderr, "\n");
    }
    if (save && save->sector >= 0 && save->sector < 0x10) {
      world = save->sector;
      screen = save->screen;
      crew.clear();
      for (const auto& rec : save->objects[0]) {
        std::int32_t id, x, y;
        std::memcpy(&id, &rec[0], 4);
        std::memcpy(&x, &rec[0x1c], 4);
        std::memcpy(&y, &rec[0x20], 4);
        crew.push_back({id, x, y});
      }
    } else if (save && save->sector == 0x5f) {  // on the ship (world +0x24 = 0x5f): the bridge
      world = 0x5f;
      screen = -1;
      crew.clear();
    } else {
      if (save) log_line("the save is from a part of the game that cannot be started from (sector " + std::to_string(save->sector) + ")");
      save.reset();  // not an away mission save
    }
  }
  const bool ship = world == 0x5f;
  // a screen whose start record says no team (0xa1c49's flag, strt +4: a console close-up): nobody placed
  std::vector<CrewSpot> placed_crew = crew;
  if (g.beam_down) placed_crew.clear();  // (the mission start places the team: ScriptHost::start_mission)
  if (!ship)
    if (auto list = afu::load_screen_list(world, [&](const std::string& n) { return find_game_file(folders, n); }))
      for (const auto& e : list->screens)
        if (e.id == screen && e.f28 != 0) placed_crew.clear();
  auto loaded = ship ? load_ship_room(folders, "bridge.rm") : load_room(folders, world, screen, placed_crew, {}, false);
  if (!g.sdl) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
      cannot_start(std::string("no video: ") + SDL_GetError());
      return 1;
    }
    g.sdl = true;
    // voices: the game's .vac files, 22050 Hz mono 16-bit
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
      const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, 22050};
      g.voice = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
      if (g.voice) SDL_ResumeAudioStreamDevice(g.voice);
    }
    if (!g.voice) log_line(std::string("sound: none, no sound device could be opened: ") + SDL_GetError());
    g.sound_device = g.voice ? SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr) : 0;
    if (g.voice && !g.sound_device) log_line(std::string("sound: voices only, the device for effects and music could not be opened: ") + SDL_GetError());
    if (g.sound_device) {
      SDL_AudioSpec spec{};
      int frames = 0;
      SDL_GetAudioDeviceFormat(g.sound_device, &spec, &frames);
      const char* driver = SDL_GetCurrentAudioDriver();
      const char* name = SDL_GetAudioDeviceName(g.sound_device);
      log_line(std::string("sound: ") + (driver ? driver : "?") + ", " + (name ? name : "?") + ", " + std::to_string(spec.freq) + " Hz, " +
               std::to_string(spec.channels) + " channels, " + std::to_string(frames) + " samples at a time");
    }
  }
  // whether one of the opening films is to play, as a new scene where there is one
  auto opening_film = [&](const char* film) {
    return startup_on && !g.started && !SDL_getenv("AFU_NOSTARTUP") && g.movies_on && find_game_file(folders, film);
  };
  SDL_AudioStream* voice = g.voice;
  if (voice) SDL_ClearAudioStream(voice);
  bool voice_playing = false;
  bool line_voiced = false;  // the line now up has a voice that is heard (also once it has been spoken)
  SDL_AudioDeviceID sound_device = g.sound_device;
  std::unique_ptr<SdlSounds> sounds = sound_device ? std::make_unique<SdlSounds>(sound_device, folders) : nullptr;
  if (sounds) sounds->smooth_loops = g.graphics.enhanced && g.graphics.smooth_loops;
  auto apply_volumes = [&] {
    if (sounds) {
      sounds->effects_gain = float(g.effects_volume) / 32767.0f;
      sounds->set_music_gain(float(g.music_volume) / 32767.0f);
    }
    if (voice) SDL_SetAudioStreamGain(voice, float(g.effects_volume) / 32767.0f);
  };
  apply_volumes();
  if (!loaded) {
    // the original stops with its fatal-error routine when a world's files cannot be opened (ScreenLoadWorld,
    // e.g. a beam-down to a mission with no world: missions 1 and 9): said, logged, and the program ends
    std::string why = g.game ? "Could not read the game's files from " + g.game->description() +
                                   ". Choose your game copy again in the launcher when OpenAFU starts."
                             : "Could not find the game files (data= lines in openafu.ini).";
    if (g.sessions > 0)
      why = "Could not load " + std::string(ship ? "the ship" : "world " + std::to_string(world) + " screen " + std::to_string(screen)) +
            ": its files are missing from the game's data.";
    log_line("FATAL " + why);
    log_line("game files asked for and not found: " + missing_game_files());
    using afu::language::ui;
    const std::string shown =
        g.sessions > 0 && ship ? ui("Could not load the ship: its files are missing from the game's data.")
        : g.sessions > 0       ? ui("Could not load world {world} screen {screen}: its files are missing from the game's data.",
                                    {{"{world}", std::to_string(world)}, {"{screen}", std::to_string(screen)}})
        : g.game               ? ui("Could not read the game's files from {path}. Choose your game copy again in the launcher when OpenAFU starts.",
                                    {{"{path}", afu::language::ui_source(g.game->description())}})
                               : ui("Could not find the game files (data= lines in openafu.ini).");
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU", shown.c_str(), nullptr);
    return 1;
  }
  LoadedRoom& r = *loaded;
  r.room.sounds = sounds.get();
  bool music_pending = !save && !ship;
  std::vector<std::uint32_t> oneshots;  // a mission start (not a loaded save) begins with the world's music
  ScriptHost host(r, world, screen);
  // 0x1319a: srand(time). A load or a beam-up starts a new session here, so each gets a seed of its own; with
  // the same one every time, the first warp after a load always showed the same sequence. Tests (AFU_SAVE) keep
  // the fixed seed, or take AFU_SEED=n.
  if (const char* seed = SDL_getenv("AFU_SEED")) host.seed(std::uint32_t(std::strtoul(seed, nullptr, 0)));
  else if (!SDL_getenv("AFU_SAVE")) {
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    const auto seed = std::uint32_t(std::uint64_t(now) / 1000000u) ^ std::uint32_t(g.sessions) * 0x9e3779b9u;
    host.seed(seed);
    r.room.rand_state = ~seed;
  }
  host.difficulty = &g.difficulty;
  host.ship_side = world == 0x5f;
  host.on_report = [](const std::string& t) {  // sweep: loud failures, written at once
    log_line(t);
    if (SDL_getenv("AFU_TRACE")) std::fprintf(stderr, "%s\n", t.c_str());
  };
  // sweep: a wait called outside the script thread is skipped and reported with where it came from
  host.runner.on_wrong_thread = [&host](const char* what) {
    host.report("wait outside runner", std::string(what) + "; " + afu::platform::backtrace_here(3));
  };
  // sweep: FREEZE when the main loop or a running script stops moving (AFU_FREEZE_EXIT: then end the
  // program, so an unattended run does not sit until its time limit)
  auto watchdog = std::make_unique<afu::platform::Watchdog>(
      [](const std::string& what) {
        log_line(what);
        std::fprintf(stderr, "%s\n", what.c_str());
        if (SDL_getenv("AFU_FREEZE_EXIT")) std::_Exit(70);
      },
      afu::platform::current_thread_handle(), host.runner.native_thread());
  watchdog->hold(true);  // (until the main loop runs)
  std::string palette_cause;  // what last set colours, for the log (a colour change is logged with it)
  r.room.on_palette = [&r, &palette_cause](std::uint32_t data) {  // RGBP in a sprite (0x14874(data, 0x100, 0, 0)): all 256, 6-bit
    palette_cause = "colours from " + r.bank->name_of(data);
    for (std::uint32_t i = 0; i < 256; ++i)
      r.palette[i] = {std::uint8_t(r.bank->data8(data + 3 * i) << 2), std::uint8_t(r.bank->data8(data + 3 * i + 1) << 2),
                      std::uint8_t(r.bank->data8(data + 3 * i + 2) << 2)};
  };
  if (save) host.load_save(*save);
  const bool beam_in = g.beam_down && save && !ship;
  if (beam_in) host.start_mission();
  else if (!ship) host.enter_screen(bool(save));
  g.beam_down = false;
  const int start_room = ship ? g.ship_room : -1;
  g.ship_room = -1;
  const int away_sector = world;  // 0x1319a keeps it for 0x12e8c
  // ---- the bridge (bridge/bridge.cpp 0x61d75)
  afu::bridge::BridgeScreen bridge;
  if (ship) {
    const afu::bridge::ShipState state = save ? afu::bridge::parse_ship_state(save->blocks[1]) : afu::bridge::ShipState{};
    afu::bridge::open_bridge(bridge, r, state, save ? afu::bridge::parse_sensor_records(save->blocks[5]) : std::vector<afu::bridge::SensorRecord>{});
    for (int k = 0; k < 5; ++k)  // 0x61c20: each crew member's object gets their bridge sprite
      if (const int a = bridge.crew_actor[k]; a >= 0) host.bind_sprite(r.room.actors[std::size_t(a)].object, a);
    // (the first time, the bed waits for the start: the logo and the films come before the bridge)
    if (sounds && g.started) sounds->set_bed("bridgamb.rac", 0x3fff, true);
  }
  int title_actor = (ship && title_start) ? afu::bridge::add_title(r) : -1;
  auto drop_title = [&] { afu::bridge::remove_title(r, title_actor); };
  std::optional<SpeechArt> art = load_speech_art(r);
  std::int32_t line_shown_at = -1;          // clock when the current line appeared
  bool view_speaking = false;               // the one on the viewscreen is saying the line (set 2 on their sprite)
  bool own_speaking = false;                // a speaker's own sprite on the screen is saying the line (0x1e3d0)
  std::int32_t own_speaker = -1, own_done_set = -1;  // who, and the set 0x1e0f6 gives their sprite after it
  bool line_spoken = false;                 // its voice (or time) is over
  int status_mouse_x = -1, status_mouse_y = -1;  // where the pointer was when the status was worked out
  std::int32_t status_object = -1;          // the object the status was made for (0x1597d0)
  bool status_fresh = false;                // the screen changed: make the status again (0x3b13f -> 0x37b64)
  int status_slot = -1;                     // the item slot the pointer is in
  const bool& text_on = g.text_on;          // the pause menu's TEXT ON/OFF (0x102abc, on at the start)
  std::optional<Actor> head;                // the speaker's head in the speech box
  bool head_plays = false;                  // it runs its picture sets (all but the viewscreen speaker's)
  std::vector<std::string> line_text;
  std::vector<std::array<int, 4>> menu_boxes;
  std::optional<Panel> panel = ship ? std::nullopt : load_panel(r);
  // cursor.dat (0x3d483): 12 pictures of 37x23, each u16 width, u16 height, pixels (0x0d blank)
  auto read_pointers = [&](const char* name, std::size_t count) {  // cursor.dat / waitcurs.dat: w, h, pixels
    std::vector<afu::sprite::Picture> out;
    if (auto f = find_game_file(folders, name))
      for (std::size_t at = 0; at + 4 <= f->size() && out.size() < count;) {
        afu::sprite::Picture p;
        p.width = (*f)[at] | (*f)[at + 1] << 8;
        p.height = (*f)[at + 2] | (*f)[at + 3] << 8;
        const std::size_t n = std::size_t(p.width) * std::size_t(p.height);
        if (at + 4 + n > f->size()) break;
        p.pixels.assign(f->begin() + std::ptrdiff_t(at + 4), f->begin() + std::ptrdiff_t(at + 4 + n));
        out.push_back(std::move(p));
        at += 4 + n;
      }
    return out;
  };
  const std::vector<afu::sprite::Picture> wait_pointers = read_pointers("waitcurs.dat", 15);  // 0x3db6a: hot (16,16)
  std::vector<afu::sprite::Picture> cursors;
  if (auto f = find_game_file(folders, "cursor.dat"))
    for (std::size_t at = 0; at + 4 <= f->size() && cursors.size() < 12;) {
      afu::sprite::Picture p;
      p.width = (*f)[at] | (*f)[at + 1] << 8;
      p.height = (*f)[at + 2] | (*f)[at + 3] << 8;
      const std::size_t n = std::size_t(p.width) * std::size_t(p.height);
      if (at + 4 + n > f->size()) break;
      p.pixels.assign(f->begin() + std::ptrdiff_t(at + 4), f->begin() + std::ptrdiff_t(at + 4 + n));
      cursors.push_back(std::move(p));
      at += 4 + n;
    }
  // the current person (0x20fda4) lives in the host: set only by 0x3bcf1 (entering), 0xae294 (loading) and
  // 0x36f51 (the next one); a script writing world +8 does not change it.
  // 0x3bcf1 -> 0xab0f9: entering the screen, the current person is the first of Picard, Riker, Data,
  // La Forge, Worf, Crusher, Troi, 7, 8 (table 0x168448) in the team (list 0x7c), else its first one
  // (none: 0, Picard - a save made while the whole team is beamed away)
  std::int32_t first_current = kPicard;
  if (!ship && !crew.empty()) {
    first_current = crew.front().who;
    static const int kOrder[9] = {0, 1, 2, 6, 5, 4, 3, 7, 8};
    bool found = false;
    for (int who : kOrder) {
      for (const CrewSpot& c : crew) if (c.who == who) { first_current = who; found = true; break; }
      if (found) break;
    }
  }  // (on the bridge the captain speaks: 0x601a9, world +8 = 0)
  host.tracing = true;  // (written to openafu.log as it happens; AFU_TRACE also prints it at the end)
  if (!ship) host.trace_crew();
  std::size_t trace_logged = 0;
  host.set_current_person(first_current);
  std::int32_t shown_person = first_current;  // the person the portrait and the title were made for
  if (save) host.set_phaser_slot(save->phaser_slot);
  std::vector<std::int32_t> item_ids;  // the objects shown in the panel's slots
  std::int32_t held = -1;              // the item picked up from the panel (used on the next click)
  std::int32_t using_item = -1;        // the item being used while its script runs
  std::string status;                  // the status line (bottom left)
  // where the speech box was last left (the original lets the player drag it; loader id 1)
  // (defaults: the game's data, 0x102f14 / 0x102f18)
  int speech_left = save && save->speech_x != -1 ? save->speech_x : 100;
  int speech_top = save && save->speech_y != -1 ? save->speech_y : 300;
  int choice_left = save && save->choice_x != -1 ? save->choice_x : 400;
  int choice_top = save && save->choice_y != -1 ? save->choice_y : 300;
  std::optional<int> wide_speech, wide_choice;
  afu::sprite::Layout layout;
  auto keep_positions = [&] {  // written into the save's loader block
    host.speech_pos[0] = std::int16_t(speech_left);
    host.speech_pos[1] = std::int16_t(speech_top);
    host.choice_pos[0] = std::int16_t(choice_left);
    host.choice_pos[1] = std::int16_t(choice_top);
  };
  keep_positions();
  // Dragging a box by its frame (lib/newwins.cpp: 0x1d5cb puts a window on each side of the frame;
  // a press there (0x1d481) follows the pointer with an inverted outline (0x1d15b, 0x34050) kept on
  // the screen, and the release (0x1d339) moves the box). The speech box and the choice list keep
  // where they were left (0x1ebda, 0x1fd66) for the next ones and the save.
  enum class Win { Speech, ViewSpeech, Choice, Replay, Request, Ask, Menu, Holo };
  struct Frame { Win kind; std::array<int, 4> r; int left, right, top, bottom; };
  std::vector<Frame> frames;  // the boxes drawn this frame, back to front
  struct Drag { Win kind; std::array<int, 4> r; int sx, sy; };
  std::optional<Drag> drag;
  std::optional<ChoiceBox> cbox;  // the conversation's choice list while it waits (0x1f472)
  bool view_moved = false, choice_moved = false;
  int view_speech_x = 320, view_speech_y = 440;  // 0x63278 puts the box at (320,440) for the viewscreen
  int req_dx = 0, req_dy = 0, ask_dx = 0, ask_dy = 0;
  auto drag_delta = [&](const Drag& d, int x, int y) {  // 0x1d15b: the box stays on the screen
    int dx = x - d.sx, dy = y - d.sy;
    const bool head = d.kind == Win::Speech || d.kind == Win::ViewSpeech || d.kind == Win::Request || d.kind == Win::Ask;
    const bool arrows = (d.kind == Win::Choice && cbox && cbox->overhang()) || d.kind == Win::Replay || d.kind == Win::Holo;
    const bool expanded = d.kind == Win::Choice && cbox && cbox->expanded;
    const int lo = layout.left() + (layout.pad && head ? 23 : 0) - d.r[0];
    const int hi = layout.right() - ((layout.pad || expanded) && arrows ? 30 : 0) - d.r[2] - 1;
    dx = std::clamp(dx, lo, std::max(lo, hi));
    if (d.r[3] + dy < 480) { if (d.r[1] + dy < 0) dy = -d.r[1]; }
    else dy = 480 - d.r[3] - 1;
    return std::pair{dx, dy};
  };
  std::optional<afu::away::ChoiceBox> replay_box;  // the bridge's replay of a conversation (0x60d19)
  // the holodeck (bridge/holodeck.cpp 0x64d14): the films seen so far, to play again
  struct Holodeck {
    int phase = 0;              // 0 off, 1 the door opening (holodoor.mac), 2 the list, 3 the door closing
    std::uint32_t door = 0;     // the door sound
    std::vector<std::uint8_t> frozen;          // from the transporter room: its last picture stays
    afu::FullPalette frozen_palette{};         // while the door sound plays (0x1319a goes straight on to 0x64d14)
    int waited_phase = -1;      // the step being waited on, and since when (a sound that never ends must
    std::int32_t waited_since = 0;  // not leave the screen stuck: at most 6 s per step)
    afu::bridge::ShipRoom room;
    std::optional<afu::away::ChoiceBox> box;
    std::vector<std::int32_t> ids;  // the films' movie.map ids, as listed
    bool pressed = false;       // the BRIDGE button held
    std::int32_t film = -1;     // chosen (phases 4 acknowledged, 5 the holodeck coming on)
  } holo;
  // astrogation (astro/astro.cpp 0x4828f)
  afu::astro::Astro astro;
  bool chart_shown = false;                // this frame's picture has a chart the card may draw
  bool planet_shown = false;               // ... or a planet
  std::vector<std::uint32_t> chart_over;   // (its window's pixels drawn after it)
  afu::away::Room astro_stage;  // engine.spr (the COURSE tab's engine)
  int astro_engine_set = -1;
  bool astro_held = false;      // the button stays down (the speed buttons repeat)
  bool travel_seen = false;     // 0x2108dc: the ship was seen under way
  std::int32_t ly_switch_at = 0; // 0x210904
  int last_sector = -1, last_region = -1;  // 0x2108fc, 0x210968
  afu::bridge::ShipRoom astro_room;
  std::optional<afu::astro::Universe> universe;
  std::vector<afu::IndexedBitmap> astro_pics;
  std::optional<afu::Font> font0, font4;
  // engineering (engineer/mech.cpp 0x6abeb)
  afu::engineering::Screen eng;
  std::vector<std::uint8_t> tp_last_frame;
  afu::FullPalette tp_last_palette{};
  std::uint8_t eng_white = 0xff;  // the pointer's colours in eng00a.pic's palette
  // the transporter room (bridge/transprm.cpp 0x696db)
  afu::bridge::Transporter tp;
  afu::bridge::ShipRoom tp_room;
  bool tp_drag_drawn = false;
  int tp_mouse_x = -1, tp_mouse_y = -1;
  bool tp_button = false;
  int tp_beam = 0;  // 1 the beam-out running, 2 done: on to the away mission
  // the library computer (astro/computer.cpp 0x55723)
  afu::bridge::Computer comp;
  afu::bridge::ShipRoom comp_room;
  afu::bridge::ShipRoom end_room;  // the end of the game (endgame.rm)
  bool ending = false;             // its Admiral's log, then the menu without RESUME or SAVE
  std::int32_t comp_second_voice = -1;  // when the second greeting starts (0x5785a: 0x3c ticks after the first)
  std::vector<std::string> cbox_for;
  int item_offset = -1;                // first carried item shown (the arrows scroll); -1: the last six
  std::vector<std::int32_t> display_order;
  using View = afu::sprite::AwayView;
  using Control = SideControls::Kind;
  View av;
  afu::sprite::ShipView sv;
  afu::bridge::ShipConsole console;
  using Stations = afu::bridge::Stations;
  Stations station;
  SideControls sides;
  afu::away::AutoHide auto_hide;
  auto hide_clock = test_ticks();
  auto side_enabled = [&] { return panel && art && g.display.enhanced() && g.graphics.wide_canvas && g.graphics.side_controls; };
  auto carried_items = [&] {
    std::vector<std::int32_t> all;
    for (auto* o : host.list_objects(0x80)) {
      const auto id = r32o(o->m, 0);
      if (id != 0x7002) all.push_back(id);  // communicator has its own button
    }
    if (side_enabled() || (g.display.enhanced() && g.graphics.remember_items)) {
      sync_inventory(display_order, all);
      all = display_order;
      std::erase(all, -1);  // the six-slot panel still takes a dense list
    }
    return all;
  };
  auto fill_panel = [&] {  // portrait and carried items (again after a screen change: new sprite bank)
    if (!panel) return;
    panel->items.clear();
    sides.invalidate();
    item_ids.clear();
    set_portrait(*panel, r, host.current_person());
    shown_person = host.current_person();
    if (save || !host.list_objects(0x80).empty()) {
      const auto all = carried_items();
      if (item_offset < 0 && !all.empty()) item_offset = int(all.size()) - 6;  // 0x3986f: the last items show
      item_offset = std::clamp(item_offset, 0, std::max(0, int(all.size()) - 6));
      for (std::size_t k = std::size_t(item_offset); k < all.size() && item_ids.size() < 6; ++k) {
        add_item(*panel, r, icon_file(r, all[k]));
        item_ids.push_back(all[k]);
      }
      panel->can_scroll = all.size() > 6;
      panel->left_lit = item_offset > 0;
      panel->right_lit = item_offset + 6 < int(all.size());
      panel->has_phaser = std::find(all.begin(), all.end(), 0x7003) != all.end();
    } else {
      add_item(*panel, r, "TRICRDR.SPR");
      add_item(*panel, r, "PHASER2.SPR");
      add_item(*panel, r, "MEDKIT.SPR");
    }
  };
  if (const char* g = (::g.sessions == 0) ? SDL_getenv("AFU_GOTO") : nullptr) {  // tests: change to that screen at the start ("screen" or "world,screen")
    int w = -1, sc = -1, ent = 0;
    const int got = std::sscanf(g, "%d,%d,%d", &w, &sc, &ent);
    if (got >= 2) host.set_world_i32(0x24, w);
    else sc = std::atoi(g);
    if (got == 3) host.set_world_i32(0x28, ent);  // ("world,screen,entrance")
    // on the script thread, as a screen result runs it: the new screen's set-up may wait (a react)
    host.runner.post([&host, sc] { host.change_screen(sc, 0); });
  }
  auto title = [&] {
    return std::string("OpenAFU ") + AFU_VERSION;
  };

  const bool from_launcher = g.window != nullptr;
  make_window(title());
  if (!g.display.started()) {
    g.game_window.start(g.window, false, from_launcher ? &g.launcher_window : nullptr);
    g.display.start(g.graphics.enhanced);
    g.display.set_settings(g.graphics);
    log_plain("drawing: " + g.display.description());
    {
      std::string t;
      for (const auto& l : g.graphics.lines()) t += (t.empty() ? "" : ", ") + l;
      log_plain("drawing settings: " + t);
    }
    if (g.display.enhanced()) {  // external ship models (the Enhancements folder beside the program)
      g.display.configure_models(to_utf8(afu::platform::program_folder() / "Enhancements"), [](const std::string& t) {
        log_plain(t);
      });
      log_plain(g.display.models_summary());
      for (const char* f : {"teaser.fvf", "title.fvf"})
        if (opening_film(f)) g.display.expect_film(f);  // read from now on: it needs a few seconds
      // the ship models and the sky onto the card now, before the game begins (a loading picture meanwhile)
      g.display.prepare_models("PREPARING ENHANCEMENTS");
    }
    if (SDL_getenv("AFU_GLCHECK"))  // tests: each enhanced picture compared with the classic one
      g.display.set_check([](const std::string& t) {
        log_line(t);
        std::fprintf(stderr, "%s\n", t.c_str());
      });
  }
  auto crew_down = [&](std::int32_t id) {  // health (phaser data +7) at or below the stun level (+9)
    afu::script::Object* o = host.object_find(id);
    return o && o->phaser && std::int8_t((*o->phaser)[7]) <= std::int8_t((*o->phaser)[9]);
  };
  host.tng_transporter = g.display.enhanced() && g.graphics.tng_transporter;
  host.tv_beam_sounds = g.display.enhanced() && g.graphics.transporter_sounds;
  if (!ship && save && extras && g.display.enhanced()) {
    if (g.graphics.remember_items) display_order = extras->inventory;
    const auto who = extras->person;
    if (g.graphics.remember_crew && who >= 0 &&
        std::any_of(crew.begin(), crew.end(), [&](const CrewSpot& c) { return c.who == who; })) {
      auto* member = host.object_find_loaded(who);
      if (member && (member->m[4] & 0x20) && !crew_down(who)) host.set_current_person(who);
    }
    log_line("Enhanced save loaded. Active crew member " + std::to_string(host.current_person()) +
             ", saved inventory entries " + std::to_string(display_order.size()));
  }
  fill_panel();
  SDL_Window* window = g.window;
  SDL_SetWindowTitle(window, title().c_str());
  if (extras && g.display.enhanced() && g.graphics.wide_canvas) {
    wide_speech = extras->speech_x;
    wide_choice = extras->choice_x;
  }
  afu::sprite::Layers layers;
  afu::sprite::Canvas battle_canvas;
  std::vector<std::uint8_t> chart_base;
  afu::sprite::Canvas canvas;
  std::vector<std::uint32_t> rgb(640 * 480);
  const Uint64 start = test_ticks();
  long ticks_done = 0;
  bool running = true;
  // ---- films (lib/movie.cpp 0x1a1c6): the sound bed stops, the film plays, the bed starts again; the
  // game clock goes on meanwhile (the timer interrupt keeps counting while the film plays)
  std::vector<afu::MovieEntry> movies;
  if (auto f = find_game_file(folders, "movie.map"))
    if (auto m = afu::parse_movie_map(*f, false)) movies = std::move(*m);
  host.restore_warp_film(movies);
  // arriving with the viewer on (0x625c7): 0x5f5b1 puts the bridge back and the pass count goes to -1,
  // so the triggers run in that same pass (twice) before the screen is flushed: a film they start
  // comes before the bridge is ever shown. The last picture stays until the film, a line or menu
  // shows, or the triggers have run without either.
  std::vector<std::uint8_t> arrival_frozen;
  std::vector<std::uint8_t> viewer_opening;  // where the main viewer's frame is open (bridge::viewer_opening)
  std::array<int, 4> viewer_box{};
  // around a picture the viewer keeps (a ship, a station): its sky, from the picture and colours it was found in
  std::vector<std::uint8_t> viewer_sky, viewer_sky_picture;
  afu::FullPalette viewer_sky_colours{};
  unsigned viewer_sky_version = 0;
  afu::enhance::StarTravel star_travel;      // the ship's flight through the viewer's stars
  std::uint64_t star_travel_at = 0;
  bool chase_read = false;                   // the models of the chase's films are being read
  afu::FullPalette arrival_palette{};
  std::uint64_t arrival_since = 0;
  auto film_by_name = [&](const std::string& name) {
    arrival_frozen.clear();
    for (std::size_t k = 0; k < movies.size(); ++k)  // 0x19f1d: the film counts as seen (the holodeck lists it)
      if (k < host.movie_seen.size() && SDL_strcasecmp(movies[k].file.c_str(), name.c_str()) == 0) host.movie_seen[k] = 1;
    auto f = find_game_file(folders, name);
    if (!f) log_line("film " + name + ": not found in the game's files");
    if (!f || !g.movies_on) return;
    log_line("film " + name + " begins");  // (so that a crash in it can be told from the log)
    if (sounds) sounds->stop_bed();
    if (voice) SDL_ClearAudioStream(voice);
    afu::FilmOptions opt;
    opt.volume = float(g.effects_volume) / 32767.0f;
    const char* shots = SDL_getenv("AFU_FILMSHOTS");  // tests: every 15th picture as prefix_<n>.bmp
    int shown = 0;
    if (shots) opt.each_frame = [&] {
      if (shown++ % 15) return;
      if (SDL_Surface* s = g.display.read_pixels()) {
        SDL_SaveBMP(s, (std::string(shots) + "_" + std::to_string(shown - 1) + ".bmp").c_str());
        SDL_DestroySurface(s);
      }
    };
    int skip_at = -1;
    if (const char* sk = SDL_getenv("AFU_FILMSKIP")) skip_at = std::atoi(sk);  // tests: Esc after n ms
    const Uint64 film_start = SDL_GetTicks();
    if (skip_at >= 0) opt.skip_now = [&] { return SDL_GetTicks() - film_start >= Uint64(skip_at); };
    // the language pack's subtitles (the pause menu's TEXT turns them off, as it does the captions)
    afu::FilmSubtitles subtitles(text_on ? afu::language::pack.subtitles(name) : std::vector<afu::Subtitle>{}, folders, r.palette, g.display.enhanced());
    if (subtitles) {
      opt.overlay_changed = [&](std::uint64_t ms) { return subtitles.at(ms); };
      opt.overlay = [&](std::vector<std::uint8_t>& rgba, int& w, int& h) { return subtitles.picture(rgba, w, h); };
      opt.draw_over = [&](const std::uint32_t*& p, int& w, int& h) { subtitles.draw(p, w, h); };
    }
    const std::size_t film_size = f->size();
    watchdog->hold(true);
    // made anew as a real-time scene, if there is one
    afu::FilmResult res = g.display.play_cinematic(name, *f, sound_device, opt);
    if (!res.played)
      res = afu::play_film(window, [&](const std::uint32_t* p, int w, int h) {
        if (subtitles) subtitles.draw(p, w, h);
        g.display.present(p, w, h);
      }, sound_device, std::move(*f), opt);
    watchdog->hold(false);
    if (!res.played) log_line("film " + name + ": cannot be played (" + std::to_string(film_size) + " bytes)");
    const long ticks = long(double(res.ms) * 72.8 / 1000.0);
    r.room.clock += std::int32_t(ticks * 4);
    ticks_done += ticks;
    if (res.quit) running = false;
    if (sounds) sounds->restart_bed();
    host.trace.push_back("film " + name + (res.skipped ? " (skipped)" : "") + " " + std::to_string(res.ms) + " ms");
    if (SDL_getenv("AFU_TRACE")) std::fprintf(stderr, "trace %s\n", host.trace.back().c_str());
  };
  host.movies_on = g.movies_on;
  // 0x19ec1: the movie.map entry with that id. Scripts run on their own thread, and a window's events and
  // drawing belong to the thread that made it (on Windows a film played from the script thread sees no
  // keys: Esc could not skip it), so the script asks and waits while the screen side plays it.
  const std::thread::id screen_thread = std::this_thread::get_id();
  std::int32_t film_asked = -1;
  host.on_film = [&](std::int32_t id) {
    if (std::this_thread::get_id() != screen_thread) {
      film_asked = id;
      while (film_asked >= 0) host.runner.wait_frame();
      return;
    }
    for (const auto& m : movies)
      if (m.id == id) { film_by_name(m.file); return; }
    log_line("film number " + std::to_string(id) + ": not in movie.map (" + std::to_string(movies.size()) + " films)");
  };
  // ---- the start of the game (main/sttng.cpp 0x13bd4 -> 0x13c99, 0x13c2e): legaleze.spr (the logo and
  // the legal text, its own palette and music), then the films teaser.fvf and title.fvf. Esc skips each.
  // The original then goes to the bridge (main/shiploop.cpp 0x1319a), which is not native yet: the away
  // screen follows instead.
  auto run_startup = [&] {
    // the new opening films go onto the card while the legal text stands still, or when the text is skipped,
    // so that no black pause comes before them. True: this one is ready (or there is none)
    bool teaser_ready = !opening_film("teaser.fvf"), title_ready = !opening_film("title.fvf");
    auto prepare_opening = [&](const char* film, bool& ready) {
      if (ready) return true;
      ready = g.display.prepare_film(film);
      if (ready && !title_ready) g.display.expect_film("title.fvf");  // (one is read at a time)
      return ready;
    };
    const int file = r.bank->load("legaleze.spr");
    if (file >= 0) {
      Room show;
      show.clock = r.room.clock;
      show.sounds = sounds.get();
      std::array<afu::Rgb, 256> pal{};
      show.on_palette = [&](std::uint32_t data) {  // 6-bit levels, kept as the palette loader does (x4)
        for (std::uint32_t i = 0; i < 256; ++i)
          pal[i] = {std::uint8_t(r.bank->data8(data + 3 * i) << 2), std::uint8_t(r.bank->data8(data + 3 * i + 1) << 2),
                    std::uint8_t(r.bank->data8(data + 3 * i + 2) << 2)};
      };
      show.actors.push_back(make_actor(*r.bank, file, show.clock));
      start_animation(*r.bank, show.actors[0], 0);
      update(show, *r.bank);
      // picture set 1 starts once the start of the file is read in (10 x 0x21880(200)) and then follows
      // the file as it streams in (0x13c99's loop); from the CD this takes seconds
      bool set1 = false;
      afu::sprite::Canvas screen, background, shown_now;
      std::vector<std::uint32_t> out(640 * 480);
      Uint64 t0 = SDL_GetTicks();
      long done = 0;
      const int skip_ms = SDL_getenv("AFU_LEGALSKIP") ? std::atoi(SDL_getenv("AFU_LEGALSKIP")) : -1;  // tests
      const char* shots = SDL_getenv("AFU_LEGALSHOTS");  // tests: "prefix:ms,ms,..." pictures of the logo
      std::vector<int> shot_at;
      std::string shot_prefix;
      if (shots) {
        std::string v = shots;
        shot_prefix = v.substr(0, v.find(':'));
        for (std::size_t p = v.find(':') + 1; p && p < v.size();) {
          shot_at.push_back(std::atoi(v.c_str() + p));
          const auto q = v.find(',', p);
          if (q == std::string::npos) break;
          p = q + 1;
        }
      }
      bool go = true, keeping = false, hurry_set1 = false;
      // the logo and the legal text drawn anew, unless a language pack has its own picture
      const bool new_card = afu::language::pack.resource("legaleze.spr").empty();
      while (go && running && !(set1 && (show.actors[0].s[afu::sprite::spr::kFlags] & afu::sprite::spr::kStopped))) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
          if (e.type == SDL_EVENT_QUIT) running = false;
          if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) go = false;  // 0x13c99: GetKeyAscii() == 0x1b
          // the wait for the file to load (native has nothing to load): a click or another key ends it
          if (!set1 && (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                        (e.type == SDL_EVENT_KEY_DOWN && e.key.key != SDLK_ESCAPE && e.key.key != SDLK_F11)))
            hurry_set1 = true;
          if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11)
            afu::platform::toggle_borderless(window, e.key.repeat);
        }
        const Uint64 ms = SDL_GetTicks() - t0;
        if (skip_ms >= 0 && ms >= Uint64(skip_ms)) go = false;
        const long due = long(double(ms) * 72.8 / 1000.0);
        for (; done < due; ++done) {
          show.clock += 4;
          // set 0 shows the logo, then (4.3 s later) the logo with the legal text, and stops; set 1 starts
          // once the start of the file is read: in the original that is about 8 s after the logo
          if (!set1 && (hurry_set1 || done * 1000 / 73 >= 7900)) {
            set1 = true;
            start_animation(*r.bank, show.actors[0], 1);
          }
          update(show, *r.bank);
          // BSON (window flag 0x15 bit 1): the window keeps what is under it, so the next pictures come and
          // go over the screen as it was (the stars under the moving streak); otherwise each picture is drawn
          // onto the screen and stays (the logo, the growing letters)
          const bool keeps = show.actors[0].s[afu::sprite::spr::kWinFlags2] & 1;
          if (keeps && !keeping) background = screen;
          if (!keeps && keeping) screen = background;
          keeping = keeps;
          if (!keeping) afu::sprite::draw_sprite(screen, show.actors[0].s, *r.bank);
        }
        if (SDL_getenv("AFU_LEGALTRACE")) {
          auto g16 = [&](std::size_t at) { std::int16_t v; std::memcpy(&v, &show.actors[0].s[at], 2); return int(v); };
          std::int32_t sc; std::memcpy(&sc, &show.actors[0].s[afu::sprite::spr::kScale], 4);
          std::uint32_t sh; std::memcpy(&sh, &show.actors[0].s[afu::sprite::spr::kSound], 4);
          std::fprintf(stderr, "legal %d: x %d y %d frame %dx%d shown %dx%d hot %d,%d flags %02x scale %d sound %u playing %d\n", int(ms), g16(0x50), g16(0x52), g16(0x4c), g16(0x4e), g16(0x54), g16(0x56), g16(0x70), g16(0x72), show.actors[0].s[0x38], int(sc),
                       sh, sounds && sh ? int(sounds->playing(sh)) : -1);
        }
        if (sounds) sounds->service();
        shown_now = keeping ? background : screen;
        if (keeping) {  // drawn at its own place (the native screen has no window backing boxes)
          std::vector<std::uint8_t> copy = show.actors[0].s;
          copy[afu::sprite::spr::kWinFlags2] &= 0xfe;
          afu::sprite::draw_sprite(shown_now, copy, *r.bank);
        }
        for (std::size_t i = 0; i < out.size(); ++i) {
          const afu::Rgb& c = pal[shown_now.pixels[i]];
          auto full = [](int v) { return std::uint32_t(v | v >> 6); };
          out[i] = full(c.r) << 16 | full(c.g) << 8 | full(c.b);
        }
        while (!shot_at.empty() && int(ms) >= shot_at.front()) {
          SDL_Surface* sf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, out.data(), 640 * 4);
          SDL_SaveBMP(sf, (shot_prefix + "_" + std::to_string(shot_at.front()) + ".bmp").c_str());
          SDL_DestroySurface(sf);
          if (!set1 && new_card && shot_at.front() >= 0) g.display.save_next(shot_prefix + "_new_" + std::to_string(shot_at.front()) + ".bmp");
          shot_at.erase(shot_at.begin());
        }
        if (set1 || !new_card || !g.display.show_still("legaleze.spr", double(done) / 72.8)) g.display.present(out.data(), 640, 480);
        if (!(teaser_ready && title_ready) && !set1 && (show.actors[0].s[afu::sprite::spr::kFlags] & afu::sprite::spr::kStopped)) {
          const Uint64 before = SDL_GetTicks();
          if (prepare_opening("teaser.fvf", teaser_ready)) prepare_opening("title.fvf", title_ready);
          t0 += SDL_GetTicks() - before;  // the legal text stays that much longer
        }
        SDL_Delay(5);
      }
      g.display.end_still();
      std::uint32_t snd;
      std::memcpy(&snd, &show.actors[0].s[afu::sprite::spr::kSound], 4);
      if (snd && sounds) sounds->free(snd);  // the music stops with the picture
      while (running && !(prepare_opening("teaser.fvf", teaser_ready) && prepare_opening("title.fvf", title_ready))) {
        SDL_Delay(5);
        SDL_PumpEvents();
      }
      host.trace.push_back("legaleze " + std::to_string(SDL_GetTicks() - t0) + " ms");
      r.room.clock = show.clock;
    }
    for (const char* f : {"teaser.fvf", "title.fvf"})  // 0x13c2e
      if (running) film_by_name(f);
  };
  if (!g.started) {  // play_film= in openafu.ini (and AFU_FILM for tests): films before the screen
    if (startup_on && !SDL_getenv("AFU_NOSTARTUP")) run_startup();
    g.started = true;
    if (const char* f = SDL_getenv("AFU_FILM")) start_films.push_back(f);
    for (const std::string& f : start_films)
      if (running) film_by_name(f);
    if (const char* id = SDL_getenv("AFU_FILMID")) host.f19ec1(std::atoi(id));  // tests: by movie.map id
    if (title_start)  // 0x13c2e: shiptour.fvf counts as seen (the holodeck lists it) without being shown
      for (std::size_t k = 0; k < movies.size(); ++k)
        if (k < host.movie_seen.size() && SDL_strcasecmp(movies[k].file.c_str(), "shiptour.fvf") == 0) host.movie_seen[k] = 1;
  }
  // 0x61d75 with the title: when there are saved games (savegame.idx), the bridge is drawn twice and the
  // menu opens over it
  int title_menu_in = -1;
  {
    std::error_code ec;
    if (title_actor >= 0 && (fs::exists(save_dir / "savegame.idx", ec) ||
        (g.display.enhanced() && g.graphics.extra_slots && !extra_slots(save_dir).empty()))) title_menu_in = 2;
  }
  // 0x61d75 starts bridgamb.rac; with the title the menu opens at once and stops it (0x22ce4(0)) until
  // the menu closes, so it is first heard when the game starts
  if (ship && sounds && sounds->bed_name().empty() && title_menu_in < 0) sounds->set_bed("bridgamb.rac", 0x3fff, true);
  // ---- the credits (main/sttng.cpp 0x142e8(text, music)): the screen cleared to 0x80 and faded out,
  // colours 0x78..0x7f from 0x102c8c, font 8; lines of the text (wrapped at 0x2c6): "NL" 0x15 down,
  // "NL1.5" 0x1f, "NEWPAGE" shows the page (fade in), holds it until 0x451 clock units after the last
  // page began, fades out and clears; ">" indents 0x1e; a tab starts a second column at 0x12c; each
  // line 0x15 down from 0x19. A key stops it. Then the music plays to its end.
  auto run_credits = [&](const std::string& text_file, const std::string& music) {
    auto text = find_game_file(folders, text_file);
    auto font_file = find_game_file(folders, "font8.fon");
    if (!text || !font_file) return;
    std::optional<afu::Font> font = afu::language::font(*font_file);
    if (!font) return;
    if (sounds) sounds->set_bed("", 0, false);  // 0x22828: the music stops
    afu::sprite::Canvas page;
    page.width = 640;
    page.height = 480;
    page.pixels.assign(640 * 480, 0x80);
    std::array<afu::Rgb, 256> pal = r.palette;
    static constexpr std::uint8_t kColours[24] = {24, 26, 58, 21, 22, 50, 17, 19, 43, 14, 16, 36, 11, 12, 28, 8, 9, 21, 5, 6, 14, 2, 2, 6};
    for (int k = 0; k < 8; ++k)
      pal[std::size_t(0x78 + k)] = {std::uint8_t(kColours[k * 3] << 2), std::uint8_t(kColours[k * 3 + 1] << 2), std::uint8_t(kColours[k * 3 + 2] << 2)};
    std::vector<std::uint32_t> out(640 * 480);
    const char* shots = SDL_getenv("AFU_CREDITSHOTS");  // tests: "prefix:ms,ms,..." from the start of the credits
    std::vector<int> shot_at;
    std::string shot_prefix;
    if (shots) {
      std::string v = shots;
      shot_prefix = v.substr(0, v.find(':'));
      for (std::size_t q = v.find(':') + 1; q && q < v.size();) {
        shot_at.push_back(std::atoi(v.c_str() + q));
        const auto nx = v.find(',', q);
        if (nx == std::string::npos) break;
        q = nx + 1;
      }
    }
    const Uint64 t0 = SDL_GetTicks();
    long ticks_done = 0;
    bool stop = false;
    int fade = 17;
    // one frame: the clock follows real time (72.8 Hz, +4 a tick), keys end it
    auto frame = [&](const afu::sprite::Canvas& c) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) { running = false; stop = true; }
        if (e.type == SDL_EVENT_KEY_DOWN) {
          if (e.key.key == SDLK_F11) afu::platform::toggle_borderless(window, e.key.repeat);
          else stop = true;
        }
      }
      const Uint64 ms = SDL_GetTicks() - t0;
      const long due = long(double(ms) * 72.8 / 1000.0);
      for (; ticks_done < due; ++ticks_done) r.room.clock += 4;
      if (sounds) sounds->service();
      watchdog->beat(r.room.clock, false, false);  // (the credits are frames too: no false freeze report)
      for (std::size_t i = 0; i < out.size(); ++i) {
        const afu::Rgb& col = pal[c.pixels[i]];
        auto full = [](int v) { return std::uint32_t(v | v >> 6); };
        if (fade == 17) out[i] = full(col.r) << 16 | full(col.g) << 8 | full(col.b);
        else out[i] = full(col.r * fade / 17 & 0xfc) << 16 | full(col.g * fade / 17 & 0xfc) << 8 | full(col.b * fade / 17 & 0xfc);
      }
      while (!shot_at.empty() && int(ms) >= shot_at.front()) {
        SDL_Surface* sf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, out.data(), 640 * 4);
        SDL_SaveBMP(sf, (shot_prefix + "_" + std::to_string(shot_at.front()) + ".bmp").c_str());
        SDL_DestroySurface(sf);
        shot_at.erase(shot_at.begin());
      }
      g.display.present(out.data(), 640, 480);
      SDL_Delay(5);
    };
    auto fade_to = [&](bool in, const afu::sprite::Canvas& c) {  // 0x23940(1 or 2, 2): 17 steps, 2 clock units each
      fade = in ? 0 : 17;
      for (;;) {
        fade += in ? 1 : -1;
        if (fade > 17 || fade < 0) { fade = std::clamp(fade, 0, 17); break; }
        const std::int32_t until = r.room.clock + 2;
        while (r.room.clock < until && running) frame(c);
      }
    };
    frame(page);  // 0x14964(0x80): cleared at once
    fade_to(false, page);
    if (sounds) sounds->set_bed(music, g.music_volume, false);  // 0x22708(0, music, 0, 0, the music volume)
    std::vector<std::string> lines;
    {
      std::string all(text->begin(), text->end());
      if (!all.empty()) all.pop_back();  // the last byte becomes the end of the text
      for (const std::string& para : [&] {
             std::vector<std::string> v;
             std::string cur;
             for (char ch : all) {
               if (ch == '\r') continue;
               if (ch == '\n') { v.push_back(cur); cur.clear(); } else cur += ch;
             }
             v.push_back(cur);
             return v;
           }()) {
        const auto w = afu::away::wrap(*font, para, 0x2c6);
        if (w.empty()) lines.push_back("");
        for (const std::string& l : w) lines.push_back(l);
      }
    }
    std::int32_t hold_until = r.room.clock + 0x451;
    int y = 0x19;
    for (const std::string& raw : lines) {
      if (stop || !running) break;
      if (raw.empty()) continue;
      if (raw == "NL1.5") { y += 0x1f; continue; }
      if (raw == "NL") { y += 0x15; continue; }
      if (raw == "NEWPAGE") {
        fade_to(true, page);
        while (r.room.clock < hold_until && !stop && running) frame(page);
        if (stop) break;
        fade_to(false, page);
        page.pixels.assign(640 * 480, 0x80);
        frame(page);
        hold_until = r.room.clock + 0x451;
        y = 0x19;
        continue;
      }
      std::string line = raw;
      int indent = 0;
      if (line[0] == '>') { line.erase(0, 1); indent = 0x1e; }
      const auto tab = line.find('\t');
      if (tab != std::string::npos) {
        afu::away::draw_text(page, *font, indent + 10, y, line.substr(0, tab), 0);
        afu::away::draw_text(page, *font, 0x12c, y, line.substr(tab + 1), 0);
      } else {
        afu::away::draw_text(page, *font, indent + 10, y, line, 0);
      }
      y += 0x15;
    }
    if (stop && sounds) sounds->set_bed("", 0, false);  // a key: the music stops too
    while (sounds && sounds->bed_playing() && running) frame(page);  // the music to its end
  };
  bool reload = false;  // the pause menu loaded a save: this session ends and the next starts from it
  // ---- the pause menu (main/adminmnu.cpp): Esc or the computer button; the game stands still meanwhile
  PauseMenu menu;
  bool menu_open = false;
  std::vector<std::string> menu_before;  // its settings as it opened
  bool menu_mouse_down = false;
  bool computer_down = false;  // the computer button held
  std::int32_t menu_clock = 0;
  auto read_file = [](const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  auto open_menu = [&](bool pause = true, bool away_team_menu = true) {
    const bool away_team = away_team_menu && !ship;  // on the ship there is no away team: the difficulty can change
    const std::vector<std::uint8_t> idx = read_file(save_dir / "savegame.idx");
    menu.text_on = g.text_on;
    menu.effects_volume = g.effects_volume;
    menu.music_volume = g.music_volume;
    menu.difficulty = g.difficulty;
    menu.play.clear();
    if (!open_pause_menu(menu, r, idx.size() >= 0x117 ? &idx : nullptr, pause, away_team, menu_clock)) return;
    if (g.display.enhanced() && g.graphics.extra_slots) extend_slots(menu, extra_slots(save_dir));
    menu_open = true;
    menu_before = menu_lines();
    menu_mouse_down = false;
    if (sounds) sounds->stop_bed();  // 0x22ce4(0)
    SDL_StartTextInput(window);
  };
  auto close_menu = [&] {
    menu_open = false;
    if (const auto now = menu_lines(); now != menu_before) remember_lines(now, is_menu_line);
    if (sounds && running && !reload) sounds->restart_bed();  // 0x22ce4(1)
    SDL_StopTextInput(window);
  };
  auto menu_act = [&](MenuAction a) {
    switch (a) {
      case MenuAction::Close: close_menu(); break;
      case MenuAction::Quit: close_menu(); running = false; break;
      case MenuAction::Save: {  // 0x10265: savegame.<slot + 1>, then the names (savegame.idx)
        const int number = slot_number(menu);
        if (menu.extended && menu.slot == int(menu.names.size()) - 1) {
          std::error_code ec;
          if (fs::exists(slot_path(save_dir, number), ec) || ec) {
            log_line("save " + std::to_string(number) + ": not written, " + (ec ? ec.message() : "there is one with that number already"));
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU", afu::language::ui("Cannot create this slot. Reopen Save and try again.").c_str(), window);
            break;
          }
        }
        if (ship) host.sensor_block = afu::bridge::build_sensor_block(bridge.records);
        const auto bytes = host.save_file();
        SaveExtras info;
        if (number > 9) info.name = menu.names[std::size_t(menu.slot)];
        const bool remember = !ship && g.display.enhanced() && (g.graphics.remember_crew || g.graphics.remember_items);
        if (remember && g.graphics.remember_crew) info.person = host.current_person();
        if (remember && g.graphics.remember_items) {
          carried_items();
          info.inventory = display_order;
        }
        if (g.display.enhanced() && g.graphics.wide_canvas) {
          info.speech_x = wide_speech;
          info.choice_x = wide_choice;
        }
        const auto index = number <= 9 ? pause_menu_index(menu) : std::vector<std::uint8_t>{};
        std::string save_why;
        const auto result = write_slot(save_dir, number, bytes, index, remember || number > 9 || info.speech_x || info.choice_x ? &info : nullptr, &save_why);
        log_line("save " + std::to_string(number) + ": " +
                 (result == SaveResult::Failed ? "FAILED" : result == SaveResult::Incomplete ? "written, but not all of it" : "written") +
                 (save_why.empty() ? "" : ", " + save_why) + " (" + std::to_string(bytes.size()) + " bytes, in " + afu::platform::path_text(save_dir) + ")");
        if (result == SaveResult::Failed) {
          SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU", afu::language::ui("Could not write the saved game. Check the save folder and available space.").c_str(), window);
          break;
        }
        if (result == SaveResult::Incomplete)
          SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "OpenAFU", afu::language::ui("Game saved, but the name or extra details could not be written.").c_str(), window);
        close_menu();
        break;
      }
      case MenuAction::Load:
      case MenuAction::NewGame: {  // 0x10081: savegame.<slot + 1>; a new game loads savegame.0
        const int n = a == MenuAction::Load ? slot_number(menu) : 0;
        const fs::path p = slot_path(save_dir, n);
        const auto bytes = read_file(p);
        auto parsed = bytes.empty() ? std::nullopt : parse_savegame(bytes);
        if (!parsed) {  // "Load game error": back to choosing a game
          log_line("load " + afu::platform::path_text(p.filename()) + ": " + (bytes.empty() ? "cannot be read" : "not a saved game or damaged") +
                   " (" + std::to_string(bytes.size()) + " bytes)");
          menu.state = 1;
          menu.header = "Select game to load";
          break;
        }
        if ((parsed->sector < 0 || parsed->sector >= 0x10) && parsed->sector != 0x5f) {
          log_line("load " + afu::platform::path_text(p.filename()) + ": sector " + std::to_string(parsed->sector) + " cannot be started from");
          SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "OpenAFU", afu::language::ui("That saved game is from a part of the game this build does not play yet.").c_str(), window);
          menu.state = 1;
          menu.header = "Select game to load";
          break;
        }
        g.next_save = p;
        reload = true;
        running = false;
        close_menu();
        break;
      }
      default: break;
    }
  };
  auto menu_sync = [&] {  // the settings the menu changed, and its sounds
    if (g.effects_volume != menu.effects_volume || g.music_volume != menu.music_volume) {
      g.effects_volume = menu.effects_volume;
      g.music_volume = menu.music_volume;
      apply_volumes();
    }
    g.text_on = menu.text_on;
    g.difficulty = menu.difficulty;
    if (sounds)
      for (const std::string& n : menu.play)
        if (const std::uint32_t h = sounds->play_file(n, 0, 0x7fff)) oneshots.push_back(h);
    menu.play.clear();
  };
  // ---- the mouse, as objects/awayteam.cpp handles it (0x37f93 picture, 0x3928c item slots,
  // 0x38e38 mode buttons, 0x388ec portrait, 0x38fbd right button and keys)
  // 0x378c4: "Use X on Y" with the object's own verb and preposition when its text ends in
  // "-verb-prep-" (byte 0xbe '-'); "Verb X" when there is no second object or no preposition
  auto use_text = [&](std::int32_t first, std::int32_t second) {
    std::string verb = "Use", prep = "on";
    if (afu::script::Object* o = host.object_find(first); o && o->m[0xbe] == '-') {
      int end = 0xbd;
      while (end > 0x5c && o->m[std::size_t(end)] != '-') --end;
      int start = end - 1;
      while (start > 0x5c && o->m[std::size_t(start)] != '-') --start;
      if (start >= 0x5c) {
        verb.assign(reinterpret_cast<const char*>(&o->m[std::size_t(start + 1)]), std::size_t(end - start - 1));
        prep.assign(reinterpret_cast<const char*>(&o->m[std::size_t(end + 1)]), std::size_t(0xbe - end - 1));
      }
    }
    const std::string a = host.object_name(first);
    if (second < 0 || prep.empty()) return afu::language::action(verb, a);
    return afu::language::action(verb, a, prep, host.object_name(second));
  };
  auto show_current = [&] {  // 0x36f51's sprite part: the portrait follows the current person
    if (shown_person == host.current_person()) return;
    shown_person = host.current_person();
    if (panel) set_portrait(*panel, r, shown_person);
    SDL_SetWindowTitle(window, title().c_str());
  };
  auto next_crew = [&] {  // 0x36f51(1): the next one in the team (list 0x7c) who is still standing
    if (ship) return;
    host.f36f51(true);
    show_current();
  };
  // Without matching enhanced details, 0x3bcf1 uses the original 0xab0f9 crew choice above.
  int last_pointer = 6;              // the pointer picture shown last (the panel keeps it)
  auto set_mode = [&](Mode m) {  // 0x38e38 / 0x38fbd: another mode drops the item in hand
    if (!panel) return;
    if (m == Mode::Walk && host.closeup()) m = Mode::Use;  // no walking on a close-up (world +0x5c)
    panel->mode = m;
    if (m != Mode::Use) held = -1;
    // 0x3d691(mode, 0): the pointer becomes the mode's own (unlit) picture at once, wherever it is
    last_pointer = m == Mode::Look ? 0 : m == Mode::Use ? 2 : m == Mode::Talk ? 4 : 6;
  };
  // 0x38fbd (a right click or a mode key), after the mode: 0x37b64 is run for the point (0, 0) - what is
  // there decides the status line and the pointer; mostly nothing, so the line is cleared and the next
  // object under the pointer gets a new line (0x1597d0 = -1)
  auto mode_command_probe = [&] {
    if (!panel) return;
    const Mode mode = panel->mode;
    const int base = last_pointer;
    const std::int32_t id = host.object_at(0, 0, mode == Mode::Use && held < 0, held >= 0);
    afu::script::Object* o = id >= 0 ? host.object_find(id) : nullptr;
    if (!o || o->m[0xc9] == 2 || o->m[0xc9] == 3) {
      status.clear();
      status_object = -1;
      if (mode == Mode::Walk) {
        std::int32_t c4 = 0;
        if (host.f3fa61_r(0, 0, 0, c4, nullptr)) last_pointer = base + 1;
      }
      return;
    }
    if (id != status_object) {
      status_object = id;
      std::string name = host.object_name(id);
      if (!name.empty() && name[0] == '[') name.clear();
      if (name.empty()) {
      } else if (held >= 0) {
        status = use_text(held, id);
      } else if (mode == Mode::Use) {
        if (id > 0x10) status = use_text(id, -1);
      } else {
        status = afu::language::action(mode == Mode::Look ? "Look at" : mode == Mode::Talk ? "Talk to" : "Walk to", name);
      }
    }
    const std::int8_t exit = std::int8_t(o->m[0x32]);
    last_pointer = exit > 0 && mode == Mode::Walk && (exit & 1) ? std::clamp(8 + int(o->m[0x31]), 0, 11) : base + 1;
  };
  // the tricorder (objects/tricord.cpp)
  Tricorder tric;
  std::vector<std::uint8_t> computer_db;
  if (auto f = find_game_file(folders, "computer.db")) computer_db = std::move(*f);
  std::optional<afu::Font> number_font;
  if (auto f = find_game_file(folders, "font3.fon")) number_font = afu::language::font(*f);
  if (ship)
    if (auto f = find_game_file(folders, "font4.fon")) font4 = afu::language::font(*f);
  auto open_tricorder = [&](int reading) {
    if (tric.pictures.empty())
      if (auto f = find_game_file(folders, "tricord.mrg"))
        if (auto p = afu::parse_mrg(*f)) tric.pictures = std::move(*p);
    tric.conversation_text = [&host](int i) { return host.replay_text(i); };
    tric.conversation_count = host.replay_count();
    tric.font = art ? &art->font : nullptr;
    tricorder_open(tric, host.computer, computer_db, host.current_sector(), reading);
    if (!tric.open) return;
    held = -1;
    const int file = r.bank->load("TRICORD.SPR");
    if (file >= 0) {
      tric.device = make_actor(*r.bank, file, r.room.clock);
      start_animation(*r.bank, *tric.device, 0);
      Room scratch;
      scratch.clock = r.room.clock;
      scratch.actors.push_back(std::move(*tric.device));
      update(scratch, *r.bank);
      tric.device = std::move(scratch.actors[0]);
    }
  };
  std::vector<std::string> voice_replay;  // 0x9d4bc: backspace plays the last three voices, oldest first
  bool asking_ship = false;          // 0x38bf8: "Do you wish to contact the ship?"
  std::vector<std::array<int, 4>> ask_boxes;
  std::optional<Actor> ask_icon;
  std::vector<std::array<int, 4>> req_boxes;  // a script's question box (the bridge's hail)
  std::optional<Actor> req_icon;
  std::int32_t pressed_on = -1;  // use mode, nothing in hand: the object the button went down on (0x20fd84)
  int pressed_x = 0, pressed_y = 0;  // where (0x20fd9c)
  std::optional<Actor> drag_icon;    // 0x37dc9: moved more than 15 pixels: the object's icon follows the pointer
  // 0x1be4d mode 4/8 (e.g. end-of-conversation settle anim 0x4d) does not clear/poll the DOS mouse
  // buffer; buffer a left-click made during a brief non-modal script animation so it fires on finish.
  struct PendingClick { int x = 0, y = 0; bool has_release = false; int rx = 0, ry = 0; };
  std::optional<PendingClick> pending_click;
  // a press in the picture (0x37f93, event 3)
  // 0x1e26d / 0x1e0f6: with text on (the original's default, 0x102abc) a line stays until a left click
  // anywhere or a key other than backspace; that click or key does nothing else. It stops the voice.
  auto end_line = [&] {
    host.runner.answer(0);
    line_shown_at = -1;
    if (voice) SDL_ClearAudioStream(voice);
    voice_playing = false;
  };
  auto picture_press = [&](int x, int y) {
    if (host.runner.menu()) {
      for (std::size_t k = 0; k < menu_boxes.size(); ++k)
        if (x >= menu_boxes[k][0] && x < menu_boxes[k][2] && y >= menu_boxes[k][1] && y < menu_boxes[k][3]) host.runner.answer(int(k));
      return;
    }
    if (host.runner.busy()) return;
    const int who = host.current_person();
    if (crew_down(who)) return;
    const Mode mode = panel ? panel->mode : Mode::Walk;
    const std::int32_t id = host.object_at(x - 1, y - 1, panel && panel->mode == Mode::Use && held < 0, held >= 0);  // at the cursor's hot spot
    const bool closeup = host.closeup();
    if (id < 0) {
      if (mode == Mode::Walk && !closeup) host.click_with_line(afu::script::kWalk, -1, who, x - 1, y - 1, -1, afu::script::kWalk, -1);
      return;
    }
    afu::script::Object* target = host.object_find(id);
    const bool square = target && target->m[0xc9] == 2;  // a "TS" square
    switch (mode) {
      case Mode::Look:  // on a close-up a square is used, not looked at
        if (closeup && square) host.click(afu::script::kUse, id, who, x, y, -1, true);
        else host.click_with_line(afu::script::kLook, id, who, x, y, -1, afu::script::kLook, -1);
        break;
      case Mode::Walk:
        if (!closeup) host.click_with_line(afu::script::kWalk, id, who, x - 1, y - 1, -1, afu::script::kWalk, -1);
        else if (square) host.click_with_line(afu::script::kUse, id, who, x, y, id, afu::script::kUse, -1);
        break;
      case Mode::Talk: host.click_with_line(afu::script::kTalk, id, who, x, y, held, afu::script::kTalk, -1); break;
      case Mode::Use:
        if (held < 0) {
          pressed_on = id;  // decided when the button comes up
          pressed_x = x;
          pressed_y = y;
          drag_icon.reset();
        } else {
          status = use_text(held, id);
          host.click_with_line(afu::script::kUse, id, who, x, y, held, afu::script::kUse, held, true);
          using_item = held;
        }
        break;
    }
  };
  // the item slots of the panel (x 242, 296, 350, 474, 528, 582; y 427; 52x48)
  auto slot_at = [&](int x, int y) {
    static const int kX[] = {242, 296, 350, 474, 528, 582};
    for (int k = 0; k < 6; ++k)
      if (x >= kX[k] && x < kX[k] + 52 && y >= 427 && y < 475) return k < int(item_ids.size()) ? k : -1;
    return -1;
  };
  // the button comes up (0x37f93 event 4 / 0x3928c event 4)
  // ---- the bridge's places and panel (0x601a9, 0x60725, 0x5f5b1, 0x6076d/0x607c8)
  struct BridgeMenu { int kind = 0; int x = 0, y = 0; std::vector<std::string> items; std::vector<std::int32_t> values; bool moved = false; };
  std::optional<BridgeMenu> bmenu;           // a menu window (0x1da38) waiting for a choice
  std::vector<std::array<int, 4>> bmenu_boxes;
  std::string notice;                        // a part of the ship that is not native yet
  std::int32_t notice_until = 0;
  int door_closing = -1;                     // a door that closes when the menu or line ends
  auto play_sound = [&](const char* name) {
    if (!sounds) return;
    if (const std::uint32_t h = sounds->play_file(name, 0, 0x7fff)) oneshots.push_back(h);
    else log_line(std::string("sound not played: ") + name);
  };
  std::int32_t voice_end_clock = 0;  // (tests: when the last voice ends on the game's clock)
  // Queue positions are measured from the end of the same PCM stream.
  // A dubbed clip may be longer or shorter than the original recording.
  struct Caption { int bytes_after; std::vector<std::string> lines; };
  std::deque<Caption> captions;
  auto play_voice = [&](const std::string& name, bool after = false) {  // 0x43197(name, 1): a voice file
    if (!voice) { log_line("voice " + name + ": no voice output"); return; }
    if (auto clip = load_clip(folders, name)) {
      if (!clip->samples.empty()) {
        if (!after) SDL_ClearAudioStream(voice);
        const int bytes = int(clip->samples.size() * 2);
        if (art && !afu::language::pack.messages.empty()) {
          const int queued = SDL_GetAudioStreamQueued(voice);
          while (!captions.empty() && queued <= captions.front().bytes_after) captions.pop_front();
          if (queued > 0 && captions.empty()) captions.push_back({0, {}});
          for (auto& caption : captions) caption.bytes_after += bytes;
          std::string key = name;
          for (auto& c : key) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
          const auto translated = afu::language::pack.get(key, "caption");
          captions.push_back({0, translated == key ? std::vector<std::string>{} : wrap(art->font, translated, 560)});
        }
        SDL_PutAudioStreamData(voice, clip->samples.data(), bytes);
        voice_end_clock = (after && r.room.clock - voice_end_clock < 0 ? voice_end_clock : r.room.clock) +
                          std::int32_t(double(clip->samples.size()) * 0x123 / 22050.0);
        SDL_FlushAudioStream(voice);  // (so that it empties: the line ends)
        log_line("voice " + name);
      } else {
        log_line("voice " + name + ": could not be decoded");
      }
    } else {
      log_line("voice " + name + ": file not found");
    }
  };
  // 0x6f508: the worst of three of the ship's systems (engineer/damage.cpp, not native yet: the ship is
  // taken as undamaged)
  auto ship_systems = [&] { return host.ship ? afu::engineering::computer_cores(*host.ship) : 100; };  // 0x6f508
  auto say = [&](const char* text, int a, int b, int c) {  // 0x65d6d / 0xafd5f(0x5f, none, 4 (Worf), text, voice)
    std::string t = text;
    host.runner.post([&host, t, a, b, c] {
      if (afu::script::Object* self = host.object_find(0)) host.talk(0x5f, *self, 4, t.c_str(), a, b, c);
    });
  };
  auto show_notice = [&](const std::string& what) {
    notice = afu::language::game_letters(afu::language::ui("{what} is not in the native engine yet.", {{"{what}", what}}));
    notice_until = r.room.clock + 0x123 * 3;
  };
  // the transporter room: what it needs from the game, opening (0x696db), leaving
  afu::bridge::TransporterIo tp_io;
  tp_io.name = [&](std::int32_t id) {
    afu::script::Object* o = host.object_find(id);
    if (!o) return std::string();
    const char* p = reinterpret_cast<const char*>(&o->m[0x48]);
    return afu::language::pack.get(std::string(p, strnlen(p, 0x20)), "object");
  };
  tp_io.health = [&](std::int32_t id, int& health, int& stun) {
    afu::script::Object* o = host.object_find(id);
    if (!o || !o->phaser) return false;
    const auto& ph = *o->phaser;
    const int full = std::int8_t(ph[6]) > 0 ? std::int8_t(ph[6]) : 1;
    health = std::max(0, int(std::int8_t(ph[7]))) * 100 / full;
    stun = int(std::int8_t(ph[9])) * 100 / full;
    return true;
  };
  tp_io.voice = [&](const std::string& name) { play_voice(name); };
  // the voice plays in real time; with AFU_SPEED above 1 (tests) the game would wait 12 times longer for it than
  // a player does: there the wait counts the game's clock (22050 samples a second, 0x123 clock a second)
  static const bool fast_test = SDL_getenv("AFU_SPEED") && std::atof(SDL_getenv("AFU_SPEED")) > 1.0;
  tp_io.voice_busy = [&] {
    if (!voice) return false;
    if (fast_test) return r.room.clock - voice_end_clock < 0;
    return SDL_GetAudioStreamQueued(voice) > 0;
  };
  auto ids_of = [&](std::size_t list) {
    std::vector<std::int32_t> out;
    for (afu::script::Object* o : host.list_objects(list)) {
      std::int32_t id;
      std::memcpy(&id, &o->m[0], 4);
      out.push_back(id);
    }
    return out;
  };
  auto set_list = [&](std::size_t list, const std::vector<std::int32_t>& ids) {
    for (afu::script::Object* o : host.list_objects(list)) host.list_remove(list, *o);
    for (std::int32_t id : ids)
      if (afu::script::Object* o = host.object_find(id)) host.list_append(list, *o);
  };
  std::function<void(const afu::bridge::TransporterLists&)> beam_down_with;  // (set below)
  auto open_transporter = [&] {
    int mission = host.world_i32(0x34);
    if (const char* m = SDL_getenv("AFU_MISSION")) {  // tests: "mission,screen" as a beam-down result sets them
      int screen_no = 1;
      std::sscanf(m, "%d,%d", &mission, &screen_no);
      host.set_world_i32(0x34, mission);
      host.set_world_i32(0x30, screen_no);
      host.set_world_i32(0x38, 0);
    }
    // 0x696db: the phaser (0x7003) is ship's equipment (not on mission 3)
    if (afu::script::Object* ph = host.object_find(0x7003)) {
      ph->m[4] |= 0x20;
      const auto equipment = ids_of(0x84);
      const bool listed = std::find(equipment.begin(), equipment.end(), 0x7003) != equipment.end();
      if (mission == 3) { if (listed) host.list_remove(0x84, *ph); }
      else if (!listed) host.list_append(0x84, *ph);
    }
    // 0x6a163: no communicator; no phaser when phaser.map has no phaser
    bool no_phaser = true;
    if (auto f = find_game_file(folders, "phaser.map"))
      if (auto t = afu::parse_phaser_map(*f))
        for (std::uint32_t v : *t) if (v >> 16) { no_phaser = false; break; }
    std::vector<std::int32_t> equipment;
    for (std::int32_t id : ids_of(0x84)) {
      if (id == 0x7002 || (id == 0x7003 && no_phaser)) continue;
      if (afu::script::Object* o = host.object_find(id)) { o->m[0x30] = 0xff; o->m[4] |= 0x40; }
      equipment.push_back(id);
    }
    if (mission == 6) {
      // 0x696db, mission 6 (the Unity Device, by shuttlecraft): no room, no sliders (0x6955c), no dissolve
      // (0x694db); 0x6a559(0) puts the mission's crew in the team and moves the phaser, the tricorder and
      // the mission's kit, whatever the difficulty, and the away mission starts (0xb)
      afu::bridge::TransporterLists l;
      const auto& mk = afu::bridge::mission_kit(mission);
      std::vector<std::int32_t> crew = ids_of(0x74);
      for (std::int32_t id : mk.crew)
        if (auto it = std::find(crew.begin(), crew.end(), id); it != crew.end()) {
          l.team.push_back(id);
          crew.erase(it);
        }
      l.crew = crew;
      std::vector<std::int32_t> kit_ids = {0x7003, 0x7001};
      kit_ids.insert(kit_ids.end(), mk.kit.begin(), mk.kit.end());
      for (std::int32_t id : kit_ids)
        if (auto it = std::find(equipment.begin(), equipment.end(), id); it != equipment.end()) {
          l.kit.push_back(id);
          equipment.erase(it);
        }
      l.equipment = equipment;
      beam_down_with(l);
      return;
    }
    if (!(drop_title(), afu::bridge::begin_ship_room(tp_room, r, "transp.rm"))) return;
    if (!afu::bridge::open_transporter(tp, r, ids_of(0x74), equipment, mission, g.difficulty, tp_io)) {
      afu::bridge::end_ship_room(tp_room, r);
      return;
    }
    host.ship_hold = true;
    bridge.hover = -1;
    bridge.status.clear();
    tp_mouse_x = tp_mouse_y = -1;
  };
  auto sync_travellers = [&] {  // the scripts' travelling ships, for the galaxy chart
    // a ship that has arrived stays on the chart (its position read from its object) until the list is
    // made again, as in the original
    std::vector<afu::astro::Traveller> old;
    for (const afu::astro::Traveller& o : astro.travellers) {
      bool listed = false, moving = false;
      for (const auto& e : astro.list) listed = listed || e.s.object == o.id;
      for (const auto& t : host.travels) moving = moving || t.id == o.id;
      if (listed && !moving) {
        old.push_back(o);
        old.back().moving = false;
      }
    }
    astro.travellers.clear();
    for (afu::astro::Traveller o : old) {
      if (afu::script::Object* ob = host.object_find(o.id)) {
        std::memcpy(&o.x, &ob->m[afu::script::obj::kUnivX], 4);
        std::memcpy(&o.y, &ob->m[afu::script::obj::kUnivY], 4);
        std::memcpy(&o.z, &ob->m[afu::script::obj::kUnivZ], 4);
      }
      astro.travellers.push_back(o);
    }
    for (const auto& t : host.travels) {
      afu::astro::Traveller o;
      o.id = t.id;
      if (afu::script::Object* ob = host.object_find(t.id)) {
        std::memcpy(&o.x, &ob->m[afu::script::obj::kUnivX], 4);
        std::memcpy(&o.y, &ob->m[afu::script::obj::kUnivY], 4);
        std::memcpy(&o.z, &ob->m[afu::script::obj::kUnivZ], 4);
        o.name = reinterpret_cast<const char*>(&ob->m[0x48]);
      }
      o.tx = t.to[0];
      o.ty = t.to[1];
      o.tz = t.to[2];
      astro.travellers.push_back(o);
    }
  };
  // 0x4828f takes a while before the charts can be used: "ACCESSING ASTROGATION CHARTS" (font 4 at
  // (0x50, 0x8c)) while astro.db is read and the view built, then the chart and a script's autowarp.
  // Times measured on the original in the emulator at 30,000 instructions per ms (openafu-emu's speed,
  // a 486 DX2-66): the message 0.62 s; from the autowarp's course to its ENGAGE (the poll 0x437d3 after
  // 16 passes of the window loop) 0.37 s.
  std::uint64_t astro_loading_until = 0;
  std::uint64_t astro_engage_not_before = 0;
  constexpr std::uint64_t kAstroLoadingMs = 620, kAutowarpEngageMs = 366;
  auto autowarp_place = [&] {  // 0x210344..0x21034c as a selection
    afu::astro::Selection t;
    const auto& w = host.autowarp_target;
    t.sector = w[0];
    t.system = w[1];
    t.planet = w[2];
    if ((w[3] & 0xf0) == 0x40) t.thing = w[4];
    else t.special = w[4];
    return t;
  };
  auto open_astro = [&](const afu::astro::Selection* target = nullptr) {
    for (int k = 1; k <= 5 && k <= host.warp_films + (host.warp_film_new ? 1 : 0); ++k)  // the warp films that may follow
      g.display.expect_film("warpout" + std::to_string(k) + ".fvf");
    afu::astro::Selection pending_target;
    if (host.autowarp_pending != 0) {  // 0x60823 / 0x55723 / 0x1319a: a pending script autowarp keeps its target
      pending_target = autowarp_place();
      target = &pending_target;
      host.ship_result = -1;
    }
    if (const char* t = SDL_getenv("AFU_TRAVEL"); t && host.travels.empty()) {  // tests: "id,x,y,z,tx,ty,tz,ticks"
      long v[8] = {};
      if (std::sscanf(t, "%lx,%ld,%ld,%ld,%ld,%ld,%ld,%ld", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) == 8) {
        const std::int32_t from[3] = {std::int32_t(v[1]), std::int32_t(v[2]), std::int32_t(v[3])};
        const std::int32_t to[3] = {std::int32_t(v[4]), std::int32_t(v[5]), std::int32_t(v[6])};
        if (afu::script::Object* ob = host.object_find(std::int32_t(v[0]))) {
          std::memcpy(&ob->m[afu::script::obj::kUnivX], &from[0], 12);
          host.queue_travel(std::int32_t(v[0]), r.room.clock, std::int32_t(v[7]), from, to);
        }
      }
    }
    sync_travellers();
    std::vector<std::uint8_t>* block = host.astro_block();
    if (!block) return;
    if (!universe) {
      auto db = find_game_file(folders, "astro.db");
      auto names = find_game_file(folders, "sector.ast");
      if (db && names) universe = afu::astro::load_universe(*db, *names);
      if (auto m = find_game_file(folders, "astro.mrg"))
        if (auto p = afu::parse_mrg(*m)) astro_pics = std::move(*p);
      if (auto f = find_game_file(folders, "font0.fon")) font0 = afu::language::font(*f);
      if (!font4)
        if (auto f = find_game_file(folders, "font4.fon")) font4 = afu::language::font(*f);
    }
    if (!universe) return;
    if (!(drop_title(), afu::bridge::begin_ship_room(astro_room, r, "astropnl.ast"))) return;
    astro.autowarp_kind = host.autowarp_target[3];  // 0x21034a (the global the charts read)
    if (!afu::astro::open_astro(astro, *universe, *block, r.room.background, astro_pics, r.room.clock, target)) {
      afu::bridge::end_ship_room(astro_room, r);
      return;
    }
    for (afu::away::Actor& a : astro_stage.actors) astro_stage.destroy_sprite(a);
    astro_stage.actors.clear();
    astro_engine_set = 0;
    if (const int f = r.bank->load("engine.spr"); f >= 0) astro_stage.actors.push_back(afu::away::make_actor(*r.bank, f, r.room.clock));
    astro.draw_engine = [&](afu::sprite::Canvas& c) {
      for (afu::away::Actor& a : astro_stage.actors) afu::away::draw_actor(c, a, *r.bank);  // (its window keeps the picture)
    };
    if (const char* t = SDL_getenv("AFU_PLANET_TURN")) astro.turn_override = std::atoi(t);
    if (const char* t = SDL_getenv("AFU_ASTRO_ANGLE")) {  // tests: a fixed view
      astro.turning = false;
      astro.angle_a = std::atoi(t);
    }
    host.ship_hold = true;
    host.in_astro = false;  // (until the charts are ready: no polls meanwhile)
    astro_loading_until = SDL_GetTicks() + kAstroLoadingMs;
    bridge.hover = -1;
    bridge.status.clear();
  };
  auto close_astro = [&] {
    afu::astro::close_astro(astro);
    afu::bridge::end_ship_room(astro_room, r);
    host.ship_hold = false;
    host.in_astro = false;
    if (sounds) sounds->set_bed("bridgamb.rac", 0x3fff, true);
  };
  // 0x6abeb: engineering. 0x6aa52 opens eng00a.pic and the pages (0x70220 the bars); the delegate
  // follows the difficulty when it changed (easy and normal on, hard off); with the delegate on
  // Geordi's preset levelN.dat is applied (0x7a2cc); on easy in combat engineering is offline.
  auto open_engineering = [&] {
    if (!host.ship) host.ship = afu::engineering::new_ship(r.room.clock);
    auto pic = find_game_file(folders, "eng00a.pic");
    auto mrg = find_game_file(folders, "eng01b.mrg");
    auto f0 = find_game_file(folders, "font0.fon");
    auto f2 = find_game_file(folders, "font2.fon");
    afu::engineering::ShipSystems& sh = *host.ship;
    if (g.difficulty != g.eng_difficulty) {
      sh.delegate = g.difficulty == 2 ? 0 : 1;
      g.eng_difficulty = g.difficulty;
    }
    if (!pic || !mrg || !afu::engineering::open_screen(eng, *pic, *mrg, f0 ? &*f0 : nullptr, f2 ? &*f2 : nullptr, sh)) {
      show_notice("Engineering");
      return;
    }
    drop_title();
    if (sh.delegate)
      if (auto lv = find_game_file(folders, "level" + std::to_string(sh.d5c) + ".dat")) afu::engineering::apply_level(sh, *lv, sh.d5c);
    sh.offline = g.difficulty == 0 && sh.dc0 != 0;
    int best = -1;
    for (int k = 0; k < 256; ++k) {
      const int v = eng.palette[std::size_t(k)].r + eng.palette[std::size_t(k)].g + eng.palette[std::size_t(k)].b;
      if (v > best) { best = v; eng_white = std::uint8_t(k); }
    }
    eng.cycle_at = 0;
    host.ship_hold = true;
    bridge.hover = -1;
    bridge.status.clear();
    if (sounds) sounds->set_bed("engamb.rac", 0x3fff, true);
  };
  // Space combat (room 7, 0x80e90): asked for here, started at the top of the next pass of the main
  // loop (outside the scripts and the room handlers). While it runs, each pass is combat's turn (a
  // frame); when it asks for the engineering room or a conversation on the viewer, the loop runs
  // that with its own code, then gives the answer back.
  bool combat_pending = false;
  std::int32_t pending_bridge_object = -1;  // 0x1319a: *(world + 0xc) exit/warp object to execute on return to bridge
  Uint64 combat_next_frame = 0;
  Uint64 combat_smooth_from = 0, combat_last_between = 0;
  double combat_picture_ms = 4.0;  // how long a smooth picture takes (an average)
  struct { Uint64 since = 0; long steps = 0, between = 0, cuts = 0; } combat_stats;  // smooth frames: when the last battle step was shown
  std::function<void(int)> after_combat;
  std::unique_ptr<CombatSoundsOn> combat_sounds;
  std::unique_ptr<CombatSession> combat;
  enum class CombatStep { Running, Engineering, Conversation, Options } combat_step = CombatStep::Running;
  // F1 in combat with enhanced drawing: OpenAFU's menu over the paused battle
  afu::platform::OptionsMenu options_menu(g.graphics, combat_scan_code);
  std::uint64_t menu_shown = ~0ull;  // the menu's picture last given to the display
  // tests: AFU_MENUSHOTS="prefix:ms,..." saves the window (menu and battle) at those times while the menu is open
  std::vector<int> menu_shots;
  std::string menu_shots_prefix;
  if (const char* c = SDL_getenv("AFU_MENUSHOTS"); c && std::strchr(c, ':')) {
    menu_shots_prefix.assign(c, static_cast<const char*>(std::strchr(c, ':')));
    for (const char* p = std::strchr(c, ':') + 1; *p;) {
      menu_shots.push_back(std::atoi(p));
      const char* q = std::strchr(p, ',');
      if (!q) break;
      p = q + 1;
    }
  }
  auto viewer_picture = [&] {
    afu::script::Object* ship_object = host.object_find(0x5f0100);
    std::int16_t frame = -1;
    if (ship_object) std::memcpy(&frame, &ship_object->m[0x0c], 2);
    if (const char* e = SDL_getenv("AFU_VIEWPICTURE")) frame = std::int16_t(std::atoi(e));  // tests: this picture outside the ship
    return frame;
  };
  // The scout of the opening chase hangs in the warbird's tractor beam as long as the bridge's viewer shows it there.
  auto show_scout = [&] {
    const int f = viewer_picture();
    std::string name = f >= 0 && f < int(r.sprite_names.size()) ? r.sprite_names[std::size_t(f)] : std::string();
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    static std::string told;
    if (name != told) log_line("combat: outside the ship: " + (name.empty() ? std::string("nothing") : name)), told = name;
    g.display.tow_scout(name == "vwsttrac");
  };
  Uint64 combat_started_at = 0;  // (tests: when the battle began)
  auto start_combat = [&] {
    if (!host.ship) host.ship = afu::engineering::new_ship(r.room.clock);
    if (g.program.empty())
      if (auto f = find_game_file(folders, "sttng.ovl")) g.program = std::move(*f);
    if (static bool logged = false; !logged && !g.program.empty()) {  // which release combat works with
      logged = true;
      log_line("combat: game program " + afu::space::program_release(g.program));
    }
    afu::space::CombatState& cs = g.combat;
    cs.ship = &*host.ship;
    if (const char* e = SDL_getenv("AFU_ENCOUNTER")) host.ship->encounter = std::atoi(e);  // tests: this encounter
    cs.difficulty = g.difficulty;
    cs.sound_on = sounds != nullptr;
    cs.effects_volume = g.effects_volume;
    cs.music_volume = g.music_volume;
    cs.clock = std::uint32_t(r.room.clock);
    cs.astro = host.astro_block() ? *host.astro_block() : std::vector<std::uint8_t>{};
    cs.warp_films = host.warp_films;
    cs.autowarp = false;
    cs.exit_object = -1;
    CombatScreenIo io;
    if (sounds) {
      combat_sounds = std::make_unique<CombatSoundsOn>(*sounds);
      io.sounds = combat_sounds.get();
    }
    io.folders = folders;
    io.save_root = save_dir.parent_path();
    io.host = &host;
    io.log = [&](const std::string& t) { log_line(t); };
    io.ticks = [] { return std::uint64_t(test_ticks()); };
    io.gpu = g.display.enhanced();
    try {
      combat = std::make_unique<CombatSession>(std::move(io), cs, g.program);
    } catch (const std::exception& e) {
      log_line(std::string("combat could not start: ") + e.what());
      show_notice("Tactical");
      return;
    }
    log_line("combat begins");
    show_scout();
    g.display.prepare_models();  // (normally ready since the game started; again after a texture size change)
    combat_step = CombatStep::Running;
    host.set_world_i32(0x20, 7);  // the ship's room
    host.ship_hold = true;
    bridge.hover = -1;
    bridge.status.clear();
    if (sounds) sounds->set_bed("", 0, false);
    combat_next_frame = 0;
    g.display.set_vsync(true);
  };
  auto finish_combat = [&] {
    const int room = combat->room();
    if (combat->quit()) {  // the quit box in combat: the program ends
      combat.reset();
      running = false;
      return;
    }
    if (!combat->error().empty()) {
      log_line("combat stopped: " + combat->error());
      notice = afu::language::game_letters(afu::language::ui("Combat stopped: {why}", {{"{why}", combat->error()}}));
      notice_until = std::int32_t(g.combat.clock) + 0x123 * 5;
    }
    combat.reset();
    g.display.set_vsync(false);
    if (g.combat.exit_object != -1) pending_bridge_object = g.combat.exit_object;
    // the game clock went on meanwhile
    r.room.clock = std::int32_t(g.combat.clock);
    ticks_done = long(double(test_ticks() - start) * 72.8 / 1000.0);
    log_line("combat ends: room " + std::to_string(room));
    host.ship_hold = false;
    if (sounds) {
      sounds->bed_fade(17);
      sounds->set_bed("bridgamb.rac", 0x3fff, true);
    }
    host.set_world_i32(0x20, (room & 0xff) == 0xfe ? host.world_i32(0x20) : room);
    if (room == 0x104 && g.combat.autowarp) {  // an autowarp (0x8ef28): astrogation takes it (as 0x61ae7's)
      for (int j = 0; j < 5; ++j) host.autowarp_target[std::size_t(j)] = g.combat.autowarp_place[std::size_t(j)];
      host.set_global_210350(1);
      host.set_global_210354(g.combat.autowarp_speed);
      host.set_world_i32(0x20, 0);
      host.ship_result = 0x104;
      return;
    }
    if (after_combat) after_combat(room);
  };
  // the room's buttons: BRIDGE (0) back to the bridge; TACTICAL (7) is space combat
  auto close_engineering = [&](int result) {
    eng.open = false;
    host.ship_hold = false;
    if (sounds) sounds->set_bed("bridgamb.rac", 0x3fff, true);
    if (combat && combat_step == CombatStep::Engineering) {  // back to combat (7) or to the bridge (0)
      combat->answer(result == 7 ? 7 : 0);
      combat_step = CombatStep::Running;
      combat_next_frame = 0;
      host.ship_hold = true;
      if (sounds) sounds->set_bed("", 0, false);
      return;
    }
    if (result == 7) combat_pending = true;
  };
  // engineering's voices (0x75090; 0x75383 plays at once too while no list is chosen, 0x164be0 = -1)
  auto engine_voices = [&] {
    if (!host.ship) return;
    for (const afu::engineering::VoiceRequest& v : host.ship->voices) {
      const afu::engineering::EngineVoice* ev = afu::engineering::engine_voice(v.id);
      if (!ev) continue;
      const bool sound = ev->channel >= 8;
      if (!afu::engineering::take_voice(*host.ship, v.id, r.room.clock, false)) continue;
      if (sound) play_sound(ev->file);
      else play_voice(ev->file, v.flag);
    }
    host.ship->voices.clear();
  };
  auto leave_transporter = [&](int result) {  // 0x696db after the loop
    const afu::bridge::TransporterLists l = afu::bridge::close_transporter(tp, r);
    std::vector<std::int32_t> crew = l.crew, equipment = l.equipment;
    // beaming down is not native yet: everyone and everything goes back, as when leaving
    crew.insert(crew.end(), l.team.begin(), l.team.end());
    equipment.insert(equipment.end(), l.kit.begin(), l.kit.end());
    set_list(0x74, crew);
    // the ship's equipment keeps the communicator (0x6a163 only left it out of the room's list)
    for (std::int32_t id : ids_of(0x84))
      if (std::find(equipment.begin(), equipment.end(), id) == equipment.end() &&
          std::find(l.equipment.begin(), l.equipment.end(), id) == l.equipment.end() && (id == 0x7002 || id == 0x7003))
        equipment.push_back(id);
    set_list(0x84, equipment);
    for (std::int32_t id : equipment)
      if (afu::script::Object* o = host.object_find(id)) o->m[4] &= 0xbf;
    afu::bridge::end_ship_room(tp_room, r);
    host.ship_hold = false;
    if (result == 9) open_engineering();
    else if (result == 0xb) {
      notice = afu::language::game_letters(afu::language::ui("Beaming down is not in the native engine yet."));
      notice_until = r.room.clock + 0x123 * 3;
    } else if (result == 10) {  // the holodeck, as from the turbolift
      if (ship_systems() < 0x50) play_voice("fe090098.vac");
      else {
        holo.frozen = tp_last_frame;
        holo.frozen_palette = tp_last_palette;
        holo.door = sounds ? sounds->play_file("holodoor.mac", 0, 0x7fff) : 0;
        holo.phase = 1;
      }
    }
  };
  // 0x696db = 0xb, then 0x1319a: the lists as the transporter leaves them, the mission's world and
  // screen, the team at the beam-down entrance; the away screen starts from that state
  beam_down_with = [&](const afu::bridge::TransporterLists& l) {
    set_list(0x74, l.crew);
    set_list(0x7c, l.team);
    std::vector<std::int32_t> kit = l.kit;
    kit.push_back(0x7002);  // 0x6a7fe: the communicator goes too
    set_list(0x80, kit);
    for (std::int32_t id : kit)
      if (afu::script::Object* o = host.object_find(id)) o->m[4] |= 0x40;
    set_list(0x84, l.equipment);
    for (std::int32_t id : l.equipment)
      if (afu::script::Object* o = host.object_find(id)) o->m[4] &= 0xbf;
    if (!l.team.empty()) host.select(l.team.front());
    const int mission = host.world_i32(0x34);
    // +0xe4: difficulty 1 counts as 0 when the whole recommended crew went (table 0x16119c)
    int level = g.difficulty;
    if (level == 1) {
      static const std::vector<std::int32_t> kCrew[8] = {{}, {0, 2, 6, 7}, {2, 4, 3, 5}, {1, 4, 5, 6}, {1, 2, 3, 6}, {0, 2, 4, 8}, {0, 2, 6, 3}, {0, 2, 4, 3}};
      level = 0;
      if (mission >= 1 && mission <= 8)
        for (std::int32_t id : kCrew[mission - 1])
          if (std::find(l.team.begin(), l.team.end(), id) == l.team.end()) { level = 2; break; }
    }
    host.set_world_i32(0xe4, level);
    const int world_no = mission == 8 ? 5 : mission;  // ScreenLoadWorld
    const int screen_no = host.world_i32(0x30);
    host.set_world_i32(0x24, world_no);
    host.set_world_i32(0x20, screen_no);
    host.set_world_i32(0x28, host.world_i32(0x38));
    if (world_no != 6) host.set_phaser_slot(0);  // 0x3bcf1(1): phaser setting 0 (0x1319a passes world != 6)
    for (std::int32_t id : l.team)  // (placed by the mission start's screen change, at the entrance +0x38)
      if (afu::script::Object* o = host.object_find(id)) o->m[4] |= 0x20;
    // (the transporter room stays on the screen until the away screen replaces it: 0x1319a goes
    // straight on to 0x3bcf1, the bridge is not drawn in between)
    host.ship_hold = false;
    for (int k = 0; k < 5; ++k)  // 0x6231d(1): the bridge goes; its sprites are no one's any more
      if (const int a = bridge.crew_actor[k]; a >= 0) host.unbind_sprite(r.room.actors[std::size_t(a)].object, a);
    const auto bytes = host.save_file();
    std::error_code ec;
    const fs::path p = fs::temp_directory_path(ec) / ("openafu-beamdown-" + std::to_string(process_id()) + ".sav");
    if (std::ofstream out(p, std::ios::binary); out) out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    g.next_save = p;
    g.beam_down = true;
    reload = true;
    running = false;
  };
  auto beam_down = [&] { beam_down_with(afu::bridge::close_transporter(tp, r)); };
  // 0x5fe31: active objects of world 0x5f screen n (names +0x48); `hail`: only those with a picture
  // to show on the viewscreen (i16 +0xe not -1)
  auto screen_objects = [&](int screen_id, bool hail = false) {
    std::vector<std::int32_t> out;
    if (auto list = afu::load_screen_list(0x5f, [&](const std::string& n) { return find_game_file(folders, n); }))
      for (const auto& sc : list->screens)
        if (sc.id == screen_id)
          for (std::int32_t id : sc.objects)
            if (afu::script::Object* o = host.object_find(id); o && (o->m[4] & 0x20) && out.size() < 10) {
              std::int16_t pic;
              std::memcpy(&pic, &o->m[0xe], 2);
              if (!hail || pic != -1) out.push_back(id);
            }
    if (auto it = std::find(out.begin(), out.end(), 0x5f0401); it != out.end()) std::iter_swap(out.begin(), it);
    return out;
  };
  // 0x616d9: what a script left for the bridge (comm_globals: 0 object, 4 conversation, 6 situation,
  // 8 kind), looked at on every bridge tick while nothing else runs
  auto view_talk = [&](std::int32_t v, const std::string& text) {  // 0x63278 with the one on the screen
    afu::script::Object* who = host.object_find(v);
    afu::script::Object* ship_object = host.object_find(0x5f0100);
    std::int16_t pic = -1, frame = -1;
    if (who) std::memcpy(&pic, &who->m[0x0e], 2);
    if (ship_object) std::memcpy(&frame, &ship_object->m[0x0c], 2);
    if (SDL_getenv("AFU_TRACE")) std::fprintf(stderr, "view talk %x picture %d\n", unsigned(v), int(pic));
    afu::bridge::open_view_talk(bridge, r, v, pic, frame);
    view_speech_x = 320;  // (0x63278 puts the player's own place back afterwards)
    view_speech_y = 440;
    bmenu_boxes.clear();
    host.runner.post([&host, v, text] {
      afu::script::Object* o = host.object_find(v);
      if (!o) {
        // 0x635fb: TalkSay(0x5f, ObjectFind(v), ...) with no such object (a script's request with object -1)
        // still runs "@95,conv,sit"; that branch of TalkSay never looks at the object
        static afu::script::Object none;
        if (!text.empty() && text[0] == '@') host.talk(0x5f, none, 0, text.c_str(), -1, -1, -1);
        return;
      }
      if (!text.empty()) host.talk(0x5f, *o, 0, text.c_str(), -1, -1, -1);
      else host.talk(0x5f, *o, 0, reinterpret_cast<const char*>(&o->m[0x5c]), r32o(o->m, 0x38), std::int16_t(r32o(o->m, 0x3a) >> 16), r32o(o->m, 0x34));
    });
  };
  auto bridge_events = [&] {
    std::span<std::uint8_t> g = host.comm_globals();
    const int kind = g[8];
    std::int16_t conv, sit;
    std::memcpy(&conv, &g[4], 2);
    std::memcpy(&sit, &g[6], 2);
    const std::int32_t object = r32o(std::vector<std::uint8_t>(g.begin(), g.begin() + 4), 0);
    auto clear = [&] {
      const std::int16_t none = -1;
      std::memcpy(&g[4], &none, 2);
      g[8] = 0xff;
    };
    const std::string talk = "@95," + std::to_string(conv) + "," + std::to_string(sit);
    // 0x61982 / 0x619ab: requests 0xa and 0x10 (combat, room 7) and 0xb and 0x11 (no room change)
    // name the encounter in the conversation field (0x167f8c = word 0x211580)
    if (kind == 0xa || kind == 0xb || kind == 0x10 || kind == 0x11) {
      if (!host.ship) host.ship = afu::engineering::new_ship(r.room.clock);
      host.ship->encounter = conv;
    }
    if (conv == -1) {
      if (kind == 10 || kind == 0x10) { clear(); combat_pending = true; }  // combat (7)
      else if (kind >= 0xb && kind <= 0x11) clear();
      return;
    }
    switch (kind) {
      case 4:    // on the bridge: the viewer goes off first
      case 5: {  // on the viewer: it comes on first
        if (bridge.viewscreen != (kind == 5)) {
          afu::script::Object* ship_object = host.object_find(0x5f0100);
          std::int16_t frame = -1;
          if (ship_object) std::memcpy(&frame, &ship_object->m[0x0c], 2);
          drop_title(), afu::bridge::toggle_viewscreen(bridge, r, frame);
        }
        clear();
        host.runner.post([&host, object, talk] {
          afu::script::Object* o = object != -1 ? host.object_find(object) : nullptr;
          if (!o) o = host.object_find(0);
          if (o) host.talk(0x5f, *o, 0, talk.c_str(), -1, -1, -1);
        });
        break;
      }
      case 7:  // the viewscreen: 99 calls the object as a hail does, else this conversation (0x635fb)
        clear();
        if (conv == 99) view_talk(object, "");
        else view_talk(object, talk);
        break;
      case 8:  // a talk on the ship
        // 0x616d9: a world that has none yet (+0x24 == -1, as 0xaaa9c leaves a new world) is the ship's.
        // (Every game here starts from savegame.0, where it is already 0x5f.)
        if (host.world_i32(0x24) == -1) host.set_world_i32(0x24, 0x5f);
        clear();
        host.runner.post([&host, object, talk] {
          afu::script::Object* o = object != -1 ? host.object_find(object) : nullptr;
          if (!o) o = host.object_find(0);
          if (o) host.talk(0x5f, *o, 0, talk.c_str(), -1, -1, -1);
        });
        break;
      case 9: clear(); open_transporter(); break;  // 0x616d9: the conversation is dropped, result 1 (the transporter room)
      case 10: case 0x10: clear(); combat_pending = true; break;
      case 0xb: case 0xc: case 0xd: case 0xe: case 0xf: case 0x11: clear(); break;
      case 0: case 1: case 2: case 3: case 6: case 0xff: break;  // (the hail box / f659b0 has them)
      default:
        host.report("communicate", "kind " + std::to_string(kind) + " (conversation " + std::to_string(conv) + ", object " +
                                      afu::script::hex_id(object) + ") left pending: no bridge handler");
        break;
    }
  };
  auto door = [&](int actor, int set) {
    if (actor >= 0) start_animation(*r.bank, r.room.actors[std::size_t(actor)], set);
  };
  auto bridge_talk = [&](std::int32_t object) {  // ObjectExecute(object, talk, Picard)
    host.click(afu::script::kTalkArrived, object, kPicard, -1, -1);
  };
  // 0x146b8 (the ship loop's room 0xfe, world +0x28 = n): 3 and 0x20 the credits, then the program ends;
  // otherwise endgame.rm, Starfleet's log n of conversation 34, situation 43 (the others switched off)
  // spoken by Admiral Reddreck's object, then the menu (0x14620 -> 0x1200d(0)) until a game is loaded,
  // a new one started or the program quit
  auto end_game = [&](int n) {
    if (n == 3 || n == 0x20) {
      run_credits("credit1.txt", "theme.rac");
      running = false;
      return;
    }
    if (n == 4) n = 1;
    if (astro.open) close_astro();
    if (!(drop_title(), afu::bridge::begin_ship_room(end_room, r, "endgame.rm"))) return;
    host.ship_hold = true;
    ending = true;
    bridge.hover = -1;
    bridge.status.clear();
    for (int k = 0; k < 0xe; ++k) host.start_conversation(0x5f, 0x22, 0x2b, k, 3);
    host.start_conversation(0x5f, 0x22, 0x2b, n - 1, 2);
    host.world_bytes()[0] = 0;
    wide_speech.reset();
    speech_left = 0x32;  // 0x102f18 = (0x32, 0x1c7) while it speaks
    speech_top = 0x1c7;
    afu::script::Object* admiral = host.object_find(0x5f0106);
    if (!admiral) return;
    admiral->m[afu::script::obj::kFlags] |= afu::script::obj::kActive;
    host.runner.post([&host, admiral] { host.talk(0x5f, *admiral, 0, "@95,34,43", -1, -1, -1); });
  };
  // astrogation left with a code: BRIDGE (1); COMPUTER (2): the library computer; ENGINEERING (3) is not
  // native yet; ENGAGE (4)
  // ENGAGE (0x46566) waits on astrogation for Picard's "Engage" (0x43197(0x159e48, 1): the voice
  // to its end, or Esc) before the warp film; the screen stays as it is meanwhile
  bool engage_wait = false;
  std::string engage_film;
  std::function<void(int, std::string)> astro_finish;
  auto astro_leave = [&](int code) {
    if (code == 4)
      if (const std::vector<std::uint8_t>* b = host.astro_block(); b && b->size() > 0x25c) {  // for bug reports
        std::int32_t warp = 0;
        float eta = 0;
        std::memcpy(&warp, &(*b)[0x10], 4);
        std::memcpy(&eta, &(*b)[4], 4);
        char line[160];
        std::snprintf(line, sizeof line, "engage: %s %d (ship %d), %.2f days, under way %d", astro.mode == 0 ? "warp" : "impulse",
                      astro.mode == 0 ? astro.speed : astro.speed_alt, int(warp), double(eta), int((*b)[0xc]));
        log_line(line);
      }
    bool spoke = false;
    for (const std::string& name : astro.sounds) {
      if (name.size() > 4 && name.substr(name.size() - 4) == ".vac") { play_voice(name, true); spoke = true; }
      else play_sound(name.c_str());
    }
    astro.sounds.clear();
    std::string film = astro.film;
    astro.film.clear();
    if (code == 4 && spoke && voice && SDL_GetAudioStreamQueued(voice) > 0) {
      engage_wait = true;
      host.escape_pressed = false;  // (only an Esc pressed during the wait ends it: an older one, left from
                                    // skipping a film or a line, had cut Picard's "Engage" off at once)
      engage_film = film;
      return;
    }
    astro_finish(code, film);
  };
  astro_finish = [&](int code, std::string film) {
    const double warp_distance = astro.distance;
    if (film == "warpout1.fvf") {  // 0x46566: one of those shown so far, or (0x21066c) the next one
      int& count = host.warp_films;
      if (host.warp_film_new && count == 5) host.warp_film_new = false;
      if (!host.warp_film_new && count != 0) {
        film = "warpout" + std::to_string((int(host.rand_b1b57()) >> 3) % count + 1) + ".fvf";
      } else {
        host.warp_film_new = false;
        ++count;
        film = "warpout" + std::to_string(count) + ".fvf";
      }
    }
    close_astro();
    if (code == 3) open_engineering();
    if (code == 4) {  // 0x100: the bridge comes back with the viewer on (0x61d75(1) -> 0x5f5b1)
      host.autowarp_target[0] = astro.sel.sector;  // 0x44880: 0x210344 = selected sector
      if (warp_distance > 3.5 && host.ship) host.ship->encounter = -1;  // 0x46566: warping > 3.5 LY clears the active encounter
      if (const std::vector<std::uint8_t>* block = host.astro_block()) bridge.ship = afu::bridge::parse_ship_state(*block);
      if (!film.empty()) {
        if (sounds) sounds->set_bed("", 0, false);
        film_by_name(film);
        star_travel_at = 0;  // (the film showed the leap to warp: the viewer opens at full speed)
        if (sounds) sounds->set_bed("bridgamb.rac", 0x3fff, true);
      }
      afu::script::Object* ship_object = host.object_find(0x5f0100);
      std::int16_t frame = -1;
      if (ship_object) std::memcpy(&frame, &ship_object->m[0x0c], 2);
      if (bridge.viewscreen) drop_title(), afu::bridge::toggle_viewscreen(bridge, r, frame);
      drop_title(), afu::bridge::toggle_viewscreen(bridge, r, frame);
    }
  };
  auto play_holofilm = [&](int pick) {
    if (pick < 0 || pick >= int(holo.ids.size()) || holo.phase != 2) return;
    holo.film = holo.ids[std::size_t(pick)];
    for (const auto& m : movies)
      if (m.id == holo.film) g.display.expect_film(m.file);
    holo.door = sounds ? sounds->play_file("baknwlgd.mac", 0, 0x7fff) : 0;
    holo.phase = 4;
  };
  auto bridge_press = [&](int x, int y) {
    if (ending) return;
    if (astro.open) {
      if (engage_wait || astro_loading_until) return;  // (0x43197 waits: nothing answers)
      const int code = afu::astro::astro_press(astro, x, y, r.room.clock);
      if (code == 0) astro_held = true;
      if (code != 0) astro_leave(code);
      return;
    }
    if (tp.open && !bmenu) {
      afu::bridge::transporter_press(tp, r, x, y, tp_io);
      return;
    }
    if (comp.open) {
      std::string sound;
      const int code = afu::bridge::computer_press(comp, x, y, r.room.clock, sound);
      if (!sound.empty()) play_sound(sound.c_str());
      if (code != 0) {  // back to the bridge (1), astrogation (2), tactical (3)
        comp.open = false;
        comp_second_voice = -1;
        afu::bridge::end_ship_room(comp_room, r);
        host.ship_hold = false;
        if (sounds) sounds->set_bed("bridgamb.rac", 0x3fff, true);
        if (code == 2) {
          if (!comp.target.empty()) {  // 0x54dbf: an entry with coordinates sets 0x210344..0x21034c and 0x210350 = 1
            int v[5] = {};
            if (std::sscanf(comp.target.c_str(), "%d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5) {
              for (int j = 0; j < 5; ++j) host.autowarp_target[std::size_t(j)] = std::int16_t(v[j]);
              host.autowarp_pending = 1;
            }
          }
          open_astro();
        }
        if (code == 3) combat_pending = true;
      }
      return;
    }
    if (holo.phase != 0) {  // the holodeck: its list and the BRIDGE button (0x64c7d) answer
      if (holo.phase != 2) return;
      if (x >= 0x1e4 && x <= 0x25c && y >= 0x1aa && y <= 0x1d3) {  // back to the bridge (0x7fff)
        holo.pressed = true;
        holo.box.reset();
        holo.door = sounds ? sounds->play_file("holodoor.mac", 0, 0x7fff) : 0;
        holo.phase = 3;
        return;
      }
      if (holo.box) {
        const int pick = afu::away::choice_box_press(*holo.box, x, y);
        if (pick == -2) play_sound("softbop.mac");
        else play_holofilm(pick);
      }
      return;
    }
    if (replay_box) {  // only the replay answers: its arrows scroll, a click on the text closes it
      const int pick = afu::away::choice_box_press(*replay_box, x, y);
      if (pick == -2) play_sound("softbop.mac");
      else if (pick >= 0) replay_box.reset();
      return;
    }
    if (bmenu) {  // a row, or anywhere else to close it (-3)
      int pick = -1;
      for (std::size_t k = 0; k < bmenu_boxes.size(); ++k)
        if (x >= bmenu_boxes[k][0] && x <= bmenu_boxes[k][2] && y >= bmenu_boxes[k][1] && y <= bmenu_boxes[k][3]) pick = int(k);
      const BridgeMenu m = *bmenu;
      bmenu.reset();
      if (door_closing >= 0) { door(door_closing, 3); play_sound("doorclos.mac"); door_closing = -1; }
      if (SDL_getenv("AFU_TRACE")) std::fprintf(stderr, "menu kind %d pick %d at %d,%d boxes %zu\n", m.kind, pick, x, y, bmenu_boxes.size());
      if (m.kind == 5) {  // the transporter room's door (0x68036)
        afu::bridge::transporter_menu_done(tp, r, pick < 0 ? -2 : m.values[std::size_t(pick)]);
        return;
      }
      if (pick < 0) return;
      const std::int32_t v = m.values[std::size_t(pick)];
      if (m.kind == 1) {  // turbolift: Transporter 1, Engineering 9, Holodeck 10, None
        if (v == 1) open_transporter();
        else if (v == 9) open_engineering();
        else if (v == 10) {  // 0x64d14: below 80 (0x6f508, the ship's worst system) the computer says no
          if (ship_systems() < 0x50) play_voice("fe090098.vac");
          else {
            holo.door = sounds ? sounds->play_file("holodoor.mac", 0, 0x7fff) : 0;
            holo.phase = 1;
            bridge.hover = -1;
            bridge.status.clear();
          }
        }
      } else if (m.kind == 2) {  // comms: the chosen one on the viewscreen (0x63278 -> 0x6372c)
        view_talk(v, "");
      } else if (m.kind == 4) {  // replay: its text (0x9d5f6) in a choice list of one (0x1f472)
        const std::string text = host.replay_text(v);
        if (!text.empty() && art) replay_box = afu::away::layout_choices(*art, {text}, choice_left, choice_top);
      } else if (m.kind == 3) {  // the conference lounge: talk to the one chosen
        bridge_talk(v);
      }
      return;
    }
    if (const int p = afu::bridge::panel_at(bridge, x, y); p >= 0) {
      if (p == 0) {  // the computer button: the pause menu (0x60725: disabled while 0x210350 != 0)
        if (host.autowarp_pending == 0) {
          bridge.pressed = 0;
          bridge.pressed_until = r.room.clock + 0x123 / 10;
          open_menu();
          menu_sync();
        }
      } else if (p == 1) {  // VIEWSCREEN
        const auto frame = viewer_picture();
        if (SDL_getenv("AFU_TRACE")) std::fprintf(stderr, "trace viewscreen picture %d clock %d\n", frame, int(r.room.clock));
        play_sound("beep7.mac");
        drop_title(), afu::bridge::toggle_viewscreen(bridge, r, frame);
      } else if (p == 2 && bridge.list_offset > 0) {
        play_sound("softbop.mac");
        --bridge.list_offset;
      } else if (p == 3 && bridge.list_offset + 3 < int(bridge.records.size())) {
        play_sound("softbop.mac");
        ++bridge.list_offset;
      } else if (p >= 10) {  // a record with a place: astrogation with that target (0x60823)
        const int i = bridge.list_offset + p - 10;
        if (i < int(bridge.records.size())) {
          play_sound("beep7.mac");
          const afu::bridge::SensorRecord& rec = bridge.records[std::size_t(i)];
          if (host.autowarp_pending != 0) {  // 0x60823: 0x210344 is preserved when 0x210350 != 0
            open_astro();
          } else if (rec.kind == 0x10) {  // 0x4828f(sector, system, planet, -1, place or thing)
            for (int j = 0; j < 5; ++j) host.autowarp_target[std::size_t(j)] = rec.place[std::size_t(j)];
            const afu::astro::Selection t = autowarp_place();
            open_astro(&t);
          }
        }
      }
      return;
    }
    const int h = afu::bridge::hotspot_at(bridge, x, y);
    if (h < 0) return;
    const afu::bridge::Hotspot& spot = afu::bridge::kHotspots[std::size_t(h)];
    switch (spot.code) {
      case 2: {  // Comms (0x5fe31 screen 1)
        play_sound("beep7.mac");
        const auto ids = screen_objects(1, true);
        if (ids.empty()) { say("There is no response to our hail", 0xfe, 2, 0xa8); break; }
        BridgeMenu m{2, 300, 0x96, {}, ids};
        for (std::int32_t id : ids) m.items.push_back(host.object_name(id));
        bmenu = m;
        break;
      }
      case 4:  // astrogation (0x4828f on astropnl.ast)
        play_sound("beep7.mac");
        open_astro();
        break;
      case 5:  // the library computer (0x55723 on compupnl.ast)
        play_sound("beep7.mac");
        if ((drop_title(), afu::bridge::begin_ship_room(comp_room, r, "compupnl.ast"))) {
          if (afu::bridge::open_computer(comp, r, computer_db, host.computer)) {
            host.ship_hold = true;
            bridge.hover = -1;
            bridge.status.clear();
          } else {
            afu::bridge::end_ship_room(comp_room, r);
          }
        }
        break;
      case 7: play_sound("tactical.mac"); combat_pending = true; break;
      case 0x30: {  // the conference lounge (0x5fe31 screen 4)
        play_sound("dooropen.rac");
        door(bridge.lounge_door, 1);
        const auto ids = screen_objects(4);
        door_closing = bridge.lounge_door;
        if (ids.empty()) {
          say("The room is empty.", 0xfe, 0, 0xa4);
          break;
        }
        BridgeMenu m{3, 10, 100, {}, ids};
        for (std::int32_t id : ids) m.items.push_back(host.object_name(id));
        bmenu = m;
        break;
      }
      case 0x31:  // the turbolift: Transporter, Engineering, Holodeck (table 0x160c98)
        play_sound("dooropen.rac");
        door(bridge.lift_door, 1);
        door_closing = bridge.lift_door;
        bmenu = BridgeMenu{1, 0x1bf, 0x55, {"Transporter", "Engineering", "Holodeck"}, {1, 9, 10}};
        break;
      case 0x32: {  // replay a conversation (0x60d19): the last nine, newest first
        play_sound("advice.mac");
        const int n = host.replay_count();
        if (n == 0) {
          say("No records", -1, -1, -1);
          break;
        }
        BridgeMenu m{4, 10, 10, {afu::language::pack.get("Previous conversation")}, {0}};
        for (int k = 1; k < n; ++k) {
          m.items.push_back(afu::language::pack.get("Conversation") + " " + std::to_string(k));
          m.values.push_back(k);
        }
        bmenu = m;
        break;
      }
      default:  // talk to a crew member
        if (spot.object) bridge_talk(spot.object);
        break;
    }
  };
  auto any_release = [&](int x, int y, bool inventory_drop = false) {
    if (ship) {
      if (tp.open) afu::bridge::transporter_release(tp, r, x, y);
      return;
    }
    if (tric.open) { tricorder_release(tric); return; }
    if (host.keys_blocked) return;  // the away screen's window is shut off (0x3b38c)
    if (computer_down) {
      computer_down = false;
      if (x >= 0 && x <= 0x2d && y >= 0x1a5 && y <= 0x1df && !host.runner.busy()) {
        open_menu();
        menu_sync();
      }
      return;
    }
    const int who = host.current_person();
    if (pressed_on >= 0) {
      const std::int32_t a = pressed_on;
      pressed_on = -1;
      drag_icon.reset();
      if (host.runner.busy()) return;
      if (inventory_drop || (x > 0xf2 && x < 0x279 && y > 0x1ab && y < 0x1da)) {  // dropped on the item slots: take it
        host.click_with_line(afu::script::kGet, a, who, x, y, -1, afu::script::kGet, -1);
        return;
      }
      if (y >= 400) return;
      const std::int32_t b = host.object_at(x - 1, y - 1, panel && panel->mode == Mode::Use && held < 0, held >= 0);
      if (b < 0) return;
      host.click_with_line(afu::script::kUse, a, who, x, y, b == a ? -1 : b, afu::script::kUse, -1, true);
      return;
    }
    // the item picked up from this slot, button up on it: the item is used by itself
    if (const int slot = slot_at(x, y); slot >= 0 && held >= 0 && item_ids[std::size_t(slot)] == held && !host.runner.busy())
      host.click(afu::script::kUse, held, who, -1, -1);
  };
  auto answer_choice = [&](int pick) {
    if (pick < 0) return;
    host.runner.answer(pick);
    cbox.reset();
  };
  auto choice_key = [&](int digit) {
    if (!drag && cbox && host.runner.menu()) answer_choice(choice_shortcut(*cbox, digit));
  };
  auto communicator = [&] {
    if (!host.comm_enabled) return;
    if (sounds) sounds->play_file("combadge.rac", 0, 0x7fff);
    held = -1;
    ask_icon = make_static(r, icon_file(r, 0x7002), 297 + 28, 233 + 54);
    if (ask_icon) {
      Room scratch;
      scratch.clock = r.room.clock;
      scratch.actors.push_back(std::move(*ask_icon));
      update(scratch, *r.bank);
      ask_icon = std::move(scratch.actors[0]);
    }
    asking_ship = true;
  };
  auto item_click = [&](int item) {
    const int who = host.current_person();
    if (held == item) held = -1;
    else if (held < 0 && panel->mode == Mode::Look && item == 0x7001) open_tricorder(0x8000);
    else if (held < 0 && panel->mode != Mode::Look) {
      held = item;
      panel->mode = Mode::Use;
    } else if (held >= 0 && panel->mode == Mode::Use) {
      status = use_text(held, item);
      host.click_with_line(afu::script::kUse, item, who, -1, -1, held, afu::script::kUse, held, true, false);
      using_item = held;
    } else {
      host.click_with_line(afu::script::kLook, item, who, -1, -1, -1, afu::script::kLook, -1, false, false);
    }
  };
  auto any_click = [&](int x, int y) {
    if (host.runner.line()) { end_line(); return; }
    if (host.runner.menu()) {  // only the choice list answers
      if (cbox) {
        const int pick = afu::away::choice_box_press(*cbox, x, y);
        if (pick == -2) play_sound("softbop.mac");
        else answer_choice(pick);
      }
      return;
    }
    if (host.runner.asked()) {  // only its buttons answer
      for (std::size_t k = 0; k < req_boxes.size(); ++k)
        if (x >= req_boxes[k][0] && x < req_boxes[k][2] && y >= req_boxes[k][1] && y < req_boxes[k][3]) {
          host.runner.answer(int(k));
          req_icon.reset();
        }
      return;
    }
    if (ship) {
      if (host.runner.menu()) {
        for (std::size_t k = 0; k < menu_boxes.size(); ++k)
          if (x >= menu_boxes[k][0] && x < menu_boxes[k][2] && y >= menu_boxes[k][1] && y < menu_boxes[k][3]) host.runner.answer(int(k));
        return;
      }
      if (!host.runner.busy()) bridge_press(x, y);
      return;
    }
    if (tric.open) {
      std::string sound;
      if (!tricorder_press(tric, host.computer, computer_db, x, y, sound)) host.tricorder_pending = false;
      if (!sound.empty() && sounds) sounds->play_file(sound, 0, 0x7fff);
      return;
    }
    if (asking_ship) {  // only its buttons answer
      for (std::size_t k = 0; k < ask_boxes.size(); ++k)
        if (x >= ask_boxes[k][0] && x < ask_boxes[k][2] && y >= ask_boxes[k][1] && y < ask_boxes[k][3]) {
          asking_ship = false;
          if (k == 0) host.click(afu::script::kUse, 0x7002, host.current_person(), -1, -1);  // Hail
        }
      return;
    }
    // the picture and the panel are the away screen's window (0x20fd34), behind 0x20fd28: shut off
    // by 0x3b38c(1, ..) as a whole (keys_blocked)
    if (host.keys_blocked) return;
    if (y < 400) {
      if (x >= 0 && x < 640 && y >= 0) picture_press(x, y);
      return;
    }
    if (!panel || host.runner.busy()) return;
    if (x >= 0 && x <= 0x2d && y >= 0x1a5 && y <= 0x1df) {  // the computer button (0x39e0a): the pause menu when let go
      computer_down = true;
      return;
    }
    const int who = host.current_person();
    if (x >= 0x32 && x <= 0x62 && y >= 0x1aa && y <= 0x1dd) {  // the portrait: the next crew member
      next_crew();
      return;
    }
    if (x >= 0xbf && x <= 0xe7 && y >= 0x1ab && y <= 0x1da) {  // the communicator (0x38bf8)
      communicator();
      return;
    }
    if (crew_down(who)) return;
    if (const int slot = slot_at(x, y); slot >= 0) {  // 0x3928c
      item_click(item_ids[std::size_t(slot)]);
      return;
    }
    if (const int slot = phaser_slot_at(x, y); slot >= 0 && panel->has_phaser) {  // 0x38a00
      host.set_phaser_slot(slot);
      return;
    }
    if (y >= 0x1ab && y <= 0x1db && x >= 0x19d && x <= 0x1ce) {  // the item arrows (0x395ce / 0x39613)
      const bool left = x <= 0x1b5;
      if (left ? panel->left_lit : panel->right_lit) {
        if (sounds) sounds->play_file("softbop.mac", 0, 0x7fff);
        item_offset = std::max(0, item_offset + (left ? -1 : 1));
        fill_panel();
      }
      return;
    }
    const Mode before = panel->mode;
    click(*panel, x, y);
    if (panel->mode != before) set_mode(panel->mode);
  };
  // the right button cycles the modes: look -> use -> walk -> talk -> look (0x38fbd)
  auto right_click = [&] {
    if (!panel) return;
    switch (panel->mode) {
      case Mode::Look: set_mode(Mode::Use); break;
      case Mode::Use: set_mode(host.closeup() ? Mode::Talk : Mode::Walk); break;
      case Mode::Walk: set_mode(Mode::Talk); break;
      case Mode::Talk: set_mode(Mode::Look); break;
    }
    mode_command_probe();
  };
  int mouse_x = -1, mouse_y = -1;
  // for automatic checks: AFU_CLICK="ms,x,y;ms,x,y;..." clicks there after ms; AFU_SHOT="ms,file.bmp" saves the picture and quits
  struct Planned { int ms, x, y; };
  std::vector<Planned> planned;
  if (const char* c = SDL_getenv("AFU_CLICK"))
    for (const char* p = c; p && *p;) {
      Planned pl{};
      if (std::sscanf(p, "%d,%d,%d", &pl.ms, &pl.x, &pl.y) == 3) planned.push_back(pl);
      p = std::strchr(p, ';');
      if (p) ++p;
    }
  // Sweep driver (docs/agent-notes/sweep-plan.md, Phase 0.4): AFU_SWEEP=<file>, one step per line,
  // each run once the screen has settled (no script, no walk, no box); speech boxes are answered,
  // choices and question boxes take the next "answer" (else 0, and the options are logged so the
  // caller can fork). Steps (WHO = crew id, default the current person; OBJ / ITEM = object ids, hex):
  //   look|talk|use|get|walkto OBJ [WHO]   useon ITEM OBJ [WHO]   useself ITEM [WHO]   walk X Y [WHO]
  //   select WHO   answer N...   wait SECONDS   goto WORLD SCREEN [ENTRANCE]   click X Y   dclick X Y   rclick   key CH
  //   objects   state FILE [noplaces]   save FILE   shot FILE   limit SECONDS   home   end
  //   autowarp SECTOR SYSTEM PLANET KIND PLACE [SPEED]   press X Y / move X Y / release X Y (a drag)   pick N (row N of an open bridge menu, logged "SWEEP bmenu ..." when it opens; N past the end closes it)
  // Every step is logged "SWEEP <n> <step>"; a step that does not settle within the limit (game
  // seconds, default 120) logs "SWEEP stuck" with what is still going on and ends the run.
  struct SweepStep { std::string op; std::vector<std::string> a; std::string text; };
  std::vector<SweepStep> sweep;
  bool sweep_reloaded = false;  // a later session (beam-up, load): the steps were for the first one
  if (const char* sf = SDL_getenv("AFU_SWEEP"); sf && g.sessions > 0) {
    sweep_reloaded = true;
  } else if (sf) {
    std::ifstream in{fs::u8path(sf)};
    for (std::string line; std::getline(in, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (const auto h = line.find('#'); h != std::string::npos) line.erase(h);
      std::istringstream ls(line);
      SweepStep st;
      st.text = line;
      if (!(ls >> st.op)) continue;
      for (std::string w; ls >> w;) st.a.push_back(w);
      sweep.push_back(std::move(st));
    }
    if (sweep.empty()) log_line("SWEEP no steps in " + std::string(sf));
  }
  std::size_t sweep_at = 0;
  std::deque<int> sweep_answers;
  int sweep_calm = 0;                // loop turns in a row with nothing going on
  std::int32_t sweep_since = 0;      // game clock when the step began waiting to settle
  std::int32_t sweep_until = -1;     // "wait": the game clock to wait for
  std::int32_t sweep_limit = 120 * 0x123;
  int sweep_line_turns = 0;
  bool sweep_stuck_logged = false;
  bool sweep_begun = false;
  int sweep_home_world = -1, sweep_home_screen = -1;  // "home": where the run began
  int shot_ms = -1;
  struct PlannedAutowarp { long ms, code, speed; };
  std::vector<PlannedAutowarp> autowarps_at;  // tests: AFU_AUTOWARPAT="ms,code,speed;..."
  if (const char* c = SDL_getenv("AFU_AUTOWARPAT"))
    for (const char* p = c; p && *p;) {
      PlannedAutowarp a{};
      if (std::sscanf(p, "%ld,%ld,%ld", &a.ms, &a.code, &a.speed) == 3) autowarps_at.push_back(a);
      p = std::strchr(p, ';');
      if (p) ++p;
    }
  char shot_file[256] = {};
  if (const char* c = SDL_getenv("AFU_SHOT")) std::sscanf(c, "%d,%255s", &shot_ms, shot_file);
  int save_at_ms = -1;
  char save_at_file[256] = {};
  if (const char* c = SDL_getenv("AFU_SAVEAT")) std::sscanf(c, "%d,%255s", &save_at_ms, save_at_file);
  // AFU_SHOTS="prefix:ms,ms,...": pictures prefix_<ms>.bmp at those times, quits after the last
  std::vector<int> shots_at;
  std::string shots_prefix;
  if (const char* c = SDL_getenv("AFU_SHOTS")) {
    std::string v = c;
    const auto colon = v.find(':');
    shots_prefix = v.substr(0, colon);
    for (std::size_t p = colon + 1; p < v.size();) {
      shots_at.push_back(std::atoi(v.c_str() + p));
      const auto q = v.find(',', p);
      if (q == std::string::npos) break;
      p = q + 1;
    }
  }
  {  // after a load from the menu the tests' times go on from the first start
    if (!g.test_start) g.test_start = test_ticks();
    const int elapsed = int(test_ticks() - g.test_start);
    std::erase_if(planned, [&](const Planned& pl) { return pl.ms < elapsed; });
    std::erase_if(shots_at, [&](int ms) { return ms < elapsed; });
  }
  auto side_input = [&] {
    return av && !menu_open && !asking_ship && !tric.open && !host.runner.line() &&
           !host.runner.menu() && !host.runner.asked() && !drag;
  };
  auto wide_stations = [&] {
    return ship && art && number_font && g.display.enhanced() && g.graphics.wide_canvas &&
           g.graphics.side_controls && !ending && !end_room.on && layout.pad >= afu::sprite::Layout::kControlsPad;
  };
  auto configure_station = [&] {
    auto name = Stations::None;
    if (wide_stations() && !bridge.talk.on && arrival_frozen.empty()) {
      if (eng.open) name = Stations::Engineering;
      else if (astro.open) name = Stations::Astrogation;  // including the chart loading screen
      else if (comp.open) name = Stations::LibraryView;
      else if (holo.room.on && holo.phase >= 2) name = Stations::Holodeck;
      // (the wide Tactical station is built from the console's parts: not over another of the game's screens)
      else if (combat && combat_step == CombatStep::Running && combat->console()) name = Stations::Tactical;
    }
    station.configure(name,layout);
  };
  auto station_point = [&](int x,int y) {
    return station.view ? station.map(station.locate(layout,x,y)) : Stations::Point{x,y};
  };
  auto station_input = [&] {
    return station.view && !menu_open && !drag && !host.runner.line() && !host.runner.menu() &&
           !host.runner.asked() && !asking_ship && !bmenu;
  };
  auto ship_view = [&] {
    if (!ship || !art || !number_font || !g.display.enhanced() || !g.graphics.wide_canvas ||
        !g.graphics.side_controls || holo.phase || comp.open || astro.open ||
        eng.open || (combat && !bridge.talk.on) || ending || end_room.on || !arrival_frozen.empty()) return afu::sprite::ShipView{};
    return afu::sprite::ShipView::fit(layout,tp.open);
  };
  auto console_input = [&] {
    return sv && !bridge.talk.on && !replay_box && !bmenu && !menu_open && !asking_ship && !drag && !host.runner.busy() &&
           !host.runner.line() && !host.runner.menu() && !host.runner.asked();
  };
  auto console_point = [&](int x,int y) {
    if (!sv) return afu::sprite::ShipView::Point{x,y};
    return console.hit(sv.locate(layout,x,y)).original;
  };
  auto item_at = [&](View::Point pt) {
    const auto hit = sides.hit(pt);
    return hit.kind == Control::Item ? sides.at(display_order, hit.value) : -1;
  };
  auto side_ready = [&] {
    return side_input() && !host.runner.busy() && !host.keys_blocked && !crew_down(host.current_person());
  };
  auto right_press = [&](int x, int y) {
    const auto pt = av.locate(layout, x, y);
    if (av && pt.area != View::Area::Room) {
      if (side_ready() && sides.source < 0 && pressed_on < 0 && item_at(pt) >= 0) {
        // Inventory clicks only examine or use. Keep the room's four-mode cycle separate.
        set_mode(panel->mode == Mode::Look ? Mode::Use : Mode::Look);
        mode_command_probe();
      }
      return;
    }
    if (av || !layout.pad || layout.room(x, y)) right_click();
  };
  auto side_press = [&](View::Point pt) {
    sides.cancel();
    if (host.keys_blocked || host.runner.busy()) return;
    if (pt.area == View::Area::Room) return picture_press(pt.x, pt.y);
    const auto target = sides.hit(pt);
    switch (target.kind) {
      case Control::Crew:
        if (!crew_down(target.value)) {
          host.set_current_person(target.value);
          show_current();
        }
        break;
      case Control::Computer: computer_down = true; break;
      case Control::Hail: communicator(); break;
      case Control::Scroll: sides.scroll(target.value); break;
      case Control::Action: set_mode(Mode(target.value)); mode_command_probe(); break;
      case Control::Phaser: host.set_phaser_slot(target.value); break;
      case Control::Item:
        // Wait for button-up before running any item script. A drag to a
        // free slot only changes the layout, even in Look mode.
        if (!crew_down(host.current_person())) sides.press_item(target.value, pt);
        break;
      default: break;
    }
  };
  auto side_release = [&](View::Point pt) {
    const auto target = sides.hit(pt);
    sides.update_drag(pt, display_order, held);  // a fast drop may precede the next frame
    const int from = sides.source, item = sides.dragging;
    sides.cancel();
    if (computer_down) {
      computer_down = false;
      if (target.kind == Control::Computer && !host.runner.busy() && !host.keys_blocked) {
        open_menu();
        menu_sync();
      }
    } else if (pressed_on >= 0) {
      if (pt.area == View::Area::Room) any_release(pt.x, pt.y);
      else if (target.kind == Control::Item) any_release(-1, -1, true);
      else { pressed_on = -1; drag_icon.reset(); }
    } else if (from >= 0 && !host.runner.busy() && !host.keys_blocked && !crew_down(host.current_person())) {
      if (target.kind == Control::Item) {
        const int to = target.value, dest = sides.at(display_order, to);
        if (dest < 0) {
          const int src = item >= 0 ? from : held < 0 ? -1 :
              int(std::find(display_order.begin(), display_order.end(), held) - display_order.begin());
          if (sides.move(display_order, src, to)) {
            held = -1;
            fill_panel();
          }
        } else if (from == to) {
          if (item >= 0) return;  // dragging back to the source cancels the drag
          item_click(dest);
          if (held == dest && !host.runner.busy()) host.click(afu::script::kUse, dest, host.current_person(), -1, -1);
        } else if (item >= 0) {
          held = item;
          set_mode(Mode::Use);
          item_click(dest);
        }
      } else if (item >= 0 && pt.area == View::Area::Room) {
        held = item;
        set_mode(Mode::Use);
        picture_press(pt.x, pt.y);
      }
    }
  };
  // presses and releases go through the box dragging first
  auto press = [&](int x, int y) {
    if (station_input()) {
      const auto pt=station.locate(layout,x,y);
      const auto at=station.map(pt);
      if (eng.open) {
        if (at.x>=0) afu::engineering::mouse_down(eng,at.x,at.y);
        return;
      }
      if (comp.open) {
        int row=station.root_row(pt);
        if (row>=0) {
          bridge_press(60,64);
          if (row) bridge_press(60,64+23*row);
          return;
        }
        if (at.x>=217 && at.x<=274 && at.y>=412 && at.y<=468) {
          if (station.scroll_text(at.y<440?-1:1)) play_sound("softbop.mac");
          return;
        }
      }
      if (holo.phase==2) {
        const int pick=station.film_press(pt);
        if (pick==-2) { play_sound("softbop.mac");return; }
        if (pick>=0) { play_holofilm(pick);return; }
      }
      if (at.x>=0) bridge_press(at.x,at.y);
      return;
    }
    if (side_input()) return side_press(av.locate(layout,x,y));
    if (console_input()) {
      const auto at = console.press(sv.locate(layout,x,y),bridge,tp,r);
      if (at.x >= 0) bridge_press(at.x,at.y);
      return;
    }
    // The round scroll buttons overlap the right frame. Give them the press
    // before the border starts dragging the whole dialogue.
    if (!menu_open && cbox && cbox->expanded && cbox->overhang() && host.runner.menu() &&
        x >= cbox->up[0] && x <= cbox->up[2] && y >= cbox->up[1] && y <= cbox->down[3]) {
      any_click(x, y);
      return;
    }
    // Side strips accept floating controls only. Never send a margin click to
    // a room script, a panel, or the "click anywhere" speech handler.
    if (layout.pad && !layout.room(x, y)) {
      if (!layout.contains(x, y)) return;
      const auto hit = [&](const auto& b) { return x >= b[0] && y >= b[1] && x <= b[2] && y <= b[3]; };
      const auto on_arrows = [&](const auto& box) { return box && (hit(box->up) || hit(box->down)); };
      if (!std::any_of(frames.begin(), frames.end(), [&](const Frame& f) { return hit(f.r); }) &&
          !on_arrows(cbox) && !on_arrows(replay_box) && !on_arrows(holo.box)) return;
    }
    if (eng.open && !menu_open) {
      afu::engineering::mouse_down(eng, x, y);
      return;
    }
    if (!menu_open)
      for (auto f = frames.rbegin(); f != frames.rend(); ++f) {
        const auto& b = f->r;
        if (x < b[0] || x > b[2] || y < b[1] || y > b[3]) continue;
        const bool inner = x >= b[0] + f->left && x <= b[2] - f->right && y >= b[1] + f->top && y <= b[3] - f->bottom;
        if (!inner) {  // on the frame: the box follows the pointer until the button comes up
          drag = Drag{f->kind, b, x, y};
          return;
        }
        break;
      }
    any_click(x, y);
  };
  // the mouse wheel (enhanced star maps): the galaxy or sector chart nearer (up) or further (down)
  auto wheel = [&](float notches) {
    if (station_input() && notches!=0) {
      auto pt=station.locate(layout,mouse_x,mouse_y);
      int step=notches<0?1:-1;
      if (holo.phase==2) {
        if (pt.x>=0 && (station.view.ultra ? pt.x>=640&&pt.y<325 : pt.x<214)) station.film_scroll(step);
        return;
      }
      if (comp.open) {
        if (pt.x>=(station.branch?350:175)) station.scroll_text(step*3);
        else bridge_press(90,step>0?451:427);
        return;
      }
    }
    if (console_input() && notches != 0 && console.scroll(sv.locate(layout,mouse_x,mouse_y),notches < 0 ? 1 : -1)) return;
    if (side_input()) {
      const auto pt = av.locate(layout,mouse_x,mouse_y);
      if (pt.area == View::Area::Side && pt.x >= av.panel && (!av.wide() || pt.y < 506))
        sides.scroll(notches < 0 ? 1 : notches > 0 ? -1 : 0);
      return;
    }
    if (cbox && cbox->expanded && host.runner.menu()) {
      if (!drag) scroll_choices(*cbox, -notches);
      return;
    }
    if (!ship || !astro.open || !g.display.star_maps() || !g.display.settings().wheel_zoom || astro.view == 2) return;
    double& z = astro.enhance.zoom[astro.view == 0 ? 0 : 1];
    z = std::clamp(z * std::pow(0.88, double(notches)), 0.3, 2.0);
    if (std::abs(z - 1.0) < 0.03) z = 1.0;  // (back to the original's view)
  };
  auto release = [&](int x, int y) {
    if (station_input()) {
      station.release();
      const auto at=station_point(x,y);
      x=at.x;
      y=at.y;
    }
    if (side_input()) return side_release(av.locate(layout,x,y));
    if (sv && tp.open && !drag) {
      auto at = console_point(x,y);
      if (tp.lever_y >= 0) {
        afu::bridge::transporter_move(tp,r,at.x,at.y,true);
        tp.lever_y = -1;
      }
      afu::bridge::transporter_release(tp,r,at.x,at.y);
      return;
    }
    sides.cancel();
    astro_held = false;
    if (astro.open) afu::astro::astro_release(astro, x, y);  // (a press on the chart: its click, or the end of a drag)
    if (eng.open && !menu_open) {
      const int a = afu::engineering::mouse_up(eng, x, y);
      engine_voices();
      if (a == 1) close_engineering(0);
      if (a == 2) close_engineering(7);
      return;
    }
    if (!drag) {
      if (layout.pad && !layout.room(x, y) && !ship) {
        computer_down = false;
        pressed_on = -1;
        drag_icon.reset();
        if (tric.open) tricorder_release(tric);
      } else any_release(x, y);
      return;
    }
    const auto [dx, dy] = drag_delta(*drag, x, y);
    const int nx = drag->r[0] + dx, ny = drag->r[1] + dy;
    switch (drag->kind) {
      case Win::Speech:
        wide_speech = layout.pad ? std::optional<int>(nx) : std::nullopt;
        if (!layout.pad || (nx >= 23 && drag->r[2] + dx < 640)) speech_left = nx;
        speech_top = ny;
        break;
      case Win::ViewSpeech: view_speech_x = nx; view_speech_y = ny; view_moved = layout.pad != 0; break;
      case Win::Choice:
        choice_moved = true;
        if (cbox) { cbox->x = nx; cbox->y = ny; }
        [[fallthrough]];
      case Win::Replay:
        if (drag->kind == Win::Replay && replay_box) { replay_box->x = nx; replay_box->y = ny; }
        wide_choice = layout.pad ? std::optional<int>(nx) : std::nullopt;
        if (!layout.pad || (nx >= 0 && drag->r[2] + dx + 30 < 640)) choice_left = nx;
        choice_top = ny;
        break;
      case Win::Request:
        if (layout.pad && host.runner.asked()) req_dx = nx - host.runner.asked()->x;
        else req_dx += dx;
        req_dy += dy;
        break;
      case Win::Ask: ask_dx = layout.pad ? nx - 320 : ask_dx + dx; ask_dy += dy; break;
      case Win::Menu: if (bmenu) { bmenu->x = nx; bmenu->y = ny; bmenu->moved = true; } break;
      case Win::Holo: if (holo.box) { holo.box->x = nx; holo.box->y = ny; } break;  // (0x102f14 is put back after)
    }
    keep_positions();
    drag.reset();
  };
  // for checking effects against the original: AFU_FX="ms,phaser,shooter,target" or
  // "ms,beamin|beamout,id/id/..." runs the effect at ms; AFU_FXDUMP=prefix saves every changed
  // picture for 3 s after it as prefix_<game clock since the start>.bmp
  int fx_ms = -1;
  char fx_kind[16] = {}, fx_args[128] = {};
  if (const char* c = SDL_getenv("AFU_FX")) std::sscanf(c, "%d,%15[^,],%127s", &fx_ms, fx_kind, fx_args);
  const char* fx_dump = SDL_getenv("AFU_FXDUMP");
  // AFU_BEAM_DUMP=prefix captures the first 4 seconds at 24 fps from the GPU.
  // Separate the pad and away sequences when testing a complete trip.
  const char* beam_dump = SDL_getenv("AFU_BEAM_DUMP");
  int beam_frame = 0;
  std::int32_t fx_clock = -1;
  std::vector<std::uint32_t> last_dump;
  if (start_room == 1) open_transporter();  // 0x1319a: the room of the ship world +0x20 names
  // 0x1319a: back from the away loop with world +0x20 = 0xfe the game ends at once (0x146b8), before
  // the bridge or any of its triggers runs
  if ((start_room & 0xff) == 0xfe) end_game(start_room >> 8);
  if (const char* e = SDL_getenv("AFU_ENDGAME"); e && ship) end_game(std::atoi(e));  // tests: the end of the game n
  if (const char* e = SDL_getenv("AFU_AUTOWARP"); e && ship) {  // tests: "code,speed" as a script's autowarp
    long code = 0, speed = 0;
    std::sscanf(e, "%ld,%ld", &code, &speed);
    host.set_time(std::int32_t(code));
    host.set_global_210350(1);
    host.set_global_210354(std::int32_t(speed));
  }
  else if (start_room == 9) open_engineering();
  else if (start_room == 10) {
    holo.door = sounds ? sounds->play_file("holodoor.mac", 0, 0x7fff) : 0;
    holo.phase = 1;
  }
  if (beam_in) {  // 0x3bcf1(1): the team beams in (0x62be4), then the mission music (0x3b3d4)
    music_pending = false;
    oneshots.clear();
    std::vector<std::uint32_t> sprites;
    for (afu::script::Object* o : host.list_objects(0x7c)) {
      std::uint32_t h;
      std::memcpy(&h, &o->m[0xe8], 4);
      if (h) sprites.push_back(h);
    }
    const int arrival = host.current_screen();
    const bool effect = host.current_sector() != 6;  // 0x3bcf1(world +0x24 != 6)
    (void)arrival;  // (its start-up event was queued by the mission start's screen change; it runs after this)
    // world 6 (0x3bcf1(0), the shuttle): no beam-in, no mission music (0x3b3d4), the phaser setting kept
    if (effect)
      host.runner.post([&host, &music_pending, sprites] {
        host.f62be4(sprites, 0, 0);
        music_pending = true;
      });
  }
  // where combat leaves to: the bridge (0), engineering (9), the transporter room (1), the holodeck
  // (10); (n << 8) | 0xfe ends the game (n: which ending; 0x1fe the ship lost)
  after_combat = [&](int room) {
    if ((room & 0xff) == 0xfe) end_game(room >> 8);
    else if (room == 9) open_engineering();
    else if (room == 1) open_transporter();
    else if (room == 10) {
      holo.door = sounds ? sounds->play_file("holodoor.mac", 0, 0x7fff) : 0;
      holo.phase = 1;
    }
  };
  // the pause menu opens with Esc on the bridge (0x60fac: key 0x1b -> 0x1200d(1)) and the away screens
  // (0x38fbd); engineering (0x6abeb), astrogation, the computer, the holodeck and the transporter room
  // have their own loops that do not call it (checked in the emulator from slot 6)
  auto esc_pauses = [&] { return !(ship && (astro.open || eng.open || tp.open || comp.open || holo.phase != 0)); };
  watchdog->hold(false);
  while (running) {
    layout = g.display.layout();
    av = side_enabled() ? View::fit(layout) : View{};
    sv = ship_view();
    console.configure(sv,tp.open);
    if (!console_input()) console.close();
    if (!side_input()) sides.cancel();
    const auto hide_now = test_ticks();
    if (!g.graphics.hide_panels) auto_hide = {};
    else if (av) {
      // A panel comes when the pointer leaves the room on its side, unless a box or a menu is in use, and the
      // items stay while one is dragged.
      const int at = av.margin(layout, mouse_x);
      const bool open = side_input();
      auto_hide.step(double(hide_now - hide_clock), at == 0 && (open || !auto_hide.gone(0)),
                     (at == 1 && (open || !auto_hide.gone(1))) || sides.source >= 0);
      for (int k = 0; k < 2; ++k) av.slide[k] = auto_hide.slide(k, av.left);
    }
    hide_clock = hide_now;
    configure_station();
    if (astro.open && !station.view) layout.pad = 0;
    watchdog->beat(r.room.clock, host.runner.busy(), menu_open);
    if (static const char* tf = SDL_getenv("AFU_TESTFREEZE"); tf && g.test_start && test_ticks() - g.test_start > 2000) {
      // tests of the sweep tools: "wait" calls a script wait from this thread (the guard reports it),
      // "main" stops this loop (the watchdog reports it)
      if (std::string(tf) == "wait") { host.runner.wait_frame(); tf = nullptr; }
      else for (;;) SDL_Delay(100);
    }
    // tests: AFU_TACTICAL=ms opens tactical combat that long after the start (as the bridge's station does)
    if (static const char* ta = SDL_getenv("AFU_TACTICAL"); ta && g.test_start && test_ticks() - g.test_start > std::atoll(ta)) {
      ta = nullptr;
      if (!combat) combat_pending = true;
    }
    if (combat_pending && !combat) {
      start_combat();
      if (combat) combat_started_at = test_ticks();
    }
    combat_pending = false;
    if (combat) show_scout();
    // tests: AFU_COMBATGLSHOTS="prefix:ms,..." saves the window's enhanced picture that long into a battle
    if (static std::vector<int> gl_shots = [] {
          std::vector<int> v;
          if (const char* c = SDL_getenv("AFU_COMBATGLSHOTS"))
            for (const char* q = std::strchr(c, ':'); q; q = std::strchr(q + 1, ',')) v.push_back(std::atoi(q + 1));
          return v;
        }();
        combat && combat_started_at && !gl_shots.empty() && int(test_ticks() - combat_started_at) >= gl_shots.front()) {
      const std::string c = SDL_getenv("AFU_COMBATGLSHOTS");
      g.display.save_next(c.substr(0, c.find(':')) + "_" + std::to_string(gl_shots.front()) + ".bmp");
      gl_shots.erase(gl_shots.begin());
    }
    if (combat && combat_step == CombatStep::Conversation && !bridge.talk.on && !host.runner.busy() && !host.runner.line() &&
        !host.runner.menu()) {
      combat->answer(0);
      combat_step = CombatStep::Running;
      combat_next_frame = 0;
      host.ship_hold = true;
    }
    if (combat && combat_step == CombatStep::Engineering && host.ship && host.ship->game_over) {
      eng.open = false;
      combat->answer(0x1fe);
      combat_step = CombatStep::Running;
      combat_next_frame = 0;
    }
    const int now_ms = int(test_ticks() - g.test_start);
    if (static const char* capture = SDL_getenv("AFU_LAYER_SHOT"); capture && now_ms >= std::atoi(capture)) {
      if (const char* file = std::strchr(capture, ',')) g.display.save_next(file + 1);
      capture = nullptr;
    }
    if (combat && combat_step == CombatStep::Running) {  // combat's turn
      configure_station();
      combat->wide = station.active == Stations::Tactical;
      auto poll_combat = [&] {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
          if (e.type == SDL_EVENT_QUIT) running = false;
          else if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11) afu::platform::toggle_borderless(window, e.key.repeat);
          else {
            g.display.convert_event(e);
            if (combat->wide && combat->battle_frame() && combat->console() &&
                (e.type==SDL_EVENT_MOUSE_MOTION || e.type==SDL_EVENT_MOUSE_BUTTON_DOWN || e.type==SDL_EVENT_MOUSE_BUTTON_UP)) {
              auto& x=e.type==SDL_EVENT_MOUSE_MOTION ? e.motion.x : e.button.x;
              auto& y=e.type==SDL_EVENT_MOUSE_MOTION ? e.motion.y : e.button.y;
              mouse_x=int(std::floor(x));
              mouse_y=int(std::floor(y));
              auto at=combat->box() ? Stations::Point{std::clamp(mouse_x,0,639),std::clamp(mouse_y,0,479)}
                                    : station_point(mouse_x,mouse_y);  // (the quit box lies in the middle)
              if (at.x<0 && e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) continue;
              x=float(std::max(0,at.x));
              y=float(std::max(0,at.y));
            }
            combat->event(e);
          }
        }
      };
      poll_combat();
      while (running && test_ticks() < combat_next_frame) {
        // between the game's battle steps: the picture drawn again, part of the way to the last step
        // (smoothframes; the screen's vsync paces it, and at most one every 4 ms without one)
        const Uint64 t = test_ticks();
        // (only when a picture fits before the next step is due: the battle's own speed comes first)
        if (combat_smooth_from && g.display.smooth_combat() && t >= combat_last_between + 4 &&
            double(t) + combat_picture_ms + 1.0 < double(combat_next_frame)) {
          combat_last_between = t;
          const Uint64 began = SDL_GetTicksNS();
          g.display.present_combat_between(double(t - combat_smooth_from) / 50.0);
          combat_picture_ms = combat_picture_ms * 0.8 + double(SDL_GetTicksNS() - began) / 1e6 * 0.2;
          ++combat_stats.between;
        } else {
          SDL_Delay(1);
        }
        poll_combat();
      }
      if (!running) {
        combat.reset();  // stops the battle
        break;
      }
      switch (combat->resume()) {
        case CombatSession::Wait::Frame: {
          // (the frame may have changed the game's screen, to or from the console: the station follows at once)
          configure_station();
          combat->wide = station.active == Stations::Tactical;
          const bool wide=combat->wide && combat->battle_frame() && combat->console();
          if (wide) {
            battle_canvas.pixels=combat->indexed();
            layers.begin(battle_canvas,layout,battle_canvas.pixels);
            station.draw(layers,battle_canvas,*art,*number_font,font4?*font4:art->font,combat->station_page(),comp);
            layers.interface(battle_canvas);
            if (combat->box()) combat->draw_box(battle_canvas);
            combat->pointer(battle_canvas,mouse_x,mouse_y);
          }
          // the bridge's viewer as the ship goes to warp (cheap.pic): the live streaks there too
          const bool warp_viewer = combat->background() == "cheap.pic" && combat->indexed().size() == 640 * 480 &&
                                   combat->frame()[20 * 640 + 320] != 0 && g.display.enhanced() &&  // (not while the screen is still black)
                                   g.graphics.new_cutscenes && g.display.prepare_viewer("vwwarped.spr");
          if (warp_viewer) {
            if (viewer_opening.empty()) viewer_opening = afu::bridge::viewer_opening(*r.bank, viewer_box);
            battle_canvas.pixels = combat->indexed();
            layers.begin(battle_canvas, layout, battle_canvas.pixels);
            layers.viewer = {"vwwarped.spr", viewer_opening, viewer_box[0], viewer_box[1], viewer_box[2], viewer_box[3]};
            layers.interface(battle_canvas);
            combat->pointer(battle_canvas);
            const std::uint64_t at = SDL_GetTicksNS();
            if (at - star_travel_at > 500'000'000) star_travel = {};  // (it begins: at the pace the original shows)
            star_travel.speed = 5;
            star_travel.step(5, std::min(0.1, double(at - star_travel_at) / 1e9));
            star_travel_at = at;
            g.display.set_star_travel(star_travel);
          }
          g.display.present_combat(combat->frame().data(), warp_viewer ? nullptr : combat->scene(), combat->palette(),
                                   wide || warp_viewer ? &layers : nullptr);
          // Pace battle frames to ~20 FPS (original 1995 DOS speed where turn/steering step per frame),
          // while keeping UI/fade wait frames responsive at ~60 FPS.
          const Uint64 interval = warp_viewer ? 5 : combat->battle_frame() && !combat->box() ? 50 : 16;  // (the viewer's wait goes by the clock)
          const Uint64 now = test_ticks();
          combat_smooth_from = combat->battle_frame() && !combat->box() && !warp_viewer ? now : 0;
          if (combat->battle_frame() && !combat->box()) {  // a line in openafu.log every 10 s of battle: how it was shown
            ++combat_stats.steps;
            if (!combat_stats.since) combat_stats.since = now, combat_stats.cuts = g.display.combat_cuts();
            if (now - combat_stats.since >= 10000) {
              const double s = double(now - combat_stats.since) / 1000.0;
              char t[200];
              std::snprintf(t, sizeof t, "battle display: %.1f game steps/s, %.1f pictures/s (smooth motion %s), camera shot changes %ld",
                            combat_stats.steps / s, (combat_stats.steps + combat_stats.between) / s,
                            g.display.smooth_combat() ? "on" : "off", g.display.combat_cuts() - combat_stats.cuts);
              log_line(t);
              combat_stats = {};
            }
          }
          combat_last_between = now;
          combat_next_frame = (combat_next_frame > 0 && now < combat_next_frame + interval) ? combat_next_frame + interval : now + interval;
          continue;
        }
        case CombatSession::Wait::Film:
          film_by_name(combat->film_name());
          combat->answer(0);
          combat_next_frame = 0;
          continue;
        case CombatSession::Wait::Engineering:  // the room runs in this loop; close_engineering answers
          r.room.clock = std::int32_t(combat->clock());
          ticks_done = long(double(test_ticks() - start) * 72.8 / 1000.0);
          combat_step = CombatStep::Engineering;
          open_engineering();
          if (!eng.open) {  // it could not open: straight back
            combat->answer(7);
            combat_step = CombatStep::Running;
          }
          break;
        case CombatSession::Wait::Conversation:  // on the viewer, as on the bridge (0x63278)
          r.room.clock = std::int32_t(combat->clock());
          ticks_done = long(double(test_ticks() - start) * 72.8 / 1000.0);
          combat_step = CombatStep::Conversation;
          host.ship_hold = false;
          view_talk(combat->talk_object(), combat->talk_text());
          break;
        case CombatSession::Wait::Options:  // the F1 menu: shown below until it changes something or closes
          options_menu.show(combat->options_info(), combat->options_settings());
          combat->set_test_sink([&](const SDL_Event& e) { options_menu.event(e); });
          combat_step = CombatStep::Options;
          SDL_ShowCursor();
          continue;
        case CombatSession::Wait::Done:
          finish_combat();
          if (!running) break;
          continue;
      }
    }
    if (combat && combat_step == CombatStep::Options) {  // the battle paused under the F1 menu
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) running = false;
        else if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11) afu::platform::toggle_borderless(window, e.key.repeat);
        else {
          g.display.convert_event(e);
          options_menu.event(e);
        }
      }
      combat->poll_tests();
      if (!running) {
        g.display.set_overlay(nullptr, 0, 0);
        combat.reset();
        break;
      }
      if (options_menu.graphics_changed()) {  // a drawing switch: shown at once, remembered
        g.display.set_settings(g.graphics);
        host.tng_transporter = g.display.enhanced() && g.graphics.tng_transporter;
        host.tv_beam_sounds = g.display.enhanced() && g.graphics.transporter_sounds;
        remember_graphics();
        log_line("drawing: " + [] {
          std::string t;
          for (const auto& l : g.graphics.lines()) t += (t.empty() ? "" : ", ") + l;
          return t;
        }());
      }
      if (options_menu.changed() || !options_menu.open()) {  // combat applies it (and saves options.dat)
        combat->options_settings() = options_menu.settings();
        combat->set_options_open(options_menu.open());
        if (!options_menu.open()) {
          g.display.set_overlay(nullptr, 0, 0);
          menu_shown = ~0ull;
          combat->set_test_sink(nullptr);
          SDL_HideCursor();
        }
        combat_step = CombatStep::Running;
        combat_next_frame = 0;
        continue;
      }
      if (const std::uint32_t* menu = options_menu.picture(); menu && options_menu.version() != menu_shown) {
        g.display.set_overlay(menu, afu::platform::OptionsMenu::width(), afu::platform::OptionsMenu::height());
        menu_shown = options_menu.version();
      }
      if (!menu_shots.empty() && g.test_start && int(test_ticks() - g.test_start) >= menu_shots.front()) {
        g.display.save_next(menu_shots_prefix + "_" + std::to_string(menu_shots.front()) + ".bmp");
        menu_shots.erase(menu_shots.begin());
      }
      g.display.present_combat(combat->frame().data(), combat->scene(), combat->palette());
      SDL_Delay(15);
      continue;
    }
    if (fx_ms >= 0 && now_ms >= fx_ms && !host.runner.busy()) {
      fx_ms = -1;
      fx_clock = r.room.clock;
      std::vector<std::int32_t> ids;
      for (const char* p = fx_args; *p;) {
        ids.push_back(std::int32_t(std::strtol(p, nullptr, 16)));
        p = std::strpbrk(p, ",/");
        if (!p) break;
        ++p;
      }
      const std::string kind = fx_kind;
      host.runner.post([&host, kind, ids] {
        if (kind == "phaser" && ids.size() >= 2) {
          auto* a = host.object_find(ids[0]);
          auto* b = host.object_find(ids[1]);
          if (a && b) host.fab55e(a, *b);
        } else {
          std::vector<std::uint32_t> sprites;
          for (std::int32_t id : ids)
            if (auto* o = host.object_find(id)) { std::uint32_t h; std::memcpy(&h, &o->m[0xe8], 4); sprites.push_back(h); }
          host.f62be4(sprites, kind == "beamout", 0);
        }
      });
    }
    if (fx_dump && fx_clock >= 0) {
      if (r.room.clock - fx_clock > 3 * 291) running = false;
      else if (rgb != last_dump) {
        last_dump = rgb;
        SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb.data(), 640 * 4);
        SDL_SaveBMP(surf, (std::string(fx_dump) + "_" + std::to_string(r.room.clock - fx_clock) + ".bmp").c_str());
        SDL_DestroySurface(surf);
      }
    }
    for (auto& pl : planned)
      if (pl.ms >= 0 && now_ms >= pl.ms) {  // x+1000: only moves the mouse there
        if (pl.x < 3000) {
          mouse_x = pl.x % 1000;
          mouse_y = pl.y;
        }
        if (pl.x >= 6000) {  // tests: 6000 + n turns the mouse wheel by y - 100 notches
          if (menu_open) scroll_slots(menu, float(100 - pl.y));
          else wheel(float(pl.y - 100));
        } else if (pl.x >= 4000) {  // tests: x + 4000 presses the button there, x + 5000 lets it go there
          mouse_x = pl.x % 1000;
          mouse_y = pl.y;
          if (pl.x < 5000) press(mouse_x, mouse_y);
          else release(mouse_x, mouse_y);
        } else if (pl.x >= 3000) {  // x + 3000: a key (ASCII: 27 Esc, 8 backspace, 13 Enter, letters)
          const int ch = pl.x - 3000;
          if (menu_open) menu_act(pause_menu_key(menu, ch));
          else if (ch == 27 && console.close()) {}
          else if (ch >= '0' && ch <= '9') choice_key(ch - '0');
          else if (ch == 27 && esc_pauses() && !host.runner.busy() && !host.keys_blocked && !asking_ship && !tric.open) open_menu();
          menu_sync();
        } else if (menu_open && pl.x < 1000) {
          mouse_x = pl.x;
          mouse_y = pl.y;
          menu_act(pause_menu_press(menu, r, pl.x, pl.y, menu_clock));
          menu_act(pause_menu_release(menu, pl.x, pl.y));
          menu_sync();
        } else if (pl.x >= 2000) { if (!host.keys_blocked) right_press(mouse_x, mouse_y); }  // x + 2000: a right click
        else if (pl.x < 1000) { press(pl.x, pl.y); release(pl.x, pl.y); }
        pl.ms = -1;
      }
    if (sweep_reloaded) {  // the run went on in a new session (a beam-up): 5 s of it, then the end
      // AFU_SWEEP_AFTER=seconds (default 5) of it, its lines answered; AFU_SWEEP_AFTERSAVE=file: a save at its end
      static std::int32_t reload_clock = r.room.clock;
      static const double after = SDL_getenv("AFU_SWEEP_AFTER") ? std::atof(SDL_getenv("AFU_SWEEP_AFTER")) : 5.0;
      static int line_turns = 0;
      if (after > 5.0 && host.runner.line()) {
        if (++line_turns > 2) { end_line(); line_turns = 0; }
      }
      if (r.room.clock - reload_clock > std::int32_t(after * 0x123) &&
          (after <= 5.0 || !host.runner.busy() || r.room.clock - reload_clock > std::int32_t((after + 60) * 0x123))) {
        if (const char* f = SDL_getenv("AFU_SWEEP_AFTERSAVE")) {
          if (ship) host.sensor_block = afu::bridge::build_sensor_block(bridge.records);
          const auto bytes = host.save_file();
          if (std::ofstream out{fs::u8path(f), std::ios::binary}; out) out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
          log_line(std::string("SWEEP saved ") + f + " (world " + std::to_string(host.current_sector()) + " screen " + std::to_string(host.current_screen()) + ")");
        }
        log_line(std::string("SWEEP done (the session was reloaded: ") + (ship ? "the ship" : "a save") +
                 (host.runner.busy() ? ", a script still running" : "") + ")");
        sweep_reloaded = false;
        running = false;
      }
    }
    // the driver's clock: the game's, and real time (in clock units) while the game's stands still (the pause
    // menu, space combat), so that waits and limits still end there
    static std::int32_t drv_clock = 0, drv_room = r.room.clock;
    static Uint64 drv_real = test_ticks();
    {
      const Uint64 now_real = test_ticks();
      const std::int32_t d = r.room.clock - drv_room;
      drv_clock += d > 0 ? d : std::int32_t((now_real - drv_real) * 0x123 / 1000);
      drv_room = r.room.clock;
      drv_real = now_real;
    }
    if (sweep_at < sweep.size() || (!sweep.empty() && sweep_at == sweep.size())) {
      auto num = [](const std::string& v) { return std::int32_t(std::strtol(v.c_str(), nullptr, 0)); };
      auto hexid = [](const std::string& v) { return std::int32_t(std::strtol(v.c_str(), nullptr, 16)); };
      if (!sweep_begun) {
        sweep_begun = true;
        sweep_since = drv_clock;
      }
      // boxes are answered
      if (host.runner.line()) {
        if (++sweep_line_turns > 2) { end_line(); sweep_line_turns = 0; }
      } else {
        sweep_line_turns = 0;
      }
      auto pick = [&](const std::vector<std::string>& options, const char* kind) {
        // a given answer, else the next option of a box already seen (a menu that comes back after each
        // answer is walked through, which ends with its way out), else the first
        static std::map<std::string, int> seen;
        std::string key = kind;
        for (const auto& o : options) key += "|" + o;
        int k = seen[key]++ % int(std::max<std::size_t>(options.size(), 1));
        if (!sweep_answers.empty()) { k = sweep_answers.front(); sweep_answers.pop_front(); }
        if (k >= int(options.size())) k = int(options.size()) - 1;
        std::string t = "SWEEP " + std::string(kind) + " " + std::to_string(options.size()) + " options, picked " + std::to_string(k) + ":";
        for (const auto& o : options) t += " | " + o.substr(0, 50);
        log_line(t);
        return std::max(k, 0);
      };
      if (const auto* m = host.runner.menu()) {
        // Input tests can leave choices for AFU_CLICK while the driver skips spoken lines.
        if (!SDL_getenv("AFU_SWEEP_MANUAL_CHOICES")) answer_choice(pick(*m, "choice"));
      } else if (const auto* q = host.runner.asked()) { host.runner.answer(pick(q->buttons, "request")); req_icon.reset(); }
      static int tric_turns = 0;  // (the script that opened it may wait for it: closed after a few turns)
      tric_turns = tric.open ? tric_turns + 1 : 0;
      if (tric.open && (!host.runner.busy() || tric_turns > 8)) { tric.open = false; host.tricorder_pending = false; log_line("SWEEP tricorder closed"); }
      // a sound picture (0x23b58) plays in real time whatever AFU_SPEED is: after 20 s of the game clock with a
      // script busy and nothing on screen to answer, Esc, as a player would (it only ends a sound picture)
      static std::int32_t busy_since = -1;
      const bool waiting = host.runner.busy() && !host.runner.line() && !host.runner.menu() && !host.runner.asked();
      if (!waiting) busy_since = -1;
      else if (busy_since < 0) busy_since = drv_clock;
      else if (drv_clock - busy_since > 20 * 0x123) {
        if (!host.escape_pressed) log_line("SWEEP Esc (script busy 20 s)");
        host.escape_pressed = true;
        busy_since = drv_clock;
      }
      if (asking_ship) { asking_ship = false; log_line("SWEEP contact-the-ship box closed"); }
      {  // a bridge menu (0x1da38) is left open for a "pick" step; its options are logged once each time it opens
        static std::string shown;
        std::string t;
        if (bmenu) {
          t = "SWEEP bmenu kind " + std::to_string(bmenu->kind) + ", " + std::to_string(bmenu->items.size()) + " options:";
          for (const auto& o : bmenu->items) t += " | " + o.substr(0, 50);
        }
        if (t != shown && !t.empty()) log_line(t);
        shown = t;
      }
      bool walking = false;
      for (const Actor& a : r.room.actors) walking = walking || (a.path && a.object >= 0);
      // (an open pause menu is settled too: the game stands still under it and the next step answers it)
      const bool calm = menu_open || (!host.runner.busy() && !host.screen_changed && !host.to_ship && !walking && !tric.open &&
                                      !host.runner.line() && !host.runner.menu() && !host.runner.asked());
      sweep_calm = calm ? sweep_calm + 1 : 0;
      if (sweep_until >= 0) {
        if (drv_clock - sweep_until >= 0) { sweep_until = -1; sweep_since = drv_clock; }
      } else if (sweep_calm >= 4) {
        sweep_calm = 0;
        sweep_since = drv_clock;
        sweep_stuck_logged = false;
        if (sweep_at == sweep.size()) {
          log_line("SWEEP done");
          sweep_at++;
          running = false;
        } else {
          const SweepStep& st = sweep[sweep_at++];
          log_line("SWEEP " + std::to_string(sweep_at) + " " + st.text);
          if (sweep_home_screen == -1) {  // (where the first step runs: after AFU_GOTO, which runs as a script)
            sweep_home_world = host.current_sector();
            sweep_home_screen = host.current_screen();
          }
          const auto& A = st.a;
          auto who_at = [&](std::size_t i) { return A.size() > i ? hexid(A[i]) : host.current_person(); };
          auto obj_xy = [&](std::int32_t id, int& x, int& y) {
            x = y = -1;
            if (afu::script::Object* o = host.object_find(id)) {
              x = r32o(o->m, afu::script::obj::kWorldX);
              y = r32o(o->m, afu::script::obj::kWorldY) - std::int16_t(r32o(o->m, 0x40) & 0xffff) / 2;
            }
          };
          int x = -1, y = -1;
          using namespace afu::script;
          // an event is done by the current person (0x37f93 sets world +8 from 0x20fda4): a step naming
          // someone makes them current first, as the player switching to them would; one who is down
          // or not in the team cannot act (picture_press)
          static const std::set<std::string> kActs = {"look", "talk", "use", "get", "walkto", "useon", "useself", "walk"};
          bool can_act = true;
          if (kActs.count(st.op) && !ship) {
            const std::size_t wi = (st.op == "useon" || st.op == "walk") ? 2 : 1;
            const std::int32_t who = who_at(wi);
            bool in_team = false;
            for (afu::script::Object* m : host.away_team()) in_team = in_team || r32o(m->m, afu::script::obj::kId) == who;
            if (!in_team || crew_down(who)) {
              log_line("SWEEP skip: " + host.object_name(who) + (in_team ? " is down" : " is not in the team"));
              can_act = false;
            } else if (who != host.current_person()) {
              host.set_current_person(who);
              host.panel_changed = true;
            }
          }
          if (!can_act) {
          } else if ((st.op == "look" || st.op == "talk" || st.op == "use" || st.op == "get" || st.op == "walkto") && !A.empty()) {
            const std::int32_t id = hexid(A[0]), who = who_at(1);
            obj_xy(id, x, y);
            afu::script::Object* t = host.object_find(id);
            const bool square = t && t->m[0xc9] == 2;
            if (st.op == "look") {
              if (host.closeup() && square) host.click(kUse, id, who, x, y, -1, true);
              else host.click_with_line(kLook, id, who, x, y, -1, kLook, -1);
            } else if (st.op == "talk") host.click_with_line(kTalk, id, who, x, y, -1, kTalk, -1);
            else if (st.op == "use") {
              if (host.closeup() && square) host.click_with_line(kUse, id, who, x, y, id, kUse, -1);
              else host.click_with_line(kUse, id, who, x, y, -1, kUse, -1, true);
            } else if (st.op == "get") host.click_with_line(kGet, id, who, x, y, -1, kGet, -1);
            else host.click_with_line(kWalk, id, who, x - 1, y - 1, -1, kWalk, -1);
          } else if (st.op == "useon" && A.size() >= 2) {
            const std::int32_t item = hexid(A[0]), id = hexid(A[1]), who = who_at(2);
            obj_xy(id, x, y);
            host.click_with_line(kUse, id, who, x, y, item, kUse, item, true);
          } else if (st.op == "useself" && !A.empty()) {
            host.click(kUse, hexid(A[0]), who_at(1), -1, -1);
          } else if (st.op == "walk" && A.size() >= 2) {
            host.click_with_line(kWalk, -1, who_at(2), num(A[0]), num(A[1]), -1, kWalk, -1);
          } else if (st.op == "select" && !A.empty()) {
            host.set_current_person(hexid(A[0]));
          } else if (st.op == "answer") {
            for (const auto& v : A) sweep_answers.push_back(num(v));
          } else if (st.op == "wait" && !A.empty()) {
            sweep_until = drv_clock + std::int32_t(std::atof(A[0].c_str()) * 0x123);
          } else if (st.op == "limit" && !A.empty()) {
            sweep_limit = std::int32_t(std::atof(A[0].c_str()) * 0x123);
          } else if (st.op == "goto" && A.size() >= 2) {
            host.set_world_i32(0x24, num(A[0]));
            if (A.size() >= 3) host.set_world_i32(0x28, num(A[2]));
            host.runner.post([&host, sc = num(A[1])] { host.change_screen(sc, 0); });
          } else if ((st.op == "click" || st.op == "dclick") && A.size() >= 2) {  // dclick: twice on the same clock
            mouse_x = num(A[0]);
            mouse_y = num(A[1]);
            if (menu_open) {  // the pause menu takes the click (as AFU_CLICK's)
              menu_act(pause_menu_press(menu, r, mouse_x, mouse_y, menu_clock));
              menu_act(pause_menu_release(menu, mouse_x, mouse_y));
              menu_sync();
            } else {
              press(mouse_x, mouse_y);
              release(mouse_x, mouse_y);
            }
            if (st.op == "dclick" && !menu_open) {
              press(mouse_x, mouse_y);
              release(mouse_x, mouse_y);
            }
          } else if (st.op == "pick" && !A.empty()) {  // row N of an open bridge menu (beyond the last: outside it)
            const std::size_t k = std::size_t(num(A[0]));
            if (!bmenu) log_line("SWEEP pick: no menu open");
            else {
              if (k < bmenu_boxes.size()) {
                mouse_x = (bmenu_boxes[k][0] + bmenu_boxes[k][2]) / 2;
                mouse_y = (bmenu_boxes[k][1] + bmenu_boxes[k][3]) / 2;
              } else {
                mouse_x = 639;
                mouse_y = 0;
              }
              press(mouse_x, mouse_y);
              release(mouse_x, mouse_y);
            }
          } else if ((st.op == "press" || st.op == "move" || st.op == "release") && A.size() >= 2) {  // a drag, in parts
            mouse_x = num(A[0]);
            mouse_y = num(A[1]);
            if (st.op == "press") press(mouse_x, mouse_y);
            else if (st.op == "release") release(mouse_x, mouse_y);
          } else if (st.op == "autowarp" && A.size() >= 5) {  // a script's autowarp to any place (0x210344..: 5 shorts)
            for (int j = 0; j < 5; ++j) host.autowarp_target[std::size_t(j)] = std::int16_t(num(A[std::size_t(j)]));
            host.set_global_210350(1);
            host.set_global_210354(A.size() > 5 ? num(A[5]) : 900);
          } else if (st.op == "rclick") {
            if (!host.keys_blocked) right_press(mouse_x, mouse_y);
          } else if (st.op == "key" && !A.empty()) {
            const int ch = num(A[0]);
            if (menu_open) menu_act(pause_menu_key(menu, ch));
            else if (ch == 27 && esc_pauses() && !host.runner.busy() && !host.keys_blocked && !asking_ship && !tric.open) open_menu();
            menu_sync();
          } else if (st.op == "objects") {
            for (const std::string& o : host.sweep_objects()) log_line("SWEEP obj " + o);
          } else if (st.op == "state" && !A.empty()) {
            if (std::ofstream out{fs::u8path(A[0])}; out) out << host.state_dump(!(A.size() > 1 && A[1] == "noplaces"));
          } else if (st.op == "save" && !A.empty()) {
            if (ship) host.sensor_block = afu::bridge::build_sensor_block(bridge.records);
            const auto bytes = host.save_file();
            if (std::ofstream out{fs::u8path(A[0]), std::ios::binary}; out) out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
          } else if (st.op == "shot" && !A.empty()) {
            SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb.data(), 640 * 4);
            SDL_SaveBMP(surf, A[0].c_str());
            SDL_DestroySurface(surf);
          } else if (st.op == "home") {  // back to where the run began, if a step went elsewhere
            if (!ship && (host.current_sector() != sweep_home_world || host.current_screen() != sweep_home_screen)) {
              log_line("SWEEP home from world " + std::to_string(host.current_sector()) + " screen " + std::to_string(host.current_screen()));
              host.set_world_i32(0x24, sweep_home_world);
              host.set_world_i32(0x28, 0);
              host.runner.post([&host, sc = sweep_home_screen] { host.change_screen(sc, 0); });  // (a script's place)
            }
          } else if (st.op == "end") {
            sweep_at = sweep.size();
          } else {
            log_line("SWEEP bad step: " + st.text);
          }
        }
      } else if (drv_clock - sweep_since > sweep_limit && !sweep_stuck_logged) {
        sweep_stuck_logged = true;
        log_line(std::string("SWEEP stuck (step ") + std::to_string(sweep_at) + "): script " + (host.runner.busy() ? "busy" : "idle") +
                 (walking ? ", walking" : "") + (host.screen_changed ? ", screen change pending" : "") +
                 (host.runner.line() ? ", line up" : "") + (menu_open ? ", menu open" : "") + (tric.open ? ", tricorder open" : "") + "; run ended");
        running = false;
      }
    }
    if (save_at_ms >= 0 && now_ms >= save_at_ms && !host.runner.busy()) {  // tests: AFU_SAVEAT="ms,file"
      save_at_ms = -1;
      if (ship) host.sensor_block = afu::bridge::build_sensor_block(bridge.records);
      const auto bytes = host.save_file();
      if (std::FILE* f = std::fopen(save_at_file, "wb")) { std::fwrite(bytes.data(), 1, bytes.size(), f); std::fclose(f); }
    }
    while (!shots_at.empty() && now_ms >= shots_at.front()) {
      SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb.data(), 640 * 4);
      SDL_SaveBMP(surf, (shots_prefix + "_" + std::to_string(shots_at.front()) + ".bmp").c_str());
      if (SDL_getenv("AFU_GLSHOTS")) g.display.save_next(shots_prefix + "_" + std::to_string(shots_at.front()) + "_window.bmp");  // tests: also the finished picture of the window
      SDL_DestroySurface(surf);
      if (SDL_getenv("AFU_SHOTIDX"))  // tests: the colour numbers and the colours too
        if (std::FILE* f = std::fopen((shots_prefix + "_" + std::to_string(shots_at.front()) + ".idx").c_str(), "wb")) {
          std::fwrite(canvas.pixels.data(), 1, canvas.pixels.size(), f);
          std::fwrite(&r.palette, 1, sizeof r.palette, f);
          std::fclose(f);
        }
      shots_at.erase(shots_at.begin());
      if (shots_at.empty()) running = false;
    }
    if (!autowarps_at.empty() && now_ms >= autowarps_at.front().ms) {
      host.set_time(std::int32_t(autowarps_at.front().code));
      host.set_global_210350(1);
      host.set_global_210354(std::int32_t(autowarps_at.front().speed));
      autowarps_at.erase(autowarps_at.begin());
      log_line("test: autowarp asked");
    }
    if (shot_ms >= 0 && now_ms >= shot_ms) {
      SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb.data(), 640 * 4);
      SDL_SaveBMP(surf, shot_file);
      SDL_DestroySurface(surf);
      running = false;
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (menu_open) {  // the menu has the keys and the mouse (0x1be4d)
        float x = 0, y = 0;
        switch (e.type) {
          case SDL_EVENT_QUIT: running = false; break;
          case SDL_EVENT_KEY_DOWN:
            if (e.key.key == SDLK_F11) afu::platform::toggle_borderless(window, e.key.repeat);
            else if (e.key.key == SDLK_HOME || e.key.key == SDLK_END)
              scroll_slots(menu, float(menu.names.size()) * (e.key.key == SDLK_HOME ? -1 : 1));
            else if (e.key.key == SDLK_PAGEUP || e.key.key == SDLK_PAGEDOWN)
              scroll_slots(menu, e.key.key == SDLK_PAGEUP ? -9.f : 9.f);
            else if (e.key.key == SDLK_ESCAPE) menu_act(pause_menu_key(menu, 27));
            else if (e.key.key == SDLK_BACKSPACE) menu_act(pause_menu_key(menu, 8));
            else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) menu_act(pause_menu_key(menu, 13));
            break;
          case SDL_EVENT_MOUSE_WHEEL:
            scroll_slots(menu, e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? e.wheel.y : -e.wheel.y);
            break;
          case SDL_EVENT_TEXT_INPUT:
            for (const char* t = e.text.text; t && *t; ++t)
              if (static_cast<unsigned char>(*t) < 0x80) menu_act(pause_menu_key(menu, *t));
            break;
          case SDL_EVENT_MOUSE_BUTTON_DOWN:
          case SDL_EVENT_MOUSE_BUTTON_UP:
            g.display.to_game(e.button.x, e.button.y, x, y);
            if (e.button.button != SDL_BUTTON_LEFT) break;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
              menu_mouse_down = true;
              menu_act(pause_menu_press(menu, r, int(x), int(y), menu_clock));
            } else {
              menu_mouse_down = false;
              menu_act(pause_menu_release(menu, int(x), int(y)));
            }
            break;
          case SDL_EVENT_MOUSE_MOTION:
            g.display.to_game(e.motion.x, e.motion.y, x, y);
            mouse_x = int(x);
            mouse_y = int(y);
            if (menu_mouse_down && menu.state == 4) set_volume_at(menu, mouse_x, mouse_y);
            break;
          default: break;
        }
        menu_sync();
        continue;
      }
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F12) {  // a snapshot for a bug report (not in the original)
        if (ship) host.sensor_block = afu::bridge::build_sensor_block(bridge.records);
        const auto bytes = host.save_file();
        std::error_code ec;
        fs::create_directories(base / "save", ec);
        char name[64];
        std::snprintf(name, sizeof name, "f12-%llu", static_cast<unsigned long long>(SDL_GetTicks() / 1000));
        const fs::path sav = base / "save" / (std::string(name) + ".sav");
        if (std::ofstream out(sav, std::ios::binary); out) out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        SDL_Surface* surf = SDL_CreateSurfaceFrom(640, 480, SDL_PIXELFORMAT_XRGB8888, rgb.data(), 640 * 4);
        SDL_SaveBMP(surf, (base / "save" / (std::string(name) + ".bmp")).string().c_str());
        SDL_DestroySurface(surf);
        log_line("F12: snapshot " + sav.filename().string() + (host.runner.busy() ? " (a script was running)" : ""));
        // what the engine dropped or could not do so far this session (sweep: loud failures)
        if (std::ofstream txt(base / "save" / (std::string(name) + ".txt")); txt) {
          txt << "world " << host.current_sector() << " screen " << host.current_screen() << (host.runner.busy() ? " (a script was running)" : "") << "\n";
          for (const auto& u : host.unhandled) txt << "UNHANDLED " << u << "\n";
        }
        notice = afu::language::game_letters(afu::language::ui("Snapshot saved for a bug report."));
        notice_until = r.room.clock + 0x123;
        continue;
      }
      switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_KEY_DOWN: {
          // In DOS (int 16h), modifier keys on their own and modern media/volume/system keys never
          // produce a BIOS keystroke; ignore them so Shift (speed-walk) and volume keys don't skip lines.
          auto is_game_key = [](SDL_Scancode sc, SDL_Keycode key) {
            switch (sc) {
              case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT:
              case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL:
              case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT:
              case SDL_SCANCODE_LGUI: case SDL_SCANCODE_RGUI:
              case SDL_SCANCODE_CAPSLOCK: case SDL_SCANCODE_NUMLOCKCLEAR: case SDL_SCANCODE_SCROLLLOCK:
              case SDL_SCANCODE_PRINTSCREEN: case SDL_SCANCODE_PAUSE:
              case SDL_SCANCODE_F11: case SDL_SCANCODE_F12:
              case SDL_SCANCODE_MUTE: case SDL_SCANCODE_VOLUMEUP: case SDL_SCANCODE_VOLUMEDOWN:
              case SDL_SCANCODE_MEDIA_PLAY: case SDL_SCANCODE_MEDIA_PAUSE: case SDL_SCANCODE_MEDIA_STOP:
              case SDL_SCANCODE_MEDIA_NEXT_TRACK: case SDL_SCANCODE_MEDIA_PREVIOUS_TRACK:
              case SDL_SCANCODE_MEDIA_PLAY_PAUSE: case SDL_SCANCODE_MEDIA_FAST_FORWARD: case SDL_SCANCODE_MEDIA_REWIND:
              case SDL_SCANCODE_MEDIA_EJECT: case SDL_SCANCODE_MEDIA_SELECT:
              case SDL_SCANCODE_AC_SEARCH: case SDL_SCANCODE_AC_HOME: case SDL_SCANCODE_AC_BACK:
              case SDL_SCANCODE_AC_FORWARD: case SDL_SCANCODE_AC_STOP: case SDL_SCANCODE_AC_REFRESH:
              case SDL_SCANCODE_AC_BOOKMARKS: case SDL_SCANCODE_SLEEP:
              case SDL_SCANCODE_UNKNOWN:
                return false;
              default: break;
            }
            switch (key) {
              case SDLK_MUTE: case SDLK_VOLUMEUP: case SDLK_VOLUMEDOWN:
              case SDLK_LSHIFT: case SDLK_RSHIFT: case SDLK_LCTRL: case SDLK_RCTRL:
              case SDLK_LALT: case SDLK_RALT: case SDLK_LGUI: case SDLK_RGUI:
              case SDLK_F11: case SDLK_F12:
                return false;
              default: return true;
            }
          };
          if (e.key.key == SDLK_F11) {
            afu::platform::toggle_borderless(window, e.key.repeat);
            break;
          }
          if (host.runner.line()) {  // 0x1e26d: backspace replays, other real keys end the line (not repeats/modifiers/volume)
            if (e.key.key == SDLK_BACKSPACE) {
              if (!e.key.repeat && voice && !voice_playing) {
                voice_replay.clear();
                for (int k = 2; k >= 0; --k)
                  if (!host.last_voices[std::size_t(k)].empty()) voice_replay.push_back(host.last_voices[std::size_t(k)]);
              }
            } else if (!e.key.repeat && is_game_key(e.key.scancode, e.key.key)) {
              end_line();
            }
            break;
          }
          if (host.runner.menu() && cbox && cbox->expanded && !e.key.repeat &&
              !(e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
            const auto key = e.key.key;
            int digit = -1;
            if (key >= SDLK_0 && key <= SDLK_9) digit = int(key - SDLK_0);
            else if (key >= SDLK_KP_1 && key <= SDLK_KP_9) digit = int(key - SDLK_KP_1) + 1;
            else if (key == SDLK_KP_0) digit = 0;
            if (digit >= 0) { choice_key(digit); break; }
          }
          // Esc stops a sound picture (0x23b58); the pause menu it opens when idle (adminmnu.cpp) is not built yet,
          // so it no longer closes the window (that lost unsaved progress)
          if (station_input() && holo.phase==2) {
            int index=station.selected;
            switch (e.key.key) {
              case SDLK_UP: --index;break;
              case SDLK_DOWN: ++index;break;
              case SDLK_HOME: index=0;break;
              case SDLK_END: index=int(station.films.size())-1;break;
              case SDLK_PAGEUP: index-=7;break;
              case SDLK_PAGEDOWN: index+=7;break;
              case SDLK_RETURN: case SDLK_KP_ENTER:
                if(!e.key.repeat) play_holofilm(index);
                continue;
              default: index=-100;break;
            }
            if(index!=-100) { station.choose(index);continue; }
          }
          if (e.key.key == SDLK_ESCAPE && console.close()) break;
          if (e.key.key == SDLK_ESCAPE) host.escape_pressed = true;
          if (e.key.key == SDLK_ESCAPE && esc_pauses() && !(ship && host.autowarp_pending != 0) && !engage_wait && !host.runner.busy() && !host.keys_blocked && !asking_ship && !tric.open) {  // 0x38fbd -> 0x38b54 / 0x60725
            open_menu();
            menu_sync();
            break;
          }
          if (!host.runner.busy() && !host.keys_blocked && !asking_ship && !tric.open) {  // 0x38fbd: space = next crew member, L T U W = modes
            if (e.key.key == SDLK_SPACE) next_crew();
            if (side_input() && sides.limit) {
              if (e.key.key == SDLK_UP) sides.scroll(-1);
              if (e.key.key == SDLK_DOWN) sides.scroll(1);
              if (e.key.key == SDLK_PAGEUP) sides.scroll(av.wide() ? -8 : -12);
              if (e.key.key == SDLK_PAGEDOWN) sides.scroll(av.wide() ? 8 : 12);
            }
            if (e.key.key == SDLK_BACKSPACE && voice) {
              voice_replay.clear();
              for (int k = 2; k >= 0; --k)
                if (!host.last_voices[std::size_t(k)].empty()) voice_replay.push_back(host.last_voices[std::size_t(k)]);
              SDL_ClearAudioStream(voice);
            } else if (!voice_replay.empty() && voice && is_game_key(e.key.scancode, e.key.key)) {  // a real key stops the replay
              voice_replay.clear();
              SDL_ClearAudioStream(voice);
            }
            if (e.key.key == SDLK_L) { set_mode(Mode::Look); mode_command_probe(); }
            if (e.key.key == SDLK_T) { set_mode(Mode::Talk); mode_command_probe(); }
            if (e.key.key == SDLK_U) { held = -1; set_mode(Mode::Use); mode_command_probe(); }  // 0x55 also drops the item in hand
            if (e.key.key == SDLK_W) { set_mode(Mode::Walk); mode_command_probe(); }
          }
          break;
        }
        case SDL_EVENT_MOUSE_WHEEL:
          wheel(e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y);
          break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
          float x = e.button.x, y = e.button.y;
          g.display.to_game(e.button.x, e.button.y, x, y);
          const bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
          if (layout.pad) { x = std::floor(x); y = std::floor(y); }
          const bool in_room = av ? av.locate(layout,int(x),int(y)).area == View::Area::Room : layout.room(int(x),int(y));
          if (e.button.button == SDL_BUTTON_RIGHT && down && !host.runner.line() && !host.runner.menu() &&
              !host.keys_blocked && !asking_ship && !tric.open) right_press(int(x), int(y));
          if (e.button.button == SDL_BUTTON_LEFT) {
            const bool busy_anim = !ship && host.runner.busy() && !host.runner.line() && !host.runner.menu() &&
                                   !host.runner.asked() && !tric.open && !asking_ship && !menu_open;
            if (busy_anim) {
              if (down && in_room && (av || y < 400))
                pending_click = PendingClick{int(x), int(y), false, 0, 0};
              else if (!down && pending_click && !pending_click->has_release) {
                pending_click->has_release = true;
                pending_click->rx = int(x);
                pending_click->ry = int(y);
              }
            } else {
              if (down) press(int(x), int(y));
              else release(int(x), int(y));
            }
          }
          break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
          float x = e.motion.x, y = e.motion.y;
          g.display.to_game(e.motion.x, e.motion.y, x, y);
          mouse_x = layout.pad ? int(std::floor(x)) : int(x);
          mouse_y = layout.pad ? int(std::floor(y)) : int(y);
          break;
        }
        default: break;
      }
    }
    // the game's timer: 72.8 ticks per second, the clock goes up 4 per tick
    const long due = long(double(test_ticks() - start) * 72.8 / 1000.0);
    for (int n = 0; ticks_done < due && n < 20; ++n, ++ticks_done) {
      if (menu_open) {  // the game's clock stands still (0x1200d puts GameClock back)
        menu_clock += 4;
        pause_menu_tick(menu, r, menu_clock);
        menu_act(pause_menu_service(menu, r, menu_clock));
        menu_sync();
        continue;
      }
      r.room.clock += 4;
      if (static bool was_busy = false; SDL_getenv("AFU_TRACE") && host.runner.busy() != was_busy) {
        was_busy = host.runner.busy();
        std::fprintf(stderr, "trace %d ms clock %d scripts %s\n", int(test_ticks() - g.test_start), int(r.room.clock), was_busy ? "busy" : "idle");
      }
      if (eng.open) {  // 0x6ad1a: the room's own loop (the bridge and its scripts wait)
        auto at=station_point(mouse_x,mouse_y);
        afu::engineering::mouse_move(eng, at.x, at.y);
        afu::engineering::step(eng, r.room.clock);
        engine_voices();
        if (host.ship && host.ship->game_over) host.trace.push_back("engineering: the ship is lost (0x1fe)");
        continue;
      }
      if (ship && host.ship && !tp.open && !combat) {  // 0x727c6 on the bridge (0x616d9) and in the computer (0x556ba)
        afu::engineering::simulate(*host.ship, r.room.clock, 7);
        engine_voices();
      }
      r.room.hurry = (SDL_GetModState() & SDL_KMOD_SHIFT) && !host.runner.busy();
      if (panel && panel->mode == Mode::Walk && host.closeup()) panel->mode = Mode::Use;  // 0x3b13f
      if (tric.open && tric.device) {  // the tricorder's lights
        Room scratch;
        scratch.clock = r.room.clock;
        scratch.actors.push_back(std::move(*tric.device));
        update(scratch, *r.bank);
        tric.device = std::move(scratch.actors[0]);
      }
      if (!ship && !host.runner.busy()) {  // 0x37263: the current person gone or down: the next one
        afu::script::Object* cur = host.object_find(host.current_person());
        if (!cur || !(cur->m[4] & 0x20) || std::int8_t(cur->m[0x30]) != host.current_screen() || crew_down(host.current_person())) next_crew();  // also another screen
      }
      if (head && head_plays) {  // the speech box's head steps like any sprite window (newest first)
        Room scratch;
        scratch.clock = r.room.clock;
        scratch.rand_state = r.room.rand_state;  // its sets pick pictures from the game's one rand
        scratch.actors.push_back(std::move(*head));
        update(scratch, *r.bank);
        head = std::move(scratch.actors[0]);
        r.room.rand_state = scratch.rand_state;
      }
      update(r.room, *r.bank);
      if (!ship && host.to_ship && !host.runner.busy() && running) {  // 0x3bcf1 ends, 0x12e8c, then the ship's room
        host.end_away_mission(away_sector);
        const auto bytes = host.save_file();
        std::error_code ec;
        const fs::path p = fs::temp_directory_path(ec) / ("openafu-beamup-" + std::to_string(process_id()) + ".sav");
        if (std::ofstream out(p, std::ios::binary); out) out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        g.next_save = p;
        g.ship_room = host.world_i32(0x20);
        // 0x3bcf1's result: a script's screen 0xfe (an ending) carries its entrance, which 0x1319a
        // passes to 0x146b8 as the ending's number (the whole team down: entrance 2, the inquiry)
        if (g.ship_room == 0xfe) g.ship_room = host.world_i32(0x28) << 8 | 0xfe;
        reload = true;
        running = false;
      }
      if (ship && (astro.open || (!tp.open && !comp.open))) {  // 0xa7cad from the bridge (0x61ae7) and astrogation (0x437d3)
        host.travel_tick(r.room.clock);
        if (astro.open) sync_travellers();
      }
      if (title_menu_in > 0 && --title_menu_in == 0 && !menu_open) {
        if (sounds && sounds->bed_name().empty()) sounds->set_bed("bridgamb.rac", 0x3fff, true);
        open_menu();
      }
      if (ship && ending && !host.runner.busy() && !menu_open) open_menu(false, false);  // 0x14620: 0x1200d(0) until it answers
      if (ship && host.ship_result != -1 && !host.runner.busy()) {  // what the bridge's polls ask for (0x1319a)
        const int res = host.ship_result;
        host.ship_result = -1;
        if (res == 0x104 && !astro.open && !tp.open && !comp.open && holo.phase == 0) {
          const afu::astro::Selection t = autowarp_place();
          open_astro(&t);  // 0x4828f(0x210344 ...)
        } else if ((res & 0xff) == 0xfe) {
          end_game(res >> 8);
        }
      }
      if (ship && astro.open && astro_loading_until && SDL_GetTicks() >= astro_loading_until) {  // the charts are ready
        astro_loading_until = 0;
        host.in_astro = true;
        if (sounds) sounds->set_bed("astro.rac", 0x5fff, true, 0x1b140);  // (0x48b17, once ready)
        if (host.autowarp_pending != 0) {  // 0x4828f: a script's autowarp
          host.autowarp_pending = 0;
          afu::astro::start_autowarp(astro, host.autowarp_speed);
          host.autowarp_speed = 0;
          astro_engage_not_before = SDL_GetTicks() + kAutowarpEngageMs;
        }
      }
      if (engage_wait && (!voice || SDL_GetAudioStreamQueued(voice) == 0 || host.escape_pressed)) {
        log_line(host.escape_pressed ? "engage: Esc ended the wait" : "engage: the voice ended");
        if (host.escape_pressed && voice) SDL_ClearAudioStream(voice);
        host.escape_pressed = false;
        engage_wait = false;
        astro_finish(4, engage_film);
      }
      if (ship && astro.open && host.astro_poll && !engage_wait) {  // 0x437d3's poll
        host.astro_poll = false;
        if (astro.autowarp && SDL_GetTicks() < astro_engage_not_before) {
          // (not yet: the original's 16 passes take longer than ours)
        } else if (astro.autowarp) {  // the autowarp engages
          astro.autowarp = false;
          if (afu::astro::astro_engage(astro, r.room.clock)) astro_leave(4);
          else {  // for bug reports: why it did not go
            std::string why = "engage refused (autowarp): travel " + std::to_string(astro.travel) + ", speed " + std::to_string(astro.speed) + ", sounds";
            for (const std::string& n : astro.sounds) why += " " + n;
            log_line(why);
          }
        } else if (host.autowarp_pending != 0) {  // 0x43295: aimed again
          host.autowarp_pending = 0;
          astro.autowarp_kind = host.autowarp_target[3];
          afu::astro::aim_astro(astro, autowarp_place(), host.autowarp_speed);
          host.autowarp_speed = 0;
        }
      }
      if (ship && astro.open) {
        astro.enhance.record = g.display.star_maps();
        astro.enhance.smooth_turning = astro.enhance.record && g.display.settings().smooth_turning;
        astro.enhance.planet = g.display.planets();
        astro.enhance.smooth_spin = astro.enhance.planet && g.display.settings().smooth_spin;
        if (!astro.enhance.record || !g.display.settings().wheel_zoom) astro.enhance.zoom[0] = astro.enhance.zoom[1] = 1.0;
        afu::astro::astro_tick(astro, r.room.clock);
        if (astro_held) {
          auto at=station_point(mouse_x,mouse_y);
          afu::astro::astro_hold(astro, at.x, at.y, r.room.clock);
        }
        if (!astro_stage.actors.empty()) {
          afu::away::Actor& engine = astro_stage.actors[0];
          if (astro.info_tab != 1 && (engine.s[afu::sprite::spr::kFlags] & afu::sprite::spr::kVisible)) {
            // SEE INFO / DISPLAY (0x4465e, 0x46d4d) hide the engine (0x24090: not shown, no picture set), so
            // COURSE starts its set again from the first picture, the whole panel
            engine.s[afu::sprite::spr::kFlags] &= std::uint8_t(~afu::sprite::spr::kVisible);
            const std::int32_t none = -1;
            std::memcpy(&engine.s[afu::sprite::spr::kListIndex], &none, 4);
          }
          if (astro.engine_start != astro_engine_set) {  // 0x45952: warp (0) or impulse (2)
            engine.s[afu::sprite::spr::kFlags] |= afu::sprite::spr::kVisible;
            afu::away::start_animation(*r.bank, engine, astro.mode == 0 ? 0 : 2);
            astro_engine_set = astro.engine_start;
          }
        }
        if (astro.planet_palette) {  // 0x14874(colours + 3, 0x7f, 1): the planet's colours
          for (int k = 1; k < 0x80; ++k)
            r.palette[std::size_t(k)] = {std::uint8_t(astro.planet.palette[std::size_t(k) * 3] << 2),
                                         std::uint8_t(astro.planet.palette[std::size_t(k) * 3 + 1] << 2),
                                         std::uint8_t(astro.planet.palette[std::size_t(k) * 3 + 2] << 2)};
          astro.planet_palette = false;
        }
        astro_stage.clock = r.room.clock;
        afu::away::update(astro_stage, *r.bank);
        for (const std::string& name : astro.sounds) {
          if (name.size() > 4 && name.substr(name.size() - 4) == ".vac") play_voice(name, true);
          else play_sound(name.c_str());
        }
        astro.sounds.clear();
      }
      if (ship && !astro.records.empty()) {  // 0x652ec: the destination goes to the top of the list
        for (const auto& n : astro.records) {
          afu::bridge::SensorRecord rec;
          rec.title = n.title;
          rec.text = n.text;
          rec.kind = std::uint16_t(n.kind);
          rec.place = n.place;
          bridge.records.insert(bridge.records.begin(), std::move(rec));
        }
        astro.records.clear();
        bridge.list_offset = 0;
      }
      if (ship) {  // 0x625c7 and 0x638c7 -> 0x4fe29: the ship on its way
        std::vector<std::uint8_t>* block = host.astro_block();
        const bool modal = host.runner.line() || host.runner.menu() || menu_open;
        if (block && block->size() > 0x25c && (*block)[0xc]) {
          // a speech box or menu puts the game's clock back when it closes (0x1cc98): the journey waits
          if (modal) {
            std::int32_t start;
            std::memcpy(&start, &(*block)[0], 4);
            start += 4;
            std::memcpy(&(*block)[0], &start, 4);
          } else {
            if (!travel_seen) {  // 0x625c7: setting off, the ship leaves what it was at (a starbase, a planet)
              if (afu::script::Object* o = host.object_find(0x5f0100)) {
                const std::int16_t none = -1;
                std::memcpy(&o->m[0x0c], &none, 2);
              }
              if (host.ship) host.ship->encounter = -1;
            }
            travel_seen = true;
            bridge.dest_seen = true;  // 0x60ac3 (0x21096a): ARR: stays after arriving
            if (r.room.clock > ly_switch_at) {  // every 0x246 ticks the status line swaps WARP and LY
              ly_switch_at = r.room.clock + 0x246;
              bridge.show_ly = !bridge.show_ly;
            }
            const int arrived = afu::astro::travel_tick(*block, r.room.clock);
            if (afu::script::Object* o = host.object_find(0x5f0100)) {  // the Enterprise's place in the universe
              std::memcpy(&o->m[0x1c], &(*block)[0x14], 12);
              o->m[0x104] |= 2;
            }
            bridge.ship = afu::bridge::parse_ship_state(*block);
            if (arrived == 8) {  // 0x4fe29: Tactical shows the starbase
              if (!host.ship) host.ship = afu::engineering::new_ship(r.room.clock);
              host.ship->encounter = 0x50;
            }
            if (arrived > 1)
              if (auto* t = host.trigger_find(arrived)) {
                (*t)[0x10] = 1;
                (*t)[5] = 1;
              }
          }
        } else if (travel_seen && block && !bridge.talk.on && !combat) {
          // arrived: the viewer goes off (0x5f5b1(3)). Not while someone talks on the viewer or combat runs
          // (a battle ends the journey early; turning the viewer off under the hail put the bridge back)
          travel_seen = false;
          bridge.show_ly = false;
          bridge.ship = afu::bridge::parse_ship_state(*block);
          if (bridge.viewscreen && !astro.open) {
            afu::script::Object* ship_object = host.object_find(0x5f0100);
            std::int16_t frame = -1;
            if (ship_object) std::memcpy(&frame, &ship_object->m[0x0c], 2);
            arrival_frozen = canvas.pixels;
            arrival_palette = r.palette;
            arrival_since = SDL_GetTicks();
            drop_title(), afu::bridge::toggle_viewscreen(bridge, r, frame);
            host.bridge_ticks = -1;  // 0x628d0
          }
        }
        // entering another sector: its alignment's encounters (0x5036d) and Data names it (0x159e2c)
        if (block && block->size() > 0x25c && universe && !modal) {
          const afu::bridge::ShipState st = afu::bridge::parse_ship_state(*block);
          const int sector = afu::bridge::sector_of(st);
          if (sector >= 0 && sector < 0x200 && sector != last_sector) {
            const int region = universe->sectors[std::size_t(sector)].alignment;
            // 0x5e078: with sensors above 34% every system and thing of the new sector is charted. The ids
            // of sector k run from the k-th to the (k+1)-th short of the table at +0x2e0 (0x21075c); the
            // charted flags (0x210758) follow it at +0x6e2.
            if (!host.ship || afu::engineering::sensors(*host.ship) > 0x22) {
              std::int16_t first = 0, end = 0;
              if (block->size() >= 0x2e0 + std::size_t(sector + 2) * 2) {
                std::memcpy(&first, &(*block)[0x2e0 + std::size_t(sector) * 2], 2);
                std::memcpy(&end, &(*block)[0x2e2 + std::size_t(sector) * 2], 2);
              }
              for (int id = first; id < end; ++id)
                if (0x6e2 + std::size_t(id) * 2 < block->size()) (*block)[0x6e2 + std::size_t(id) * 2] |= 1;
            }
            if (last_sector >= 0) {
              if (region != last_region || region == 1) {
                for (int k = 0; k < 16; ++k) {
                  static constexpr int kEnds[16] = {2, 1, 2, 2, 1, 0, 0, 3, 2, 2, 2, 3, 3, 3, 3, 3};  // 0x15a12c
                  if (kEnds[k] == last_region)
                    if (auto* t = host.trigger_find(0xd0 + k)) { (*t)[0x10] = 0; (*t)[5] = 1; }
                }
                afu::script::Object* o5 = host.object_find(0x5f0605);
                afu::script::Object* o6 = host.object_find(0x5f0606);
                // the two objects' states (+8), which the campaign's scripts change: no encounters until they are set
                const int s5 = o5 ? std::int8_t(o5->m[afu::script::obj::kState]) : 0, s6 = o6 ? std::int8_t(o6->m[afu::script::obj::kState]) : 0;
                int pick = 0;
                switch (region) {
                  case 0: if (s5) pick = (std::array<int, 2>{0xd5, 0xd6})[host.rand_b1b57() % 2]; break;
                  case 1:
                    if (last_region != 1 || (host.rand_b1b57() & 3) == 3) {
                      const int n = int(host.rand_b1b57() % 4);
                      pick = s5 == 0 ? (std::array<int, 4>{0xcf, 0xd1, 0xd1, 0xd1})[std::size_t(n)] : (std::array<int, 4>{0xcf, 0xd4, 0xd4, 0xd4})[std::size_t(n)];
                    }
                    break;
                  case 2: if (s5) pick = (std::array<int, 5>{0xd2, 0xd3, 0xd8, 0xd9, 0xda})[host.rand_b1b57() % 5]; break;
                  case 3: if (s6) pick = (std::array<int, 6>{0xd7, 0xdb, 0xdc, 0xdd, 0xde, 0xdf})[host.rand_b1b57() % 6]; break;
                  default: break;
                }
                if (pick)
                  if (auto* t = host.trigger_find(pick)) {
                    (*t)[0x10] = 1;
                    std::memset(&(*t)[0x18], 0, 4);
                    (*t)[5] = 1;
                  }
              }
              if (region != last_region && (*block)[0x8f] == 0) {
                static const char* kVoices[5] = {"fe090078.vac", "fe090079.vac", "fe09007a.vac", "fe0900ad.vac", "fe09007b.vac"};
                if (region >= 0 && region < 5) play_voice(kVoices[region], true);
              }
            }
            (*block)[0x8f] = 0;
            last_sector = sector;
            last_region = region;
          }
        }
      }
      if (ship && tp.open) {
        afu::bridge::transporter_tick(tp, r, tp_io);
        if (tp.door_menu == 2 && !bmenu) {  // 0x68036: the door's menu at (0, 0x6f)
          bmenu = BridgeMenu{5, 0, 0x6f, {"Bridge", "Engineering", "Holodeck"}, {0, 9, 10}};
          tp.door_menu = 4;  // up (answered through transporter_menu_done)
        }
        if (tp.result == 0xb) {
          if (tp_beam == 0) {  // 0x694db: those on the pads dissolve (0x62be4, out)
            tp_beam = 1;
            std::vector<std::uint32_t> handles;
            for (Actor& a : afu::bridge::transporter_pad_sprites(tp)) {
              r.room.actors.push_back(std::move(a));
              handles.push_back(ScriptHost::sprite_handle(r.room.actors.size() - 1));
            }
            if (tp.mission == 6 || handles.empty()) tp_beam = 2;
            else host.runner.post([&host, &tp_beam, handles] { host.f62be4(handles, 1, 0); tp_beam = 2; });
          } else if (tp_beam == 2 && !host.runner.busy()) {
            tp_beam = 0;
            beam_down();
          }
        } else if (tp.result >= 0) {
          leave_transporter(tp.result);
        }
      }
      if (SDL_getenv("AFU_SPRTRACE"))  // tests: the current person's sprite whenever it changes
        for (const Actor& a : r.room.actors)
          if (a.crew && a.object == host.current_person()) {
            auto g16 = [&](std::size_t at) { std::int16_t v; std::memcpy(&v, &a.s[at], 2); return int(v); };
            std::int32_t sc; std::memcpy(&sc, &a.s[0x98], 4);
            char b[200];
            std::snprintf(b, sizeof b, "x %d y %d w %d scale %d flags %02x list %d path %s %d,%d idx %d", g16(0x50), g16(0x52), g16(0x54), int(sc), a.s[0x38],
                          [&] { std::int32_t li; std::memcpy(&li, &a.s[afu::sprite::spr::kListIndex], 4); return int(li); }(),
                          a.path ? "on" : "off", a.path ? a.path->x : 0, a.path ? a.path->y : 0, a.path ? a.path->index : 0);
            static std::string last;
            if (last != b) { last = b; std::fprintf(stderr, "spr %d %s\n", r.room.clock, b); }
          }
      host.tick();
      if (ship && astro.open && !host.runner.busy() && !menu_open) {
        // 0x437d3 -> 0x616d9 in astrogation: a hail for the viewscreen (7), the bridge (4, 5: the
        // bridge window is gone, result 0), the transporter (9) or combat (10, 0x10) leaves the room;
        // the bridge then takes it up. A talk on the ship (8) runs where it is.
        std::span<std::uint8_t> cg = host.comm_globals();
        std::int16_t cconv;
        std::memcpy(&cconv, &cg[4], 2);
        const int ck = cg[8];
        if (!engage_wait && cconv != -1 && (ck == 4 || ck == 5 || ck == 7 || ck == 9 || ck == 10 || ck == 0x10)) astro_leave(1);
      }
      if (ship && pending_bridge_object != -1 && !astro.open && !eng.open && !tp.open && !comp.open && holo.phase == 0 && !ending &&
          !host.runner.busy() && !bmenu && !bridge.talk.on && !menu_open && !combat) {
        const std::int32_t exit_id = pending_bridge_object;
        pending_bridge_object = -1;
        host.runner.post([&host, &bridge, exit_id] {
          if (afu::script::Object* o = host.object_find(exit_id))
            host.execute_event(o, afu::script::kUse, 0, -1, -1, -1);
          if (bridge.viewscreen) host.ship_picture_changed = true;
        });
      }
      if (ship && !astro.open && !host.runner.busy() && !bmenu && !bridge.talk.on && !menu_open && !combat) bridge_events();
      else if (ship && astro.open && !host.runner.busy() && !menu_open) {
        std::span<std::uint8_t> cg = host.comm_globals();
        std::int16_t cconv;
        std::memcpy(&cconv, &cg[4], 2);
        if (cconv != -1 && cg[8] == 8 && !combat) bridge_events();
      }
      if (host.ship_picture_changed && !bridge.talk.on) {  // the Enterprise's picture changed: the viewer shows the new one
        host.ship_picture_changed = false;
        if (ship && bridge.viewscreen) {
          afu::script::Object* ship_object = host.object_find(0x5f0100);
          std::int16_t frame = -1;
          if (ship_object) std::memcpy(&frame, &ship_object->m[0x0c], 2);
          drop_title(), afu::bridge::toggle_viewscreen(bridge, r, frame);
          drop_title(), afu::bridge::toggle_viewscreen(bridge, r, frame);
        }
      }
      if (ship && !host.new_records.empty()) {  // 0x652ec: new sensor records go to the top of the list
        for (auto& n : host.new_records) {
          afu::bridge::SensorRecord rec;
          rec.title = n.title;
          rec.text = n.text;
          bridge.records.insert(bridge.records.begin(), std::move(rec));
        }
        host.new_records.clear();
        bridge.list_offset = 0;
      }
      if (panel) update(*panel, r);
      if (host.runner.busy()) {  // the sound service while a script runs (0x234a4 -> 0x3db6a(2))
        if (host.runner.line() || host.runner.menu() || host.runner.asked() || asking_ship || tric.open) host.wait_pointer_box();
        else host.wait_pointer_service();
      }
    }
    if (ticks_done < due) ticks_done = due;  // never fall behind more than 20 ticks
    if (!menu_open) host.runner.frame();       // the script goes on until it waits again
    // sweep self-checks (AFU_CHECK=1), in the states a player can see: no script running, or one
    // waiting for the player; each broken rule written once as "CHECK <rule>: <ids>"
    if (static const bool checking = SDL_getenv("AFU_CHECK") != nullptr; checking && !ship && !host.screen_changed &&
        !host.to_ship && (!host.runner.busy() || host.runner.line() || host.runner.menu() || host.runner.asked())) {
      static std::set<std::string> checked;
      for (const std::string& c : host.self_check())
        if (checked.insert(c).second)
          log_line("CHECK " + c + " (world " + std::to_string(host.current_sector()) + " screen " + std::to_string(host.current_screen()) + ")");
    }
    if (host.runner.line() || host.runner.menu() || host.runner.asked() || host.screen_changed || menu_open || tric.open ||
        asking_ship || host.to_ship)
      pending_click.reset();
    else if (!ship && pending_click && !host.runner.busy()) {
      const PendingClick pc = *pending_click;
      pending_click.reset();
      press(pc.x, pc.y);
      if (pc.has_release) release(pc.rx, pc.ry);
    }
    for (; trace_logged < host.trace.size(); ++trace_logged) log_line(host.trace[trace_logged]);
    if (!SDL_getenv("AFU_TRACE") && host.trace.size() > 4000) {  // (kept only for the end-of-run print)
      host.trace.clear();
      trace_logged = 0;
    }
    if (film_asked >= 0) {                     // a script's film (see host.on_film)
      for (const auto& m : movies)
        if (m.id == film_asked) { film_by_name(m.file); break; }
      film_asked = -1;
    }
    if (sounds) {  // the sound bed: the mission music, then the screen's ambient (0x3bc19 / 0x3b486)
      sounds->service();
      if (host.stop_sound_bed) {  // a screen change (0xa139a -> 0x22ce4(0)): music or ambient stops
        sounds->set_bed("", 0, false);
        music_pending = false;
        host.stop_sound_bed = false;
      }
      if (music_pending) {
        const SoundBed m = mission_music(host.current_sector(), unsigned(SDL_GetTicks()));
        if (!m.file.empty()) sounds->set_bed(m.file, m.volume, false);
        music_pending = false;
      } else if (!ship) {
        afu::script::Object* probe = host.object_find_loaded(0x40603);
        const SoundBed a = ambient_sound(host.current_sector(), host.current_screen(), probe && (probe->m[4] & 0x20));
        const bool music_on = sounds->bed_playing() && sounds->bed_name().find("int") != std::string::npos;
        if (!a.file.empty() && !music_on && a.file != sounds->bed_name()) sounds->set_bed(a.file, a.volume, true, a.loop_from);
        else if (!a.file.empty() && !sounds->bed_playing()) sounds->set_bed(a.file, a.volume, true, a.loop_from);
      }
    }
    for (std::int32_t id : host.items_off_panel)  // 0x39be9: the item in hand left the carried list: the hand empties
      if (id == held) held = -1;
    host.items_off_panel.clear();
    if (host.panel_changed && !host.screen_changed) {
      host.panel_changed = false;
      show_current();  // the current member may have changed (0x36f51)
      fill_panel();
    }
    if (sounds) {  // phaser and transporter sounds, freed when done
      for (const std::string& name : host.sounds_to_play)
        if (const std::uint32_t h = sounds->play_file(name, 0, 0x7fff)) oneshots.push_back(h);
      std::erase_if(oneshots, [&](std::uint32_t h) { if (sounds->playing(h)) return false; sounds->free(h); return true; });
    }
    host.sounds_to_play.clear();
    if (!sounds) host.stop_sound_bed = false;
    if (host.screen_changed) {
      host.screen_changed = false;
      host.panel_changed = false;
      fill_panel();
      head.reset();
      line_shown_at = -1;
      status_fresh = true;  // 0x3b13f ends with 0x37b64: the line made again for what is under the pointer now
    }
    if (!voice_replay.empty() && voice && (!host.runner.line() || line_spoken) && SDL_GetAudioStreamQueued(voice) == 0) {
      captions.clear();
      const std::string name = voice_replay.front();
      voice_replay.erase(voice_replay.begin());
      if (auto clip = load_clip(folders, name); clip && !clip->samples.empty())
        SDL_PutAudioStreamData(voice, clip->samples.data(), int(clip->samples.size() * 2));
      SDL_FlushAudioStream(voice);  // (so that it empties: the line ends)
    }
    auto stop_view_speaking = [&] {  // 0x1e0f6: their mouth closes (set 1) once the line is spoken or gone
      if (!view_speaking) return;
      view_speaking = false;
      if (bridge.talk.on && bridge.talk.target >= 0) start_animation(*r.bank, r.room.actors[std::size_t(bridge.talk.target)], 1);
    };
    auto stop_own_speaking = [&] {  // 0x1e0f6: the speaker's sprite (looked for again) gets the line's second set
      if (!own_speaking) return;
      own_speaking = false;
      host.speaker_plays(host.speaking_sprite(own_speaker), own_done_set);
    };
    if (const Speech* line = host.runner.line()) {
      if (line_shown_at < 0) {  // a new line
        line_shown_at = r.room.clock;
        line_spoken = false;
        head = make_portrait(r, line->speaker, kSpeechHeadX, kSpeechHeadY);
        head_plays = false;
        if (ship && bridge.talk.on && line->speaker != -1 && line->speaker == bridge.talk.object) {
          // 0x1e3d0: the one on the viewscreen talks there (set 2 on their sprite, 0x102f64); the box's
          // head (their icon) gets no picture set: it keeps its first picture
          if (bridge.talk.target >= 0) start_animation(*r.bank, r.room.actors[std::size_t(bridge.talk.target)], 2);
          view_speaking = true;
        } else {
          // 0x1e3d0: anyone else talks with their own sprite on the screen (the crew on the bridge, the
          // away team, people met): the line's first set (their mouth moving), the second when spoken
          own_speaker = line->speaker;
          own_done_set = line->done_set;
          const std::uint32_t s = host.speaking_sprite(line->speaker);
          own_speaking = s != 0;
          host.speaker_plays(s, line->talk_set);
        }
        if (head && view_speaking) {  // its first picture, as the communicator's icon gets
          Room scratch;
          scratch.clock = r.room.clock;
          scratch.actors.push_back(std::move(*head));
          update(scratch, *r.bank);
          head = std::move(scratch.actors[0]);
        }
        if (head && !view_speaking) {  // 0x1e3d0: the head plays picture set 2, its mouth moving, while the
          start_animation(*r.bank, *head, 2);  // line is spoken (+0x15 |= 0x24 only tells the window manager
          head_plays = true;                    // how to redraw it; checked in the emulated original)
          Room scratch;
          scratch.clock = r.room.clock;
          scratch.rand_state = r.room.rand_state;
          scratch.actors.push_back(std::move(*head));
          update(scratch, *r.bank);
          head = std::move(scratch.actors[0]);
        }
        if (art) line_text = speech_lines(*art, line->text);
        voice_playing = line_voiced = false;
        if (voice) SDL_ClearAudioStream(voice);
        captions.clear();
        auto clip = line->voice_file.empty() ? std::nullopt : load_clip(folders, line->voice_file);
        log_line("line [" + host.object_name(line->speaker) + "] " + line->text.substr(0, 60) + " | voice " +
                 (line->voice_file.empty() ? std::string("(none)") : line->voice_file + (clip ? "" : " (file not found)")) +
                 (voice ? "" : " (no voice output)") +
                 (clip && !afu::language::pack.voice_dir.empty() ? " samples=" + std::to_string(clip->samples.size()) : ""));
        if (voice && clip && !clip->samples.empty()) {
          SDL_PutAudioStreamData(voice, clip->samples.data(), int(clip->samples.size() * 2));
          SDL_FlushAudioStream(voice);
          voice_playing = true;
          line_voiced = true;
          host.last_voices[2] = host.last_voices[1];  // 0xb04fb / 0x1e3d0: the last three voices
          host.last_voices[1] = host.last_voices[0];
          host.last_voices[0] = line->voice_file;
        }
      }
      // the line goes when its voice has been spoken, or after its time when it has none (0x1e3d0)
      // 0x1e310: when the voice has been spoken (or after its time without one) the voice is let go
      // (0x1e0f6: the head goes on with picture set 1, mouth still); with text on the line stays until
      // dismissed
      const bool spoken = voice_playing ? SDL_GetAudioStreamQueued(voice) == 0 : r.room.clock - line_shown_at >= speech_time(line->text);
      if (spoken && !line_spoken) {
        line_spoken = true;
        if (head && head_plays) start_animation(*r.bank, *head, 1);  // 0x1e0f6
        stop_view_speaking();
        stop_own_speaking();
        voice_playing = false;
        if (!text_on) end_line();
      }
    } else {
      line_shown_at = -1;
      stop_view_speaking();
      stop_own_speaking();
    }
    // the viewer's pictures (0x634ee's, 0x5f5b1's) are drawn onto the screen and stay there: their later
    // pictures only hold what changes (the first holds the whole view, e.g. Mertens Station with its
    // planet), so each is drawn into the background as well as over it
    if (ship) {
      int keep = -1;
      if (bridge.talk.on) keep = bridge.talk.target;
      else if (bridge.viewscreen) keep = bridge.view_space;
      if (keep >= 0 && keep < int(r.room.actors.size()) &&
          (r.room.actors[std::size_t(keep)].s[afu::sprite::spr::kFlags] & afu::sprite::spr::kVisible)) {
        afu::sprite::Canvas bg;
        bg.width = 640;
        bg.height = 480;
        bg.pixels = std::move(r.room.background);
        afu::sprite::draw_sprite(bg, r.room.actors[std::size_t(keep)].s, *r.bank);
        r.room.background = std::move(bg.pixels);
      }
    }
    // the log: what is on the screen whenever that changes, and every change of colours with what
    // caused it (so a wrong-colour report can be traced from openafu.log)
    if (afu::platform::log_is_open()) {
      auto sprite_name = [&](int a) -> std::string {
        if (a < 0 || a >= int(r.room.actors.size())) return "-";
        const auto& s = r.room.actors[std::size_t(a)].s;
        std::uint32_t f = 0;
        std::memcpy(&f, &s[afu::sprite::spr::kFrame], 4);
        std::string n = f ? r.bank->name_of(f) : std::string("(no picture)");
        if (!(s[afu::sprite::spr::kFlags] & afu::sprite::spr::kVisible)) n += " (hidden)";
        return n;
      };
      std::string state = ship ? "ship" : "away";
      if (ship) {
        if (bridge.talk.on) state += ", on the viewscreen: " + sprite_name(bridge.talk.target);
        else if (bridge.viewscreen) state += ", viewscreen: " + sprite_name(bridge.view_space);
        if (astro.open) state += ", astrogation";
        if (tp.open) state += ", transporter";
        if (holo.phase) state += ", holodeck " + std::to_string(holo.phase);
        if (eng.open) state += ", engineering";
      }
      if (menu_open) state += ", menu";
      static std::string last_state;
      static afu::FullPalette last_palette{};
      static bool have_palette = false;
      if (state != last_state) {
        log_line("screen: " + state);
        last_state = state;
      }
      if (!have_palette || std::memcmp(&last_palette, &r.palette, sizeof last_palette) != 0) {
        int lo = 0, hi = 0;
        for (int k = 0; k < 256; ++k)
          if (!have_palette || std::memcmp(&last_palette[std::size_t(k)], &r.palette[std::size_t(k)], sizeof r.palette[0]) != 0)
            ++(k < 128 ? lo : hi);
        unsigned sum = 0;
        for (int k = 0; k < 256; ++k)
          sum = sum * 31 + r.palette[std::size_t(k)].r * 7 + r.palette[std::size_t(k)].g * 3 + r.palette[std::size_t(k)].b;
        // colours that cycle (engineering's lights, fades) change every frame: after three such
        // changes in the same screen with nothing new causing them, one line says so and the rest are quiet
        static int quiet_run = 0;
        static std::string quiet_state;
        if (palette_cause.empty() && state == quiet_state) ++quiet_run;
        else quiet_run = 0;
        quiet_state = state;
        char t[96];
        std::snprintf(t, sizeof t, "colours: %d low, %d high changed (set %08x)", lo, hi, sum);
        if (quiet_run < 3) log_line(std::string(t) + (palette_cause.empty() ? "" : ", " + palette_cause) + "; " + state);
        else if (quiet_run == 3) log_line("colours keep changing (cycling or fading); " + state);
        last_palette = r.palette;
        have_palette = true;
      }
      palette_cause.clear();  // (a cause that changed nothing this frame is not kept for a later change)
    }
    // The outgoing session may already have dismantled its transporter
    // room. Leave the last complete picture up until the new room draws.
    if (reload) break;
    // Release the held picture before choosing this frame's wide layout.
    if (!arrival_frozen.empty() && (host.runner.line() || host.runner.menu() ||
        (host.bridge_ticks >= 1 && !host.runner.busy()) || SDL_GetTicks() - arrival_since > 10000))
      arrival_frozen.clear();
    configure_station();
    const bool sprite_scaling = !ship && g.display.enhanced() && g.graphics.sprite_scaling;
    const bool transporting = host.tng_transporter && std::any_of(r.room.actors.begin(), r.room.actors.end(),
        [](const Actor& a) { return a.transport.has_value(); });
    const bool layered = sprite_scaling || transporting || (g.display.enhanced() && g.graphics.wide_canvas && (!astro.open || station.view)) ||
                         (g.display.enhanced() && g.graphics.new_cutscenes && ship && !astro.open && (bridge.talk.on || bridge.viewscreen));
    if (layered) layers.begin(canvas, layout, r.room.background, sprite_scaling);
    else { canvas.plane = {}; canvas.pad = 0; }
    draw(r.room, *r.bank, canvas, layered ? &layers : nullptr);
    if (beam_dump && transporting) {
      for (const auto& s : layers.scaled) {
        if (!s.beam) continue;
        if (s.beam.seconds*24 >= beam_frame && beam_frame < 96)
          g.display.save_next(std::string(beam_dump)+(ship ? "_ship_" : "_away_")+std::to_string(beam_frame++)+".bmp");
        break;
      }
    } else beam_frame = 0;
    if (ship && bridge.talk.on && !host.runner.busy()) afu::bridge::close_view_talk(bridge, r);  // back to the bridge
    if (ship && holo.phase != 0) {  // the holodeck's steps, each waiting for its sound
      if (holo.waited_phase != holo.phase) {
        holo.waited_phase = holo.phase;
        holo.waited_since = r.room.clock;
      }
      const bool sound_done = !sounds || !holo.door || !sounds->playing(holo.door) || r.room.clock - holo.waited_since > 0x123 * 6;
      host.ship_hold = true;
      if (holo.phase == 1 && sound_done) {  // the door is open: holoon.mac, holodeck.rm, the list at (50,50)
        play_sound("holoon.mac");
        (drop_title(), afu::bridge::begin_ship_room(holo.room, r, "holodeck.rm"));
        std::vector<std::string> titles;
        holo.ids.clear();
        for (std::size_t k = 0; k < movies.size() && titles.size() < 0x28; ++k)  // 0x19e34: seen ones, at most 40
          if (k < host.movie_seen.size() && host.movie_seen[k]) {
            titles.push_back(afu::language::pack.get(movies[k].comment, "film"));
            holo.ids.push_back(movies[k].id);
          }
        if (art) {
          holo.box = afu::away::layout_choices(*art, titles, 0x32, 0x32);  // ram 0x102f14 = (0x32, 0x32)
          holo.box->line_gap = 0;  // +0x74 = 0 after the layout
        }
        station.films = std::move(titles);
        station.choose(0);
        holo.phase = 2;
      } else if (holo.phase == 3 && sound_done) {  // the door has closed: the bridge again
        afu::bridge::end_ship_room(holo.room, r);
        holo.phase = 0;
        holo.pressed = false;
        host.ship_hold = false;
      } else if (holo.phase == 4 && sound_done) {
        holo.door = sounds ? sounds->play_file("holoon.mac", 0, 0x7fff) : 0;
        holo.phase = 5;
      } else if (holo.phase == 5 && sound_done) {
        for (const auto& m : movies)
          if (m.id == holo.film) { film_by_name(m.file); break; }
        play_sound("holooff.mac");
        holo.phase = 2;
      }
    }
    if (ship && comp.open) {  // 0x556ba -> 0x5785a: the greeting, once, then the computer's hum
      if (!comp.spoke) {
        comp.spoke = true;
        if (ship_systems() != 0) play_voice("fe090081.vac");
        comp_second_voice = r.room.clock + 0x3c * 4;
      } else if (comp_second_voice >= 0 && r.room.clock >= comp_second_voice) {
        comp_second_voice = -1;
        const int sys = ship_systems();
        play_voice(sys == 100 ? "fe090082.vac" : sys == 0 ? "fe090098.vac" : "fe0900aa.vac", true);
        if (sounds) sounds->set_bed("compute.rac", 0x3fff, true, 0x19740);  // 0x57908
      }
    }
    if (ship && !bridge.talk.on && !holo.room.on && !comp_room.on && !tp_room.on && !astro_room.on && !end_room.on) afu::bridge::draw_panel(canvas, bridge, r, r.room.clock);
    if (ship && astro.open && astro_loading_until) {
      if (font4) afu::away::draw_text(canvas, *font4, 0x50, 0x8c, afu::language::pack.get("ACCESSING ASTROGATION CHARTS", "chart"));
    } else if (ship && astro.open && art) {
      afu::astro::draw_astro(canvas, astro, {font0 ? &*font0 : nullptr, &art->font, font4 ? &*font4 : nullptr});
      chart_shown = astro.chart.valid;
      planet_shown = astro.planet_scene.valid;
    }
    tp_drag_drawn = false;
    sv = ship_view();
    console.configure(sv,tp.open);
    const auto ship_mouse = console_point(mouse_x,mouse_y);
    if (ship && tp.open && art && number_font) {
      if (sv && !tp.map) afu::bridge::transporter_press(tp,r,20,390,tp_io);
      if (ship_mouse.x != tp_mouse_x || ship_mouse.y != tp_mouse_y) {  // event 1: the pointer moved
        tp_mouse_x = ship_mouse.x;
        tp_mouse_y = ship_mouse.y;
        afu::bridge::transporter_move(tp, r, tp_mouse_x, tp_mouse_y, tp_button);
      }
      tp_drag_drawn = afu::bridge::draw_transporter(canvas, tp, r, art->font, *number_font, mouse_x, mouse_y);
    }
    if (ship && comp.open && art && number_font) afu::bridge::draw_computer(canvas, comp, art->font, *number_font, r.room.clock);
    if (layered && ship && comp.open && art && number_font) layers.replace(canvas);
    if (layered && sv) {
      if (!console_input()) console.close();
      console.draw(layers,canvas,r,*art,*number_font,font4 ? &*font4 : nullptr,bridge,tp,
                   sv.ultra && !tp.open ? viewer_picture() : -1,sv.locate(layout,mouse_x,mouse_y),nearest(r.palette,0,130,198));
    }
    if (ship && holo.room.on && bridge.sensor.size() > 1)  // the BRIDGE button: sensor.mrg 1, 0 while held
      afu::away::blit(canvas, bridge.sensor[holo.pressed ? 0 : 1], 0x1e4, 0x1aa);
    if (layered && station.view) {
      if (astro.open) {
        chart_base=canvas.pixels;
        const auto& sel = astro.sel;
        station.sister = station.crowded = false;
        if (astro.u && sel.sector >= 0 && std::size_t(sel.sector) < astro.u->sectors.size() && sel.system >= 0) {
          const auto& systems = astro.u->sectors[std::size_t(sel.sector)].systems;
          station.sister = std::size_t(sel.system) < systems.size() && (systems[std::size_t(sel.system)].flags & 2);
        }
        for (const auto& e : astro.list) station.crowded = station.crowded || e.x + std::max(e.w / 2, 12) > 350;
      }
      if (holo.phase==2 && station_input()) station.film_move(station.locate(layout,mouse_x,mouse_y));
      int mode = astro_loading_until && astro.open ? 0 :
          astro.open && astro.view == 1 && astro.chart.valid ? 3 : astro.view;
      station.draw(layers,eng.open?eng.canvas:canvas,*art,*number_font,font4?*font4:art->font,
                   eng.open?eng.page:mode,comp);
      layers.interface(canvas);
    }
    if (!host.runner.busy()) using_item = -1;
    if (panel) {  // health of the selected crew member, phaser marker (blinks every 0x32 ticks)
      panel->show_health = false;
      if (afu::script::Object* o = host.object_find_loaded(host.current_person()); o && o->phaser) {
        const auto& ph = *o->phaser;
        const int full = std::int8_t(ph[6]) > 0 ? std::int8_t(ph[6]) : 1;
        panel->health = std::max(0, int(std::int8_t(ph[7]))) * 100 / full;
        panel->stun = int(std::int8_t(ph[9])) * 100 / full;
        panel->show_health = true;
      }
      panel->phaser_slot = host.phaser_bar_slot;  // (the one setting: world +0x18 follows it)
      panel->blink = (r.room.clock / 0x32) % 3;
    }
    const auto point = av.locate(layout, mouse_x, mouse_y);
    const int room_x = av ? point.x : mouse_x, room_y = av ? point.y : mouse_y;
    const bool in_scene = av ? point.area == View::Area::Room : layout.room(mouse_x, mouse_y);
    sides.update_drag(point, display_order, held);
    const int in_hand = sides.dragging >= 0 ? sides.dragging : held;
    if (av) {
      layers.away = av;
      std::vector<SideControls::Member> members;
      for (auto* member : host.away_team()) {
        const int id = r32o(member->m, 0);
        if (!(member->m[4] & 0x20) || std::int8_t(member->m[0x30]) != host.current_screen()) continue;
        int health = -1, stun = 0;
        if (member->phaser) {
          const auto& ph = *member->phaser;
          const int full = std::max(1, int(std::int8_t(ph[6])));
          health = std::max(0, int(std::int8_t(ph[7]))) * 100 / full;
          stun = int(std::int8_t(ph[9])) * 100 / full;
        }
        members.push_back({id,health,stun,!crew_down(id)});
      }
      const bool interactive = side_input() && !host.runner.busy() && !host.keys_blocked;
      const auto hover = interactive ? point : View::Point{View::Area::Outside,-1,-1};
      const auto edge = sides.hit(hover);
      if (sides.dragging >= 0 && edge.kind == Control::Scroll) {
        if (r.room.clock >= sides.next_scroll) {
          sides.scroll(edge.value);
          sides.next_scroll = r.room.clock + 80;
        }
      } else sides.next_scroll = 0;
      sides.draw(layers, r, *panel, *art, number_font ? *number_font : art->font, display_order,
                 members, host.current_person(), in_hand >= 0 ? in_hand : using_item, hover);
    } else if (panel) {  // the item in hand (or being used) is not in its slot
      const std::int32_t hidden = held >= 0 ? held : using_item;
      std::vector<std::uint8_t> keep;
      for (std::size_t k = 0; k < panel->items.size(); ++k) {
        keep.push_back(panel->items[k].s[afu::sprite::spr::kFlags]);
        if (k < item_ids.size() && item_ids[k] == hidden) panel->items[k].s[afu::sprite::spr::kFlags] &= std::uint8_t(~1);
      }
      draw(*panel, r, canvas);
      for (std::size_t k = 0; k < panel->items.size(); ++k) panel->items[k].s[afu::sprite::spr::kFlags] = keep[k];
    }
    const int hover_item = point.area == View::Area::Side && side_ready() ? item_at(point) : -1;
    menu_boxes.clear();
    frames.clear();
    if (art) {
      // the status line follows the cursor while nothing runs, and stays while a script runs
      // it is worked out again only when the pointer moves (mouse move events 0x37b64 / 0x37a0a /
      // 0x38a00; a move while a line or script holds the screen is not seen)
      const bool fresh = status_fresh;  // (a screen change: looked at again, running script or not)
      status_fresh = false;
      if (fresh) status_object = -1;
      const bool pointer_moved = fresh || mouse_x != status_mouse_x || mouse_y != status_mouse_y;
      // (moves do not reach the away screen's window while 0x3b38c has it shut off either)
      if (pointer_moved && !fresh && (host.runner.busy() || host.keys_blocked)) {  // the move is used up
        status_mouse_x = mouse_x;
        status_mouse_y = mouse_y;
      }
      if (pointer_moved && (fresh || (!host.runner.busy() && !host.keys_blocked)) && panel) {
        status_mouse_x = mouse_x;
        status_mouse_y = mouse_y;
        // the status line keeps its text until something replaces it (0x37b64, 0x37a0a, 0x38a00)
        if (tric.open || asking_ship) {
        } else if (layout.pad && !in_scene) {
          status.clear();
          status_slot = status_object = -1;
        } else if (!av && panel->has_phaser && phaser_slot_at(mouse_x, mouse_y) >= 0) {
          const int ps = host.phaser_bar_slot;
          status = ps < 4 ? "Phaser on stun" : ps < 8 ? "Phaser on low setting" : ps < 12 ? "Phaser on medium setting" : "Phaser on high setting";
        } else if (room_y >= 0 && room_y < 400) {
          status_slot = -1;
          const std::int32_t id = host.object_at(room_x - 1, room_y - 1, panel && panel->mode == Mode::Use && held < 0, held >= 0);
          afu::script::Object* o = id >= 0 ? host.object_find(id) : nullptr;
          std::string name = id >= 0 ? host.object_name(id) : std::string();
          if (!name.empty() && name[0] == '[') name.clear();
          if (!o || o->m[0xc9] == 2 || o->m[0xc9] == 3) {
            status.clear();  // 0x37b64: nothing (or a square) under the pointer
            status_object = -1;
          } else if (id != status_object) {  // only when the object under the pointer changes (0x1597d0)
            status_object = id;
            if (name.empty()) {
            } else if (held >= 0) {
              status = use_text(held, id);
            } else if (pressed_on >= 0 && pressed_on != id && drag_icon) {
              status = use_text(pressed_on, id);
            } else if (panel->mode == Mode::Use) {
              if (id > 0x10) status = use_text(id, -1);  // (the crew: the line stays)
            } else {
              const char* verb = panel->mode == Mode::Look ? "Look at" : panel->mode == Mode::Talk ? "Talk to" : "Walk to";
              status = afu::language::action(verb, name);
            }
          }
        } else if (const int slot = slot_at(mouse_x, mouse_y); slot != status_slot) {  // 0x37a0a: on entering a slot
          status_slot = slot;
          if (slot >= 0 && item_ids[std::size_t(slot)] != held) {
            const std::string name = host.object_name(item_ids[std::size_t(slot)]);
            if (panel->mode == Mode::Look) status = afu::language::action("Look at", name);
            else if (panel->mode == Mode::Use) status = held >= 0 ? (held > 0x10 ? use_text(held, item_ids[std::size_t(slot)]) : status) : afu::language::action("Use", name);
          }
        }
      }
      if (ship && pointer_moved && !host.runner.busy() && !bmenu && holo.phase == 0 && !comp.open && !tp.open && !astro.open) {  // 0x5f459: the place's name; 7: cleared
        status_mouse_x = mouse_x;
        status_mouse_y = mouse_y;
        bridge.hover = afu::bridge::hotspot_at(bridge, ship_mouse.x, ship_mouse.y);
        bridge.status = bridge.hover >= 0 ? afu::language::pack.get(afu::bridge::kHotspots[std::size_t(bridge.hover)].name) : "";
      }
      if (ship && bmenu) {
        int lit = -1;
        for (std::size_t k = 0; k < bmenu_boxes.size(); ++k)
          if (mouse_x >= bmenu_boxes[k][0] && mouse_x <= bmenu_boxes[k][2] && mouse_y >= bmenu_boxes[k][1] &&
              mouse_y <= bmenu_boxes[k][3])
            lit = int(k);
        std::array<int, 4> f{};
        canvas.floating = bmenu->moved && layered;
        auto labels = bmenu->items;
        for (auto& label : labels) label = afu::language::pack.get(label, "object");
        bmenu_boxes = afu::bridge::draw_menu(canvas, *art, bridge.lit ? &*bridge.lit : nullptr, bmenu->x, bmenu->y,
                                             labels, lit, &f);
        canvas.floating = false;
        frames.push_back({Win::Menu, f, 40, 16, 16, 16});  // style 0x102f34's insets
      }
      auto place_choice = [&](ChoiceBox& box, std::optional<int> x) {
        if (box.area || !layered) return;
        // Include the protruding scroll buttons in the draggable footprint.
        if (layout.pad || box.x < 0 || box.x + box.width > 640)
          box.x = layout.bounds(afu::sprite::Layout::Area::Canvas).place(x.value_or(box.x), box.width + box.overhang());
      };
      if (ship && holo.phase == 2 && holo.box && !station.view) {
        place_choice(*holo.box, {});
        draw_choice_box(canvas, *art, number_font ? &*number_font : nullptr, *holo.box, mouse_x, mouse_y);
        frames.push_back({Win::Holo, {holo.box->x, holo.box->y, holo.box->x + holo.box->width - 1,
                                        holo.box->y + holo.box->height - 1}, 8, 8, 8, 8});
      }
      if (ship && replay_box) {
        place_choice(*replay_box, wide_choice);
        draw_choice_box(canvas, *art, number_font ? &*number_font : nullptr, *replay_box, mouse_x, mouse_y);
        frames.push_back({Win::Replay, {replay_box->x, replay_box->y, replay_box->x + replay_box->width - 1,
                                        replay_box->y + replay_box->height - 1}, 8, 8, 8, 8});
      }
      if (voice && !captions.empty()) {
        const int queued = SDL_GetAudioStreamQueued(voice);
        while (!captions.empty() && queued <= captions.front().bytes_after) captions.pop_front();
        if (text_on && !captions.empty() && !captions.front().lines.empty() && !host.runner.line()) {
          const auto& lines = captions.front().lines;
          int w = 0;
          for (auto& s : lines) w = std::max(w, text_width(art->font, s));
          const int h = 20 * int(lines.size()) + 20;
          draw_frame(canvas, *art, 304-w/2, 374-h, w+32, h);
          int y = 386-h;
          for (auto& s : lines) {
            draw_text(canvas, art->font, 320-text_width(art->font,s)/2, y, s);
            y += 20;
          }
        }
      }
      if (ship && !notice.empty() && r.room.clock < notice_until) {
        const int w = text_width(art->font, notice) + 48;
        draw_frame(canvas, *art, 320 - w / 2, 170, w, 56);
        draw_text(canvas, art->font, 320 - w / 2 + 24, 190, notice);
      }
      if (ship && !bmenu && !host.runner.busy() && door_closing >= 0) {  // the lounge's door closes after the line
        door(door_closing, 3);
        play_sound("doorclos.mac");
        door_closing = -1;
      }
      if (!ship && !av && !status.empty()) draw_status(canvas, *art, afu::language::pack.get(status));
      if (side_input() && !host.runner.busy() && !host.keys_blocked) {
        const auto over = sides.hit(point);
        std::string tip;
        if (over.kind == Control::Item) {
          if (hover_item >= 0) {
            if (in_hand == hover_item) tip = afu::language::action("Put back", host.object_name(hover_item));
            else if (in_hand >= 0) tip = use_text(in_hand, hover_item);
            else if (panel->mode == Mode::Look) tip = afu::language::action("Look at", host.object_name(hover_item));
            else tip = afu::language::action("Use", host.object_name(hover_item));  // the room verb can be "Get" for a carried item
          } else if (in_hand >= 0 && sides.at(display_order, over.value) < 0) tip = "Move here";
        } else if (in_scene && status_object >= 0) {
          tip = sides.dragging >= 0 ? use_text(sides.dragging, status_object) : status;
        } else if (!av.wide()) {
          if (over.kind == Control::Crew) tip = host.object_name(over.value);
          if (over.kind == Control::Computer) tip = "Menu";
          if (over.kind == Control::Hail) tip = "Hail";
          if (over.kind == Control::Action) {
            constexpr const char* names[] = {"Look","Use","Talk","Walk"};
            tip = names[over.value];
          }
        }
        if (!tip.empty()) {
          tip = afu::language::pack.get(tip, "panel");
          const int w = text_width(art->font,tip)+24;
          const int tx = layout.bounds(afu::sprite::Layout::Area::Canvas).place(mouse_x > 320 ? mouse_x-w-42 : mouse_x+32,w);
          const int ty = std::clamp(mouse_y-16,0,444);
          draw_frame(canvas,*art,tx,ty,w,36);
          draw_text(canvas,art->font,tx+12,ty+11,tip);
        }
      }
      if (host.runner.line()) {
        const bool view_line = ship && bridge.talk.on;
        canvas.floating = view_line ? view_moved : (layout.pad && wide_speech.has_value());
        // with TEXT OFF the original puts the box off the screen (0x1e3d0). A line that cannot be heard (no
        // recording, no sound device) still shows here, or it would be lost
        const bool shown = text_on || (line_shown_at >= 0 && !line_voiced);
        if (shown && view_line)  // 0x63278 puts the box at (320, 440) while the viewscreen talks
          frames.push_back({Win::ViewSpeech, draw_speech(canvas, *art, line_text, head ? &*head : nullptr, *r.bank,
                                                         view_speech_x, view_speech_y,
                                                         sv && !sv.ultra && !view_moved ? 409 : 480), 8, 8, 8, 8});
        else if (shown)
          frames.push_back({Win::Speech, draw_speech(canvas, *art, line_text, head ? &*head : nullptr, *r.bank,
                                                     layout.pad ? wide_speech.value_or(speech_left) : speech_left, speech_top), 8, 8, 8, 8});
        canvas.floating = false;
      } else if (const auto* menu = host.runner.menu()) {
        const bool expanded = g.display.enhanced() && g.graphics.expanded_choices;
        const bool resize = cbox && cbox->expanded && cbox->expanded->pad != layout.pad;
        if (!cbox || cbox_for != *menu || resize || expanded != cbox->expanded.has_value()) {
          int keep = 0;
          if (resize && cbox_for == *menu && !cbox->regions.empty()) keep = cbox->regions.front()[4];
          if (drag && drag->kind == Win::Choice) drag.reset();
          cbox_for = *menu;
          if (expanded) {
            cbox = layout_expanded_choices(*art, *menu, choice_left, choice_top, layout.pad, keep);
            // The original viewer has a dedicated reply strip at the bottom.
            // Grow upwards from it until the player chooses a floating position.
            if (ship && bridge.talk.on && !choice_moved && !wide_choice) {
              cbox->x = (640 - cbox->width - cbox->overhang()) / 2;
              cbox->y = 480 - cbox->height;
            }
          } else if (ship && bridge.talk.on)
            cbox = afu::away::layout_choices(*art, *menu, 0, 0, afu::away::kViewscreenArea);
          else
            cbox = afu::away::layout_choices(*art, *menu, choice_left, choice_top);
        }
        place_choice(*cbox, wide_choice);
        draw_choice_box(canvas, *art, number_font ? &*number_font : nullptr, *cbox, mouse_x, mouse_y);
        if (!cbox->area)  // in the viewscreen's text area there is no frame to hold
          frames.push_back({Win::Choice, {cbox->x, cbox->y, cbox->x + cbox->width - 1, cbox->y + cbox->height - 1}, 8, 8, 8, 8});
      } else {
        cbox.reset();
      }
      if (host.tricorder_pending && !tric.open) {
        open_tricorder(host.tricorder_request);
        if (!tric.open) host.tricorder_pending = false;
      }
      if (tric.open && number_font) tricorder_draw(canvas, tric, *r.bank, art->font, *number_font);
      if (const auto* q = host.runner.asked()) {
        if (!req_icon) {
          req_icon = make_static(r, icon_file(r, q->icon), q->x + 5, q->y + 87);
          if (req_icon) {
            Room scratch;
            scratch.clock = r.room.clock;
            scratch.actors.push_back(std::move(*req_icon));
            update(scratch, *r.bank);
            req_icon = std::move(scratch.actors[0]);
          }
        }
        std::array<int, 4> f{};
        canvas.floating = layered && (req_dx < -q->x || (layout.pad && req_dx != 0));
        req_boxes = draw_requester(canvas, *art, q->text, q->buttons, req_icon ? &*req_icon : nullptr, *r.bank,
                                   nearest(r.palette, 32, 142, 227), q->x + req_dx, q->y + req_dy,
                                   number_font ? &*number_font : nullptr, mouse_x, mouse_y, &f);
        canvas.floating = false;
        frames.push_back({Win::Request, f, 8, 8, 8, 8});
      } else {
        req_icon.reset();
        req_dx = req_dy = 0;
      }
      std::array<int, 4> ask_frame{};
      canvas.floating = layered && (ask_dx < -320 || (layout.pad && ask_dx != 0));
      if (asking_ship)
        ask_boxes = draw_requester(canvas, *art, afu::language::pack.get("Do you wish to contact the ship?", "contact"),
                                   {afu::language::pack.get("Hail", "contact"), afu::language::pack.get("Ignore", "contact")}, ask_icon ? &*ask_icon : nullptr,
                                   *r.bank, nearest(r.palette, 32, 142, 227), 320 + ask_dx, 200 + ask_dy,
                                   number_font ? &*number_font : nullptr, mouse_x, mouse_y, &ask_frame);
      if (asking_ship) frames.push_back({Win::Ask, ask_frame, 8, 8, 8, 8});
      else ask_dx = ask_dy = 0;
      canvas.floating = false;
      if (drag) {  // the outline follows the pointer (0x34050: the pixels inverted)
        const auto [dx, dy] = drag_delta(*drag, mouse_x, mouse_y);
        const int x0 = drag->r[0] + dx, y0 = drag->r[1] + dy, x1 = drag->r[2] + dx, y1 = drag->r[3] + dy;
        auto inv = [&](int x, int y) {
          canvas.invert(x, y);
        };
        for (int x = x0; x <= x1; ++x) { inv(x, y0); if (y1 != y0) inv(x, y1); }
        for (int y = y0 + 1; y < y1; ++y) { inv(x0, y); if (x1 != x0) inv(x1, y); }
      }
    }
    if (eng.open) canvas.pixels = eng.canvas.pixels;
    if (tp.open) {  // what the transporter room last showed (kept for the holodeck's door, above)
      tp_last_frame = canvas.pixels;
      tp_last_palette = r.palette;
    }
    if (!arrival_frozen.empty()) canvas.pixels = arrival_frozen;
    if (holo.phase == 1 && !holo.frozen.empty()) canvas.pixels = holo.frozen;
    else holo.frozen.clear();
    // The saved indexed canvas has no side panels. During a wide hold,
    // keep the already presented frame while the scripts and audio run.
    // The same for a live scene on the viewer: the canvas only has the original picture under it.
    const bool live_viewer_held = !arrival_frozen.empty() && g.display.enhanced() && g.graphics.new_cutscenes;
    if (((wide_stations() && (!arrival_frozen.empty() || !holo.frozen.empty())) || live_viewer_held) && !menu_open) {
      SDL_Delay(5);
      continue;
    }
    if (layered && ((eng.open && !station.view) || !arrival_frozen.empty() || !holo.frozen.empty())) layers.replace(canvas);
    // the viewer's stars pass at the ship's own speed; a film or another screen is a pause, not a leap
    // (a new speed takes hold after Picard's "Engage", as the viewer opens)
    if (ship) {
      const std::uint64_t now = SDL_GetTicksNS();
      const float warp = bridge.ship.travelling && bridge.ship.at_warp_picture ? float(bridge.ship.warp) / 100.0f : 0.0f;
      if (star_travel_at == 0) star_travel.speed = warp;  // (a game loaded under way)
      else star_travel.step(engage_wait ? star_travel.speed : warp, std::min(0.1, double(now - star_travel_at) / 1e9));
      star_travel_at = now;
      g.display.set_star_travel(star_travel);
    }
    // the ship outside is known before the viewer opens: its scene gets ready meanwhile
    if (ship && !bridge.viewscreen && !bridge.talk.on && g.display.enhanced() && g.graphics.new_cutscenes && !eng.open && !astro.open)
      for (const char* stars : {"vwwarped.spr", "vwspace.spr"}) g.display.prepare_viewer(stars);
    if (ship && !bridge.viewscreen && !bridge.talk.on && g.display.enhanced() && g.graphics.new_cutscenes && !eng.open && !astro.open)
      if (const int f = viewer_picture(); f >= 0 && f < int(r.sprite_names.size())) {
        std::string name = r.sprite_names[std::size_t(f)] + ".spr";
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        // the chase: once its picture is ready, the Enterprise's model too, for the films that can follow at any word
        if (g.display.prepare_viewer(name) && name == "vwsttrac.spr" && !std::exchange(chase_read, true)) g.display.expect_film("tracbloc.fvf");
      }
    // the main viewer's picture as a live 3D scene, where there is one (Enhancements/Cinematics)
    if (layered && ship && (bridge.talk.on || bridge.viewscreen) && !eng.open && !comp.open && !astro.open && !tp.open && holo.phase == 0 &&
        !ending && !end_room.on && arrival_frozen.empty()) {
      const int a = bridge.talk.on ? bridge.talk.target : bridge.view_space;
      if (a >= 0 && a < int(r.room.actors.size())) {
        const auto& s = r.room.actors[std::size_t(a)].s;
        std::uint32_t f = 0;
        std::memcpy(&f, &s[afu::sprite::spr::kFrame], 4);
        if (f && (s[afu::sprite::spr::kFlags] & afu::sprite::spr::kVisible)) {
          std::string name = r.bank->name_of(f);
          for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
          if (g.display.prepare_viewer(name)) {
            if (viewer_opening.empty()) viewer_opening = afu::bridge::viewer_opening(*r.bank, viewer_box);
            layers.viewer = {name, viewer_opening, viewer_box[0], viewer_box[1], viewer_box[2], viewer_box[3]};
            if (g.display.viewer_sky_only(name)) {  // the picture stays: the stars only around what it shows
              const std::span<const std::uint8_t> picture(r.room.background.data(), 640 * 364);
              if (!std::equal(picture.begin(), picture.end(), viewer_sky_picture.begin(), viewer_sky_picture.end()) ||
                  std::memcmp(&viewer_sky_colours, &r.palette, sizeof r.palette) != 0) {
                viewer_sky_picture.assign(picture.begin(), picture.end());
                viewer_sky_colours = r.palette;
                viewer_sky = afu::bridge::viewer_sky(picture, r.palette, viewer_opening);
                ++viewer_sky_version;
              }
              layers.viewer.opening = viewer_sky;
              layers.viewer.version = viewer_sky_version;
            }
          }
        }
      }
    }
    if (menu_open) pause_menu_draw(canvas, menu, r);
    // the pointer (objects/awaycurs.cpp): over the panel the arrow; in the picture the mode's
    // picture (0x3d691: look 0, use 2, talk 4, walk 6, +1 over something), an exit arrow (8 + object
    // byte 0x31 when byte 0x32 is odd, in walk mode), or the item in hand (0x3d89d)
    if (layout.contains(mouse_x, mouse_y)) {
      auto put = [&](int x, int y, std::uint8_t v) {
        if (v != 0x0d) canvas.put(x, y, v);
      };
      auto g16 = [](const std::vector<std::uint8_t>& v, std::size_t at) { std::int16_t x; std::memcpy(&x, &v[at], 2); return int(x); };
      auto s16 = [](std::vector<std::uint8_t>& v, std::size_t at, int x) { const std::int16_t y = std::int16_t(x); std::memcpy(&v[at], &y, 2); };
      bool drawn = tp_drag_drawn;
      if (host.wait_shown && host.wait_due && host.runner.busy() && !host.runner.line() && !host.runner.menu() && !host.runner.asked() && !asking_ship && !tric.open &&
          host.wait_picture < int(wait_pointers.size())) {  // the wait pointer (0x3db6a); a speech box, menu or
                                                            // requester (0x1e3d0 / 0x1ffb2 -> 0x3d791(1)) puts it away
        const auto& p = wait_pointers[std::size_t(host.wait_picture)];
        for (int y = 0; y < p.height; ++y)
          for (int x = 0; x < p.width; ++x) put(mouse_x - 16 + x, mouse_y - 16 + y, p.pixels[std::size_t(y) * p.width + std::size_t(x)]);
        drawn = true;
      }
      // 0x37dc9: dragging an object (use mode) more than 15 pixels: its icon (not the default one)
      if (pressed_on >= 0 && !drag_icon && pressed_on > 0x10 &&
          (!in_scene || std::abs(room_x - pressed_x) > 15 || std::abs(room_y - pressed_y) > 15)) {
        const std::string file = icon_file(r, pressed_on);
        if (file != "deficon.spr") drag_icon = make_static(r, file, 0, 0);
      }
      // the arrow only over the panel's left part (0x38f7b on window (0,400)-(0xf1,479)) and over
      // the phaser bar when a phaser is carried; over the item slots the mode's pointer, lit (0x37a0a)
      const bool over_items = mouse_y >= 0x1ab && mouse_y <= 0x1da && mouse_x >= 0xf2 && mouse_x <= 0x279 &&
                              !(mouse_x >= 0x19d && mouse_x <= 0x1ce);
      const bool tp_lit = ship && tp.open && !bmenu && !menu_open && afu::bridge::transporter_lit_pointer(tp, ship_mouse.x, ship_mouse.y);
      const bool arrow = !tp_lit && ((!in_scene && hover_item < 0) || menu_open || eng.open || (ship && (bridge.hover < 0 || bmenu || holo.phase != 0 || comp.open || tp.open || astro.open)) || asking_ship || host.runner.asked() || tric.open || host.runner.line() || host.runner.menu() || (!av && mouse_y >= 400 && mouse_x <= 0xf1) ||
                         (!av && panel && panel->has_phaser && mouse_x >= 0x19a && mouse_y >= 0x191 && mouse_y <= 0x1a4));
      if (!drawn && side_input() && in_hand >= 0 && !host.runner.busy() &&
          (in_scene || sides.dragging >= 0 || sides.hit(point).kind == Control::Item)) {
        sides.draw_hand(canvas,in_hand,mouse_x,mouse_y);
        drawn = true;
      }
      Actor* hand = nullptr;  // the picture that follows the pointer
      if (drag_icon) hand = &*drag_icon;
      else if (held >= 0 && panel && panel->mode == Mode::Use)
        for (std::size_t k = 0; k < item_ids.size() && k < panel->items.size(); ++k)
          if (item_ids[k] == held) hand = &panel->items[k];
      if (!drawn && !arrow && hand) {
        {
            Actor a = *hand;

            const int w = g16(a.s, afu::sprite::spr::kShownW), h = g16(a.s, afu::sprite::spr::kShownH);
            const int mx = g16(a.s, afu::sprite::spr::kMposX), my = g16(a.s, afu::sprite::spr::kMposY);
            const int hx = mx ? mx : w / 2, hy = my ? my : h / 2;
            s16(a.s, afu::sprite::spr::kX, mouse_x - hx + w / 2);
            s16(a.s, afu::sprite::spr::kY, mouse_y - hy + h);
            a.s[afu::sprite::spr::kFlags] |= afu::sprite::spr::kVisible;
            afu::sprite::draw_sprite(canvas, a.s, *r.bank);
            drawn = true;
          }
      }
      if (!drawn && (arrow || cursors.size() < 12 || host.runner.line() || host.runner.menu())) {
        static const char* kArrow[16] = {"WW", "WBW", "WBBW", "WBBBW", "WBBBBW", "WBBBBBW", "WBBBBBBW", "WBBBBBBBW",
                                         "WBBBBBBBBW", "WBBBBBWWWWW", "WBBWBBW", "WBW.WBBW", "WW..WBBW", ".....WBBW",
                                         ".....WBBW", "......WWW"};
        for (int y = 0; y < 16; ++y)
          for (int x = 0; kArrow[y][x]; ++x)
            if (kArrow[y][x] != '.') put(mouse_x + x, mouse_y + y, eng.open ? (kArrow[y][x] == 'W' ? eng_white : 0) : kArrow[y][x] == 'W' ? 0x8f : 0x80);
        drawn = true;
      }
      if (!drawn) {
        static const int kHot[12][2] = {{18, 11}, {18, 11}, {33, 11}, {33, 11}, {4, 4}, {4, 4},
                                        {33, 22}, {33, 22}, {36, 22}, {36, 22}, {36, 22}, {36, 22}};
        const Mode mode = panel ? panel->mode : Mode::Walk;
        int index = mode == Mode::Look ? 0 : mode == Mode::Use ? 2 : mode == Mode::Talk ? 4 : 6;
        if (ship) {  // 0x5f459: the talk pointer lit for the crew and the replay, else the use pointer lit
          const int code = bridge.hover >= 0 ? afu::bridge::kHotspots[std::size_t(bridge.hover)].code : 0;
          index = !tp_lit && code >= 0x32 && code <= 0x36 ? 5 : 3;
        }
        const std::int32_t id = !ship && in_scene && room_y < 400 ? host.object_at(room_x - 1, room_y - 1, panel && panel->mode == Mode::Use && held < 0, held >= 0) : -1;
        afu::script::Object* o = id >= 0 ? host.object_find(id) : nullptr;
        if (ship) {
        } else if (hover_item >= 0) {
          index = mode == Mode::Look ? 1 : 3;  // lit eye or hand, matching item_click
        } else if (room_y >= 400) {
          // 0x37a0a: over an item, lit in look mode (and use mode with nothing in hand); elsewhere
          // on the panel the pointer stays as it was
          if (over_items && slot_at(mouse_x, mouse_y) >= 0 && (mode == Mode::Look || mode == Mode::Use)) index += 1;
          else index = last_pointer;
        } else if (o && o->m[0xc9] != 2 && o->m[0xc9] != 3) {
          const std::int8_t exit = std::int8_t(o->m[0x32]);
          if (exit > 0 && mode == Mode::Walk && (exit & 1)) index = 8 + o->m[0x31];
          else index += 1;
        } else if (mode == Mode::Walk) {
          std::int32_t c4 = 0;
          if (host.f3fa61_r(0, room_x, room_y, c4, nullptr)) index += 1;
        }
        index = std::clamp(index, 0, 11);
        last_pointer = index;
        const auto& pic = cursors[std::size_t(index)];
        for (int y = 0; y < pic.height; ++y)
          for (int x = 0; x < pic.width; ++x)
            put(mouse_x - kHot[index][0] + x, mouse_y - kHot[index][1] + y, pic.pixels[std::size_t(y * pic.width + x)]);
      }
    }
    if (sounds) sounds->bed_fade(std::clamp(host.music_fade, 0, 17));
    {  // the log: when what is shown does not use the room's colours, say so (once per change)
      const char* shown_from = eng.open ? "engineering" : !holo.frozen.empty() ? "the transporter room (frozen)" : "";
      static std::string last_from;
      if (last_from != shown_from) {
        log_line(std::string("colours shown from ") + (*shown_from ? shown_from : "the room"));
        last_from = shown_from;
      }
    }
    // Resolve the original DAC rounding once per palette entry for both paths.
    const int fade = std::clamp(host.screen_fade, 0, 17);  // 0x2388c: the palette times level / 17
    std::array<std::uint32_t, 256> colours{};
    const auto& pal = eng.open ? eng.palette : !holo.frozen.empty() ? holo.frozen_palette : !arrival_frozen.empty() ? arrival_palette : r.palette;
    auto full = [](int v) { return std::uint32_t(v | v >> 6); };
    for (std::size_t k = 0; k < 256; ++k) {
      const afu::Rgb& c = pal[k];
      if (fade == 17) colours[k] = full(c.r) << 16 | full(c.g) << 8 | full(c.b);
      else colours[k] = full(c.r * fade / 17 & 0xfc) << 16 | full(c.g * fade / 17 & 0xfc) << 8 | full(c.b * fade / 17 & 0xfc);
    }
    for (std::size_t i = 0; i < rgb.size(); ++i) rgb[i] = colours[canvas.pixels[i]];
    const bool planet_now = planet_shown && astro.open && astro.planet_scene.drawn.size() == canvas.pixels.size();
    if ((chart_shown && astro.open && astro.chart.drawn.size() == canvas.pixels.size()) || planet_now) {
      // the chart's or planet's window: what was drawn after it (the pointer, the panel's edge) shown over it
      chart_over.clear();
      const std::vector<std::uint8_t>& drawn = planet_now ? astro.planet_scene.drawn : astro.chart.drawn;
      const int wx0 = planet_now ? astro.planet_scene.x0 : astro.chart.x0, wy0 = planet_now ? astro.planet_scene.y0 : astro.chart.y0;
      const int wx1 = planet_now ? wx0 + 119 : astro.chart.x1, wy1 = planet_now ? wy0 + 119 : astro.chart.y1;
      for (int y = wy0; y <= wy1; ++y)
        for (int x = wx0; x <= wx1; ++x) {
          const std::size_t i = std::size_t(y) * 640 + std::size_t(x);
          if (canvas.pixels[i] != drawn[i]) chart_over.push_back(std::uint32_t(i));
        }
      const auto* wide=layered && station.view ? &layers : nullptr;
      if (wide) {
        // Keep the native overlay marks, but not the pointer and dialogue
        // that are already on the separate UI plane.
        // The planet's scene reaches past its window: clear it there too, or a second pointer shows.
        if (planet_now) for (const auto& p : layers.scenes)
          for (int y=p.sy;y<p.sy+p.sh;++y) for (int x=p.sx;x<p.sx+p.sw;++x) {
            const std::size_t i=std::size_t(y)*640+std::size_t(x);
            rgb[i]=colours[chart_base[i]];
          }
        chart_over.clear();
        for (int y=wy0;y<=wy1;++y) for (int x=wx0;x<=wx1;++x) {
          int i=y*640+x;
          rgb[i]=colours[chart_base[i]];
          if(chart_base[i]!=drawn[i]) chart_over.push_back(std::uint32_t(i));
        }
      }
      if (planet_now) g.display.present_planet(rgb.data(), astro.planet_scene, chart_over, colours.data(),wide);
      else g.display.present_chart(rgb.data(), astro.chart, chart_over, colours.data(),wide);
    } else if (layered) {
      g.display.present_layers(layers, colours.data(), rgb.data());
    } else {
      g.display.present(rgb.data(), 640, 480, true);
    }
    chart_shown = planet_shown = false;
    SDL_Delay(5);
  }
  if (SDL_getenv("AFU_TRACE")) {
    for (const auto& t : host.trace) std::fprintf(stderr, "trace %s\n", t.c_str());
    for (const auto& l : host.runner.said) std::fprintf(stderr, "said [%s] %s\n", host.object_name(l.speaker).c_str(), l.text.c_str());
    for (const auto& u : host.unhandled) std::fprintf(stderr, "not connected: %s\n", u.c_str());
  }
  r.room.sounds = nullptr;
  sounds.reset();
  g.sessions++;
  return reload ? kReload : 0;
}

int main(int argc, char** argv) {
  SDL_SetLogOutputFunction(log_message, nullptr);
  if (const char* d = SDL_getenv("AFU_DIFFICULTY")) g.difficulty = std::atoi(d);  // tests
  if (SDL_getenv("AFU_BEAMIN")) g.beam_down = true;  // tests: AFU_SAVE is a game saved as the team beams down
  const bool exporting = argc > 1 && std::string_view(argv[1]) == "--export-language";
  if (exporting && argc != 3) return 2;
  if (!exporting) {
    afu::platform::log_open(afu::platform::user_folder(), std::string("OpenAFU ") + AFU_VERSION + ", " + AFU_BUILD_INFO);
    afu::platform::install_crash_log();
    afu::dos::set_problem_log([](const std::string& t) { log_once("game files: " + t); });
  }
  if (!choose_game(exporting)) {
    if (!exporting) afu::platform::log_close();
    return exporting ? 3 : 0;
  }
  if (!exporting) {
    const auto& pack = afu::language::pack;
    log_plain("language: " + (pack.text_dir.empty() ? "original" : afu::platform::path_text(pack.text_dir.filename())) +
              ", voices: " + (pack.voice_dir.empty() ? "original" : afu::platform::path_text(pack.voice_dir.filename())) + ", " +
              std::to_string(pack.messages.size()) + " translations, " + std::to_string(pack.rejected) + " rejected" +
              (pack.letters ? ", with its own font" : "") + (pack.missing.empty() ? "" : ", characters that cannot be shown: " + pack.missing));
    if (g.game) log_plain("game: " + g.game->description());
  }
  if (exporting) return afu::language::export_catalogue(*g.game, from_utf8(argv[2])) ? 0 : 4;
  int rc;
  do rc = session(argc, argv);
  while (rc == kReload);
  if (g.sound_device) SDL_CloseAudioDevice(g.sound_device);
  if (g.voice) SDL_DestroyAudioStream(g.voice);
  g.game_window.finish(g.window_ini, "gamewindow");
  g.display.close();
  afu::platform::log_close();
  if (g.sdl) SDL_Quit();
  return rc;
}
