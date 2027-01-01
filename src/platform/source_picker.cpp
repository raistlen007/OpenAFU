// SPDX-License-Identifier: GPL-3.0-or-later
// The launcher; see source_picker.h. Drawn with SDL's renderer at a variable width in the manner of a
// Starfleet computer panel: rounded frame bars, pill-shaped buttons, condensed capitals. The lettering is
// Antonio (SIL Open Font License, assets/Antonio-OFL.txt), built into the program.
#include "source_picker.h"

#include "log_file.h"
#include "window_state.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "afu/language.h"
#include "afu/language_install.h"
#include "afu/ui_text.h"
#include "lcars.h"
#include "launcher_fx.h"
#include "update_check.h"

namespace afu::platform {

namespace fs = std::filesystem;
using namespace lcars;
using afu::language::chop_utf8;
using afu::language::ui;
using afu::language::upper_utf8;

namespace {

fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string to_utf8(const fs::path& p) {
  auto u = p.u8string();
  return std::string(u.begin(), u.end());
}

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// Where a copy of the game is likely to be on this computer: CD drives holding the game's CD, and GOG or
// Steam folders named after the game.
std::vector<std::pair<std::string, fs::path>> likely_places() {
  std::vector<std::pair<std::string, fs::path>> out;
  std::error_code ec;
  auto look_in = [&](const fs::path& root, const std::string& what) {
    for (const auto& e : fs::directory_iterator(root, ec)) {
      std::error_code e2;
      if (!e.is_directory(e2)) continue;
      const std::string name = lower(to_utf8(e.path().filename()));
      if (name.find("final unity") != std::string::npos || name.find("finalunity") != std::string::npos ||
          name.find("final_unity") != std::string::npos)
        out.emplace_back(what, e.path());
    }
  };
#ifdef _WIN32
  wchar_t drives[256];
  const DWORD n = GetLogicalDriveStringsW(255, drives);
  for (const wchar_t* d = drives; n && n < 256 && *d; d += wcslen(d) + 1)
    if (GetDriveTypeW(d) == DRIVE_CDROM) {
      const fs::path p(d);
      if (fs::exists(p / "STTNG.ZIP", ec) || fs::exists(p / "sttng.zip", ec)) out.emplace_back("CD DRIVE", p);
    }
  for (const char* root :
       {"C:\\GOG Games", "C:\\Program Files (x86)\\GOG Galaxy\\Games", "C:\\Program Files (x86)\\GOG.com",
        "C:\\Program Files (x86)\\Steam\\steamapps\\common", "C:\\Program Files\\Steam\\steamapps\\common"})
    look_in(root, std::strstr(root, "Steam") ? "STEAM" : "GOG");
#elif defined(__APPLE__)
  for (const auto& e : fs::directory_iterator("/Volumes", ec)) {  // CDs and opened disk images
    std::error_code e2;
    if (fs::exists(e.path() / "STTNG.ZIP", e2) || fs::exists(e.path() / "sttng.zip", e2)) out.emplace_back("CD DRIVE", e.path());
  }
  look_in("/Applications", "GOG");
  if (const char* home = SDL_getenv("HOME")) {
    look_in(fs::path(home) / "GOG Games", "GOG");
    look_in(fs::path(home) / "Library/Application Support/Steam/steamapps/common", "STEAM");
  }
#else
  if (const char* home = SDL_getenv("HOME")) {
    look_in(fs::path(home) / "GOG Games", "GOG");
    look_in(fs::path(home) / ".steam/steam/steamapps/common", "STEAM");
    look_in(fs::path(home) / ".local/share/Steam/steamapps/common", "STEAM");
  }
#endif
  if (out.size() > 2) out.resize(2);
  return out;
}

struct DialogChoice {
  std::atomic<bool> done{false};
  std::string path;
};

void SDLCALL dialog_done(void* user, const char* const* list, int) {
  auto* c = static_cast<DialogChoice*>(user);
  if (list && list[0]) c->path = list[0];
  c->done = true;
}

struct Button {
  SDL_FRect box;
  int id;
};

bool inside(const SDL_FRect& b, float x, float y) { return x >= b.x && y >= b.y && x < b.x + b.w && y < b.y + b.h; }

}  // namespace

bool run_launcher(SDL_Window* window, SDL_Renderer* renderer, const std::string& problem, const std::string& gl_problem,
                  LauncherChoice& io) {
  SDL_ShowCursor();
  Font hero, title, big, body, small;
  if (!hero.init(renderer, 100) || !title.init(renderer, 50) || !big.init(renderer, 40) || !body.init(renderer, 27) ||
      !small.init(renderer, 21)) {
    log_line(std::string("FATAL the launcher could not be drawn: ") + SDL_GetError());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenAFU", ui("The launcher could not be drawn.").c_str(), window);
    return false;
  }
  Painter p(renderer);
  const bool gl_ok = gl_problem.empty();
  if (!gl_ok) io.graphics.enhanced = false;  // (shown as the only choice)
  // places worth offering (CD drives, GOG and Steam folders): only looked for when there is no copy yet
  const auto places = io.game ? std::vector<std::pair<std::string, fs::path>>{} : likely_places();

  // the launcher speaks the language of the text chosen in it
  afu::language::Pack words;
  std::string words_of;
  afu::language::ui_pack(&words);
  auto choose_words = [&] {
    if (io.language == words_of) return;
    words_of = io.language;
    words.load(io.languages_dir, words_of, "original");
  };
  choose_words();

  enum class State { Waiting, Scanning, Found, Failed };
  State state = io.game ? State::Found : problem.empty() ? State::Waiting : State::Failed;
  std::string detail = io.game ? io.game->description() : problem;
  std::thread scan;
  std::atomic<bool> scan_done{false};
  std::shared_ptr<afu::dos::GameFiles> scanned;
  std::string scan_report;
  fs::path scan_path;
  DialogChoice dialog;
  bool dialog_open = false;

  // INSTALL LANGUAGE PACK: what was picked is looked at, the player is asked, and then the pack is made
  enum class Install { Off, Choose, Reading, AskPack, AskGame, Working, Done, Failed };
  Install install = Install::Off;
  bool dialog_for_install = false;
  std::thread install_work;
  std::atomic<bool> install_done{false};
  fs::path install_path;
  std::string install_text, install_why, install_language;  // written by the thread, read once install_done is set
  Install install_next = Install::Off;
  std::vector<afu::GameText> texts_here, texts_there;
  afu::ProgramTexts labels;
  afu::PackAssets assets;
  afu::language::Installed installed;
  auto install_start = [&](Install during, std::function<void()> work) {
    if (install_work.joinable()) install_work.join();
    install = during;
    install_done = false;
    install_work = std::thread([&install_done, &install_next, &install_text, work = std::move(work)] {
      try {
        work();
      } catch (const std::exception& e) {
        install_text = e.what();
        install_next = Install::Failed;
      }
      install_done = true;
    });
  };
  auto install_look = [&](const fs::path& path) {
    install_path = path;
    install_start(Install::Reading, [&, path, game = io.game] {
      install_next = Install::Failed;
      if (afu::language::is_pack(path)) {
        install_next = Install::AskPack;
        return;
      }
      std::string report;
      const auto other = afu::dos::GameFiles::detect(path, report);
      if (!other) {
        install_why = report;
        install_text = "Neither a language pack nor a copy of the game: {why}";
        return;
      }
      if (!game) {
        install_text = "Choose your English copy of the game first. The pack is made by comparing the two.";
        return;
      }
      auto texts = [](const afu::dos::GameFiles& g) {
        return afu::collect_game_texts(g.resource_names(), [&g](const std::string& n) { return g.resource(n); });
      };
      texts_here = texts(*game);
      texts_there = texts(*other);
      labels = afu::pair_program_texts(game->program(), other->program());
      install_language = afu::language::guess_language(texts_there);
      if (afu::language::guess_language(texts_here) != "en")
        install_text = "The game selected in the launcher must be the English release.";
      else if (install_language == "en")
        install_text = "This is the English release too. Choose a translated one.";
      else {
        assets = afu::import_assets(game->resource_names(), [&](const std::string& n) { return game->resource(n); },
                                    other->resource_names(), [&](const std::string& n) { return other->resource(n); });
        install_next = Install::AskGame;
      }
    });
  };

  auto start_scan = [&](const fs::path& path) {
    if (scan.joinable()) scan.join();
    scan_path = path;
    scan_done = false;
    state = State::Scanning;
    detail = to_utf8(path);
    scan = std::thread([&, path] {
      std::string report;
      auto g = afu::dos::GameFiles::detect(path, report);
      scanned = g;
      scan_report = report;
      scan_done = true;
    });
  };

  GraphicsSettings& gs = io.graphics;
  const auto toggles = enhancement_toggles(gs);
  const char* pages[] = {"GAME SOURCE", "DISPLAY", "SPACE COMBAT", "STAR MAPS", "PLANETS", "GAMEPLAY"};
  constexpr int page_count = int(std::size(pages));
  enum {
    kFolder = 1,
    kImage,
    kExit,
    kEngage,
    kClassic,
    kEnhanced,
    kDefaults,
    kSound,
    kMotion,
    kLoad,
    kPlace = 10,
    kBack = 16,
    kUpdate,
    kUpdateSwitch,
    kPopupOpen,
    kPopupLater,
    kPage = 20,
    kLanguage = 80, kVoices, kInstall, kInstallFolder, kInstallImage, kInstallGo, kInstallClose,
    kToggle = 100,
    kSave = 1000
  };
  constexpr int kLoadView = page_count;  // the LOAD GAME list: a page without a tab
  // the saves offered: the original's nine slots, and OpenAFU's extra slots when they are switched on
  auto offered = [&] {
    std::vector<const SavedGame*> out;
    for (const auto& s : io.saves)
      if (s.number <= 9 || (gs.enhanced && gs.extra_slots)) out.push_back(&s);
    return out;
  };
  int first_save = 0;  // the list's scroll position
  UpdateCheck updates;
  if (gs.update_check) updates.start(AFU_VERSION);
  // the pop-up that says a newer release is out: once per start, when the check finds one
  bool popup = false, popup_shown = false;
  int page = 0, pressed = 0;
  float mx = -1, my = -1;
  bool result = false, running = true;
  OrbitalDisplay globe(renderer);
  ConsoleAudio audio;
  auto tone = [&](ConsoleAudio::Cue cue) {
    if (gs.launcher_sound) audio.play(cue);
  };
  Uint64 t0 = SDL_GetTicks(), changed = t0, engaging = 0;
  auto go = [&](int to) {
    if (page != to) {
      page = to;
      first_save = 0;
      changed = SDL_GetTicks();
      tone(ConsoleAudio::Page);
    }
  };
  auto live = [&](int i) { return gs.enhanced && (!toggles[i].applies || toggles[i].applies()); };
  auto open_dialog = [&](bool folder) {
    dialog_open = true;
    dialog.done = false;
    dialog.path.clear();
    static std::string images, all;  // (kept while the dialog is open)
    static SDL_DialogFileFilter filters[2];
    images = ui("CD images");
    all = ui("All files");
    filters[0] = {images.c_str(), "cue;iso;bin;img;nrg;gog;inst;dat"};
    filters[1] = {all.c_str(), "*"};
    if (folder)
      SDL_ShowOpenFolderDialog(dialog_done, &dialog, window, nullptr, false);
    else
      SDL_ShowOpenFileDialog(dialog_done, &dialog, window, filters, 2, nullptr, false);
  };
  auto click = [&](int id) {
    if (engaging || dialog_open) return;
    if (install != Install::Off) {  // only the panel's own buttons
      if (id == kInstallFolder || id == kInstallImage) {
        tone(ConsoleAudio::Select);
        dialog_for_install = true;
        open_dialog(id == kInstallFolder);
      } else if (id == kInstallGo) {
        tone(ConsoleAudio::Select);
        install_start(Install::Working, [&, pack = install == Install::AskPack] {
          installed = pack ? afu::language::install_pack(install_path, io.languages_dir)
                           : afu::language::install_translation(texts_here, texts_there, io.languages_dir, labels, assets);
          install_text = installed.message;
          install_next = installed.id.empty() ? Install::Failed : Install::Done;
        });
      } else if (id == kInstallClose) {
        tone(ConsoleAudio::Deselect);
        install = Install::Off;
        texts_here.clear();
        texts_there.clear();
        labels = {};
        assets = {};
      }
      return;
    }
    if (popup) {  // only the pop-up's own buttons
      if (id == kPopupOpen) {
        const std::string url = updates.url();
        if (!url.empty()) SDL_OpenURL(url.c_str());
        tone(ConsoleAudio::Select);
        popup = false;
      } else if (id == kPopupLater) {
        tone(ConsoleAudio::Deselect);
        popup = false;
      }
      return;
    }
    if (id == kExit) {
      running = false;
      return;
    }
    if (id >= kPage && id < kPage + page_count) {
      go(id - kPage);
      return;
    }
    if (id == kBack) {
      go(0);
      return;
    }
    if (id == kUpdate) {  // the newer release's page, in the player's browser
      const std::string url = updates.url();
      if (!url.empty()) SDL_OpenURL(url.c_str());
      tone(ConsoleAudio::Select);
      return;
    }
    if (id == kUpdateSwitch) {
      gs.update_check = !gs.update_check;
      if (gs.update_check)
        updates.start(AFU_VERSION);
      else
        updates.stop();
      tone(gs.update_check ? ConsoleAudio::Select : ConsoleAudio::Deselect);
      return;
    }
    if (id == kSound) {
      gs.launcher_sound = !gs.launcher_sound;
      if (!gs.launcher_sound) audio.silence();
      tone(ConsoleAudio::Select);
      return;
    }
    if (id == kMotion) {
      gs.launcher_motion = !gs.launcher_motion;
      tone(gs.launcher_motion ? ConsoleAudio::Select : ConsoleAudio::Deselect);
      return;
    }
    if (id == kClassic || id == kEnhanced) {
      gs.enhanced = gl_ok && id == kEnhanced;
      tone(gs.enhanced ? ConsoleAudio::Select : ConsoleAudio::Deselect);
      return;
    }
    if (id == kLanguage || id == kVoices) {
      const auto& list = id == kLanguage ? io.text_packs : io.voice_packs;
      auto& current = id == kLanguage ? io.language : io.voices;
      auto it = std::find(list.begin(), list.end(), current);
      current = it == list.end() || ++it == list.end() ? list.front() : *it;
      choose_words();
      tone(ConsoleAudio::Select);
      return;
    }
    if (id == kDefaults) {
      gs.reset_enhancements();
      tone(ConsoleAudio::Found);
      return;
    }
    if (id >= kToggle && id < kSave) {
      int i = id - kToggle;
      if (live(i)) {
        toggles[i].next();
        tone(toggles[i].value() == "OFF" ? ConsoleAudio::Deselect : ConsoleAudio::Select);
      }
      return;
    }
    if (state == State::Scanning) return;
    if (id == kInstall) {
      tone(ConsoleAudio::Select);
      install = Install::Choose;
      return;
    }
    if (id == kLoad) {
      if (state == State::Found && !offered().empty()) go(kLoadView);
      return;
    }
    if (id >= kSave) {  // start straight from this save
      if (state != State::Found) return;
      io.load = id - kSave;
      tone(ConsoleAudio::Engage);
      engaging = SDL_GetTicks() + (gs.launcher_sound ? 210 : gs.launcher_motion ? 140 : 0);
      return;
    }
    if (id == kEngage) {
      io.load = -1;
      if (state != State::Found) {
        go(0);
        return;
      }
      tone(ConsoleAudio::Engage);
      engaging = SDL_GetTicks() + (gs.launcher_sound ? 210 : gs.launcher_motion ? 140 : 0);
    } else if (id == kFolder || id == kImage) {
      tone(ConsoleAudio::Select);
      dialog_for_install = false;
      open_dialog(id == kFolder);
    } else if (id >= kPlace && id < kPlace + int(places.size())) {
      start_scan(places[id - kPlace].second);
    }
  };

  // Hidden smoke tests use the same layout, buttons and actions as the visible launcher.
  if (const char* s = SDL_getenv("AFU_PICKERSCAN")) start_scan(from_utf8(s));
  if (const char* s = SDL_getenv("AFU_PICKERINSTALL")) install_look(from_utf8(s));  // as picked for INSTALL LANGUAGE PACK
  if (const char* s = SDL_getenv("AFU_LAUNCHERPAGE")) page = std::clamp(std::atoi(s) - 1, 0, page_count);  // 7: LOAD GAME
  if (const char* s = SDL_getenv("AFU_PICKERMOUSE")) std::sscanf(s, "%f,%f", &mx, &my);
  int shot_ms = -1;
  std::string shot_file;
  if (const char* s = SDL_getenv("AFU_PICKERSHOT"); s && std::strchr(s, ',')) {
    shot_ms = std::atoi(s);
    shot_file = std::strchr(s, ',') + 1;
  }
  const char* clicks = SDL_getenv("AFU_PICKERCLICK");  // ms,x,y;... in logical coordinates
  int logical_width = 0;
  while (running) {
    if (dialog_open && dialog.done) {
      dialog_open = false;
      if (!dialog.path.empty()) {
        if (dialog_for_install) install_look(from_utf8(dialog.path));
        else start_scan(from_utf8(dialog.path));
      }
    }
    if ((install == Install::Reading || install == Install::Working) && install_done) {
      install_work.join();
      install = install_next;
      pressed = 0;
      if (install == Install::Failed)
        log_line("launcher: no language pack made from " + to_utf8(install_path) + ": " + install_text + (install_why.empty() ? "" : " (" + install_why + ")"));
      tone(install == Install::Failed ? ConsoleAudio::Failed : ConsoleAudio::Found);
      if (install == Install::Done) {  // offered and selected at once; remembered on Engage, as a choice by hand
        auto offer = [&](std::vector<std::string>& list) {
          if (std::find(list.begin(), list.end(), installed.id) == list.end()) list.push_back(installed.id);
          std::sort(list.begin() + 1, list.end());
        };
        if (installed.text) { offer(io.text_packs); io.language = installed.id; choose_words(); }
        if (installed.voices) { offer(io.voice_packs); io.voices = installed.id; }
      }
    }
    if (state == State::Scanning && scan_done) {
      scan.join();
      if (scanned) {
        state = State::Found;
        io.game = scanned;
        io.picked = scan_path;
        detail = io.game->description();
        log_line("launcher: game copy chosen: " + detail);
        tone(ConsoleAudio::Found);
      } else {
        state = State::Failed;
        detail = afu::language::ui_source(scan_report) + "   " + to_utf8(scan_path);
        log_line("launcher: no usable game copy at " + to_utf8(scan_path) + ": " + scan_report);
        tone(ConsoleAudio::Failed);
      }
    }
    if (!popup_shown && updates.state() == UpdateCheck::State::Available && !engaging && install == Install::Off && !dialog_open) {
      popup = popup_shown = true;
      pressed = 0;
      tone(ConsoleAudio::Found);
    }
    const Uint64 now = SDL_GetTicks();
    if (engaging && now >= engaging) {
      result = true;
      break;
    }
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(renderer, &w, &h);
    w = visible_width(window, w);
    const int width = std::clamp(int(std::lround(960.0 * w / std::max(h, 1))), 1280, 3840);
    if (logical_width != width) {
      logical_width = width;
      SDL_SetRenderLogicalPresentation(renderer, width, 960, SDL_LOGICAL_PRESENTATION_LETTERBOX);
      pressed = 0;
    }
    const float right = float(width) - 28, left = 278 + std::max(0.f, (width - 1750) * .13f);
    const float space = right - left - 24;
    const float field = std::min(page ? 1060.f : 850.f, space * (page ? .58f : .54f));
    const float aside = left + field + 48, span = right - 24 - aside;
    const float time = gs.launcher_motion ? float(now - t0) / 1000 : 0;
    const float sweep = gs.launcher_motion ? std::min(1.f, float(now - changed) / 300) : 1;
    const bool ready = state == State::Found, busy = dialog_open || state == State::Scanning;
    std::vector<Button> buttons;
    auto label = [&](const Font& f, const std::string& s, float x, float y, Colour c) { f.draw(renderer, s, x, y, c); };
    auto right_label = [&](const Font& f, const std::string& s, float x, float y, Colour c) {
      label(f, s, x - f.width(s), y, c);
    };
    auto text = [&](const Font& f, const std::string& s, float x, float y, float width, Colour c, int count) {
      auto lines = f.wrap(s, width);
      for (int i = 0; i < int(lines.size()) && i < count; ++i) {
        std::string line = lines[i];
        if (i == count - 1 && int(lines.size()) > count) {
          while (!line.empty() && f.width(line + "...") > width) chop_utf8(line);
          line += "...";
        }
        label(f, line, x, y, c);
        y += f.size() + 8;
      }
    };
    auto control = [&](int id, SDL_FRect b, Colour c, bool enabled = true) {
      if (!enabled) return dimmed(c);
      buttons.push_back({b, id});
      return pressed == id ? kSky : inside(b, mx, my) ? lighter(c) : c;
    };
    // the largest lettering `s` fits in, shortened if none is small enough
    auto fitting = [&](const Font& first, std::string& s, float width) -> const Font& {
      for (const Font* f : std::initializer_list<const Font*>{&first, &body, &small})
        if (f->size() <= first.size() && f->width(s) <= width) return *f;
      while (!s.empty() && small.width(s + "...") > width) chop_utf8(s);
      s += "...";
      return small;
    };
    auto pill = [&](int id, std::string s, SDL_FRect b, Colour c, bool enabled = true) {
      p.pill(b.x, b.y, b.w, b.h, control(id, b, c, enabled));
      const auto& f = fitting(id == kEngage ? big : body, s, b.w - 24);
      label(f, s, b.x + (b.w - f.width(s)) / 2, middle(f, b.y, b.h), kBlack);
    };
    auto stripe = [&](float x, float y, float length, Colour c) {
      p.rect(x, y, length, 6, dimmed(c));
      p.rect(x, y, length * sweep, 6, c);
    };
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    // One continuous LCARS frame. Its straight runs take up the extra width.
    p.elbow(28, 24, 450, 152, 208, 54, 72, 32, kOrange, false);
    p.rect(488, 24, 86, 54, kLilac);
    p.rect(584, 24, 32, 54, kPeach);
    const std::string version = AFU_VERSION;
    {
      // the top bar; when a newer release is out it becomes a button that opens its page
      const float bar_w = right - 926 - small.width(version);
      if (updates.state() == UpdateCheck::State::Available && bar_w > 120) {
        const SDL_FRect b{626, 24, bar_w, 54};
        p.rect(b.x, b.y, b.w, b.h, control(kUpdate, b, kSky));
        const std::string latest = upper_utf8(updates.latest());
        std::string notice = ui("UPDATE AVAILABLE") + "   " + latest;
        if (small.width(notice) > bar_w - 28) notice = ui("UPDATE") + " " + latest;
        if (small.width(notice) > bar_w - 28) notice = ui("UPDATE");
        right_label(small, notice, b.x + b.w - 14, 61, kBlack);
      } else {
        p.rect(626, 24, bar_w, 54, kTan);
      }
    }
    right_label(small, version, right - 277, 61, kPeach);
    right_label(title, "OPENAFU", right - 60, 71, kOrange);
    p.pill(right - 44, 24, 44, 54, kOrange, false, true);
    right_label(body, "NCC-1701-D", 221, 157, kBlack);

    for (int i = 0; i < page_count; ++i) {
      const float y = i == 0 ? 188 : 318 + 76.f * (i - 1);
      const float height = i == 0 ? 78 : 66;
      Colour c = page == i ? kOrange : i == 0 ? kPeach : i == 5 ? kLilac : kBlue;
      p.rect(28, y, 208, height, control(kPage + i, {28, y, 208, height}, c));
      if (page == i) p.rect(28, y + 10, 7, height - 20, kBlack);
      std::string name = ui(pages[i]);
      const Font& f = fitting(body, name, 180);
      right_label(f, name, 221, y + height - 14, kBlack);
    }
    right_label(small, ui("ENHANCEMENTS"), 229, 301, kPeach);
    p.rect(28, 698, 208, 30, kTan);
    p.elbow(28, 740, right - 87, 196, 208, 46, 72, 32, kLilac, true);
    p.pill(right - 48, 890, 48, 46, kLilac, false, true);
    const std::string keys = ui("TAB   NEXT PAGE       F11   FULL SCREEN       ESC   EXIT       ENTER   ENGAGE");
    p.rect(right - 66 - small.width(keys) - 14, 890, small.width(keys) + 28, 46, kBlack);
    right_label(small, keys, right - 66, 921, kLilac);
    const float footer = 796;
    auto on_off = [](const char* name, bool on) { return ui(name) + "   " + ui(on ? "ON" : "OFF"); };
    pill(kSound, on_off("UI SOUND", gs.launcher_sound), {left, footer, 168, 58},
         gs.launcher_sound ? kSky : kLilac);
    pill(kMotion, on_off("MOTION", gs.launcher_motion), {left + 182, footer, 180, 58},
         gs.launcher_motion ? kSky : kLilac);
    pill(kExit, ui("EXIT"), {right - 429, footer, 146, 58}, kRed);
    const float load_w = std::min(200.f, right - 443 - (left + 376));
    const float load_x = right - 443 - load_w;
    pill(kLoad, ui("LOAD GAME"), {load_x, footer, load_w, 58}, page == kLoadView ? kOrange : kBlue,
         ready && !busy && !offered().empty());
    pill(kEngage, ui("ENGAGE"), {right - 266, footer - 6, 266, 70}, engaging ? kSky : kOrange, ready && !busy);
    float bar = load_x - 26 - (left + 389);
    for (int i = 0; i < 8 && bar > 60; ++i)
      p.rect(left + 389 + i * bar / 8, footer + 19, bar / 8 - 5, 20,
             engaging || (gs.launcher_motion && int(time * 4) % 14 == i) ? kPeach : dimmed(kTan));

    auto mode = [&](float y) {
      const float bw = std::min(214.f, (field - 155) / 2);
      label(body, ui("RENDERER"), left, middle(body, y, 52), kPeach);
      pill(kClassic, ui("CLASSIC"), {left + 136, y, bw, 52}, gs.enhanced ? kLilac : kOrange);
      pill(kEnhanced, ui("ENHANCED"), {left + 150 + bw, y, bw, 52}, gs.enhanced ? kOrange : kLilac, gl_ok);
    };
    if (!page) {
      const float radius = std::min(223.f, span / 3.56f);
      globe.draw(aside + span / 2, 421, radius, time);
      {
        // the update check's switch, and what it found
        const SDL_FRect b{aside + std::max(0.f, (span - 420) / 2), 668, std::min(span, 420.f), 52};
        const auto st = updates.state();
        const std::string name = ui("UPDATE CHECK");
        const std::string value = !gs.update_check                        ? ui("OFF")
                                  : st == UpdateCheck::State::Checking    ? ui("CHECKING")
                                  : st == UpdateCheck::State::UpToDate    ? ui("UP TO DATE")
                                  : st == UpdateCheck::State::Available   ? ui("NEW") + "  " + upper_utf8(updates.latest())
                                  : st == UpdateCheck::State::Failed      ? ui("NO ANSWER")
                                                                          : ui("ON");
        const Colour base = !gs.update_check ? kLilac : st == UpdateCheck::State::Available ? kSky : kPeach;
        p.pill(b.x, b.y, b.w, b.h, control(kUpdateSwitch, b, base), false, true);
        p.rect(b.x, b.y, 9, b.h, gs.update_check ? kOrange : kBlue);
        const auto& f = body.width(name) + body.width(value) + 60 < b.w && b.w >= 380 ? body : small;
        label(f, name, b.x + 20, middle(f, b.y, b.h), kBlack);
        right_label(f, value, b.x + b.w - 21, middle(f, b.y, b.h), kBlack);
      }
      label(body, ui("STAR TREK    /    THE NEXT GENERATION"), left, 184, kSky);
      label(hero, ui("A FINAL UNITY"), left, 287, kPeach);
      stripe(left, 322, field, kBlue);
      const Colour status = ready ? kSky : state == State::Failed ? kRed : kPeach;
      const std::string message = ui(ready                      ? "READY TO ENGAGE"
                                  : state == State::Scanning ? "SCANNING"
                                  : state == State::Failed   ? "GAME NOT FOUND"
                                                             : "LOCATE YOUR GAME");
      p.circle(left + 10, 382, 10, status);
      label(big, message, left + 36, middle(big, 358, 48), status);
      if (state == State::Scanning && gs.launcher_motion) {
        float position = std::fmod(time, 1.4f) / 1.4f;
        p.rect(left + position * (field - 76), 322, 76, 6, kPeach);
      }
      text(body,
           state == State::Waiting ? ui("Choose your installed game folder, CD drive or disc image (.cue, .iso, .bin, .nrg or .gog).")
           : ready                 ? afu::language::ui_source(detail)
                                   : detail,
           left, 444, field, state == State::Failed ? kRed : kPeach, 3);
      const float bw = std::min(324.f, (field - 16) / 2);
      const bool settings = ready || places.empty();
      pill(kFolder, ui("CHOOSE FOLDER"), {left, settings ? 538.f : 550.f, bw, 58}, kLilac, !busy);
      pill(kImage, ui("CHOOSE CD IMAGE"), {left + bw + 16, settings ? 538.f : 550.f, bw, 58}, kBlue, !busy);
      if (settings) {
        const bool languages = io.text_packs.size() > 1 || io.voice_packs.size() > 1;
        mode(languages ? 606 : 638);
        if (languages) {
          auto selector = [&](int id, float x, std::string caption, std::string value, bool enabled) {
            if (value.empty() || value == "original") value = ui("ORIGINAL");
            else if (value == "de") value = "DEUTSCH";
            else if (value == "de-sample") value = "DEUTSCH (DEMO)";
            else if (value == "fr") value = "FRANCAIS";
            else if (value == "es") value = "ESPANOL";
            else if (value == "it") value = "ITALIANO";
            pill(id, caption + value, {x, 668, bw, 46}, kTan, enabled && !busy);
          };
          selector(kLanguage, left, ui("TEXT") + "   ", io.language, io.text_packs.size() > 1);
          selector(kVoices, left + bw + 16, ui("VOICES") + "   ", io.voices, io.voice_packs.size() > 1);
        }
        const bool narrow = small.width(ui("INSTALL LANGUAGE PACK")) > bw - 24;
        pill(kInstall, ui(narrow ? "INSTALL LANGUAGE" : "INSTALL LANGUAGE PACK"), {left, 724, bw, 46}, kSky, !busy);
        if (!gl_ok) text(small, ui("Enhanced requires OpenGL 3.3.") + " " + gl_problem, left + bw + 16, 744, field - bw - 16, kRed, 2);
      } else {
        label(small, ui("DETECTED LOCATIONS"), left, 645, kSky);
        for (int i = 0; i < int(places.size()); ++i) {
          const auto& [source, path] = places[i];
          float y = 657.f + i * 55;
          p.pill(left, y, field, 46, control(kPlace + i, {left, y, field, 46}, kSky, !busy), true, false);
          text(small, ui(source) + "   " + to_utf8(path), left + 26, y + 31, field - 48, kBlack, 1);
        }
      }
    } else if (page == kLoadView) {
      // LOAD GAME: the saves, newest first; a click starts the game from one
      label(title, ui("LOAD GAME"), left, 171, kOrange);
      pill(kBack, ui("BACK"), {left + field - 170, 124, 170, 48}, kTan);
      stripe(left, 200, field, kBlue);
      const auto list = offered();
      const float row_h = 52, row_step = 60, top = 232;
      const int rows = 8;
      first_save = std::clamp(first_save, 0, std::max(0, int(list.size()) - rows));
      std::string subject = ui("SAVED GAMES");
      std::string about = ui(
          "Choose a saved game to start straight from it. ENGAGE starts as usual, with the opening films and the title.");
      if (!gs.enhanced || !gs.extra_slots)
        about += " " + ui("Only the original nine slots are shown: OpenAFU's extra slots need Enhanced and Extra Save Slots.");
      const float list_w = list.size() > std::size_t(rows) ? field - 22 : field;
      for (int k = 0; k < rows && first_save + k < int(list.size()); ++k) {
        const SavedGame& sg = *list[std::size_t(first_save + k)];
        const SDL_FRect b{left, top + k * row_step, list_w, row_h};
        p.pill(b.x, b.y, b.w, b.h, control(kSave + sg.number, b, sg.number <= 9 ? kPeach : kLilac, !busy), false, true);
        p.rect(b.x, b.y, 9, b.h, sg.number <= 9 ? kOrange : kBlue);
        const auto& f = b.w < 560 ? small : body;
        const float when_w = small.width(sg.when);
        right_label(small, sg.when, b.x + b.w - 21, middle(small, b.y, b.h), kBlack);
        std::string name = upper_utf8(sg.name);
        while (!name.empty() && f.width(name) > b.w - when_w - 70) chop_utf8(name);
        label(f, name, b.x + 20, middle(f, b.y, b.h), kBlack);
        if (inside(b, mx, my)) {
          subject = upper_utf8(sg.name);
          about = ui(sg.number <= 9 ? "Slot {slot} of the original's nine, saved {when}. Click to start the game from this save."
                                    : "OpenAFU extra slot {slot}, saved {when}. Click to start the game from this save.",
                     {{"{slot}", std::to_string(sg.number)}, {"{when}", sg.when}});
        }
      }
      if (list.size() > std::size_t(rows)) {  // a scroll bar: the mouse wheel moves the list
        const float track = rows * row_step - (row_step - row_h);
        p.rect(left + field - 10, top, 10, track, dimmed(kBlue));
        const float thumb = std::max(30.f, track * rows / float(list.size()));
        const float at = (track - thumb) * first_save / float(int(list.size()) - rows);
        p.rect(left + field - 10, top + at, 10, thumb, kBlue);
      }
      globe.draw(aside + span / 2, 295, std::min(112.f, span / 3.66f), time);
      stripe(aside, 490, span, kBlue);
      label(body, subject, aside, 546, kSky);
      text(span < 515 ? small : body, about, aside, 590, span, kPeach, 6);
    } else {
      // Group by the screen the player wants to change. Keep dependencies
      // visible for inspection, but don't let dimmed switches accept clicks.
      label(title, ui(pages[page]), left, 171, kOrange);
      pill(kDefaults, ui("RESET ALL"), {left + field - 170, 124, 170, 48}, kTan);
      stripe(left, 200, field, kBlue);
      mode(232);
      std::string about = ui("Point at a setting to see its effect. Click to change it.");
      std::string subject = ui("ENHANCED");
      if (!gl_ok) {
        subject = ui("CLASSIC");
        about = ui("Enhanced requires OpenGL 3.3.") + " " + gl_problem;
      } else if (!gs.enhanced) {
        subject = ui("CLASSIC");
        about = ui(
            "The original 640 x 480 picture and nine save slots are active. Select Enhanced to use the settings on this "
            "page.");
      }
      if (inside({left + field - 170, 124, 170, 48}, mx, my)) {
        subject = ui("RESET ALL");
        about = ui(
            "Restore all five pages of enhancements to their defaults. Your renderer, game source and launcher preferences "
            "stay as selected.");
      }
      int count = 0;
      float y = 339;
      std::string group;
      // a page of more than five rows: the rows closer together, so they stay above the bottom bar
      int on_page = 0;
      for (const auto& option : toggles)
        if (page != 5 && std::string(option.group) == (page == 1 ? "GENERAL" : pages[page])) ++on_page;
      const int rows = (on_page + 1) / 2;
      const float row_step = rows > 5 ? std::floor(455.f / float(rows)) : 91.f, row_h = rows > 5 ? row_step - 20 : 68.f;
      // GAMEPLAY has its groups' names between the rows: closer together too when they would reach the bottom bar
      int heads = 0, group_rows = 0, in_group = 0;
      std::string counted;
      for (const auto& option : toggles) {
        if (std::string(option.section) != pages[5]) continue;
        if (counted != option.group) {
          counted = option.group;
          ++heads;
          in_group = 0;
        }
        if (in_group++ % 2 == 0) ++group_rows;
      }
      const float game_step =
          std::min(73.f, std::floor((780.f - y - float(heads * 14 + (heads - 1) * 24) + 16) / float(std::max(1, group_rows))));
      const float game_h = std::min(52.f, game_step - 16);
      for (int i = 0; i < int(toggles.size()); ++i) {
        const auto& option = toggles[i];
        const std::string name = option.group;
        if (page == 5 ? std::string(option.section) != pages[5] : name != (page == 1 ? "GENERAL" : pages[page])) continue;
        if (name != group) {
          if (page == 5) {
            if (count % 2) y += game_step;
            if (!group.empty()) y += 24;
            const std::string shown = ui(name);
            label(small, shown, left, y, kSky);
            p.rect(left + small.width(shown) + 18, y - 9, field - small.width(shown) - 18, 3, dimmed(kBlue));
            y += 14;
          }
          group = name;
          count = 0;
        }
        const float bw = (field - 16) / 2;
        const SDL_FRect b{left + (count % 2) * (bw + 16), y, bw, page == 5 ? game_h : row_h};
        const std::string value = option.value();
        const bool enabled = live(i);
        Colour base = value == "OFF" ? kLilac : kPeach;
        Colour c = control(kToggle + i, b, base, enabled);
        std::string shown = ui(option.name);
        const std::string shown_value = ui(value);
        const Font& first = bw < 340 ? small : body;
        const Font& f = first.width(shown) + first.width(shown_value) + 60 > b.w ? small : first;
        while (!shown.empty() && f.width(shown) + f.width(shown_value) + 50 > b.w) chop_utf8(shown);
        p.pill(b.x, b.y, b.w, b.h, c, false, true);
        p.rect(b.x, b.y, 9, b.h, enabled ? (value == "OFF" ? kBlue : kOrange) : kGrey);
        label(f, shown, b.x + 20, middle(f, b.y, b.h), kBlack);
        right_label(f, shown_value, b.x + b.w - 21, middle(f, b.y, b.h), kBlack);
        if (inside(b, mx, my) && gs.enhanced) {
          subject = ui(option.name);
          about = ui(option.about);
          if (!enabled) {
            const char* first = nullptr;  // what has to be changed before this one works
            const std::string n = option.name;
            if (name == "SPACE COMBAT") {
              if (n == "SHARP STARS")
                first = "Turn New Stars off to use the game's own stars.";
              else if (n == "MODEL TEXTURES")
                first = "Enable New Ship Models first.";
              else if (!gs.true_colour)
                first = "Enable Full Colour under Display.";
              else if (n == "SLANTED SURFACES")
                first = "Enable Smooth Textures first.";
              else
                first = "Enable Smooth Edges under Display.";
            } else if (name == "GENERAL")
              first = n == "SCENE RESOLUTION" ? "Enable New Cutscenes first." : "Enable TNG Transporter first.";
            else if (name == "SCREEN")
              first = "Enable Wide Canvas first.";
            else if (name == "PLANETS" && gs.planets)
              first = "Enable Sunlight first.";
            else
              first = "Enable Drawn by Card first.";
            about = ui(first) + " " + about;
          }
        }
        if (++count % 2 == 0) y += page == 5 ? game_step : row_step;
      }
      globe.draw(aside + span / 2, 295, std::min(112.f, span / 3.66f), time);
      stripe(aside, 490, span, kBlue);
      label(body, subject, aside, 546, kSky);
      text(span < 515 ? small : body, about, aside, 590, span, kPeach, 6);
    }

    // The launcher dimmed behind a panel with a heading, a text and room for buttons; its inner left edge and
    // the buttons' height on the screen.
    auto panel = [&](const std::string& heading, const std::string& message, int lines) {
      buttons.clear();
      SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
      SDL_SetRenderDrawColor(renderer, 0, 0, 0, 200);
      const SDL_FRect all{0, 0, float(width), 960};
      SDL_RenderFillRect(renderer, &all);
      SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
      const float pw = 820, ph = 360, x0 = std::round((float(width) - pw) / 2), y0 = 290;
      p.rect(x0, y0, pw, ph, kBlack);
      p.elbow(x0, y0, 330, 120, 96, 34, 44, 22, kSky, false);
      p.rect(x0 + 340, y0, pw - 340 - 50, 34, kSky);
      p.pill(x0 + pw - 40, y0, 40, 34, kSky, false, true);
      p.rect(x0, y0 + 130, 96, ph - 130 - 120, kBlue);
      p.elbow(x0, y0 + ph - 110, 330, 110, 96, 30, 44, 22, kSky, true);
      p.rect(x0 + 340, y0 + ph - 30, pw - 340 - 50, 30, kSky);
      p.pill(x0 + pw - 40, y0 + ph - 30, 40, 30, kSky, false, true);
      const float tx = x0 + 130;
      label(title, heading, tx, y0 + 98, kOrange);
      text(lines > 3 ? small : body, message, tx, y0 + (lines > 3 ? 138 : 150), pw - 170, kPeach, lines);
      return SDL_FPoint{tx, y0 + ph - 112};
    };
    if (install != Install::Off) {
      const std::string language = ui(install_done && install_language == "de"   ? "German"
                                   : install_done && install_language == "fr" ? "French"
                                   : install_done && install_language == "es" ? "Spanish"
                                   : install_done && install_language == "it" ? "Italian"
                                                                              : "translated");
      const bool working = install == Install::Reading || install == Install::Working;
      const char* heading = "LANGUAGE PACK";
      std::string message;
      switch (install) {
        case Install::Choose:
          message = ui("Choose the folder of a finished language pack, or your own copy of a translated release: its folder "
                       "(a complete translation patch works too), CD drive or CD image. OpenAFU can make a pack from it.");
          break;
        case Install::Reading: message = ui("Reading..."); break;
        case Install::Working: message = ui("Making the pack..."); break;
        case Install::AskPack:
          heading = "INSTALL THIS PACK?";
          message = to_utf8(install_path) + "   " + ui("The pack is copied into the languages folder. Install only packs from people you trust.");
          break;
        case Install::AskGame:
          heading = "CREATE A PACK?";
          message = ui("This is a {language} copy of the game. OpenAFU can take its texts and make a language pack for your English "
                       "copy. Both copies stay as they are, and nothing is uploaded. The translation belongs to its owners: "
                       "the pack is for your own use, please do not pass it on.", {{"{language}", language}});
          break;
        case Install::Done: heading = "INSTALLED"; message = afu::language::ui_counted(install_text) + " " + ui("The pack is selected. Press ENGAGE to play with it."); break;
        default: heading = "NOT INSTALLED"; message = ui(install_text, {{"{why}", afu::language::ui_source(install_why)}}); break;
      }
      const SDL_FPoint at = panel(ui(heading), message, install == Install::AskGame || install == Install::Choose || install == Install::Failed ? 5 : 3);
      if (install == Install::Choose) {
        pill(kInstallFolder, ui("CHOOSE FOLDER"), {at.x, at.y, 220, 58}, kOrange, !dialog_open);
        pill(kInstallImage, ui("CHOOSE CD IMAGE"), {at.x + 236, at.y, 230, 58}, kOrange, !dialog_open);
        pill(kInstallClose, ui("CANCEL"), {at.x + 482, at.y, 150, 58}, kLilac, !dialog_open);
      } else if (install == Install::AskPack || install == Install::AskGame) {
        pill(kInstallGo, ui(install == Install::AskPack ? "INSTALL" : "CREATE PACK"), {at.x, at.y, 320, 58}, kOrange);
        pill(kInstallClose, ui("CANCEL"), {at.x + 336, at.y, 180, 58}, kLilac);
      } else if (!working) {
        pill(kInstallClose, ui("OK"), {at.x, at.y, 180, 58}, kOrange);
      }
    } else if (popup) {  // a newer release
      const SDL_FPoint at = panel(ui("UPDATE AVAILABLE"),
           ui("OpenAFU {new} is out. This copy is {old}. The release page has the download and the list of changes.",
              {{"{new}", updates.latest()}, {"{old}", AFU_VERSION}}), 3);
      pill(kPopupOpen, ui("OPEN RELEASE PAGE"), {at.x, at.y, 320, 58}, kOrange);
      pill(kPopupLater, ui("LATER"), {at.x + 336, at.y, 180, 58}, kLilac);
    }
    auto hit = [&](float x, float y) {
      for (const auto& b : buttons)
        if (inside(b.box, x, y)) return b.id;
      return 0;
    };
    if (shot_ms >= 0 && now - t0 >= Uint64(shot_ms)) {
      if (SDL_Surface* s = SDL_RenderReadPixels(renderer, nullptr)) {
        SDL_SaveBMP(s, shot_file.c_str());
        SDL_DestroySurface(s);
      }
      running = false;
      result = SDL_getenv("AFU_PICKERGO") != nullptr && ready;
    }
    SDL_RenderPresent(renderer);
    if (!running) break;
    if (clicks) {
      int ms = 0;
      float x, y;
      if (std::sscanf(clicks, "%d,%f,%f", &ms, &x, &y) == 3 && int(now - t0) >= ms) {
        mx = x;
        my = y;
        click(hit(x, y));
        clicks = std::strchr(clicks, ';');
        if (clicks) ++clicks;
        continue;
      }
    }
    SDL_Event e;
    if (SDL_WaitEventTimeout(&e, gs.launcher_motion || engaging ? 25 : 80)) {
      do {
        SDL_ConvertEventToRenderCoordinates(renderer, &e);
        if (e.type == SDL_EVENT_QUIT)
          running = false;
        else if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
          pressed = 0;
          break;
        } else if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE || e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
          pressed = 0;
          mx = my = -1;
        } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
          if (page == kLoadView) first_save -= e.wheel.y > 0 ? 1 : e.wheel.y < 0 ? -1 : 0;
        } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
          mx = e.motion.x;
          my = e.motion.y;
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)
          pressed = hit(e.button.x, e.button.y);
        else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
          if (pressed && pressed == hit(e.button.x, e.button.y)) click(pressed);
          pressed = 0;
          break;
        } else if (e.type == SDL_EVENT_KEY_DOWN && !dialog_open && !e.key.repeat) {
          if (install != Install::Off) {  // Enter only closes a result: making a pack is asked for by its button
            if (install != Install::Reading && install != Install::Working &&
                (e.key.key == SDLK_ESCAPE ||
                 ((install == Install::Done || install == Install::Failed) && (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER))))
              click(kInstallClose);
            break;
          }
          if (popup && (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)) {
            click(e.key.key == SDLK_ESCAPE ? kPopupLater : kPopupOpen);
            break;
          }
          if (e.key.key == SDLK_ESCAPE) {
            if (page == kLoadView)
              go(0);
            else
              running = false;
          }
          else if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)
            click(kEngage);
          else if (e.key.key == SDLK_TAB) {
            int direction = e.key.mod & SDL_KMOD_SHIFT ? -1 : 1;
            go(((page == kLoadView ? 0 : page) + direction + page_count) % page_count);
            break;
          } else if (e.key.key == SDLK_F11) {
            afu::platform::toggle_borderless(window, e.key.repeat);
            break;
          }
        }
      } while (running && SDL_PollEvent(&e));
    }
  }
  if (scan.joinable()) scan.join();
  if (install_work.joinable()) install_work.join();
  afu::language::ui_pack(nullptr);
  SDL_SetRenderLogicalPresentation(renderer, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_HideCursor();  // the game draws its own pointer
  return result;
}

}  // namespace afu::platform
