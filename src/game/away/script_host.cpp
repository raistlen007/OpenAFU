// SPDX-License-Identifier: GPL-3.0-or-later
// The script system on the native away-team screen; see afu/away/script_host.h.
#include "afu/language.h"
#include "afu/away/script_host.h"

#include "afu/away/screen_text.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <semaphore>
#include <stdexcept>
#include <thread>

#include "afu/away/speech.h"
#include "afu/bitmaps.h"
#include "afu/conversation.h"
#include "afu/records.h"
#include "afu/script/layout.h"
#include "afu/worldfiles.h"

namespace afu::away {

namespace {

namespace spr = sprite::spr;
using script::Object;

constexpr std::uint32_t kSpriteTag = 0x1000000, kAreaTag = 0x2000000;
constexpr std::size_t kSpriteField = 0xe8;
// This port's list of the screen's objects. The original's list at world +0x78 holds only crew members
// who dropped out of the away team (0xa5415 / 0xa52f8); its saves always have it empty.
constexpr std::size_t kScreenObjects = 0x1078;
// 0x159924: per crew member (object id 0..14, rows of 0x48 bytes; read from the original's memory) and direction code (0..11): the phaser's offset from
// the sprite's anchor (x, up, at full size) and the picture count at which it fires (0x41b53)
constexpr std::int16_t kPhaserMuzzle[15][12][3] = {
    {{14, 138, 8}, {36, 105, 8}, {36, 105, 8}, {50, 96, 7}, {28, 97, 8}, {28, 97, 8}, {-21, 82, 8}, {-40, 94, 7}, {-40, 94, 7}, {-56, 101, 8}, {-15, 104, 8}, {-15, 104, 8}},
    {{14, 136, 6}, {37, 127, 6}, {37, 127, 6}, {52, 118, 5}, {25, 105, 5}, {25, 105, 5}, {-5, 107, 6}, {-43, 97, 6}, {-43, 97, 6}, {-79, 117, 6}, {-62, 115, 6}, {-62, 115, 6}},
    {{7, 129, 7}, {50, 110, 7}, {50, 110, 7}, {55, 110, 7}, {48, 104, 7}, {48, 104, 7}, {-12, 110, 7}, {-48, 100, 7}, {-48, 100, 7}, {-57, 105, 7}, {-40, 106, 7}, {-40, 106, 7}},
    {{1, 113, 7}, {38, 94, 7}, {38, 94, 7}, {47, 88, 7}, {39, 77, 7}, {39, 77, 7}, {1, 75, 6}, {-35, 77, 7}, {-35, 77, 7}, {-41, 91, 7}, {-32, 97, 7}, {-32, 97, 7}},
    {{2, 154, 6}, {42, 128, 6}, {42, 128, 6}, {61, 120, 6}, {44, 104, 6}, {44, 104, 6}, {6, 96, 5}, {-47, 102, 5}, {-47, 102, 5}, {-64, 110, 5}, {-39, 136, 5}, {-39, 136, 5}},
    {{0, 135, 6}, {37, 107, 6}, {37, 107, 6}, {55, 90, 6}, {40, 97, 5}, {40, 97, 5}, {2, 107, 6}, {-38, 101, 6}, {-38, 101, 6}, {-66, 102, 5}, {-42, 109, 5}, {-42, 109, 5}},
    {{8, 114, 7}, {44, 100, 7}, {44, 100, 7}, {46, 68, 6}, {47, 77, 6}, {47, 77, 7}, {-7, 96, 7}, {-52, 68, 6}, {-52, 68, 6}, {-42, 76, 7}, {-30, 81, 7}, {-30, 81, 7}},
    {{23, 118, 6}, {50, 117, 6}, {50, 117, 6}, {59, 95, 6}, {43, 95, 6}, {43, 95, 6}, {-11, 90, 6}, {-48, 102, 6}, {-48, 102, 6}, {-66, 98, 6}, {-46, 114, 6}, {-46, 114, 6}},
    {{9, 113, 6}, {37, 107, 6}, {37, 107, 6}, {50, 93, 6}, {32, 88, 6}, {32, 88, 6}, {-7, 95, 6}, {-43, 89, 6}, {-43, 89, 6}, {-43, 96, 6}, {-29, 106, 6}, {-29, 106, 6}},
    {{11, 122, 7}, {35, 128, 7}, {35, 128, 7}, {50, 117, 7}, {23, 102, 7}, {23, 102, 7}, {-5, 107, 7}, {-39, 101, 7}, {-39, 101, 7}, {-64, 114, 7}, {-64, 114, 7}, {11, 122, 7}},
    {{11, 122, 7}, {35, 128, 7}, {35, 128, 7}, {50, 117, 7}, {23, 102, 7}, {23, 102, 7}, {-5, 107, 7}, {-39, 101, 7}, {-39, 101, 7}, {-64, 114, 7}, {-64, 114, 7}, {11, 122, 7}},
    {{11, 122, 7}, {35, 128, 7}, {35, 128, 7}, {50, 117, 7}, {23, 102, 7}, {23, 102, 7}, {-5, 107, 7}, {-39, 101, 7}, {-39, 101, 7}, {-64, 114, 7}, {-64, 114, 7}, {11, 122, 7}},
    {{11, 122, 7}, {35, 128, 7}, {35, 128, 7}, {50, 117, 7}, {23, 102, 7}, {23, 102, 7}, {-5, 107, 7}, {-39, 101, 7}, {-39, 101, 7}, {-64, 114, 7}, {-64, 114, 7}, {11, 122, 7}},
    {{11, 122, 7}, {35, 128, 7}, {35, 128, 7}, {50, 117, 7}, {23, 102, 7}, {23, 102, 7}, {-5, 107, 7}, {-39, 101, 7}, {-39, 101, 7}, {-64, 114, 7}, {-64, 114, 7}, {11, 122, 7}},
    {{11, 122, 7}, {35, 128, 7}, {35, 128, 7}, {50, 117, 7}, {23, 102, 7}, {23, 102, 7}, {-5, 107, 7}, {-39, 101, 7}, {-39, 101, 7}, {-64, 114, 7}, {-64, 114, 7}, {11, 122, 7}},
};

std::int16_t r16(std::span<const std::uint8_t> s, std::size_t at) { std::int16_t v; std::memcpy(&v, &s[at], 2); return v; }
std::int32_t r32(std::span<const std::uint8_t> s, std::size_t at) { std::int32_t v; std::memcpy(&v, &s[at], 4); return v; }
void w32(std::span<std::uint8_t> s, std::size_t at, std::int32_t v) { std::memcpy(&s[at], &v, 4); }
void w16(std::span<std::uint8_t> s, std::size_t at, std::int16_t v) { std::memcpy(&s[at], &v, 2); }

std::vector<script::Entry> to_entries(const std::vector<ResultBlock>& blocks) {
  std::vector<script::Entry> out;
  for (std::size_t k = 0; k < blocks.size(); ++k) {
    script::Entry e;
    e.condition = blocks[k].condition;
    e.results = blocks[k].results;
    e.order = std::int32_t(k);
    out.push_back(std::move(e));
  }
  return out;
}

}  // namespace

std::string voice_file_name(int kind, std::int32_t who, std::int32_t a, std::int32_t b, std::int32_t c) {
  if (b == -1 || c == -1) return {};
  const unsigned w = (std::uint32_t(who) <= 9) ? unsigned(who) : 0xffu;
  char name[40];
  // (the argument order differs per form, as 0xb04fb pushes them: shared lines (a 0xfe) a, who, b, c;
  // a world's own lines a, b, who, c; descriptions and the like a, kind, b, who, c)
  if (a == 0xfe)
    std::snprintf(name, sizeof name, "%02x%02x%02x%02x.vac", unsigned(a), w, unsigned(b), unsigned(c));
  else if (kind == 0)
    std::snprintf(name, sizeof name, "%02x%02x%02x%02x.vac", unsigned(a), unsigned(b), w, unsigned(c));
  else
    std::snprintf(name, sizeof name, "%02x%c%1x%02x%02x.vac", unsigned(a), char(kind), unsigned(b), w, unsigned(c));
  return name;
}

// ---- ScriptRunner: two semaphores pass a single "turn" between the screen and the script thread.
struct ScriptRunner::Impl {
  std::binary_semaphore to_script{0}, to_screen{0};
  std::deque<std::function<void()>> jobs;
  std::thread thread;
  bool quit = false;
};

ScriptRunner::ScriptRunner() : impl_(std::make_unique<Impl>()) {
  impl_->thread = std::thread([this] {
    for (;;) {
      impl_->to_script.acquire();
      if (impl_->quit) return;
      while (!impl_->jobs.empty()) {
        auto job = std::move(impl_->jobs.front());
        impl_->jobs.pop_front();
        job();
      }
      active_ = false;
      impl_->to_screen.release();
    }
  });
}

ScriptRunner::~ScriptRunner() {
  // a script waiting in a box is abandoned: it is only ever resumed from frame()
  impl_->quit = true;
  if (!active_) { impl_->to_script.release(); impl_->thread.join(); }
  else impl_->thread.detach();
}

void ScriptRunner::post(std::function<void()> job) { impl_->jobs.push_back(std::move(job)); }

bool ScriptRunner::busy() const { return active_ || !impl_->jobs.empty(); }

void ScriptRunner::frame() {
  if (!active_ && impl_->jobs.empty()) return;
  if ((line_ || !menu_.empty() || ask_) && !answered_) return;  // waiting for the player
  active_ = true;
  impl_->to_script.release();
  impl_->to_screen.acquire();
}

void ScriptRunner::answer(int pick) {
  if (!line_ && menu_.empty() && !ask_) return;
  answer_ = pick;
  answered_ = true;
}

bool ScriptRunner::on_runner_thread() const { return std::this_thread::get_id() == impl_->thread.get_id(); }

void* ScriptRunner::native_thread() { return reinterpret_cast<void*>(impl_->thread.native_handle()); }

namespace {
// true when the call is on the wrong thread (reported; the caller skips its wait)
bool wrong_thread(const ScriptRunner& r, const std::function<void(const char*)>& report, const char* what) {
  if (r.on_runner_thread()) return false;
  if (report) report(what);
  return true;
}
}  // namespace

void ScriptRunner::wait_frame() {
  if (auto_answer) return;
  if (wrong_thread(*this, on_wrong_thread, "wait_frame")) return;
  impl_->to_screen.release();
  impl_->to_script.acquire();
}

void ScriptRunner::say(Speech s) {
  said.push_back(s);
  if (auto_answer) return;
  if (wrong_thread(*this, on_wrong_thread, ("say: " + s.text.substr(0, 60)).c_str())) return;
  s.text = language::pack.get(s.text, s.voice_file);
  line_ = std::move(s);
  answered_ = false;
  while (!answered_) wait_frame();
  line_.reset();
  answered_ = false;
}

static bool SDL_getenv_trace() { return std::getenv("AFU_TRACE") != nullptr; }

int ScriptRunner::choose(std::vector<std::string> options) {
  if (auto_answer) {
    Speech s;
    s.text = "(choice) ";
    for (std::size_t k = 0; k < options.size(); ++k) s.text += (k ? " | " : "") + options[k];
    said.push_back(s);
    return 0;
  }
  if (SDL_getenv_trace()) {
    std::string t = "choice:";
    for (const auto& o : options) t += " | " + o;
    std::fprintf(stderr, "%s\n", t.c_str());
  }
  if (wrong_thread(*this, on_wrong_thread, "choose")) return 0;
  for (auto& item : options) item = language::pack.get(item, "choice");
  menu_ = std::move(options);
  answered_ = false;
  while (!answered_) wait_frame();
  menu_.clear();
  answered_ = false;
  return answer_;
}

int ScriptRunner::request(Ask a) {
  if (auto_answer) {
    Speech s;
    s.text = "(request) " + a.text;
    said.push_back(s);
    return 0;
  }
  if (wrong_thread(*this, on_wrong_thread, ("request: " + a.text.substr(0, 60)).c_str())) return 0;
  a.text = language::pack.get(a.text);
  for (auto& item : a.buttons) item = language::pack.get(item);
  ask_ = std::move(a);
  answered_ = false;
  while (!answered_) wait_frame();
  ask_.reset();
  answered_ = false;
  return answer_;
}

// ---- conversations (newobj/converse.cpp) on the script objects
class ScriptHost::Conv : public ConversationHost {
 public:
  explicit Conv(ScriptHost& h) : h_(h) {}
  std::vector<std::uint8_t> file(std::int8_t world, std::int8_t number) override {
    auto f = find_game_file(h_.r_.folders, conversation_file_name(world, number));
    return f ? *f : std::vector<std::uint8_t>{};
  }
  const ConvWorld& world() override {
    w_.flag = h_.world_[0] != 0;
    w_.default_speaker = r32(h_.world_, 8);
    w_.screen = r32(h_.world_, 0x20);
    w_.sector = r32(h_.world_, 0x24);
    return w_;
  }
  ConvObject* find_object(int id) override {
    Object* o = h_.object_find(id);
    return o ? fill(*o) : nullptr;
  }
  bool in_away_team(const ConvObject* c) override {
    if (!c) return false;
    Object* o = h_.object_find_loaded(c->id);
    return o && h_.in_away_team(*o);
  }
  ConvObject* executing_object() override {
    Object* o = h_.events_.current;
    return o ? fill(*o) : nullptr;
  }
  std::uint32_t sprite_flags(int sprite) override {
    Actor* a = h_.actor(std::uint32_t(sprite));
    return a && (a->s[spr::kFlags] & spr::kVisible) ? 1 : 0;
  }
  std::uint32_t sprite_state_flags(int sprite) override {
    // 0x20d10: SETF/UNSE select the responder's pose after a line (e.g. Aelont's set 1).
    Actor* a = h_.actor(std::uint32_t(sprite));
    return a ? std::uint32_t(r32(a->s, spr::kFlagBits)) : 0;
  }
  ConvSpriteInfo sprite_info(int sprite) override {
    Actor* a = h_.actor(std::uint32_t(sprite));
    if (!a) return {};
    return {a->object, r16(a->s, spr::kX), r16(a->s, spr::kY)};
  }
  void sprite_play(int sprite, int anim) override { h_.f24492(std::uint32_t(sprite), anim); }
  int sprite_animation(int sprite) override { return h_.f275d0(std::uint32_t(sprite)); }
  int run_dialog(int handle, int mode) override {
    if (mode == 4 || mode == 8) {  // one turn of the screen (0x1be4d modes 4 and 8)
      if (h_.runner.auto_answer) {
        h_.r_.room.clock += 20;
        update(h_.r_.room, *h_.r_.bank);
      } else {
        h_.runner.wait_frame();
      }
      return 0;
    }
    if (handle == kMenu) return h_.runner.choose(menu_);
    if (handle == kLine) { h_.runner.say(line_); return 0; }
    return 0;
  }
  void pump() override {}
  int menu_create(const std::vector<std::string>& texts) override { menu_ = texts; return kMenu; }
  int voice(int who, int a, int b, int c, bool defined) override {
    voice_[0] = a; voice_[1] = b; voice_[2] = c;
    voice_file_ = defined ? voice_file_name(0, who, a, b, c) : std::string();
    return 0;
  }
  int dialog_create(const std::string& text, int who, int, int anim_a, int anim_b) override {
    line_ = Speech{};
    line_.speaker = who;
    line_.talk_set = anim_a;
    line_.done_set = anim_b;
    line_.text = text;
    for (int k = 0; k < 3; ++k) line_.voice[k] = voice_[k];
    line_.voice_file = voice_file_;
    voice_file_.clear();
    return kLine;
  }
  int random() override { return int(h_.rand_b1b57()); }
  void run_results(const ConvRunContext& c, const std::vector<ResultBlock>& blocks) override {
    script::ConditionContext ctx;
    ctx.event = c.event;
    ctx.self = c.has_self ? h_.object_find(c.self_id) : nullptr;
    ctx.other = c.other;
    ctx.who = c.who;
    ctx.x = c.x;
    ctx.y = c.y;
    auto entries = to_entries(blocks);
    if (h_.tracing) {
      std::string t = "conversation results:";
      for (const auto& b : blocks) { t += b.condition ? " [c]" : " []"; for (const auto& r : b.results) { char x[16]; std::snprintf(x, sizeof x, " %x", r.type); t += x; } }
      h_.trace.push_back(t);
    }
    script::run_entries(h_, ctx, entries, [&](const script::ConditionContext& cc, Result& r) { return script::execute_result(h_, cc, r); });
  }
  void log(const std::string& m) override { h_.report("conversation", m); }

 private:
  static constexpr int kMenu = 0x7000001, kLine = 0x7000002;
  ConvObject* fill(Object& o) {
    const std::int32_t id = r32(o.m, script::obj::kId);
    ConvObject& c = cache_[id];
    c.id = id;
    c.flags = o.m[script::obj::kFlags];
    c.x = r32(o.m, script::obj::kWorldX);
    c.y = r32(o.m, script::obj::kWorldY);
    c.screen = std::int8_t(o.m[script::obj::kScreen]);
    c.sprite = r32(o.m, kSpriteField);
    c.sprite_kind = r32(o.m, 0xec);
    return &c;
  }
  ScriptHost& h_;
  ConvWorld w_;
  std::map<std::int32_t, ConvObject> cache_;
  std::vector<std::string> menu_;
  Speech line_;
  int voice_[3] = {-1, -1, -1};
  std::string voice_file_;
};

ScriptHost::~ScriptHost() { r_.room.owner = nullptr; }

ScriptHost::ScriptHost(LoadedRoom& room, int world, int screen)
    : r_(room), world_number_(world), screen_(screen), conv_host_(std::make_unique<Conv>(*this)) {
  w32(world_, 0x08, kRiker);   // default speaker
  w32(world_, 0x18, 1);        // phaser setting
  w32(world_, 0x20, screen);
  w32(world_, 0x24, world);
  w32(world_, 0x28, -1);
  conversations_.replay_enabled = true;  // 0x1683c0 starts at 1
  r_.room.owner = [this](std::int32_t id) -> std::span<std::uint8_t> {  // sprite +0xa4
    Object* o = object_find_loaded(id);
    return o ? std::span<std::uint8_t>(o->m) : std::span<std::uint8_t>();
  };
}

std::string ScriptHost::object_name(std::int32_t id) {
  Object* o = object_find_loaded(id);
  if (!o) return {};
  return std::string(reinterpret_cast<const char*>(&o->m[0x48]));
}

Object* ScriptHost::object_find_loaded(std::int32_t id) {
  auto it = objects_.find(id);
  return it == objects_.end() ? nullptr : it->second.get();
}

Object* ScriptHost::object_find(std::int32_t id) {
  if (Object* o = object_find_loaded(id)) return o;
  if (id < 0 || id > 0x610000 || id == 0x10) return nullptr;
  char name[32];
  std::snprintf(name, sizeof name, "o_%06x.bst", unsigned(id));
  auto f = find_game_file(r_.folders, name);
  if (!f) { report("object_find", std::string("no file ") + name); return nullptr; }
  auto file = parse_object_file(*f);
  if (!file) { report("object_find", std::string("cannot read ") + name); return nullptr; }
  auto o = std::make_unique<Object>();
  o->m = file->header;
  o->m.resize(0x108);
  for (int k = 0; k < 4; ++k) o->lists[std::size_t(k)] = to_entries(file->lists[std::size_t(k)]);
  descriptions_[id] = file->descriptions;
  std::snprintf(name, sizeof name, "p_%06x.bst", unsigned(id));
  if (auto pf = find_game_file(r_.folders, name)) {
    if (auto p = parse_phaser_file(*pf)) {
      o->phaser = p->image;
      o->phaser_lists[0] = to_entries(p->stun);
      o->phaser_lists[1] = to_entries(p->gtp);
      o->phaser_lists[2] = to_entries(p->kill);
    }
  }
  Object* raw = o.get();
  objects_[id] = std::move(o);
  apply_diff(*raw);
  return raw;
}

namespace {
// copies the saved object fields of a type-2 record (0xe4) into the object (0xacb8c / 0xaf53a)
void apply_object_record(Object& o, const std::vector<std::uint8_t>& rec, std::int32_t clock) {
  auto& m = o.m;
  auto cp = [&](std::size_t to, std::size_t from, std::size_t n) { std::memcpy(&m[to], &rec[from], n); };
  cp(0x04, 0x10, 4); cp(0x08, 0x14, 1); cp(0x0a, 0x16, 2); cp(0x0c, 0x18, 2); cp(0x0e, 0x1a, 2);
  cp(0x10, 0x1c, 24);                       // world x y z, universe x y z
  cp(0x28, 0x34, 4); cp(0x2c, 0x38, 4); cp(0x30, 0x3c, 3); cp(0x34, 0x40, 4); cp(0x38, 0x44, 4);
  cp(0x3c, 0x48, 2); cp(0x3e, 0x4a, 2); cp(0x40, 0x4c, 2);
  cp(0x48, 0x4e, 0x14); cp(0x5c, 0x62, 100);
  cp(0xc0, 0xc6, 2); cp(0xc4, 0xc8, 4); cp(0xc8, 0xcc, 2); cp(0xcc, 0xd0, 4); cp(0xd0, 0xd4, 2); cp(0xd2, 0xd6, 2);
  cp(0xf0, 0xdc, 2);
  w32(m, 0x100, r32(rec, 0xe0) + clock);
}
}  // namespace

void ScriptHost::apply_diff(Object& o) {
  // 0xabe0c: a type-1 diff takes the object's state fields (0xacdde), else a type-2 diff all fields
  // (0xacb8c); then the phaser diff (0xad042)
  if (!save_) return;
  const std::int32_t id = r32(o.m, script::obj::kId), sector = r32(world_, 0x24), clock = save_->clock;
  const SaveDiff* d1 = find_diff(*save_, id, 1, sector);
  const SaveDiff* d2 = find_diff(*save_, id, 2, sector);
  if (d1 && d2) {
    const auto& rec = d2->rec;
    std::memcpy(&o.m[0x04], &rec[0x10], 4);
    o.m[0x08] = rec[0x14];
    std::memcpy(&o.m[0x0a], &rec[0x16], 6);
    std::memcpy(&o.m[0x10], &rec[0x1c], 24);
    std::memcpy(&o.m[0xd2], &rec[0xd6], 2);
    w32(o.m, 0x100, r32(rec, 0xe0) + clock);
  } else if (!d1 && d2) {
    apply_object_record(o, d2->rec, clock);
  }
  if (o.phaser)
    if (const SaveDiff* d4 = find_diff(*save_, id, 4, sector)) {
      auto& p = *o.phaser;
      const auto& rec = d4->rec;
      std::memcpy(&p[4], &rec[0x10], 2);
      std::memcpy(&p[6], &rec[0x12], 7);
      w32(p, 0x20, r32(rec, 0x1c) + clock);
      w32(p, 0x1c, r32(rec, 0x20) + clock);
      w32(p, 0x24, 0);
    }
  w32(o.m, 0x104, 0);
}

void ScriptHost::load_save(const SaveGame& s) {
  movie_seen = s.blocks[2];
  save_ = s;
  {  // 0xae294: after the triggers, world +0xe8's lines (u32 length with its 0, the text) until -1
    screen_texts_.clear();
    const auto& tail = s.tail;
    auto u32 = [&](std::size_t p) { std::uint32_t v = 0xffffffff; if (p + 4 <= tail.size()) std::memcpy(&v, &tail[p], 4); return v; };
    std::size_t at = 1 + 4 + 12 + 1 + 4 + 4 + 4 + 8 + 4;
    if (u32(at) == 0x30303030) {
      at += 8 + 8 * std::size_t(u32(at + 4)) + 4;
      if (u32(at) == 0x03030303) at += 8 + std::size_t(u32(at + 4)) + 4;
      for (std::uint32_t len; (len = u32(at)) != 0xffffffff && len > 0 && at + 4 + len <= tail.size(); at += 4 + len)
        screen_texts_.emplace_back(reinterpret_cast<const char*>(&tail[at + 4]), strnlen(reinterpret_cast<const char*>(&tail[at + 4]), len));
    }
  }
  computer = parse_computer_block(s.blocks[0]);
  r_.room.clock = s.clock;
  autowarp_pending = s.autowarp;
  ship = engineering::parse_space_block(s.blocks[7], s.clock);
  warp_films = s.warp_films;
  world_[0] = s.world_flag;
  w32(world_, 0x18, s.phaser_setting);
  w32(world_, 0x04, s.world4);
  w32(world_, 0x20, s.screen);
  w32(world_, 0x24, s.sector);
  w32(world_, 0x28, s.world28);
  w32(world_, 0x2c, s.world2c);
  w32(world_, 0x30, s.world30);
  w32(world_, 0x34, s.world34);
  w32(world_, 0x38, s.world38);
  w32(world_, 0x08, s.current);
  w32(world_, 0x10, s.current);
  if (s.current >= 0) leader_ = s.current;
  world_number_ = s.sector;
  screen_ = s.screen;
  // the away team, the room's objects, list 0xa4 (0xaf53a on each)
  const std::size_t lists[3] = {0x7c, 0x78, 0xa4};
  for (int k = 0; k < 3; ++k)
    for (const auto& rec : s.objects[std::size_t(k)]) {
      Object* o = object_find(r32(rec, 0));
      if (!o) continue;
      if (!list_contains(lists[k], *o)) list_append(lists[k], *o);
      apply_object_record(*o, rec, s.clock);
      if (o->phaser)
        if (const SaveDiff* d4 = find_diff(s, r32(rec, 0), 4, s.sector)) {
          auto& p = *o->phaser;
          std::memcpy(&p[4], &d4->rec[0x10], 2);
          std::memcpy(&p[6], &d4->rec[0x12], 7);
        }
    }
  // the other lists by kind
  for (auto [kind, id] : s.listed) {
    Object* o = object_find(id);
    if (!o) continue;
    static const std::size_t kList[] = {0x74, 0, 0, 0x80, 0x84, 0x88, 0x8c, 0x90, 0x94, 0x98, 0x9c, 0xa0, 0, 0xa8, 0xac, 0xb0, 0xb4};
    if (kind < 0 || kind > 16 || kList[kind] == 0) { note("save: unknown object list kind"); continue; }
    if (list_contains(kList[kind], *o)) continue;
    list_append(kList[kind], *o);
    if (kind == 0) o->m[script::obj::kScreen] = 0xff;
    if (kind == 3) {
      o->m[script::obj::kFlags] |= 0x40;
      w32(o->m, script::obj::kWorldX, -1);
      w32(o->m, script::obj::kWorldY, -1);
    }
  }
  // the waiting events (0xae294 reads them back in order)
  events_.queue0.clear();
  events_.queue1.clear();
  for (auto [from, to] : {std::pair{&s.queue0, &events_.queue0}, std::pair{&s.queue1, &events_.queue1}})
    for (const auto& e : *from) {
      script::QueuedEvent q;
      q.ctx.event = e[0];
      std::int32_t v;
      std::memcpy(&v, &e[4], 4);
      q.ctx.self = v != -1 ? object_find(v) : nullptr;
      std::memcpy(&q.ctx.other, &e[8], 4);
      std::memcpy(&q.ctx.who, &e[0xc], 4);
      std::memcpy(&q.ctx.x, &e[0x10], 4);
      std::memcpy(&q.ctx.y, &e[0x14], 4);
      q.serial = events_.next_serial++;
      to->push_back(q);
    }
  phaser_bar_slot = s.phaser_slot;
  // conversation states, walk region states
  if (!conversations_.load(s.blocks[4])) note("save: conversation block not read");
  for (std::size_t k = 0; k < 3; ++k) {  // the last voices, saved with the conversations
    const auto& b = conversations_.buffers14[k];
    last_voices[k] = std::string(reinterpret_cast<const char*>(b.data()), strnlen(reinterpret_cast<const char*>(b.data()), b.size()));
  }
  region_records_ = parse_region_records(s);
}

void ScriptHost::apply_region_states() {
  // 0x3fbb7: the screen's region states come from its record (scripts change them), or a record is
  // made from the file's states on the first visit
  const std::int32_t sector = r32(world_, 0x24), screen = r32(world_, 0x20);
  for (RegionRecord& rec : region_records_)
    if (rec.sector == sector && rec.screen == screen) {
      for (std::size_t k = 0; k < rec.states.size() && k < r_.room.regions.size(); ++k) r_.room.regions[k].state = rec.states[k];
      return;
    }
  RegionRecord rec;
  rec.sector = sector;
  rec.screen = screen;
  for (const Region& g : r_.room.regions) rec.states.push_back(std::uint8_t(g.state));
  region_records_.insert(region_records_.begin(), std::move(rec));
}

void ScriptHost::set_region_state(std::int32_t id, std::uint8_t on) {
  int index = -1;
  for (std::size_t k = 0; k < r_.room.regions.size(); ++k)
    if (r_.room.regions[k].id == id) { index = int(k); break; }
  if (index < 0) {  // "Couldn't find region" (the original only logs it)
    report("region state", "no region " + std::to_string(id) + " on world " + std::to_string(world_number_) + " screen " + std::to_string(screen_));
    return;
  }
  const std::int32_t sector = r32(world_, 0x24), screen = r32(world_, 0x20);
  for (RegionRecord& rec : region_records_)
    if (rec.sector == sector && rec.screen == screen) {
      if (std::size_t(index) < rec.states.size()) rec.states[std::size_t(index)] = on;
      r_.room.regions[std::size_t(index)].state = on;
      return;
    }
}

void ScriptHost::setup_screen() {
  // the away team: their sprites already stand in the room
  for (std::size_t i = 0; i < r_.room.actors.size(); ++i) {
    Actor& a = r_.room.actors[i];
    if (!a.crew) continue;
    Object* o = object_find(a.object);
    if (!o) continue;
    if (list_contains(0x78, *o) && lying_screen(*o) != screen_) {  // (kept elsewhere: only its picture here)
      w32(o->m, kSpriteField, std::int32_t(kSpriteTag | i));
      w32(o->m, 0xec, 1);
      continue;
    }
    // 0xa1c49 looks up both size and region after placement, including on load.
    // Newly active action squares compare +0xc4 even before anyone walks.
    std::int32_t region = -1;
    set_size(a, size_at(r_.room.regions, a.obj_x, a.obj_y, 2, &region).value_or(0x100));
    w32(o->m, 0xc4, region);
    w32(o->m, script::obj::kWorldX, a.obj_x);
    w32(o->m, script::obj::kWorldY, a.obj_y);
    o->m[script::obj::kScreen] = std::uint8_t(screen_);
    o->m[script::obj::kFlags] |= script::obj::kActive;
    w32(o->m, kSpriteField, std::int32_t(kSpriteTag | i));
    w32(o->m, 0xec, 1);
    if (!list_contains(0x7c, *o) && !list_contains(0x78, *o)) list_append(0x7c, *o);  // (lying here: not in the team)
  }
  if (tracing) trace_crew();
}

void ScriptHost::load_screen_objects(bool with_team) {
  // 0xa1953's first part: the screen's objects are loaded and set up (0xa7a3b -> 0xa7eac), before the
  // team is placed (0xa1c49); an action square set up here is used by a member standing in its region
  // (by the region the member had so far). A loaded save (0xae294) loads the screen before its team.
  std::vector<Object*> team;
  if (!with_team) team.swap(lists_[0x7c]);
  load_screen_objects_now();
  if (!with_team) team.swap(lists_[0x7c]);
}

void ScriptHost::load_screen_objects_now() {
  // the screen's objects
  char name[32];
  std::snprintf(name, sizeof name, "w%02x%02xobj.bst", world_number_, screen_);
  auto list = find_game_file(r_.folders, name);
  if (!list) return;
  // 0xa1953: the file's objects not moved to another screen (0xad7e4), then those moved here (0xad1e7)
  std::vector<std::int32_t> ids;
  for (std::size_t at = 0; at + 0x128 <= list->size(); at += 0x128) {
    const std::int32_t id = r32(*list, at + 2);
    const std::int32_t moved = fad7e4(id);
    if (moved == -1 || moved == screen_) ids.push_back(id);
  }
  if (save_)
    for (const SaveDiff& d : save_->diffs)
      if (d.type == 8 && d.id >= 0x10 && d.rec.size() >= 0x1c && r32(d.rec, 0x14) == screen_ && r32(d.rec, 0x10) == world_number_ &&
          std::find(ids.begin(), ids.end(), d.id) == ids.end())  // (crew lying here: below)
        ids.push_back(d.id);
  for (std::int32_t id : ids) {
    Object* o = object_find(id);
    if (!o) continue;
    if (!list_contains(kScreenObjects, *o)) list_append(kScreenObjects, *o);
    // ObjectLoadFromFile (0xa7a3b) sets the object up (0xa7eac) with the screen it has so far (its file's,
    // or a saved one); only then does 0xa1953 give it this screen (+0x30)
    script::object_setup_impl(*this, *o);
    o->m[script::obj::kScreen] = std::uint8_t(screen_);
  }
}

void ScriptHost::load_crew_and_inventory() {
  auto list = afu::load_screen_list(0, [&](const std::string& n) { return find_game_file(r_.folders, n); });
  if (!list) { report("new game", "no screen list for world 0"); return; }
  // 0xa1953(screen): each object not moved elsewhere (0xad7e4) is loaded and set up (ObjectLoadFromFile
  // 0xa7a3b -> 0xa7eac), and only then given the screen (+0x30)
  auto load_screen = [&](int screen) -> const afu::ScreenEntry* {
    for (const auto& e : list->screens) {
      if (e.id != screen) continue;
      for (std::int32_t id : e.objects) {
        const std::int32_t moved = fad7e4(id);
        if (moved != -1 && moved != screen) continue;
        Object* o = object_find(id);
        if (!o) continue;
        script::object_setup_impl(*this, *o);
        o->m[script::obj::kScreen] = std::uint8_t(screen);
      }
      return &e;
    }
    report("new game", "world 0 has no screen " + std::to_string(screen));
    return nullptr;
  };
  if (const afu::ScreenEntry* crew = load_screen(0)) {
    for (std::int32_t id : crew->objects)
      if (id != 9)
        if (Object* o = object_find(id); o && !list_contains(0x74, *o)) list_append(0x74, *o);
    for (Object* o : lists_[0x74]) o->m[script::obj::kFlags] |= 0x20;
  }
  if (const afu::ScreenEntry* items = load_screen(0x70))
    for (std::int32_t id : items->objects)
      if (Object* o = object_find(id); o && !list_contains(0x84, *o)) list_append(0x84, *o);
}

std::int32_t ScriptHost::object_at(int x, int y, bool use_without_item, bool holding) {
  // 0x37778: the lists 0x90 (click areas), 0x7c (away team), 0x78 (room), 0x8c in turn (the team and
  // the room not in use mode with nothing in hand); in each the front-most object under the point on
  // this screen (0x37607, not the current person unless an item is in hand); a later list's object
  // wins when it is less than a quarter the size of the one found so far (a person standing in a big
  // doorway), or, being of a like size, when it is in front (0x3785a..0x37893)
  const std::int32_t current = r32(world_, 8), screen = r32(world_, 0x20);
  struct Pick { Object* o = nullptr; std::int32_t depth = 0; int area = 0; };
  auto in_list = [&](std::size_t list) {
    Pick best;
    for (Object* o : lists_[list]) {
      if (o->m[0x30] != std::uint8_t(screen)) continue;
      const std::int32_t id = r32(o->m, script::obj::kId);
      if (id == current && !holding) continue;
      const std::uint32_t handle = std::uint32_t(r32(o->m, kSpriteField));
      if (handle == 0) continue;
      Actor* a = nullptr;
      if (r32(o->m, 0xec) == 1) a = actor(handle);
      if (a && (!(a->s[spr::kFlags] & spr::kVisible) || (a->s[spr::kWinFlags2] & 2))) continue;
      if (!a && r32(o->m, 0xec) == 0) {
        ClickArea* ca = area(handle);
        if (!ca || !ca->enabled) continue;
      }
      int x0, y0, x1, y1, w, h;
      const std::int32_t rx = r32(o->m, 0x1c), ry = r32(o->m, 0x20);
      if (rx != -1 && ry != -1) {
        w = r16(o->m, 0x3e);
        h = r16(o->m, 0x40);
        x0 = rx; y0 = ry; x1 = rx + w - 1; y1 = ry + h - 1;
      } else if (a) {
        w = r16(a->s, spr::kShownW);
        h = r16(a->s, spr::kShownH);
        x0 = r16(a->s, spr::kX) - w / 2; y0 = r16(a->s, spr::kY) - h; x1 = x0 + w - 1; y1 = y0 + h - 1;
      } else {  // a click area: its box (x +- width/2, y - height .. y)
        if ((o->m[script::obj::kFlags] & 0xa0) == 0 || (o->m[script::obj::kFlags] & 0x40)) continue;
        const int ox = r32(o->m, script::obj::kWorldX), oy = r32(o->m, script::obj::kWorldY);
        w = r16(o->m, 0x3e);
        h = r16(o->m, 0x40);
        x0 = ox - w / 2; x1 = ox + w / 2; y0 = oy - h; y1 = oy;
      }
      if (x < x0 || x > x1 || y < y0 || y > y1) continue;
      std::int32_t depth;
      if (a) depth = a->depth;
      else {
        const std::int16_t pri = r16(o->m, 0x0a);
        depth = pri == -1 ? -r32(o->m, script::obj::kWorldY) : -pri;
      }
      if (best.o && best.depth <= depth) continue;
      best = {o, depth, r16(o->m, 0x3e) * r16(o->m, 0x40)};  // 0x37778: the object's own width x height
    }
    return best;
  };
  Pick best;
  for (std::size_t list : {std::size_t(0x90), std::size_t(0x7c), std::size_t(0x78), std::size_t(0x8c)}) {
    if (use_without_item && (list == 0x7c || list == 0x78)) continue;
    const Pick p = in_list(list);
    if (!p.o) continue;
    if (!best.o || best.area / 4 > p.area || p.depth < best.depth) best = p;
  }
  return best.o ? r32(best.o->m, script::obj::kId) : -1;
}

void ScriptHost::trace_crew(std::int32_t who) {
  for (std::size_t list : {0x7c, 0x78}) {
    for (const Object* member : lists_[list]) {
      const auto& m = member->m;
      const int id = r32(m, script::obj::kId);
      const int px = r32(m, script::obj::kWorldX), py = r32(m, script::obj::kWorldY);
      char line[160];
      std::snprintf(line, sizeof line, "  %s%s%s screen=%d/%d at=%d,%d region=%d",
                    object_name(id).c_str(), id == who ? " (using)" : "", list == 0x78 ? " (down)" : "",
                    world_number_, m[script::obj::kScreen], px, py, r32(m, 0xc4));
      std::string state(line);
      if (m[script::obj::kScreen] == screen_) {
        const Region* floor = region_at(r_.room.regions, px, py, 1);
        state += " floor=" + std::to_string(floor ? floor->id : -1);
      }
      if (member->phaser) {
        const auto& p = *member->phaser;
        state += " health=" + std::to_string(std::int8_t(p[7])) + "/" + std::to_string(p[6]);
      }
      trace.push_back(std::move(state));
    }
  }
}

std::uint32_t ScriptHost::click_event(std::uint8_t event, std::int32_t object, std::int32_t who, int x, int y, std::int32_t other) {
  if (tracing) trace.push_back("event " + std::to_string(event) + " on " + object_name(object));
  // A use script can relocate the crew before the first visible sign of a fall.
  if (tracing && event == script::kUse) trace_crew(who);
  try {
    return execute_event(object >= 0 ? object_find(object) : nullptr, event, who, other, x, y);
  } catch (const std::exception& e) {
    report("stopped", e.what());
    events_.executing = false;
    return 0;
  }
}

void ScriptHost::click(std::uint8_t event, std::int32_t object, std::int32_t who, int x, int y, std::int32_t other, bool clear_queue) {
  if (runner.busy()) return;  // the original ignores clicks while a script runs
  runner.post([=, this] {
    if (clear_queue)
      if (Object* p = object_find(who)) script::process_queue(*this, p, 2);
    if (who >= 0 && who < 0x10) select(who);  // 0x37f93 / 0x3928c: world +8 and +0x10 = the current person (0x20fda4) first
    click_event(event, object, who, x, y, other);
  });
}

void ScriptHost::click_with_line(std::uint8_t event, std::int32_t object, std::int32_t who, int x, int y, std::int32_t other,
                                 int line_event, std::int32_t item_in_hand, bool always, bool clear_queue) {
  if (runner.busy()) return;
  runner.post([=, this] {
    if (clear_queue)
      if (Object* p = object_find(who)) script::process_queue(*this, p, 2);
    if (who >= 0 && who < 0x10) select(who);  // (as above)
    std::uint32_t status = click_event(event, object, who, x, y, other);
    if (line_event < 0 || (!always && status == 0)) return;  // 0x37f93 asks for a line only for a nonzero status
    if (line_event == script::kUse) {
      if (item_in_hand < 0) status &= ~2u;
      else if (item_in_hand == 0x7001 && !(status & 0x8000)) {
        status |= 0x100000;
        tricorder_sound();
      } else status |= 2;
    }
    const char* text = default_text(line_event, who, status);
    if (!text || !*text) return;
    Object* self = object >= 0 ? object_find(object) : nullptr;
    if (!self) self = object_find(who);
    if (!self) return;
    const bool keep = conversations_.replay_enabled;
    conversations_.replay_enabled = false;  // default lines are not recorded
    try {
      talk(r32(world_, 0x24), *self, who, text, -1, -1, -1);
    } catch (const std::exception& e) {
      report("stopped", e.what());
    }
    conversations_.replay_enabled = keep || true;
  });
}

void ScriptHost::unload_object(Object& o) {
  if (list_contains(0x80, o) || list_contains(0x84, o) || list_contains(0x8c, o)) return;  // carried along
  if (r32(o.m, 0x104) != 0 || (o.phaser && o.phaser->size() >= 0x28 && r32(*o.phaser, 0x24) != 0)) flush_object(o);
  for (std::size_t list : {std::size_t(0x90), std::size_t(0x94), std::size_t(0x98), std::size_t(0x9c), std::size_t(0xa0), std::size_t(0xa4), std::size_t(0x8c), std::size_t(0xac), std::size_t(0xa8), std::size_t(0x78), std::size_t(0x88), kScreenObjects}) list_remove(list, o);
  const std::int32_t id = r32(o.m, script::obj::kId);
  auto it = objects_.find(id);
  if (it != objects_.end() && it->second.get() == &o) {
    unloaded_.push_back(std::move(it->second));
    objects_.erase(it);
  }
}

void ScriptHost::f3db6a(int on) {
  if (on == 0) {
    wait_shown = false;
    wait_due = 0;
  } else if (wait_due == 0) {
    wait_due = r_.room.clock + 100;
  }
}

void ScriptHost::wait_pointer_service() {
  if (wait_due == 0 || wait_due >= r_.room.clock) return;
  wait_shown = true;
  wait_due = r_.room.clock + 100;
  wait_picture = (wait_picture + 1) % 15;
}

void ScriptHost::wait_pointer_box() {
  if (!wait_shown) wait_due = 0;
}

void ScriptHost::f23940(int direction, int what) {
  const bool in = direction == 1;
  bool screen = (what & 2) != 0, music = (what & 1) != 0;
  if (screen) screen_fade = in ? 0 : 17;
  if (music) music_fade = in ? 0 : 17;
  while (screen || music) {
    if (screen) {
      screen_fade += in ? 1 : -1;
      if (screen_fade > 17 || screen_fade < 0) { screen_fade = std::clamp(screen_fade, 0, 17); screen = false; }
    }
    if (music) {
      music_fade += in ? 1 : -1;
      if (music_fade > 17 || music_fade < 0) { music_fade = std::clamp(music_fade, 0, 17); music = false; }
    }
    wait_clock(2);
  }
}

std::optional<ScreenEntry> ScriptHost::screen_entry(int sector, int screen) {
  // the screen's record in w_XXscrn.bst / w_XXstrt.bst, with a kept screen-info change (type 0x10, 0xad6d4)
  auto list = load_screen_list(sector, [&](const std::string& n) { return find_game_file(r_.folders, n); });
  if (!list) return std::nullopt;
  for (const ScreenEntry& e : list->screens) {
    if (e.id != screen) continue;
    ScreenEntry out = e;
    if (save_)
      if (const SaveDiff* d = find_diff(*save_, std::int16_t(e.f08), 0x10, sector); d && d->rec.size() >= 0x37) {
        out.f08 = std::uint16_t(r16(d->rec, 0x14));
        out.f0c = r32(d->rec, 0x18);
        out.f10 = d->rec[0x1c];
        out.f14 = r32(d->rec, 0x20);
        out.f18 = r32(d->rec, 0x24);
        out.f1c = r32(d->rec, 0x28);
        out.f20 = r32(d->rec, 0x2c);
        out.f24 = std::uint16_t(r16(d->rec, 0x30));
        out.f26 = std::uint16_t(r16(d->rec, 0x32));
        out.f28 = d->rec[0x34];
        out.f29 = d->rec[0x35];
        out.f2a = d->rec[0x36];
      }
    return out;
  }
  return std::nullopt;
}

void ScriptHost::put_away_screen(int sector, int old_screen) {
  // 0xa2360: the old screen's objects (its file's, then those moved to it) are put away; crew members
  // kept there (lying, 0xa5415) only lose their picture; the action squares go
  lists_[0x88].clear();
  std::vector<std::int32_t> ids;
  if (auto list = load_screen_list(sector, [&](const std::string& n) { return find_game_file(r_.folders, n); }))
    for (const ScreenEntry& e : list->screens)
      if (e.id == old_screen) ids = e.objects;
  if (save_)
    for (const SaveDiff& d : save_->diffs)
      if (d.type == 8 && d.rec.size() >= 0x1c && r32(d.rec, 0x14) == old_screen && r32(d.rec, 0x10) == sector) ids.push_back(d.id);
  if (tracing) trace.push_back("leaving screen " + std::to_string(old_screen) + ": " + std::to_string(ids.size()) + " objects");
  for (std::int32_t id : ids)
    if (id >= 0x10)
      if (Object* o = object_find_loaded(id)) unload_object(*o);
}

void ScriptHost::place_list(std::size_t list, bool no_team, bool at_entrance, int index) {
  // 0xa1c49: the objects of a list (the team 0x7c, those with it 0x8c, list 0xa4) on the screen now
  // shown. On a screen without the team (a close-up) or when not active they get no picture; the others
  // get one, at the entrance's places (sl%03d.scr, the place index counting from 4 - index) when asked;
  // standing (0x4e) when well, as they were when stunned; entrance +0x80 sends each a few steps in.
  const int screen = screen_;
  const std::int32_t entrance = r32(world_, 0x28);
  int place = 4 - index;
  for (Object* o : std::vector<Object*>(lists_[list])) {
    const std::int32_t id = r32(o->m, script::obj::kId);
    const bool active = (o->m[script::obj::kFlags] & script::obj::kActive) != 0;
    if (no_team || !active) {
      if (list != 0xa4) o->m[script::obj::kScreen] = std::uint8_t(screen);
      // a picture it still has (a team member's, carried from the screen before) stops walking and is
      // hidden (0x24d94, 0x24090): on a close-up nobody of the team is seen
      if (const std::int32_t h = r32(o->m, kSpriteField); h != 0)
        if (Actor* a = actor(std::uint32_t(h))) {
          cut_walk(*a);
          hide(*a);
        }
      continue;
    }
    if (list == 0xa4 && std::int8_t(o->m[script::obj::kScreen]) != screen) continue;  // (shown only on its screen)
    // a picture already made for it in this room (the save's team, a member who came round here): the
    // original places an existing sprite again too, when the object is on this screen (without the
    // entrance, except for list 0x8c) or is a crew member of the team; any other is hidden
    std::size_t existing = SIZE_MAX;
    for (std::size_t k = 0; k < r_.room.actors.size(); ++k)
      if (r_.room.actors[k].object == id && (id >= 0x10 || r_.room.actors[k].crew)) existing = k;
    bool to_entrance = at_entrance;
    if (existing != SIZE_MAX) {
      if (std::int8_t(o->m[script::obj::kScreen]) == screen) {
        if (list != 0x8c) to_entrance = false;
      } else if (!(id < 0x10 && list == 0x7c)) {
        hide(r_.room.actors[existing]);
        continue;
      }
    }
    int x = r32(o->m, script::obj::kWorldX), y = r32(o->m, script::obj::kWorldY);
    if (to_entrance) {  // (an entrance with no such slot leaves the place: the original reads stale values)
      if (entrance_place(screen, entrance & 0xf, ((place % 4) + 4) % 4, x, y)) {
        w32(o->m, script::obj::kWorldX, x);
        w32(o->m, script::obj::kWorldY, y);
      }
      if (id > 0x10) o->m[0x104] |= 2;
    }
    o->m[script::obj::kScreen] = std::uint8_t(screen);
    const std::int16_t bitmap = std::int16_t(r16(o->m, 0x0e));
    std::size_t made = r_.room.actors.size();
    if (existing != SIZE_MAX) {
      made = existing;
      Actor& e = r_.room.actors[existing];
      cut_walk(e);  // 0x24d94
      if (x != -1 && y != -1) {
        move_to(e, x, y);
        e.obj_x = x;
        e.obj_y = y;
      }
      e.s[spr::kFlags] |= spr::kVisible;
    } else if (id < 0x10) add_crew(r_, id, x, y);
    else if (bitmap != -1 && sprite_create(bitmap) != 0) {
      Actor& a = r_.room.actors.back();
      if (x != -1 && y != -1) move_to(a, x, y);
      sprite_set_owner(kSpriteTag | std::uint32_t(made), *o);
    }
    if (existing == SIZE_MAX && r_.room.actors.size() == made) continue;
    Actor& a = r_.room.actors[made];
    w32(o->m, kSpriteField, std::int32_t(kSpriteTag | made));
    w32(o->m, 0xec, 1);
    if (!(o->m[script::obj::kFlags] & script::obj::kInInventory)) {
      if (id >= 0x10) set_size(a, size_at(r_.room.regions, x, y, 2).value_or(0x100));
      const bool well = o->phaser && o->phaser->size() > 9 && std::int8_t((*o->phaser)[9]) < std::int8_t((*o->phaser)[7]);
      std::int16_t pose = 0x4e;
      if (!well) {  // no phaser data or stunned: the picture they had (0x275d0), unless not a pose
        std::int16_t had;
        std::memcpy(&had, &o->m[0x0c], 2);
        if (had >= 0xc && had <= 0x46) pose = had;
      }
      start_animation(*r_.bank, a, pose);
      if (pose != 0x4e) settle(r_.room, *r_.bank, a);
      a.depth = -y;
      if (to_entrance && (entrance & 0x80) && x != -1 && y != -1) {  // a few steps into the room
        static constexpr int kStep[3] = {-1, 0, 1};  // 0x1683c8
        const int size = size_at(r_.room.regions, x, y, 2).value_or(0x100);
        const int k = (size * 0x1e + 0x80) >> 8;
        int wx = x + k * kStep[(int(rand_b1b57()) >> 4) % 3];
        int wy = y + k * kStep[(int(rand_b1b57()) >> 4) % 3];
        wx = std::clamp(wx, 0, 639);
        wy = std::clamp(wy, 0, 399);
        execute_event(nullptr, script::kWalk, id, -1, wx, wy);
      }
    }
    ++place;
  }
}

void ScriptHost::apply_screen_entry(const ScreenEntry& e) {
  // 0xa139a: world +0x3c..+0x5f is a copy of the entry from +8; the panel (0x3b13f) then applies +0x5e
  // (keys blocked) and +0x5d (communicator) with 0x3b38c; +0x5c marks a close-up (no walking)
  w16(world_, 0x3c, std::int16_t(e.f08));
  w32(world_, 0x40, e.f0c);
  world_[0x44] = e.f10;
  w32(world_, 0x48, e.f14);
  w32(world_, 0x4c, e.f18);
  w32(world_, 0x50, e.f1c);
  w32(world_, 0x54, e.f20);
  w16(world_, 0x58, std::int16_t(e.f24));
  w16(world_, 0x5a, std::int16_t(e.f26));
  world_[0x5c] = e.f28;
  world_[0x5d] = e.f29;
  world_[0x5e] = e.f2a;
  f3b38c(std::int8_t(e.f2a), std::int8_t(e.f29));
}

void ScriptHost::arrive_on_screen(int sector, int screen, int flag, const std::optional<ScreenEntry>& before) {
  // 0xa139a from step 5 on, the room already built for `screen`: regions, the screen's objects and the
  // lists placed (0xa1953, 0xa1c49), the record into the world (0xad6d4), the start-up event, the advice
  const std::optional<ScreenEntry> now = screen_entry(sector, screen);
  w32(world_, 0x20, screen);
  screen_ = screen;
  world_number_ = sector;
  apply_region_states();  // 0x3fbb7
  const bool closeup = now && now->f28 != 0, from_closeup = before && before->f28 != 0;
  // the team goes to the entrance's places unless this screen is a close-up or, with no entrance, they
  // come back from one (they stand where they were)
  const bool at_entrance = (!from_closeup || r32(world_, 0x28) != -1) && !closeup;
  // 0xa1953: the screen's objects, the crew left lying here, those with the team come along
  load_screen_objects(true);  // 0xa1953: the file's objects, then those moved here
  // (0xa1953 also gets those who came round back up and into the team, before the team is placed)
  for (Object* o : place_downed_crew(false)) fa52f8(*o, 1);
  for (Object* o : lists_[0x8c]) o->m[script::obj::kScreen] = std::uint8_t(screen);
  const int with_team = int(lists_[0x8c].size());
  place_list(0x8c, closeup, at_entrance, 0);
  place_list(0xa4, closeup, false, 0);
  if (flag == 0) {
    int index = 0;
    const auto& team = lists_[0x7c];
    Object* current = object_find_loaded(r32(world_, 0x10));
    for (std::size_t k = 0; k < team.size(); ++k) if (team[k] == current) index = int(k);
    place_list(0x7c, closeup, at_entrance, index + with_team);
  }
  setup_screen();
  if (now) {
    apply_screen_entry(*now);
    // the screen's start-up event (w_XXstrt.bst), not when coming back from a close-up
    if (tracing) {
      char t[96];
      std::snprintf(t, sizeof t, "screen start record %d: object %x event %d who %x other %x", std::int16_t(now->f08), unsigned(now->f0c), int(now->f10), unsigned(now->f14), unsigned(now->f18));
      trace.push_back(t);
    }
    if (now->f0c != -1 && std::int16_t(now->f08) != -1 && flag == 0 && !from_closeup) screen_startup_event(*now);
    if (std::int16_t(now->f24) != -1) {  // 0x3ccc4: the screen's advice and its timer
      if (tracing) trace.push_back("screen advice " + std::to_string(std::int16_t(now->f24)));
      advice_timer(std::int16_t(now->f24), std::int16_t(now->f26));
    }
  }
}

void ScriptHost::change_screen(int screen, int flag) {
  // 0xa139a
  screen_fade = 17;  // the new screen's palette
  music_fade = 17;
  if (tracing) trace.push_back("screen change to " + std::to_string(screen) + " entrance " + std::to_string(r32(world_, 0x28)) + " flag " + std::to_string(flag));
  const int old_screen = screen_, old_world = world_number_;
  put_away_screen(old_world, old_screen);  // 0xa2360, first in every case
  screen_texts_.clear();  // 0xa139a: world +0xe8's list freed
  script::process_queue(*this, nullptr, 3);
  const int sector = r32(world_, 0x24);
  if (sector == 0 || sector == 0x5f) {  // to the ship: list 0x8c goes, +0x24 = 0x5f, no room is looked for
    for (Object* o : std::vector<Object*>(lists_[0x8c])) {
      list_remove(0x8c, *o);
      unload_object(*o);
    }
    lists_[0x8c].clear();
    w32(world_, 0x24, 0x5f);
    // (on the ship already, e.g. a script's screen 0xfe for an ending, the original takes the same branch)
    if (!ship_side) to_ship = true;
    return;
  }
  // (the session's sprite files are kept: the original's pictures outside the screen, such as the panel's
  // portrait, point into files that stay loaded; a new bank renumbered them under those sprites)
  auto fresh = load_room(r_.folders, sector, screen, {}, {}, false, &r_.bank);
  if (!fresh) { note("screen change: screen not found"); return; }
  world_[0] = 0;
  stop_sound_bed = true;  // 0x22ce4(0): the music or ambient stops; the new screen's ambient follows (0x3bc19)
  // 0xa2360 unloads the screen's objects; the away team (list 0x7c) is not among them and keeps its
  // sprites, so the new screen's set-up (0xa7eac: a member standing in an action square's region uses it)
  // and 0xa1c49, which places an existing sprite again, see the members' pictures. Every other picture
  // belongs to the old room.
  std::vector<std::pair<Object*, Actor>> carried;
  for (Object* o : lists_[0x7c])
    if (r32(o->m, script::obj::kId) < 0x10 && r32(o->m, 0xec) == 1)
      if (Actor* a = actor(std::uint32_t(r32(o->m, kSpriteField)))) {
        carried.emplace_back(o, *a);
        w32(a->s, spr::kSound, 0);  // (the copy keeps its sound: the old room's sprite must not free it)
      }
  for (auto& [id, o] : objects_) {
    w32(o->m, kSpriteField, 0);
    w32(o->m, 0xec, -1);
  }
  lists_[kScreenObjects].clear();
  areas.clear();
  Room kept = std::move(r_.room);  // (the session's room: only the screen's part is replaced)
  r_ = std::move(*fresh);
  kept.take_screen(std::move(r_.room));
  r_.room = std::move(kept);
  for (auto& [o, a] : carried) {
    r_.room.actors.push_back(std::move(a));
    w32(o->m, kSpriteField, std::int32_t(kSpriteTag | (r_.room.actors.size() - 1)));
    w32(o->m, 0xec, 1);
  }
  // (the old screen looked up in the world now loaded: after a world change the original finds a screen
  // of the new world with the old number, if any)
  const std::optional<ScreenEntry> before = screen_entry(sector, old_screen);
  arrive_on_screen(sector, screen, flag, before);
  screen_changed = true;
}

int ScriptHost::lying_screen(Object& o) {
  // where a member out of the team (list 0x78) is kept: the screen its type-8 diff names, else its own
  const std::int32_t kept = fad7e4(r32(o.m, script::obj::kId));
  return kept != -1 ? kept : std::int8_t(o.m[script::obj::kScreen]);
}

std::vector<Object*> ScriptHost::place_downed_crew(bool from_save) {
  // the crew out of the team (list 0x78, kept on a screen by 0xa5415). After a screen change (0xa1953)
  // the ones kept here have the sprite they had: still showing the picture they fell in, but with no
  // animation (0x24090 by 0xa2360 when the team left, or by the beam that sent them: +0x8c = -1).
  // 0xa1953 puts it back in place and gets up those who came round (0xa52f8 picks animation 0x39 since
  // +0x8c is -1; 0xa1c49 then places them standing). Checked in the emulator: a member left stunned is
  // seen lying there again when the team comes back. A loaded save (0xae294) draws them the same way.
  std::vector<Object*> came_round;
  const int screen = screen_;
  for (Object* o : lists_[0x78]) {
    const std::int32_t id = r32(o->m, script::obj::kId);
    if (id >= 0x10) continue;
    if (lying_screen(*o) != screen) {
      // kept on another screen (lying there, or beamed there): the original keeps the member's sprite,
      // hidden (0x24090), so a script can still move or beam them here by their picture (0xa32ca)
      const std::size_t before = r_.room.actors.size();
      add_crew(r_, id, r32(o->m, script::obj::kWorldX), r32(o->m, script::obj::kWorldY));
      if (r_.room.actors.size() == before) continue;
      hide(r_.room.actors.back());
      continue;
    }
    o->m[script::obj::kScreen] = std::uint8_t(screen);
    const std::size_t before = r_.room.actors.size();
    add_crew(r_, id, r32(o->m, script::obj::kWorldX), r32(o->m, script::obj::kWorldY));
    if (r_.room.actors.size() == before) continue;
    Actor& a = r_.room.actors.back();
    std::int16_t pose;  // the fall they played (0xab260: 0x3c + slot), at its end
    std::memcpy(&pose, &o->m[0x0c], 2);
    if (pose != 0x4e) {
      start_animation(*r_.bank, a, pose);
      settle(r_.room, *r_.bank, a);
    }
    if (!from_save) w32(a.s, spr::kListIndex, -1);  // (the picture stays; no animation)
    if (o->phaser && o->phaser->size() > 9 && std::int8_t((*o->phaser)[9]) < std::int8_t((*o->phaser)[7])) came_round.push_back(o);
  }
  return came_round;
}

void ScriptHost::end_away_mission(int sector) {
  w32(world_, 0x24, sector);
  world_[0] = 0;
  for (Object* o : std::vector<Object*>(lists_[0x78])) fa52f8(*o, 0);  // crew left behind rejoin
  for (Object* o : std::vector<Object*>(lists_[kScreenObjects])) unload_object(*o);
  for (Object* o : std::vector<Object*>(lists_[0x7c])) {
    list_remove(0x7c, *o);
    if (!list_contains(0x74, *o)) list_append(0x74, *o);
  }
  for (Object* o : lists_[0x74]) {  // the crew: off every screen, healed
    o->m[script::obj::kScreen] = 0xff;
    w32(o->m, kSpriteField, 0);
    if (o->phaser) {
      (*o->phaser)[7] = (*o->phaser)[6];
      (*o->phaser)[10] = 0;  // allow the next stun to trigger a fall again
      o->m[script::obj::kState] = 0;
      faced6(*o);  // 0x12e8c: replace the injury record before returning to the ship
    }
  }
  for (Object* o : std::vector<Object*>(lists_[0xa4])) {
    w32(o->m, kSpriteField, 0);
    if (o->phaser) (*o->phaser)[7] = (*o->phaser)[6];
  }
  lists_[0xa4].clear();
  for (Object* o : std::vector<Object*>(lists_[0x8c])) {
    list_remove(0x8c, *o);
    unload_object(*o);
  }
  lists_[0x8c].clear();
  for (Object* o : lists_[0x80])  // the mission's own items stay on its world
    if (r32(o->m, script::obj::kId) >> 16 != 0) {
      fad301(*o, 0xff);
      o->m[script::obj::kScreen] = 0xff;
      o->m[4] &= 0xbf;
    }
  for (Object* o : std::vector<Object*>(lists_[0x80])) {
    list_remove(0x80, *o);
    if (!list_contains(0x84, *o)) list_append(0x84, *o);
  }
  w32(world_, 0x24, 0x5f);  // ScreenLoadWorld(0)
  to_ship = false;
}

void ScriptHost::screen_startup_event(int screen) {
  const std::optional<ScreenEntry> e = screen_entry(r32(world_, 0x24), screen);
  if (e && e->f0c != -1 && std::int16_t(e->f08) != -1) screen_startup_event(*e);
}

void ScriptHost::screen_startup_event(const ScreenEntry& e) {
  // the screen's start record: an event on an object (ObjectDelay(event, 1))
  // 0x1683d0 holds dwords 0, 1, 2, 1, 4, 5 and then 0; the original indexes it without a bound, and the
  // start records use 2, 3 and 6 (6 = use: most rooms' start-up events). Read from the original's memory.
  static const std::uint8_t kEvents[] = {0, 1, 2, 1, 4, 5, 0};
  Object* o = object_find(e.f0c);
  if (!o) { note("start-up event: object not found"); return; }  // "Object error!  Couldn't find %d"
  if (e.f10 >= 7) return;  // (past the table the original reads unrelated data; no start record does this)
  script::ConditionContext ctx;
  ctx.self = o;
  ctx.event = kEvents[e.f10];
  // 0xa139a builds ObjectDelay's record as {event, object, +0x18, +0x14, +0x1c, +0x20}; the queue runs it as
  // ObjectExecute(object, event, who = record +0xc, other = record +8): so who is +0x14 and other +0x18
  ctx.who = e.f14;
  ctx.other = e.f18;
  ctx.x = e.f1c;
  ctx.y = e.f20;
  script::delay_event(*this, ctx, 1);
}

bool ScriptHost::entrance_place(int screen, int slot, int pos, int& x, int& y) {
  // 0x3f7b5 on sl%03d.scr
  char name[32];
  std::snprintf(name, sizeof name, "sl%03d.scr", r32(world_, 0x24));
  auto f = find_game_file(r_.folders, name);
  if (!f || f->size() < 2) return false;
  const auto& table = *f;
  const int count = r16(table, 0);
  for (int k = 0; k < count && std::size_t(6 + 8 * k + 4) <= table.size(); ++k) {
    if (r32(table, std::size_t(2 + 8 * k)) != screen) continue;
    const std::size_t at = std::size_t(r32(table, std::size_t(6 + 8 * k)));
    if (at + 0x1c >= table.size() || slot >= table[at + 0x1c] || pos >= 4 || pos < 0) return false;
    const std::size_t p = at + std::size_t(slot) * 0x12 + std::size_t(pos) * 4;
    if (p + 0x23 > table.size()) return false;
    x = r16(table, p + 0x1f);
    y = r16(table, p + 0x21);
    return true;
  }
  return false;
}

void ScriptHost::f3f7b5(std::int32_t screen, std::int32_t entrance, std::int32_t index, std::int32_t& x, std::int32_t& y) {
  int px = -1, py = -1;
  entrance_place(screen, entrance & 0xf, index % 4, px, py);
  x = px;
  y = py;
}

void ScriptHost::wait_clock(std::int32_t units) {
  if (runner.auto_answer) { r_.room.clock += units; return; }  // tools: no screen to wait for
  const std::int32_t until = r_.room.clock + units;
  for (int guard = 0; r_.room.clock < until && guard < 100000; ++guard) runner.wait_frame();
}

void ScriptHost::wait_for_sprite(std::uint32_t sprite, std::int32_t anim) {
  // 0xa28e6: waits until the sprite's animation has stopped (flag 4) or another animation runs
  // (0x275d0, +0x8c); no time limit. (A 5-second limit here cut the Frigis door's opening short, so
  // its SILE never ran and its sound went on.)
  Actor* a = actor(sprite);
  if (!a || runner.auto_answer) return;
  if (!runner.on_runner_thread()) { runner.wait_frame(); return; }  // (reported by the thread guard)
  while (!(a->s[spr::kFlags] & spr::kStopped) && r32(a->s, spr::kListIndex) == anim) {
    runner.wait_frame();
    a = actor(sprite);
    if (!a) return;
  }
}

void ScriptHost::fall(Actor& a, Object& o, int slot) {
  // 0xab260: the crew member stops and plays the falling animation 0x3c + slot
  if (tracing) trace.push_back(std::to_string(r_.room.clock) + " falls " + object_name(r32(o.m, script::obj::kId)) + " (animation " + std::to_string(slot + 0x3c) + ")");
  cut_walk(a);  // 0x24d94: the walk ends without arriving (its callback 0xa9237 never runs)
  w32(o.m, script::obj::kWorldX, a.obj_x);
  w32(o.m, script::obj::kWorldY, a.obj_y);
  const std::int16_t frame = std::int16_t(slot + 0x3c);
  std::memcpy(&o.m[0x0c], &frame, 2);
  start_animation(*r_.bank, a, frame);
  // their cry, "fe<id><n>.vac" with n from table 0x16846c (Data has none), played by 0x43197(name, 0):
  // the one sound that routine keeps (0x210750) is unloaded first; it is not waited for
  static constexpr std::int16_t kCry[14] = {0x4ea, 0x330, -1, 0x2aa, 0x2ff, 0x24a, 0x32f, 0x2c1, 0x2e7, 0, -1, -1, 2, 0};
  const std::int32_t id = r32(o.m, script::obj::kId);
  if (id >= 0 && id < 14 && kCry[id] >= 0 && r_.room.sounds) {
    if (cry_sound_) r_.room.sounds->free(cry_sound_);
    char name[20];
    std::snprintf(name, sizeof name, "fe%02x%04x.vac", unsigned(id), unsigned(kCry[id]));
    cry_sound_ = r_.room.sounds->play_file(name, 0, 0x7fff);
  }
}

void ScriptHost::damage(Object& o, std::int32_t slot, std::int8_t amount) {
  // 0xab389
  if (!o.phaser) return;
  auto& p = *o.phaser;
  const std::int32_t id = r32(o.m, script::obj::kId);
  script::ConditionContext ctx;
  ctx.self = &o;
  ctx.event = 0;
  p[7] = std::uint8_t(std::int8_t(p[7]) - amount);
  if (id < 0x10) panel_changed = true;
  if (slot < 0) slot = 6;
  auto run = [&](int list) {
    if (!o.phaser_lists[std::size_t(list)].empty())
      script::run_entries(*this, ctx, o.phaser_lists[std::size_t(list)],
                          [&](const script::ConditionContext& c, Result& r) { return script::execute_result(*this, c, r); });
  };
  auto crew_falls = [&] {
    if (id < 0x10)
      for (Actor& a : r_.room.actors)
        if (a.crew && a.object == id) fall(a, o, slot);
  };
  if (std::int8_t(p[7]) < 1) {
    if (std::int8_t(p[7]) < 0) { p[7] = 0xff; o.m[8] = 3; }  // dead
    else o.m[8] = 2;
    run(2);  // kill list (+0x18)
    if (p[10] == 0) {
      crew_falls();
      w32(p, 0x1c, r_.room.clock);
      w32(p, 0x20, r_.room.clock);
    }
  } else if (std::int8_t(p[9]) < std::int8_t(p[7]) || p[10] != 0) {
    o.m[8] = 1;  // hurt
  } else {
    run(0);  // stun list (+0x10)
    o.m[8] = 2;
    p[10] = 1;
    w32(p, 0x1c, r_.room.clock);
    w32(p, 0x20, r_.room.clock);
    crew_falls();
  }
  p[0x24] |= 4;
  faced6(o);  // 0xab389 ends with 0xaced6: recorded at once
}

void ScriptHost::fa5415(Object& o) {
  // 0xa5415: a stunned or dead crew member leaves the away team (stays on the screen as an object)
  const std::int32_t id = r32(o.m, script::obj::kId);
  if (id >= 0x10) return;
  if (tracing) trace.push_back(std::to_string(r_.room.clock) + " down: " + object_name(id) + " leaves the team");
  if (!list_contains(0x78, o)) list_append(0x78, o);
  list_remove(0x7c, o);
  for (Actor& a : r_.room.actors)
    if (a.crew && a.object == id) cut_walk(a);
  script::process_queue(*this, &o, 2);
  if (fad7e4(id) != -1) fad1a8(id);  // kept as lying on this screen (0xad301): the screen change shows them
  fad301(o, std::int8_t(o.m[script::obj::kScreen]));  // there again (0xa1953) and nowhere else
  if (id == r32(world_, 8)) f36f51(true);  // the next able member becomes the current one
  o.m[0x104] |= 2;
  panel_changed = true;
}

void ScriptHost::fa52f8(Object& o, int flag) {
  // 0xa52f8: a crew member is back on their feet and in the away team
  const std::int32_t id = r32(o.m, script::obj::kId);
  if (id >= 0x10) return;
  if (flag) {
    for (Actor& a : r_.room.actors)
      if (a.crew && a.object == id) start_animation(*r_.bank, a, r32(a.s, spr::kListIndex) < 0x42 ? 0x39 : 0x3a);
    const std::int16_t stand = 0x4e;
    std::memcpy(&o.m[0x0c], &stand, 2);
    if (o.phaser) (*o.phaser)[10] = 0;
  }
  list_remove(0x78, o);
  if (!list_contains(0x7c, o)) list_append(0x7c, o);
  if (fad7e4(id) != -1) fad1a8(id);
  faced6(o);  // 0xa52f8: record the new health and stun flag on rejoining
  o.m[0x104] |= 2;
  panel_changed = true;
}

void ScriptHost::f23b58(std::int32_t id) {
  static const char* const kSounds[60] = {
      "futility.rac", "playsnth.rac", "wtchstep.rac", "pad1-in.mac", "pad2-in.mac", "pad3-in.mac", "pad4-in.mac",
      "pad5-in.mac", "pad6-in.mac", "pad7-in.mac", "pad8-in.mac", "pad9-in.mac", "pad10-in.mac", "pad11-in.mac",
      "pad12-in.mac", "pad13-in.mac", "pad14-in.mac", "pad15-in.mac", "pad16-in.mac", "pad17-in.mac", "pad18-in.mac",
      "pad19-in.mac", "pad20-in.mac", "pad21-in.mac", "pad22-in.mac", "trns.mac", "selblip.mac", "errblip.mac",
      "serrblip.mac", "acid.rac", "onrobot.mac", "offrobot.mac", "fileeraz.mac", "footstep.mac", "hphaser.rac",
      "dethspin.mac", "dethcrwl.mac", "feff0501.vac", "feff0502.vac", "feff0503.vac", "metlblck.mac", "feff101f.vac",
      "probeesc.mac", "lifefail.mac", "liferest.mac", "corejett.mac", "buttbeep.mac", "tooluse.mac", "klaxon.mac",
      "hypospra.mac", "c_phaser.mac", "extract.mac", "rodprog.mac", "redalert.mac", "buttn.mac", "buttn2.mac",
      "beep11.mac", "beep14.mac", "tactical.mac", "level21.mac"};
  if (tracing) trace.push_back("sound picture " + std::to_string(id) + (r_.room.sounds ? "" : " (no sound)"));
  // an id not in the table: the original looks for it and returns (the data has some, e.g. 36 in world 5)
  if (id < 500 || id >= 560) { if (tracing) trace.push_back("  not in the table: nothing"); return; }
  if (!r_.room.sounds) return;
  const std::uint32_t h = r_.room.sounds->play_file(kSounds[id - 500], 0, 0x7fff);
  if (tracing) trace.push_back(std::string("  handle ") + std::to_string(h));
  if (!h) return;
  escape_pressed = false;
  for (int guard = 0; guard < 40000 && !runner.auto_answer && r_.room.sounds->playing(h) && !escape_pressed; ++guard) runner.wait_frame();
  escape_pressed = false;
  r_.room.sounds->free(h);
}

void ScriptHost::wait_sound(std::uint32_t h) {
  if (!h || !r_.room.sounds) return;
  for (int guard = 0; guard < 20000 && !runner.auto_answer && r_.room.sounds->playing(h); ++guard) runner.wait_frame();
  r_.room.sounds->free(h);
}

void ScriptHost::fab55e(Object* shooter_obj, Object& target) {
  // 0xab55e (newobj/object.cpp): `shooter` fires at `target`
  if (!shooter_obj) return;
  Object& shooter = *shooter_obj;
  auto scaled = [](const Actor& a, int v) {  // (v * size + 0x80) / 256 when the sprite is scaled
    return (a.s[spr::kFlags] & spr::kScaled) ? (v * r32(a.s, spr::kScale) + 0x80) / 256 : v;
  };
  // where the beam hits: the target sprite's MPOS point, else half way up the target
  int tx = -1, ty = 0;
  const std::uint32_t th = std::uint32_t(r32(target.m, kSpriteField));
  Actor* ta = th ? actor(th) : nullptr;
  if (ta && r32(target.m, 0xec) == 1) {
    const int mx = r16(ta->s, spr::kMposX), my = r16(ta->s, spr::kMposY);
    if (mx != 0 || my != 0) {
      tx = r16(ta->s, spr::kX) + scaled(*ta, mx) - scaled(*ta, r16(ta->s, spr::kHotX));
      ty = r16(ta->s, spr::kY) + scaled(*ta, my) - scaled(*ta, r16(ta->s, spr::kHotY));
    }
  }
  if (tx == -1) {
    int half = 0;
    if (r16(target.m, 0x40) == 0) half = ta ? r16(ta->s, spr::kShownH) / 2 : 0;
    else half = r16(target.m, 0x40) / 2;
    tx = r32(target.m, script::obj::kWorldX);
    ty = r32(target.m, script::obj::kWorldY) - half;
  }
  const std::int32_t sid = r32(shooter.m, script::obj::kId);
  const std::uint32_t shandle = std::uint32_t(r32(shooter.m, kSpriteField));
  Actor* s = actor(shandle);
  ClickArea* ca = !s ? area(shandle) : nullptr;
  const bool crew = sid < 0x10;
  int code = 0;
  if (crew) {
    const int sx = r32(shooter.m, script::obj::kWorldX), sy = r32(shooter.m, script::obj::kWorldY);
    const int hw = r16(shooter.m, 0x3e) / 2, hh = r16(shooter.m, 0x40) / 2;
    auto across = [&](int l, int m, int r) { return tx < sx - hw ? l : tx < hw + sx ? m : r; };
    if (sy < ty) code = across(7, 6, 5);
    else if (ty < sy - hh) code = across(10, 0, 2);
    else code = across(9, 6, 5);
    if (!s || r32(shooter.m, 0xec) != 1) {  // "User of phaser does not have correct sprite." (original: logs, returns)
      report("phaser", object_name(r32(shooter.m, script::obj::kId)) + " has no crew picture to fire from");
      return;
    }
    cut_walk(*s);
    w32(s->s, spr::kListIndex, -1);
    start_animation(*r_.bank, *s, code + 0xc);
  }
  // 0x41b53: the phaser's place and the picture at which it fires (table 0x159924, per crew
  // member and direction: x, y, picture; non-crew: +0x1c/+0x20 offset, or window centre, or worldX/Y - h/2)
  auto muzzle = [&](int& x, int& y, int& fire) {
    if (crew) {
      const int size = r32(s->s, spr::kScale);
      const auto& t = kPhaserMuzzle[std::size_t(std::min(sid, 14))][std::size_t(code)];  // (id 15 would read past the table)
      fire = t[2];
      x = r16(s->s, spr::kX) + ((size * t[0]) >> 8);
      y = r16(s->s, spr::kY) - ((size * t[1]) >> 8);
    } else {
      const std::int32_t ox = r32(shooter.m, 0x1c), oy = r32(shooter.m, 0x20);
      if (ox == -1 || oy == -1) {
        if (s) {
          const int w = r16(s->s, spr::kShownW), h = r16(s->s, spr::kShownH);
          const int left = r16(s->s, spr::kX) - w / 2, top = r16(s->s, spr::kY) - h;
          x = left + w / 2;
          y = top + h / 2;
        } else if (ca) {
          x = (ca->left + ca->right) / 2;
          y = (ca->top + ca->bottom) / 2;
        } else {
          x = r32(shooter.m, script::obj::kWorldX);
          y = r32(shooter.m, script::obj::kWorldY) - r16(shooter.m, 0x40) / 2;
        }
      } else {
        x = ox + r32(shooter.m, script::obj::kWorldX);
        y = oy + r32(shooter.m, script::obj::kWorldY);
      }
      fire = 6;
    }
  };
  int mx = 0, my = 0, fire = 0;
  muzzle(mx, my, fire);
  if (crew)  // until the phaser is up
    for (int guard = 0; guard < 2000 && !runner.auto_answer; ++guard) {
      s = actor(shandle);
      if (!s || r32(s->s, spr::kFrameCount) > fire || (s->s[spr::kFlags] & spr::kStopped)) break;
      runner.wait_frame();
    }
  s = actor(shandle);
  ca = !s ? area(shandle) : nullptr;
  if (crew && !s) return;
  const std::uint32_t sound = r_.room.sounds ? r_.room.sounds->play_file(crew ? "hphaser.rac" : "c_phaser.mac", 0, 0x7fff) : 0;
  muzzle(mx, my, fire);
  if (blast_.empty())
    if (auto f = find_game_file(r_.folders, "phaser.anm")) blast_ = load_raw_pictures(*f);
  phaser = make_phaser_beam(tx, ty, mx, my);
  const std::int32_t shooter_depth = s ? s->depth : (ca ? ca->depth : -r32(shooter.m, script::obj::kWorldY));
  phaser.depth = (ta ? ta->depth : shooter_depth) - 10;
  r_.room.overlay_depth = phaser.depth;
  r_.room.overlay = [this](sprite::Canvas& c) { draw_phaser_beam(c, phaser, blast_); };
  if (crew) s->s[spr::kFlags] |= spr::kStopped;
  // a stage every 6 ticks (16 stages); the window goes when the last has been drawn
  const std::int32_t start = r_.room.clock;
  for (int k = 0; k < 16; ++k) {
    wait_clock(start + 6 * (k + 1) - r_.room.clock);
    phaser.stage = k;
    runner.wait_frame();
  }
  phaser.on = false;
  r_.room.overlay = nullptr;
  wait_sound(sound);
  if (crew)
    if (Actor* a = actor(std::uint32_t(r32(shooter.m, kSpriteField)))) a->s[spr::kFlags] &= std::uint8_t(~0x24);
}

void ScriptHost::f62be4(const std::vector<std::uint32_t>& sprites, int out, int kind) {
  // 0x62be4 (bridge/energize.cpp): the transporter effect. A sparkle sprite (teffect.spr, or
  // chodbeam.spr for kind 1) stands on each person; its animation 0 runs, then animation 1 while
  // the people dissolve in (or out) over 7 steps of 0x3c ticks, re-randomised every tick.
  const bool enhanced = tng_transporter && !kind;
  const char* file_name = kind ? "CHODBEAM.SPR" : "TEFFECT.SPR";
  // The original plays beamout.rac for leaving and beamin.rac for arriving. In the TV series the two are
  // the other way round, and tv_beam_sounds follows the series.
  const bool out_sound = (out != 0) != tv_beam_sounds;
  const char* sound_name = kind ? "acid.rac" : out_sound ? "beamout.rac" : "beamin.rac";
  const int file = r_.bank->load(file_name);
  beam_rand_.seed(std::uint32_t(sprites.size()));
  struct One { std::uint32_t person = 0; std::size_t fx = SIZE_MAX; std::int32_t list = -1; std::vector<std::uint8_t> picture; int w = 0, h = 0; };
  std::vector<One> people;
  // people just put in the room have no picture yet until their animation has run once (the
  // original's screen has been drawn by then): let it run, still unseen, so there is something to
  // dissolve in
  for (int guard = 0; guard < 4 && !runner.auto_answer; ++guard) {
    bool none = false;
    for (std::uint32_t h : sprites)
      if (Actor* a = actor(h); a && r32(a->s, spr::kFrame) == 0) none = true;
    if (!none) break;
    runner.wait_frame();
  }
  if (!out)
    for (std::uint32_t h : sprites)
      if (Actor* a = actor(h)) a->s[spr::kFlags] |= spr::kVisible;
  for (std::uint32_t h : sprites) {
    One one;
    Actor* a = actor(h);
    if (!a || !(a->s[spr::kFlags] & spr::kVisible) || file < 0) {
      people.push_back(one);
      continue;
    }
    one.person = h;
    one.list = r32(a->s, spr::kListIndex);
    a->s[spr::kFlags] |= spr::kStopped;
    cut_walk(*a);
    Actor fx = make_actor(*r_.bank, file, r_.room.clock);
    start_animation(*r_.bank, fx, 0);
    move_to(fx, r16(a->s, spr::kX), r16(a->s, spr::kY));
    fx.depth = a->depth - 1;
    std::int32_t size = r32(a->s, spr::kScale);
    if (r16(a->s, spr::kShownH) < r16(a->s, spr::kShownW)) {
      std::int32_t c4 = 0;
      f3fa61(2, r16(a->s, spr::kX), r16(a->s, spr::kY), c4, size);
    }
    set_size(fx, size);
    // 0x24809: the person's picture as it is on screen
    one.w = r16(a->s, spr::kShownW);
    one.h = r16(a->s, spr::kShownH);
    sprite::Canvas cap;
    std::fill(cap.pixels.begin(), cap.pixels.end(), std::uint8_t(0x0d));
    const std::uint8_t keep = a->s[spr::kFlags];
    a->s[spr::kFlags] |= spr::kVisible;
    sprite::draw_sprite(cap, a->s, *r_.bank);
    a->s[spr::kFlags] = keep;
    const int x0 = r16(a->s, spr::kX) - one.w / 2, y0 = r16(a->s, spr::kY) - one.h;
    one.picture.assign(std::size_t(std::max(0, one.w * one.h)), 0x0d);
    for (int y = 0; y < one.h; ++y)
      for (int x = 0; x < one.w; ++x)
        if (x0 + x >= 0 && x0 + x < cap.width && y0 + y >= 0 && y0 + y < cap.height)
          one.picture[std::size_t(y * one.w + x)] = cap.pixels[std::size_t((y0 + y) * cap.width + x0 + x)];
    if (enhanced && one.w > 0 && one.h > 0) {
      a->transport = Actor::Transport{r_.room.clock, out != 0};
      a->transport->swapped_sound = tv_beam_sounds;
      // For horizontal objects the original uses the room scale at the
      // target's feet. TEFFECT.SPR has a 176-row column at full scale.
      if (one.w > one.h)
        a->transport->reference_height = 176 * (size > 0 && size < 256 ? size : 256) / 256;
      a->custom = std::move(one.picture);
      a->custom_w = one.w;
      a->custom_h = one.h;
      fx.timing_only = true;
    }
    if (!out) hide(*a);
    r_.room.actors.push_back(std::move(fx));  // (may move the actors: look them up again)
    one.fx = r_.room.actors.size() - 1;
    people.push_back(std::move(one));
  }
  const std::uint32_t sound = r_.room.sounds ? r_.room.sounds->play_file(sound_name, 0, 0x7fff) : 0;
  // Set the visual timeline before the first rendered frame. The original
  // animation and sound waits below still control script execution.
  if (enhanced && sound && r_.room.sounds->playing(sound))
    for (const One& p : people)
      if (p.person)
        if (Actor* a = actor(p.person); a && a->transport) a->transport->has_sound = true;
  // until every sparkle's animation 0 has stopped
  for (int guard = 0; guard < 3000 && !runner.auto_answer; ++guard) {
    bool running = false;
    for (const One& p : people)
      if (p.person && p.fx < r_.room.actors.size() && !(r_.room.actors[p.fx].s[spr::kFlags] & spr::kStopped)) running = true;
    if (!running) break;
    runner.wait_frame();
  }
  for (const One& p : people) {
    if (!p.person) continue;
    Actor& fx = r_.room.actors[p.fx];
    start_animation(*r_.bank, fx, 1);
    fx.s[spr::kFlags] = std::uint8_t((fx.s[spr::kFlags] & ~0x24) | spr::kVisible);
    if (Actor* a = actor(p.person)) a->s[spr::kFlags] |= spr::kVisible;
  }
  int level = out ? 6 : 0;
  const int step = out ? -1 : 1;
  for (int n = 0; n < 7; ++n, level += step) {
    const std::int32_t until = r_.room.clock + 0x3c;
    do {
      for (const One& p : people)
        if (p.person)
          if (Actor* a = actor(p.person)) {
            if (a->transport) continue;
            dissolve(a->custom, p.picture, p.w, p.h, level, beam_rand_);
            a->custom_w = p.w;
            a->custom_h = p.h;
          }
      if (runner.auto_answer) break;
      const std::int32_t before = r_.room.clock;
      while (r_.room.clock == before && runner.on_runner_thread()) runner.wait_frame();  // one tick
      if (!runner.on_runner_thread()) { runner.wait_frame(); break; }  // (reported by the thread guard)
    } while (r_.room.clock - until < 0);
  }
  wait_sound(sound);
  for (const One& p : people) {
    if (!p.person) continue;
    if (Actor* a = actor(p.person)) {
      a->transport.reset();
      a->custom.clear();
      // dissolved in: shown; dissolved out: gone (they do not stand there again for a picture before
      // the next screen)
      if (out) a->s[spr::kFlags] &= std::uint8_t(~spr::kVisible);
      else a->s[spr::kFlags] |= spr::kVisible;
      w32(a->s, spr::kListIndex, -1);
      start_animation(*r_.bank, *a, p.list);
      a->s[spr::kFlags] &= std::uint8_t(~0x24);
      if (out) hide(*a);
    }
    if (p.fx < r_.room.actors.size()) {
      hide(r_.room.actors[p.fx]);
      r_.room.actors[p.fx].object = -1;
    }
  }
}

void ScriptHost::set_current_person(std::int32_t who) {
  // 0x3bcf1 / 0xae294: the current person (0x20fda4), also world +8 and +0x10
  current_person_ = who;
  select(who);
}

void ScriptHost::f36f51(bool update) {
  // 0x36f51: the current person (0x20fda4) again. One no longer in the team (list 0x7c) is replaced: from
  // the team's first member on, the next in the list (round to its start) who is active and not stunned
  // (a stunned one only when back where it began); with update set the next after the current one
  auto& team = lists_[0x7c];
  if (team.empty() && lists_[0x78].empty()) return;
  std::size_t at = team.size();
  for (std::size_t k = 0; k < team.size(); ++k)
    if (r32(team[k]->m, script::obj::kId) == current_person_) at = k;
  if (at == team.size()) {
    if (team.empty()) return;
    at = 0;
    update = true;
  }
  if (!update) return;
  const std::size_t start = at;
  for (std::size_t n = 0; n <= team.size(); ++n) {  // (the original loops until it finds one)
    at = (at + 1) % team.size();
    Object* m = team[at];
    if (!(m->m[script::obj::kFlags] & 0x20)) continue;
    if (is_stunned(*m) && at != start) continue;
    break;
  }
  current_person_ = r32(team[at]->m, script::obj::kId);
  select(current_person_);
  panel_changed = true;
}

void ScriptHost::select(std::int32_t who) {
  w32(world_, 0x08, who);
  w32(world_, 0x10, who);
}

void ScriptHost::set_time(std::int32_t code) {
  // 0x4f7ec: table 0x159f38 (23 records of 0x10 bytes: the code, then 5 shorts)
  static constexpr std::int32_t kCodes[23] = {92076056, 106084099, 55050101, 88045105, 31067130, 51069131, 43128052, 69034076,
                                              139074145, 153099136, 152098134, 100085061, 111090065, 115083076, 70091075, 103098073,
                                              97073051, 77094066, 90090090, 131074086, 89090094, 0, 1};
  static constexpr std::int16_t kPlaces[23][5] = {
      {156, 3, 3, 33, -1}, {293, 3, 2, 33, -1}, {338, 4, 1, 33, -1}, {340, 4, 5, 33, -1}, {409, 3, 2, 33, -1}, {410, 4, -1, 32, -1},
      {178, 5, 2, 33, -1}, {203, -1, -1, 72, 1}, {478, -1, -1, 72, 2}, {423, -1, -1, 72, 0}, {423, 0, -1, 32, -1}, {229, 6, 1, 132, 0},
      {229, -1, -1, 129, 0}, {229, 3, -1, 32, -1}, {227, 2, -1, 32, -1}, {229, 4, -1, 32, 0}, {156, -1, -1, 73, 3}, {227, -1, -1, 73, 2},
      {292, -1, -1, -1, -1}, {286, 3, 3, 132, -1}, {292, 5, -1, 32, -1}, {89, 0, 0, 131, 0}, {352, 0, 0, 131, 0}};
  for (int k = 0; k < 23; ++k)
    if (kCodes[k] == code) {
      for (int j = 0; j < 5; ++j) autowarp_target[std::size_t(j)] = kPlaces[k][j];
      return;
    }
}

void ScriptHost::f505e4(std::int32_t idx) {
  static constexpr std::int32_t kSystems[5] = {1326, 2577, 3914, 3858, 3906};  // 0x15a178
  std::vector<std::uint8_t>* b = astro_block();
  if (!b || idx < 0 || idx >= 5) return;
  const std::size_t at = 0x6e2 + 2 * std::size_t(kSystems[idx]);
  if (at < b->size()) (*b)[at] |= 0x10;
}

void ScriptHost::f70173() {
  if (!ship) return;
  engineering::repair_all(*ship, r_.room.clock);
  if (auto level = find_game_file(r_.folders, "level0.dat")) engineering::apply_level(*ship, *level, 0);  // 0x7a2cc(0)
}

void ScriptHost::f76c9() {
  if (!triggers_loaded_) load_triggers();
  for (Trigger& t : triggers_) {
    std::int32_t kind;
    std::memcpy(&kind, &t.d[8], 4);
    if (t.d[0x10] != 0 && kind == 1) std::memset(&t.d[0x18], 0, 4);
  }
}

namespace {
// 0x15a1f8: all 71 entries (read from the original's memory; the table ends before the readings at 0x15a288).
// Entries 64..70 are the readings' library entries (229, 241, 244, 251, 255, 253, 243), so 8064..8070 learn them.
constexpr std::int16_t kLibraryEntries[] = {
    339, 340, 341, 342, 343, 344, 345, 257, 272, 273, 274, 259, 258, 269, 270, 271, 260, 275, 261, 276, 262, 277, 263, 278,
    264, 279, 280, 265, 281, 266, 282, 267, 283, 268, 284, 200, 197, 198, 199, 213, 201, 202, 203, 204, 205, 207, 208, 209,
    210, 194, 195, 196, 206, 164, 165, 214, 160, 161, 169, 170, 171, 172, 173, 174, 229, 241, 244, 251, 255, 253, 243};
int library_entry_of(std::int32_t idx) {
  return idx >= 0 && idx < std::int32_t(std::size(kLibraryEntries)) ? kLibraryEntries[idx] : -1;
}
}  // namespace

void ScriptHost::f5732a(std::int32_t, std::int32_t idx) {
  const int entry = library_entry_of(idx);
  for (const auto& r : tricorder_readings())  // 0x54c82: the reading with that entry
    if (r.entry == entry) { computer_learn(computer, r.id); return; }
}
void ScriptHost::f572f8(std::int32_t, std::int32_t idx) { computer_set_bit(computer, library_entry_of(idx), true); }
void ScriptHost::f572c9(std::int32_t, std::int32_t idx) { computer_set_bit(computer, library_entry_of(idx), false); }

void ScriptHost::tick() {
  if (!runner.busy()) unloaded_.clear();
  if (!runner.busy()) team_tick();
  if (ship_side) {
    if (in_astro) {  // 0x437d3: every 16 passes the triggers, then the autowarp or the bridge's events
      if (++astro_ticks % 16 == 0 && !runner.busy()) {
        trigger_tick(0);
        astro_poll = true;
      }
    } else if (!ship_hold && ++bridge_ticks % 25 == 0 && !runner.busy()) {  // 0x61ae7
      if (autowarp_pending == 0) {
        // 0x61bcc: when the count is 0 the triggers run twice; the second pass after the first's
        // script has run (the original runs them in turn), so a trigger it switched off stays off
        trigger_tick(0);
        if (bridge_ticks == 0) runner.post([this] { trigger_tick(0); });
        if (r32(world_, 0x20) == 0xfe) ship_result = r32(world_, 0x28) << 8 | 0xfe;
      } else {
        ship_result = 0x104;
      }
    }
  } else if (!runner.busy() && !keys_blocked) {  // 0x3bc6a is the away window's: not while it is shut off
    trigger_tick();
  }
  // events waiting for the next opportunity (queue 1)
  if (!runner.busy() && !events_.queue1.empty())
    runner.post([this] {
      try {
        script::process_queue(*this, nullptr, 1);
      } catch (const std::exception& e) {
        report("stopped", e.what());
      }
    });
  // timed results (0xa7be9): each object on list 0xa8 runs its timer list when its time comes. The
  // original walks the list by position (ListNth each time) and runs each one at once, so a timer's
  // script that changes the list or another timer is seen by the ones after it; who is world +8 then.
  if (!runner.busy()) {
    bool due = false;
    for (Object* o : lists_[0xa8]) if (r32(o->m, 0x100) <= r_.room.clock) due = true;
    if (due)
      runner.post([this] {
        for (std::size_t k = 0; k < lists_[0xa8].size(); ++k) {
          Object* o = lists_[0xa8][k];
          if (r32(o->m, 0x100) > r_.room.clock) continue;
          w32(o->m, 0x100, r_.room.clock + r16(o->m, 0xd2) * 0x123);
          if (tracing) trace.push_back(std::to_string(r_.room.clock) + " timer " + object_name(r32(o->m, 0)));
          try {
            execute_event(o, script::kTimer, r32(world_, 8), -1, -1, -1);
          } catch (const std::exception& e) {
            report("stopped", e.what());
            events_.executing = false;
          }
        }
      });
  }
  for (Actor& a : r_.room.actors) owner_follows_sprite(a);  // animations started outside a script (walks, arrivals, setup)
  for (Actor& a : r_.room.actors) {  // 0x24f2f: an object without its own box takes the sprite's size
    if (a.object < 0 || !a.width) continue;
    Object* o = object_find_loaded(a.object);
    if (!o || r32(o->m, 0x1c) != -1) continue;
    if (r16(o->m, 0x3e) != -1) { const std::int16_t v = std::int16_t(a.width); std::memcpy(&o->m[0x3e], &v, 2); }
    if (r16(o->m, 0x40) != -1) { const std::int16_t v = std::int16_t(a.height); std::memcpy(&o->m[0x40], &v, 2); }
  }
  for (Actor& a : r_.room.actors) {
    if (a.object < 0) continue;
    // the crew are looked at always; another object's sprite only while it walks or has just arrived
    // (0x2678a's step writes the position into the owner, 0x24f2f; the callback 0xa9237 is the walk's)
    if (!a.crew && !a.path && !a.arrived) continue;
    Object* o = object_find_loaded(a.object);
    if (!o) continue;
    // the walk's callback (0xa9237, given to 0x3c405): due when a walk that has it reached its end, even a
    // walk that began and ended since the last look; a walk cut short (path deleted, 0x24d94) has none
    const bool was = a.arrived;
    a.arrived = false;
    const bool moved = a.stepped;
    a.stepped = false;
    w32(o->m, script::obj::kWorldX, a.obj_x);
    w32(o->m, script::obj::kWorldY, a.obj_y);
    if (moved) w32(o->m, 0xc4, -1);  // 0x2678a: a step forgets the region

    if (was) {
      const std::int32_t walker = a.object;
      const std::uint32_t cuts = walk_cuts_[walker];
      runner.post([this, o, walker, cuts] {  // arrived (0xa9237), for anyone whose walk reached its end
        // (the original runs it at once from the sprite update; ours waits for a running script: a walk cut
        // meanwhile, 0x24d94 - a stunned walker's fall, say - cancels it, as the arrival had then been earlier)
        if (walk_cuts_[walker] != cuts) return;
        try {
          for (Actor& w : r_.room.actors)
            if (w.object == r32(o->m, script::obj::kId)) start_animation(*r_.bank, w, 0x4e);
          std::int32_t region = r32(o->m, 0xc4);
          f3fa61_r(2, r32(o->m, script::obj::kWorldX), r32(o->m, script::obj::kWorldY), region, nullptr);
          w32(o->m, 0xc4, region);
          Object* square = nullptr;  // 0xa91db: an action square in that region
          for (Object* q : lists_[0x88]) if (r32(q->m, 0xc4) == region) { square = q; break; }
          if (tracing) {
            std::string t = "arrived at " + std::to_string(r32(o->m, script::obj::kWorldX)) + "," + std::to_string(r32(o->m, script::obj::kWorldY)) + " region " + std::to_string(region) + "; squares:";
            for (Object* q : lists_[0x88]) t += " " + object_name(r32(q->m, 0)) + "(" + std::to_string(r32(q->m, 0xc4)) + ")";
            trace.push_back(t);
          }
          if (square) {
            script::process_queue(*this, o, 2);
            execute_event(square, script::kUse, r32(o->m, script::obj::kId), -1, -1, -1);
          }
          script::process_queue(*this, o, 0);
          o->m[0x104] |= 2;
        } catch (const std::exception& e) {
          report("stopped", e.what());
        }
      });
    }
  }
  if (!runner.busy()) action_squares();
}

void ScriptHost::action_squares() {
  // 0x37263 (1), every tick outside a script: each member of the team (list 0x7c, in order) whose region
  // is unknown (a step forgets it) finds it; if the member is walking (a path, 0x3cc3c), every action
  // square (list 0x88) of that region is used, the walker held still meanwhile (0x3cc8c / 0x3cc74), world
  // +8 and +0x10 being the walker. A use that changes the screen ends that member's squares (the end of
  // the outermost Execute changes it and forgets the team's regions); the others find theirs on the new
  // screen. The original runs the uses at once;
  // ours runs them as one script, and the members after the first walker that uses a square are looked at
  // after it (they still have no region then).
  for (Object* m : std::vector<Object*>(lists_[0x7c])) {
    if (r32(m->m, 0xc4) != -1) continue;
    std::int32_t region = -1;
    f3fa61_r(2, r32(m->m, script::obj::kWorldX), r32(m->m, script::obj::kWorldY), region, nullptr);
    if (region == -1) continue;
    w32(m->m, 0xc4, region);
    const std::int32_t id = r32(m->m, script::obj::kId);
    Actor* walker = nullptr;
    for (Actor& a : r_.room.actors) if (a.crew && a.object == id) walker = &a;
    if (!walker || !walker->path) continue;
    std::vector<Object*> squares;
    for (Object* q : lists_[0x88]) if (r32(q->m, 0xc4) == region) squares.push_back(q);
    if (squares.empty()) continue;
    walker->s[spr::kFlags] |= spr::kStopped;
    runner.post([this, squares, m, id] {
      for (Object* q : squares) {
        if (!list_contains(0x88, *q)) break;  // (a screen change put the old screen's squares away)
        Actor* w = actor(std::uint32_t(r32(m->m, kSpriteField)));
        if (!w || !w->path) break;  // (0x3cc3c again for each square: the walk may have ended)
        if (tracing) trace.push_back("walking square " + object_name(r32(q->m, 0)) + " region " + std::to_string(r32(m->m, 0xc4)) + " at " + std::to_string(r32(m->m, script::obj::kWorldX)) + "," + std::to_string(r32(m->m, script::obj::kWorldY)));
        w->s[spr::kFlags] |= spr::kStopped;
        select(id);
        try {
          execute_event(q, script::kUse, id, -1, -1, -1);
        } catch (const std::exception& e) {
          report("stopped", e.what());
        }
        if (Actor* w2 = actor(std::uint32_t(r32(m->m, kSpriteField)))) w2->s[spr::kFlags] &= std::uint8_t(~0x24);
      }
      if (Actor* w = actor(std::uint32_t(r32(m->m, kSpriteField)))) w->s[spr::kFlags] &= std::uint8_t(~0x24);
    });
    return;  // (the rest of the team after this script, as the original sees them after the use)
  }
}

Object* ScriptHost::current_character() { return object_find(leader_); }

bool ScriptHost::in_away_team(const Object& o) {
  for (Object* m : lists_[0x7c]) if (m == &o) return true;
  return false;
}

bool ScriptHost::is_stunned(const Object& o) {
  return o.phaser && std::int8_t((*o.phaser)[7]) <= std::int8_t((*o.phaser)[9]);
}

std::vector<Object*> ScriptHost::objects_for_position_test() {
  std::vector<Object*> out = lists_[0x7c];
  for (Object* o : lists_[0x78]) out.push_back(o);
  return out;
}

std::uint32_t ScriptHost::rand_b1b57() {
  rand_ = rand_ * 0x41c64e6du + 0x3039u;
  return (rand_ >> 16) & 0x7fff;
}

std::uint32_t ScriptHost::random(std::uint32_t n) { return (((rand_b1b57() & 0xff) * n + 0x80) >> 8); }

void ScriptHost::walk_to(const script::ConditionContext& ctx, std::int32_t x, std::int32_t y) {
  auto pending = ctx;
  delay(pending, 0);
  execute_event(nullptr, script::kWalk, ctx.who, -1, x, y);
}

std::int32_t ScriptHost::world_field8() { return r32(world_, 8); }

bool ScriptHost::f3fa61_r(int kind, std::int32_t x, std::int32_t y, std::int32_t& out_field_c4, std::int32_t* out_value) {
  std::int32_t region = -1;
  const auto size = size_at(r_.room.regions, x, y, kind, &region);
  if (!size) return false;
  out_field_c4 = region;
  if (out_value) *out_value = *size;
  return true;
}

void ScriptHost::f3fa61(int kind, std::int32_t x, std::int32_t y, std::int32_t& out_field_c4, std::int32_t& out_value) {
  f3fa61_r(kind, x, y, out_field_c4, &out_value);
}

Actor* ScriptHost::actor(std::uint32_t sprite) {
  if ((sprite & 0xff000000u) != kSpriteTag) return nullptr;
  const std::size_t i = sprite & 0xffffff;
  return i < r_.room.actors.size() ? &r_.room.actors[i] : nullptr;
}

ClickArea* ScriptHost::area(std::uint32_t handle) {
  if ((handle & 0xff000000u) != kAreaTag) return nullptr;
  const std::size_t i = handle & 0xffffff;
  return i < areas.size() ? &areas[i] : nullptr;
}

void ScriptHost::log(const char* what, std::uint32_t sprite, std::int32_t a, std::int32_t b) {
  if (!tracing) return;
  char line[160];
  Actor* ac = actor(sprite);
  std::snprintf(line, sizeof line, "%6d %s %x (%s) %d %d", r_.room.clock, what, sprite, ac ? object_name(ac->object).c_str() : "-", a, b);
  trace.push_back(line);
}

void ScriptHost::f24749(std::uint32_t sprite, std::int32_t value) { log("size", sprite, value); if (Actor* a = actor(sprite)) set_size(*a, value); }
void ScriptHost::sprite_move(std::uint32_t sprite, std::int32_t x, std::int32_t y) {
  log("move", sprite, x, y);
  if (Actor* a = actor(sprite)) {
    move_to(*a, x, y);
    a->obj_x = x;
    a->obj_y = y;
  }
}
void ScriptHost::f124b8(std::uint32_t sprite, std::int32_t value) {
  if (Actor* a = actor(sprite)) a->depth = value;
  if (ClickArea* c = area(sprite)) c->depth = value;
}
void ScriptHost::f24090(std::uint32_t sprite) { log("hide", sprite); if (Actor* a = actor(sprite)) hide(*a); }
void ScriptHost::f20d30(std::uint32_t sprite) { log("show", sprite); if (Actor* a = actor(sprite)) a->s[spr::kFlags] |= spr::kVisible; }
void ScriptHost::f24492(std::uint32_t sprite, std::int32_t value) {
  log("anim", sprite, value);
  if (Actor* a = actor(sprite)) {
    start_animation(*r_.bank, *a, value);
    owner_follows_sprite(*a);  // (at once: the script may look at the object's place next)
  }
}
void ScriptHost::owner_follows_sprite(Actor& a) {
  // 0x24f2f, run by 0x24492 when an animation starts: the owner object stands where the sprite is
  if (!a.anim_started) return;
  a.anim_started = false;
  if (a.object < 0) return;
  Object* o = object_find_loaded(a.object);
  if (!o) return;
  w32(o->m, script::obj::kWorldX, a.anim_x);
  w32(o->m, script::obj::kWorldY, a.anim_y);
}
std::uint32_t ScriptHost::speaking_sprite(std::int32_t who) {
  if (who < 0x10 && conversations_.speaker.sprite != 0) {  // 0x20cec(0x2114dc): its object is `who`
    const std::uint32_t s = std::uint32_t(conversations_.speaker.sprite);
    if (Actor* a = actor(s); a && a->object == who) return s;
  }
  Object* o = object_find_loaded(who);  // (ObjectFind: a speaker with a sprite is on this screen)
  if (!o) return 0;
  const std::uint32_t s = std::uint32_t(r32(o->m, kSpriteField));
  if (s == 0 || r32(o->m, 0xec) != 1) return 0;
  Actor* a = actor(s);
  return a && (r32(a->s, spr::kFlagBits) & 1) ? s : 0;  // 0x20d10: sprite +0x3c
}
void ScriptHost::bind_sprite(std::int32_t object, int actor_index) {
  if (actor_index < 0 || std::size_t(actor_index) >= r_.room.actors.size()) return;
  r_.room.actors[std::size_t(actor_index)].object = object;
  if (Object* o = object_find(object)) {
    w32(o->m, kSpriteField, std::int32_t(kSpriteTag | std::uint32_t(actor_index)));
    w32(o->m, 0xec, 1);
  }
}
void ScriptHost::unbind_sprite(std::int32_t object, int actor_index) {
  if (actor_index < 0) return;
  Object* o = object_find_loaded(object);
  if (o && std::uint32_t(r32(o->m, kSpriteField)) == (kSpriteTag | std::uint32_t(actor_index))) {
    w32(o->m, kSpriteField, 0);
    w32(o->m, 0xec, -1);
  }
}
void ScriptHost::speaker_plays(std::uint32_t sprite, std::int32_t set) {
  Actor* a = sprite ? actor(sprite) : nullptr;
  if (a && (a->s[spr::kFlags] & spr::kVisible) && set >= 0) f24492(sprite, set);  // GetField38 (+0x38) & 1
}
std::int32_t ScriptHost::f275d0(std::uint32_t sprite) { Actor* a = actor(sprite); return a ? r32(a->s, spr::kListIndex) : -1; }
void ScriptHost::f24d94(std::uint32_t sprite) { if (Actor* a = actor(sprite)) cut_walk(*a); }

void ScriptHost::cut_walk(Actor& a) {
  // 0x24d94: the path is deleted, so the walk's callback (0xa9237) never runs. The original runs that
  // callback from the sprite update at once; ours posts it to run after the script running now, so a walk
  // cut meanwhile also cancels an arrival already posted.
  a.path.reset();
  a.arrived = false;
  if (a.object >= 0) ++walk_cuts_[a.object];
}
void ScriptHost::dispose_sprite(std::uint32_t sprite) {
  log("dispose", sprite);
  if (Actor* a = actor(sprite)) {
    hide(*a);
    r_.room.destroy_sprite(*a);  // 0x240f2: its sound is unloaded too
  }
}

void ScriptHost::show_screen_text(const std::string& t) {
  // 0xb0644(sector, screen, n): record n of t_SSWW00.bst ("rec x y w h font" then lines up to '@'):
  // the box cleared (0x14a94 into the screen buffer), the lines drawn 16 apart in that font; it stays
  // over the sprites until one under it is drawn again (Room::screen_text)
  const int target_idx = std::atoi(t.c_str() + 1);
  char fname[32];
  std::snprintf(fname, sizeof fname, "t_%02x%02x00.bst", unsigned(r32(world_, 0x24)), unsigned(r32(world_, 0x20)));
  auto f = find_game_file(r_.folders, fname);
  if (!f) { note("Cannot find attext file"); return; }
  for (const ScreenText& rec : parse_screen_texts(*f)) {
    if (rec.record != target_idx) continue;
    auto& layer = r_.room.screen_text;
    if (layer.size() != 640 * 480) layer.assign(640 * 480, -1);
    for (const auto& [at, colour] : screen_text_beside_) if (layer[at] == colour) layer[at] = -1;
    screen_text_beside_.clear();
    const int x0 = std::max(0, rec.x), y0 = std::max(0, rec.y), x1 = std::min(639, rec.x + rec.w), y1 = std::min(479, rec.y + rec.h);
    sprite::Canvas c;
    c.width = 640;
    c.height = 480;
    c.pixels.assign(640 * 480, 0);
    char font_name[32];
    std::snprintf(font_name, sizeof font_name, "font%d.fon", rec.font & 0xff);
    std::optional<Font> font;
    if (auto ff = find_game_file(r_.folders, font_name)) font = language::font(*ff);
    const std::string text = language::pack.get(rec.text, "console");
    if (font) {
      int cur_y = rec.y;
      for (std::size_t from = 0; from <= text.size(); cur_y += 16) {
        const std::size_t to = std::min(text.find('\n', from), text.size());
        draw_text(c, *font, rec.x, cur_y, text.substr(from, to - from), 0x8f);
        from = to + 1;
      }
    }
    for (int cy = 0; cy < 480; ++cy)
      for (int cx = 0; cx < 640; ++cx) {
        const std::size_t k = std::size_t(cy) * 640 + std::size_t(cx);
        const bool in_box = cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1;
        if (!in_box && c.pixels[k] != 0 && layer[k] == -1 && text != rec.text) screen_text_beside_.emplace_back(k, c.pixels[k]);
        if (in_box || c.pixels[k] != 0) layer[k] = c.pixels[k];
      }
  }
}

void ScriptHost::talk(std::int32_t world, Object& self, std::int32_t speaker, const char* text, std::int32_t a, std::int32_t b, std::int32_t c) {
  // TalkSay 0xafd5f
  std::string t = text ? text : "";
  if (!t.empty() && t[0] == '1') t.erase(0, 1);  // "immediate" token
  if (!t.empty() && t[0] == '!') {  // advice from a crew member
    // the one talked to gives it (TalkSay uses its object id, at most 15)
    const int level = (t.size() > 1 && t[1] >= '0' && t[1] <= '9') ? t[1] - '0' : 2;
    const std::int32_t adviser = r32(self.m, script::obj::kId);
    if (!advise(adviser, level) && in_away_team(self)) talk(world, self, adviser, "@95,34,42", -1, -1, -1);
    return;
  }
  if (!t.empty() && t[0] == '~') {  // a tricorder reading (0xafd5f -> 0x4158d(sector, n))
    tricorder_request = std::atoi(t.c_str() + 1);
    tricorder_pending = true;
    for (int guard = 0; tricorder_pending && !runner.auto_answer && guard < 1000000; ++guard) runner.wait_frame();
    tricorder_pending = false;
    return;
  }
  if (!t.empty() && t[0] == '@') {
    // "@conversation,situation" in this world, or "@world,conversation,situation"; "?n" = random 0..n
    std::vector<std::string> parts;
    std::string cur;
    for (std::size_t k = 1; k < t.size() && t[k] != ' '; ++k) {
      if (t[k] == ',') { parts.push_back(cur); cur.clear(); }
      else cur += t[k];
    }
    parts.push_back(cur);
    auto num = [&](const std::string& p) {
      if (!p.empty() && p[0] == '?') return int((rand_b1b57() >> 2) % std::uint32_t(std::atoi(p.c_str() + 1) + 1));
      return std::atoi(p.c_str());
    };
    if (parts.size() >= 3) run_conversation(num(parts[0]), num(parts[1]), num(parts[2]), speaker);
    else if (parts.size() == 2) run_conversation(world, std::atoi(parts[0].c_str()), num(parts[1]), speaker);
    return;
  }
  if (!t.empty() && t[0] == '^') {  // a console's text (0xafd5f -> 0xb0644), kept in world +0xe8's list
    show_screen_text(t);
    screen_texts_.push_back(t);
    return;
  }
  Speech s;
  s.speaker = speaker;
  bool description = false;
  if (!t.empty() && t[0] == '|') {  // a description (0xaaf8e); 0xafd5f shows it with sets 0x1e and 0x20
    t.erase(0, 1);
    description = true;
    s.talk_set = 0x1e;
    s.done_set = 0x20;
  }
  s.text = t;
  s.voice[0] = a;
  s.voice[1] = b;
  s.voice[2] = c;
  s.voice_file = voice_file_name(description ? 'l' : 't', speaker, a, b, c);
  // 0x9cfb2: the line goes into the conversation record as "Name: text" (a record of its own when
  // no conversation is being recorded)
  if (conversations_.replay_enabled) {
    Object* who_obj = object_find(speaker);
    const std::string line = std::string(reinterpret_cast<const char*>(&(who_obj ? *who_obj : self).m[0x48])) + ": " + s.text;
    const bool own = conversations_.replay() == nullptr;
    if (own) conversations_.replay_begin();
    if (auto* rb = conversations_.replay()) {
      rb->push_back(0);
      rb->push_back(0xff);
      rb->insert(rb->end(), line.begin(), line.end());
      rb->push_back(0);
    }
    if (own) conversations_.replay_close();
  }
  runner.say(std::move(s));
}

bool ScriptHost::advise(std::int32_t speaker, int level, bool speak) {
  // 0x3cfa9 on the world's advice file (w%03da000.dat): "#", the advice number, a time, then lines
  // "Name,text" for level 1, "~", lines for level 2, "#"
  if (tracing) trace.push_back("advice " + std::to_string(advice_) + " level " + std::to_string(level) + " by " + std::to_string(speaker));
  if (level == 3 || advice_ == -1) return false;
  const std::vector<std::string> lines = advice_lines();
  static const struct { const char* name; int id; } kNames[] = {{"ANYONE", 15}, {"PICARD", 0}, {"RIKER", 1}, {"DATA", 2}, {"TROI", 3},
                                                                  {"WORF", 4}, {"CRUSHER", 5}, {"LAFORGE", 6}, {"CARLSTROM", 7}, {"BUTLER", 8}};
  const int who = speaker < 15 ? speaker : 15;
  {
    const std::size_t time = advice_block(lines);
    if (time == std::string::npos) return false;
    std::size_t at = time + 1;
    // level 2: past the first line holding '~', stopping at "EOF" (0x3cfa9)
    if (level == 2) {
      while (at < lines.size() && lines[at].find('~') == std::string::npos && lines[at].compare(0, 3, "EOF") != 0) ++at;
      if (at >= lines.size() || lines[at].find('~') == std::string::npos) return false;
      ++at;
    }
    for (; at < lines.size() && !lines[at].empty() && lines[at][0] != '#' && lines[at][0] != '~'; ++at) {
      const std::string& l = lines[at];
      const auto comma = l.find(',');
      if (comma == std::string::npos) return false;
      for (const auto& n : kNames) {
        const std::size_t len = std::strlen(n.name);
        if (l.size() < len) continue;
        bool same = true;
        for (std::size_t c = 0; c < len; ++c) same = same && std::toupper(static_cast<unsigned char>(l[c])) == n.name[c];
        if (!same) continue;
        if (n.id != who) break;
        std::string said = l.substr(comma + 1);
        while (!said.empty() && said[0] == ' ') said.erase(0, 1);
        while (!said.empty() && said.back() == ' ') said.pop_back();
        Object* self = object_find(speaker);
        if (!self) return false;
        if (!speak) return true;
        if (!said.empty() && said[0] == '@') talk(r32(world_, 0x24), *self, speaker, said.c_str(), -1, -1, -1);
        else {
          Speech sp;
          sp.speaker = speaker;
          sp.text = said;
          sp.voice_file = voice_file_name('h', speaker, r32(world_, 0x24), level, advice_);
          runner.say(std::move(sp));
        }
        return true;
      }
    }
    return false;
  }
  return false;
}

std::vector<std::string> ScriptHost::advice_lines() const {
  std::vector<std::string> lines;
  char name[32];
  std::snprintf(name, sizeof name, "w%03da000.dat", world_number_);
  auto f = find_game_file(r_.folders, name);
  if (!f) return lines;
  std::string text(f->begin(), f->end());
  for (std::size_t p = 0, q; p < text.size(); p = q + 1) {
    q = text.find('\n', p);
    if (q == std::string::npos) q = text.size();
    std::string l = text.substr(p, q - p);
    if (!l.empty() && l.back() == '\r') l.pop_back();
    lines.push_back(l);
  }
  return lines;
}

std::size_t ScriptHost::advice_block(const std::vector<std::string>& lines) const {
  // 0x3ce9a: a block is the advice number, its time, then lines up to one holding '#'; the next
  // block's number follows. The first block starts on the first line, with no '#' before it.
  // "EOF" ends the file. Returns the index of the time line, or npos.
  std::size_t k = 0;
  while (k < lines.size()) {
    if (std::atoi(lines[k].c_str()) == advice_) return k + 1 < lines.size() ? k + 1 : std::string::npos;
    ++k;
    while (k < lines.size() && lines[k].find('#') == std::string::npos) {
      if (lines[k].compare(0, 3, "EOF") == 0) return std::string::npos;
      ++k;
    }
    ++k;
    if (k < lines.size() && lines[k].compare(0, 3, "EOF") == 0) return std::string::npos;
  }
  return std::string::npos;
}

int ScriptHost::advice_time_from_file() {
  // the line after the advice number (0x3ce9a)
  if (advice_ == -1) return -1;
  const std::vector<std::string> lines = advice_lines();
  const std::size_t time = advice_block(lines);
  return time == std::string::npos ? -1 : std::atoi(lines[time].c_str());
}

void ScriptHost::advice_timer(std::int32_t advice, std::int32_t time) {
  // 0x3ccc4(advice, time): -1 leaves a value; advice -2: none; time -2: no timed advice, -1: the
  // time from the advice file; then the next advice in `time` seconds
  if (advice == -1 && time == -1) return;
  if (advice >= 0 || advice < -2) advice_ = advice;
  else if (advice == -2) advice_ = -1;
  if (std::uint32_t(time) > 0xfffffffdu) {
    if (time != -1) {
      advice_period_ = 0;
      return;
    }
    time = advice_time_from_file();
    if (time == -1) {  // "Bad timer val in advice timer" (the original only logs it; advice -2 / none ends here too)
      if (advice_ != -1) report("advice timer", "no time for advice " + std::to_string(advice_));
      return;
    }
  }
  // normal difficulty with the whole recommended crew (+0xe4 == 0): twice as long
  if (r32(world_, 0xe4) == 0 && difficulty && *difficulty == 1) time <<= 1;
  advice_due_ = r_.room.clock + time * 0x123;
  advice_period_ = time;
}

void ScriptHost::team_tick() {
  // 0x37263: the away team's states (object +8: 0 well, 1 hurt, 2 stunned, 3 dead) and stunned
  // people coming round (one point every 0x110d ticks); stunned room objects get up (0xa52f8)
  const std::int32_t clock = r_.room.clock, before = clock - 0x110d;
  auto ph32 = [](auto& p, std::size_t at) { std::int32_t v; std::memcpy(&v, &p[at], 4); return v; };
  auto set32 = [](auto& p, std::size_t at, std::int32_t v) { std::memcpy(&p[at], &v, 4); };
  for (Object* o : lists_[0x7c]) {
    if (!o->phaser || o->phaser->size() < 0x24) continue;
    auto& p = *o->phaser;
    const auto health = std::int8_t(p[7]), stun = std::int8_t(p[9]), full = std::int8_t(p[6]);
    if (stun < health) o->m[8] = health < full ? 1 : 0;
    else if (health < 0) o->m[8] = 3;
    else {
      o->m[8] = 2;
      if (ph32(p, 0x1c) < before) {
        p[7] = std::uint8_t(health + 1);
        set32(p, 0x1c, clock);
        set32(p, 0x20, clock);
        if (std::int8_t(p[9]) < std::int8_t(p[7])) p[10] = 0;
        faced6(*o);
      }
    }
  }
  const std::vector<Object*> room = lists_[0x78];
  for (Object* o : room) {
    if (!o->phaser || o->phaser->size() < 0x24) continue;
    auto& p = *o->phaser;
    if (!(std::int8_t(p[7]) <= std::int8_t(p[9]) && ph32(p, 0x1c) < before && std::int8_t(p[7]) > 0)) continue;
    p[7] = std::uint8_t(p[7] + 1);
    set32(p, 0x1c, clock);
    set32(p, 0x20, clock);
    if (std::int8_t(p[7]) <= std::int8_t(p[9]) || o->m[0x30] != std::uint8_t(r32(world_, 0x20))) {
      faced6(*o);
      continue;
    }
    fa52f8(*o, 1);
    o->m[8] = 1;
  }
  // 0x3d1f6: timed advice from a random member of a four-person team
  if (advice_period_ != 0 && advice_ != -1 && clock >= advice_due_ && world_[0] == 0 && r32(world_, 0xe4) == 0 && !runner.busy()) {
    std::vector<std::int32_t> ids;
    for (Object* o : lists_[0x7c]) ids.push_back(r32(o->m, script::obj::kId));
    int k = int(ids.size()) - 1, pick = -1;
    for (; k >= 0; --k) {
      pick = int(rand_b1b57() % std::uint32_t(k + 1));
      if (advise(ids[std::size_t(pick)], 1, false)) break;
      ids[std::size_t(pick)] = ids[std::size_t(k)];
    }
    if (k >= 0 && lists_[0x7c].size() == 4) {
      const std::int32_t who = ids[std::size_t(pick)];
      runner.post([this, who] {
        if (Object* self = object_find(who)) talk(r32(world_, 0x24), *self, who, "!", -1, -1, -1);
      });
    }
    advice_due_ = clock + advice_period_ * 0x123;
  }
}

std::string ScriptHost::replay_text(int index) {
  // 0x9d5f6 on the replay list (0x2114f0): after a 4-byte length, records of six bytes (world,
  // conversation, situation, response id, speaker, reply) or (byte, 0xff, text) until 0xff
  const auto& list = conversations_.replay_list();
  if (index < 0 || index >= int(list.size())) return {};
  const std::vector<std::uint8_t>& b = list[std::size_t(index)];
  std::string out;
  auto name_of = [&](int id) -> std::string {
    if (id >= 0x10) return language::pack.get("Chorus");
    Object* o = object_find(id);
    return o ? language::pack.get(reinterpret_cast<const char*>(&o->m[0x48]), "object") : std::string();
  };
  auto trim_voice = [](std::string t) {  // a trailing "@...@" (the voice) is cut, with the spaces before it
    if (!t.empty() && t.back() == '@') {
      const std::size_t at = t.find_last_of('@', t.size() - 2);
      if (at != std::string::npos) {
        t.erase(at);
        while (!t.empty() && t.back() == ' ') t.pop_back();
      }
    }
    return t;
  };
  int world = -1, number = -1;
  Conversation conv;
  for (std::size_t p = 4; p < b.size() && b[p] != 0xff;) {
    if (p + 1 < b.size() && b[p + 1] == 0xff) {
      std::string t;
      for (p += 2; p < b.size() && b[p]; ++p) t += char(b[p]);
      if (const auto colon = t.find(": "); colon != std::string::npos)  // "Name: text" (0x9cfb2)
        t = language::pack.get(t.substr(0, colon), "object") + ": " + language::pack.get(t.substr(colon + 2));
      out += t + "\n";
      ++p;
      continue;
    }
    if (p + 6 > b.size()) break;
    if (int(std::int8_t(b[p])) != world || int(std::int8_t(b[p + 1])) != number) {
      world = std::int8_t(b[p]);
      number = std::int8_t(b[p + 1]);
      conv = Conversation{};
      conv.world = std::int8_t(world);
      conv.number = std::int8_t(number);
      if (auto f = find_game_file(r_.folders, conversation_file_name(conv.world, conv.number))) load_conversation(conv, *f, true);
    }
    const int situation = b[p + 2], response = b[p + 3], speaker = b[p + 4], reply = b[p + 5];
    if (situation < int(conv.situations.size()))
      for (const ConvResponse& r : conv.situations[std::size_t(situation)].responses) {
        if (r.id != response) continue;
        const std::string said = trim_voice(r.text);
        if (!said.empty()) out += name_of(speaker) + ": " + language::pack.get(said) + "\n";
        if (reply < int(r.texts.size()) && !r.texts[std::size_t(reply)].text.empty()) {
          int who = r.f34;
          if (who >= 0x20 && who <= 0x30) who -= 0x20;
          else if (who >= 0x30 && who < 0x41) who -= 0x30;
          Object* responder = object_find(who);  // not found: no name, the line starts with a space
          const std::string n = responder ? language::pack.get(reinterpret_cast<const char*>(&responder->m[0x48]), "object") + ":" : std::string();
          std::string answer = trim_voice(r.texts[std::size_t(reply)].text);
          if (!language::pack.messages.empty()) {
            // a text ending in '>' goes on in the next one (step.cpp); packs translate them as one
            const std::string& first = r.texts[0].text;
            const std::string whole = reply == 0 && r.texts.size() > 1 && first.size() == 0xfe && first.back() == '>'
                                          ? first.substr(0, 0xfd) + r.texts[1].text : answer;
            const std::string voice = voice_file_name(0, who, r.texts[std::size_t(reply)].f08, r.texts[std::size_t(reply)].f0c, r.texts[std::size_t(reply)].f04);
            if (const std::string t = language::pack.get(whole, voice); t != whole) answer = t;
          }
          out += n + " " + answer + "\n";
        }
        break;
      }
    p += 6;
  }
  return out;
}

void ScriptHost::load_triggers() {
  // 0xa6972: TRIGGER.DAT records of 0x18 / 0x20 / 0x28 / 0x1c bytes by type (+8); +4 and +5 cleared
  triggers_loaded_ = true;
  triggers_.clear();
  auto f = find_game_file(r_.folders, "TRIGGER.DAT");
  if (!f) return;
  for (std::size_t p = 0; p + 0x18 <= f->size();) {
    std::int32_t type;
    std::memcpy(&type, &(*f)[p + 8], 4);
    const std::size_t n = type == 0 ? 0x18 : type == 1 ? 0x20 : type == 2 ? 0x28 : type == 3 ? 0x1c : 0;
    if (!n || p + n > f->size()) break;
    Trigger t;
    std::copy_n(f->begin() + std::ptrdiff_t(p), std::min<std::size_t>(n, 0x20), t.d.begin());
    if (n > 0x20) std::copy_n(f->begin() + std::ptrdiff_t(p + 0x20), n - 0x20, t.more.begin());
    t.d[4] = t.d[5] = 0;
    triggers_.push_back(t);
    p += n;
  }
  // 0xa6acf: the save's states, (id, enabled) pairs after 0x30303030 (the last one in the diff block)
  if (save_) {
    const auto& b = save_->blocks[6];
    for (std::size_t p = b.size() >= 8 ? b.size() - 8 : 0; p > 0; --p) {
      std::uint32_t m;
      std::memcpy(&m, &b[p], 4);
      if (m != 0x30303030) continue;
      std::uint32_t n;
      std::memcpy(&n, &b[p + 4], 4);
      if (p + 8 + 8 * std::size_t(n) > b.size()) continue;
      for (std::uint32_t k = 0; k < n; ++k) {
        std::int32_t id, v;
        std::memcpy(&id, &b[p + 8 + 8 * std::size_t(k)], 4);
        std::memcpy(&v, &b[p + 12 + 8 * std::size_t(k)], 4);
        if (auto* t = trigger_find(id)) {
          (*t)[0x10] = std::uint8_t(v);
          (*t)[5] = 1;
        }
      }
      break;
    }
  }
}

std::array<std::uint8_t, 0x20>* ScriptHost::trigger_find(std::int32_t id) {
  if (!triggers_loaded_) load_triggers();
  for (Trigger& t : triggers_) {
    std::int32_t v;
    std::memcpy(&v, t.d.data(), 4);
    if (v == id) return &t.d;
  }
  return nullptr;
}

bool ScriptHost::ship_travelling() const {
  return save_ && save_->blocks[1].size() > 0xc && save_->blocks[1][0xc] != 0;
}

bool ScriptHost::ship_at_planet(std::int32_t x, std::int32_t y, std::int32_t z) const {
  // 0x5060d with the planet table at 0x159f38 (23 x 0x10: x*1000000 + y*1000 + z, ..., +8 the planet's
  // number): a place with no planet passes; a planet passes when the ship orbits it (astro +0x60)
  struct P { std::int32_t at; std::int16_t planet; };
  static constexpr P kPlanets[] = {
      {92076056, 3},  {106084099, 2}, {55050101, 1},  {88045105, 5},  {31067130, 2},  {51069131, -1},
      {43128052, 2},  {69034076, -1}, {139074145, -1}, {153099136, -1}, {152098134, -1}, {100085061, 1},
      {111090065, -1}, {115083076, -1}, {70091075, -1}, {103098073, -1}, {97073051, -1}, {77094066, -1},
      {90090090, -1}, {131074086, 3}, {89090094, -1}, {0, 0},          {1, 0}};
  const std::int32_t at = x * 1000000 + y * 1000 + z;
  for (const P& p : kPlanets)
    if (p.at == at && p.planet != -1) {
      std::int16_t orbit = -2;
      if (save_ && save_->blocks[1].size() >= 0x62) std::memcpy(&orbit, &save_->blocks[1][0x60], 2);
      return orbit == p.planet;
    }
  return true;
}

bool ScriptHost::distance_test(const Trigger& t) {
  // 0xa663c: object +0x1c against object +0x20 (or the point +0x12/+0x14/+0x16), radius +0x18;
  // +0x24 set: fire inside the radius, clear: fire outside it. With an object to reach and radius 0
  // the ship must also be at its planet (0x5060d) and, firing inside, not travelling.
  auto rd = [&](std::size_t at) {
    std::int32_t v;
    if (at + 4 <= 0x20) std::memcpy(&v, &t.d[at], 4);
    else std::memcpy(&v, &t.more[at - 0x20], 4);
    return v;
  };
  auto rd16 = [&](std::size_t at) { std::int16_t v; std::memcpy(&v, &t.d[at], 2); return std::int32_t(v); };
  Object* a = object_find(rd(0x1c));
  if (!a) return false;
  Object* b = rd(0x20) != -1 ? object_find(rd(0x20)) : nullptr;
  const std::int32_t ax = r32(a->m, 0x1c), ay = r32(a->m, 0x20), az = r32(a->m, 0x24);
  // (the point and the radius are the high words of the dwords at +0x10, +0x12, +0x14, +0x16: the shorts
  // at +0x12, +0x14, +0x16, +0x18)
  const std::int32_t dx = ax - (b ? r32(b->m, 0x1c) : rd16(0x12)), dy = ay - (b ? r32(b->m, 0x20) : rd16(0x14)),
                     dz = az - (b ? r32(b->m, 0x24) : rd16(0x16));
  const std::int32_t d2 = dx * dx + dy * dy + dz * dz, r = rd16(0x18), r2 = r * r;
  const bool inside_wanted = t.more[4] != 0;
  if (tracing) {
    char line[200];
    std::snprintf(line, sizeof line, "distance %x at %d,%d,%d to %d,%d,%d radius %d %s", unsigned(rd(0x1c)), ax, ay, az, ax - dx, ay - dy, az - dz, int(r),
                  inside_wanted ? "inside" : "outside");
    dist_trace_ = line;
  }
  bool at_planet = true;
  if (b) at_planet = ship_at_planet(r32(b->m, 0x1c), r32(b->m, 0x20), r32(b->m, 0x24));
  if (r2 < d2 || !inside_wanted) {
    if ((r2 < d2 || (b && !at_planet && r2 == 0)) && !inside_wanted) return !b || !at_planet || r2 != 0;
    return false;
  }
  if (r2 == 0 && ship_travelling()) return false;
  if (!b || r2 != 0) return true;
  return at_planet;
}

void ScriptHost::trigger_tick(int mode) {
  // 0xa64e4(mode): the first enabled trigger of this side (1 away, 0 ship) whose test passes runs its
  // object's use list (type 0 always, 1 timer: every +0x14 seconds, 2 distance in space, 3 never)
  if (!triggers_loaded_) load_triggers();
  if (mode != trigger_mode_) {  // 0xa7611: the ship's timers stand still while the team is away
    if (mode == 0) {
      const std::int32_t gone = r_.room.clock - trigger_paused_;
      for (auto& t : triggers_) {
        std::int32_t type, due;
        std::memcpy(&type, &t.d[8], 4);
        std::memcpy(&due, &t.d[0x1c], 4);
        if (t.d[0x10] && t.d[6] == 0 && type == 1 && due != 0) {
          due += gone;
          std::memcpy(&t.d[0x1c], &due, 4);
        }
      }
    } else {
      trigger_paused_ = r_.room.clock;
    }
    trigger_mode_ = mode;
  }
  for (std::size_t k = 0; k < triggers_.size(); ++k) {
    auto& d = triggers_[k].d;
    if (!d[0x10] || d[6] != mode) continue;
    std::int32_t type;
    std::memcpy(&type, &d[8], 4);
    bool fire = false;
    if (type == 0) fire = true;
    else if (type == 2) {
      fire = distance_test(triggers_[k]);
      if (fire && tracing) trace.push_back(dist_trace_);
    }
    else if (type == 1) {  // 0xa68f1
      std::int32_t secs, start, due;
      std::memcpy(&secs, &d[0x14], 4);
      std::memcpy(&start, &d[0x18], 4);
      std::memcpy(&due, &d[0x1c], 4);
      const std::int32_t now = r_.room.clock;
      if (start == 0) {
        start = now;
        due = now + secs * 0x123;
      } else if (now >= due) {
        start = now;
        due = start + secs * 0x123;
        fire = true;
      }
      std::memcpy(&d[0x18], &start, 4);
      std::memcpy(&d[0x1c], &due, 4);
    }
    if (!fire) continue;
    if (d[4] == 0) {
      std::int32_t id;
      std::memcpy(&id, &d[0xc], 4);
      if (tracing) {
        std::int32_t tid;
        std::memcpy(&tid, &d[0], 4);
        trace.push_back(std::to_string(r_.room.clock) + " trigger " + std::to_string(tid) + " (type " + std::to_string(type) + ")");
      }
      runner.post([this, id] {
        if (Object* o = object_find(id)) {
          try {
            execute_event(o, script::kUse, 0, -1, -1, -1);
          } catch (const std::exception& e) {
            report("stopped", e.what());
          }
        }
      });
      return;
    }
    triggers_.erase(triggers_.begin() + std::ptrdiff_t(k));  // a one-off trigger goes
    --k;
  }
}

void ScriptHost::f659b0() {
  // 0x659b0 (bridge/speeches.cpp) with comm_globals (0x21157c object, 0x211580 conversation and
  // situation, 0x211584 kind): kinds 0..3 ask the captain (the box at 0x80,0x80 with icon 4) and log a
  // "Received Hail" sensor record; 6 runs the conversation now; the rest wait for the bridge (0x616d9)
  const int kind = comm_[8];
  if (kind < 4) {
    static const char* kAsk[4] = {"Captain, we are being hailed.",
                                  "Captain, we are picking up something on a subspace frequency.",
                                  "Captain, we are being hailed by the planet.",
                                  "Captain, we are picking up something from a beacon."};
    static const char* kYes[4] = {"On Screen", "Open Channels", "On Screen", "Open Channels"};
    static const char* kLog[4] = {"The Enterprise received a hail on stardate ",
                                  "The Enterprise picked up something on a subspace frequency on stardate ",
                                  "The Enterprise was hailed by a planet on stardate ",
                                  "The Enterprise detected a hail from a beacon on stardate "};
    if (tracing) trace.push_back(std::string("hail: ") + kAsk[kind]);
    ScriptRunner::Ask a;
    a.text = kAsk[kind];
    a.buttons = {kYes[kind], "Ignore That"};
    a.x = a.y = 0x80;
    a.icon = 4;
    runner.request(a);
    new_records.push_back({"Received Hail", std::string(kLog[kind]) + ".", 1});  // kind 1 adds the full stop
    return;
  }
  if (kind == 6) {
    std::int16_t conv, sit;
    std::memcpy(&conv, &comm_[4], 2);
    std::memcpy(&sit, &comm_[6], 2);
    const std::int16_t none = -1;
    std::memcpy(&comm_[4], &none, 2);
    run_conversation(0x5f, conv, sit, 0);  // 0x9d0fc(0x5f, conversation, situation, 0, 1)
  }
}

void ScriptHost::apply_screen_advice() {
  // the screen's record into the world (0xa139a) and its advice timer (0x3ccc4, when it names advice)
  const std::optional<ScreenEntry> e = screen_entry(r32(world_, 0x24), r32(world_, 0x20));
  if (!e) return;
  apply_screen_entry(*e);
  if (std::int16_t(e->f24) == -1) return;
  if (tracing) trace.push_back("screen advice " + std::to_string(std::int16_t(e->f24)));
  advice_timer(std::int16_t(e->f24), std::int16_t(e->f26));
}

void ScriptHost::start_mission() {
  // 0x1319a after the transporter (0x696db = 0xb): ScreenLoadWorld(world) (the front end built the room
  // for world +0x24 / +0x20), world +0x28 = +0x38, then 0xa139a(+0x30, 0) as for any screen change,
  // coming from no screen; its 0xa1c49 per member with the pad number then moves nobody (each already
  // has a picture on this screen, and only list 0x8c is placed again)
  const int sector = r32(world_, 0x24), screen = r32(world_, 0x20);
  if (tracing) trace.push_back("mission start: world " + std::to_string(sector) + " screen " + std::to_string(screen) + " entrance " + std::to_string(r32(world_, 0x38)));
  w32(world_, 0x28, r32(world_, 0x38));
  script::process_queue(*this, nullptr, 3);
  world_[0] = 0;
  stop_sound_bed = true;
  screen_ = screen;
  world_number_ = sector;
  arrive_on_screen(sector, screen, 0, std::nullopt);
}

void ScriptHost::enter_screen(bool from_save) {
  apply_region_states();  // 0x3fbb7
  load_screen_objects(!from_save);
  if (from_save) {
    const std::optional<ScreenEntry> e = screen_entry(r32(world_, 0x24), r32(world_, 0x20));
    const bool closeup = e && e->f28 != 0;
    place_downed_crew(true);  // (any who came round get up by themselves)
    place_list(0x8c, closeup, false, 0);
    place_list(0xa4, closeup, false, 0);
  }
  setup_screen();
  apply_screen_advice();
  if (from_save) {  // 0xae294: each line of world +0xe8's list said again (TalkSay) and kept
    // (the sprites were set up and drawn first: 0x2619f until stopped, then 0x2678a(.., 1))
    for (Actor& a : r_.room.actors) a.s[spr::kWinFlags] &= 0xc1;
    for (const std::string& line : screen_texts_) if (!line.empty() && line[0] == '^') show_screen_text(line);
  }
}

void ScriptHost::run_conversation(int world, int number, int situation, int who) {
  // 0x9d0fc(world, number, situation, who, run=1)
  Object* const saved = events_.current;
  if (tracing) trace.push_back("conversation " + std::to_string(world) + "," + std::to_string(number) + "," + std::to_string(situation) + " who " + std::to_string(who));
  try {
    bool flag = false;
    conversations_.open(*conv_host_, world == 0 ? 0x5f : world, number, situation, who, true, flag);
  } catch (const std::exception& e) {
    report("conversation stopped", e.what());
  }
  events_.current = saved;
}

void ScriptHost::start_conversation(std::int32_t world, std::int32_t number, std::int32_t situation, std::int32_t response, std::int8_t value) {
  conversations_.set_state(*conv_host_, world, number, situation, response, std::uint8_t(value));
}

void ScriptHost::faaf8e(std::int32_t who, Object& o) {
  // looking at something without a look list: its description for this character (0xaaf8e)
  const std::int32_t id = r32(o.m, script::obj::kId);
  for (const Description& d : descriptions_[id]) {
    const auto& m = d.image;
    bool match = false;
    for (int k = 0; k < 0xf; ++k) if (m[std::size_t(k)] == std::uint8_t(who)) match = true;
    if (!match || m[0xf] == 0) continue;
    const std::string text = std::string("|") + reinterpret_cast<const char*>(&m[0xf]);
    std::int16_t b16;
    std::memcpy(&b16, &m[0xb0], 2);
    talk(r32(world_, 0x24), o, who, text.c_str(), r32(m, 0xac), b16, r32(m, 0xa8));
    return;
  }
  // no description for this character: the default line for looking (0xb0874(2, who, 0))
  talk(r32(world_, 0x24), o, who, default_text(2, who, 0), -1, -1, -1);
}

const char* ScriptHost::default_text(int event, std::int32_t who, std::uint32_t status) {
  // 0xb0874: table 0x168484 {event, who, status, text}; best match wins (event must match)
  struct Entry { int event, who; std::int32_t status; const char* text; };
  static const Entry kTable[] = {
      {2, -2, -1, "@95,34,1"}, {5, -2, -1, "@95,34,2"}, {0, -2, -1, "@95,34,3"}, {0, -2, 2, "@95,34,4"},
      {0, -2, 0x80000, "@95,34,5"}, {0, -2, 0x100000, "@5,15,23"}};
  // the original lists these six for each character 0..8; any other character gets no +2
  if (status & 0x8000) return "";          // handled: nothing to add
  if (status & 0x80000) status = 0x80000;  // phaser unusable
  const char* best = nullptr;
  unsigned best_score = 0;
  for (const Entry& e : kTable) {
    unsigned score = 0;
    if (e.event == event) score += 0x200;
    if (std::uint32_t(e.status) == status) score += 0x20;
    if (e.status == -1) score += 0x10;
    if (who >= 0 && who <= 8) score += 2;
    if (score > best_score && score > 0x1ff) { best = e.text; best_score = score; }
  }
  return best ? best : "";
}

Object* ScriptHost::object_from_sprite(std::uint32_t sprite) {
  for (auto& [id, o] : objects_) if (std::uint32_t(r32(o->m, kSpriteField)) == sprite) return o.get();
  return nullptr;
}

void ScriptHost::fatal(const char* message) { throw std::runtime_error(message); }

std::vector<std::string> ScriptHost::self_check() {
  std::vector<std::string> out;
  auto id_of = [](const Object& o) { return r32(o.m, script::obj::kId); };
  auto ids = [&](const std::vector<std::int32_t>& v) {
    std::string t;
    for (std::int32_t i : v) t += (t.empty() ? "" : " ") + script::hex_id(i);
    return t;
  };
  auto fail = [&](const char* rule, const std::vector<std::int32_t>& v) {
    if (!v.empty()) out.push_back(std::string(rule) + ": " + ids(v));
  };
  const auto& team = lists_[0x7c];
  // a team member is not also lying on a screen (0x78)
  {
    std::vector<std::int32_t> bad;
    for (Object* o : team)
      if (list_contains(0x78, *o)) bad.push_back(id_of(*o));
    fail("team member also in 0x78", bad);
  }
  // the current person (world +8) is in the team, or the team is empty
  if (!team.empty()) {
    const std::int32_t cur = r32(world_, 8);
    bool in = false;
    for (Object* o : team) in = in || id_of(*o) == cur;
    if (!in) fail("current person not in the team", {cur});
  }
  // no list holds an object that is not loaded (or a stale copy of one)
  {
    std::vector<std::int32_t> bad;
    for (const auto& [list, v] : lists_)
      for (Object* o : v) {
        (void)list;
        auto it = objects_.find(id_of(*o));
        if (it == objects_.end() || it->second.get() != o) bad.push_back(id_of(*o));
      }
    std::sort(bad.begin(), bad.end());
    bad.erase(std::unique(bad.begin(), bad.end()), bad.end());
    fail("list holds an unloaded object", bad);
  }
  // every object's sprite belongs to it
  {
    std::vector<std::int32_t> bad;
    for (const auto& [id, o] : objects_) {
      const std::uint32_t h = std::uint32_t(r32(o->m, 0xe8));
      if (h == 0 || r32(o->m, 0xec) != 1) continue;
      Actor* a = actor(h);
      if (!a || a->object != id) bad.push_back(id);
    }
    fail("sprite handle not owned by its object", bad);
  }
  // every crew member on this screen (active team members, crew lying here) has exactly one picture
  {
    std::vector<std::int32_t> none, many;
    std::vector<Object*> here;
    if (!closeup())  // (0xa1c49 makes no pictures on a close-up, it only hides those there are)
      for (Object* o : team)
        if (o->m[script::obj::kFlags] & 0x20) here.push_back(o);
    for (Object* o : lists_[0x78])
      if (std::int8_t(o->m[script::obj::kScreen]) == screen_) here.push_back(o);
    for (Object* o : here) {
      const std::int32_t id = id_of(*o);
      if (id >= 0x10) continue;
      int n = 0;
      for (const Actor& a : r_.room.actors) n += a.object == id ? 1 : 0;
      if (n == 0) none.push_back(id);
      if (n > 1) many.push_back(id);
    }
    fail("crew member on this screen without a picture", none);
    fail("crew member with more than one picture", many);
  }
  // action squares (0x88) belong to this screen
  {
    std::vector<std::int32_t> bad;
    for (Object* o : lists_[0x88]) {
      if (std::int8_t(o->m[script::obj::kScreen]) != screen_) bad.push_back(id_of(*o));
    }
    fail("action square not of this screen", bad);
  }
  return out;
}

std::vector<std::string> ScriptHost::sweep_objects() {
  std::vector<std::string> out;
  for (const auto& [id, op] : objects_) {
    Object& o = *op;
    const char* where = list_contains(0x7c, o) ? "team"
                      : list_contains(0x78, o) ? "down"
                      : (o.m[script::obj::kFlags] & 0x40) ? "item"
                      : std::int8_t(o.m[script::obj::kScreen]) == screen_ ? "screen" : "off";
    char b[400];
    std::snprintf(b, sizeof b, "%s %s kind=%d flags=%02x x=%d y=%d lists=%zu/%zu/%zu/%zu trans=%s sprite=%d %s", script::hex_id(id).c_str(),
                  where, int(o.m[0xc9]), unsigned(o.m[script::obj::kFlags]), r32(o.m, script::obj::kWorldX), r32(o.m, script::obj::kWorldY),
                  o.lists[0].size(), o.lists[1].size(), o.lists[2].size(), o.lists[3].size(), script::hex_id(r32(o.m, 0xcc)).c_str(),
                  r32(o.m, 0xe8) != 0 ? 1 : 0, reinterpret_cast<const char*>(&o.m[0x48]));
    out.push_back(b);
  }
  return out;
}

std::string ScriptHost::state_dump(bool with_places) {
  std::string t;
  char b[300];
  std::snprintf(b, sizeof b, "world %d screen %d entrance %d person %d current %d phaser %d\n", r32(world_, 0x24), r32(world_, 0x20),
                r32(world_, 0x28), r32(world_, 8), current_person_, r32(world_, 0x18));
  t += b;
  std::snprintf(b, sizeof b, "advice %d period %d level %d\n", advice_, advice_period_, r32(world_, 0xe4));
  t += b;
  for (const auto& [list, v] : lists_) {
    if (v.empty() || list == kScreenObjects) continue;
    std::snprintf(b, sizeof b, "list %zx:", list);
    t += b;
    std::vector<std::int32_t> ids;
    for (Object* o : v) ids.push_back(r32(o->m, script::obj::kId));
    if (list != 0x7c && list != 0x78 && list != 0x8c && list != 0xa4) std::sort(ids.begin(), ids.end());  // (order kept where it matters)
    for (std::int32_t i : ids) t += " " + script::hex_id(i);
    t += "\n";
  }
  for (const RegionRecord& rec : region_records_) {
    std::snprintf(b, sizeof b, "regions %d/%d:", rec.sector, rec.screen);
    t += b;
    for (std::uint8_t s : rec.states) t += char('0' + s % 10);
    t += "\n";
  }
  for (const auto& [id, op] : objects_) {
    const Object& o = *op;
    std::snprintf(b, sizeof b, "obj %s flags=%02x screen=%d frame=%d", script::hex_id(id).c_str(), unsigned(o.m[script::obj::kFlags]),
                  int(std::int8_t(o.m[script::obj::kScreen])), int(std::int16_t(r16(o.m, 0x0c))));
    t += b;
    if (with_places) {
      std::snprintf(b, sizeof b, " at=%d,%d region=%d", r32(o.m, script::obj::kWorldX), r32(o.m, script::obj::kWorldY), r32(o.m, 0xc4));
      t += b;
    }
    if (o.phaser && o.phaser->size() >= 10) {
      std::snprintf(b, sizeof b, " phaser=%d/%d", int((*o.phaser)[7]), int((*o.phaser)[9]));
      t += b;
    }
    t += "\n";
  }
  return t;
}

void ScriptHost::report(const char* where, const std::string& details) {
  std::string key = std::string(where) + ": " + details;
  if (!unhandled.insert(key).second) return;  // once per distinct case
  if (on_report) on_report("UNHANDLED " + key);
  else if (tracing) trace.push_back("UNHANDLED " + key);
}

void ScriptHost::f3c405(Object& o, std::int16_t x, std::int16_t y) {
  // 0x3c405 with no callback (0xa40ec: the team gathers at the leader): no arrival when they get there
  const std::int32_t id = r32(o.m, script::obj::kId);
  for (Actor& a : r_.room.actors)
    if (a.crew && a.object == id) { away::walk_to(r_.room, *r_.bank, a, id, x, y, false); return; }
}

std::int32_t ScriptHost::global_i32(std::uint32_t address) {
  if (address == 0x105340) return 640;
  if (address == 0x105344) return 480;
  if (address == 0x18955b) return movies_on ? 1 : 0;  // movies on (execute_general films)
  if (address == 0x2107d8) return 0;  // the computer (its state is ScriptHost::computer)
  report("global_i32", "address " + script::hex_id(address) + " not connected (read as 0)");
  return 0;
}

bool ScriptHost::list_contains(std::size_t list, Object& o) {
  auto& l = lists_[list];
  return std::find(l.begin(), l.end(), &o) != l.end();
}
void ScriptHost::list_remove(std::size_t list, Object& o) { std::erase(lists_[list], &o); }
void ScriptHost::list_push_front(std::size_t list, Object& o) { lists_[list].insert(lists_[list].begin(), &o); }
void ScriptHost::list_append(std::size_t list, Object& o) { lists_[list].push_back(&o); }
std::vector<Object*> ScriptHost::list_objects(std::size_t list) { return lists_[list]; }

std::uint32_t ScriptHost::run_list(const script::ConditionContext& ctx, Object& owner, int list) {
  if (tracing && ctx.event == script::kUse && owner.m[0xc9] == 3) {
    trace.push_back("  action square " + object_name(r32(owner.m, 0)) + " region=" + std::to_string(r32(owner.m, 0xc4)) +
                    " triggered by " + object_name(ctx.who));
  }
  std::vector<script::Entry>& entries = list < 4 ? owner.lists[std::size_t(list)] : owner.phaser_lists[std::size_t(list - 4)];
  return script::run_entries(*this, ctx, entries, [&](const script::ConditionContext& c, Result& r) {
    if (tracing) {
      char t[96];
      std::snprintf(t, sizeof t, "  result %x of %s list %d (event %d)", r.type, object_name(r32(owner.m, 0)).c_str(), list, c.event);
      trace.push_back(t);
    }
    return script::execute_result(*this, c, r);
  });
}

bool ScriptHost::walk_start(Object& who, std::int16_t& x, std::int16_t& y) {
  const std::int32_t id = r32(who.m, script::obj::kId);
  // 0x3c405: any object with a sprite walks (the crew, and things like the biotope's field units); one
  // without a sprite counts as walking at once
  for (Actor& a : r_.room.actors)
    if (a.object == id) return away::walk_to(r_.room, *r_.bank, a, id, x, y);
  return r32(who.m, kSpriteField) == 0;
}

std::uint32_t ScriptHost::sprite_create(std::int16_t bitmap) {
  if (bitmap < 0 || bitmap >= std::int16_t(r_.sprite_names.size())) return 0;
  const int file = r_.bank->load(r_.sprite_names[std::size_t(bitmap)] + ".SPR");
  if (file < 0) return 0;
  r_.room.actors.push_back(make_actor(*r_.bank, file, r_.room.clock));
  log("create", kSpriteTag | std::uint32_t(r_.room.actors.size() - 1), bitmap);
  return kSpriteTag | std::uint32_t(r_.room.actors.size() - 1);
}

std::uint32_t ScriptHost::region_create(std::int16_t left, std::int16_t top, std::int16_t right, std::int16_t bottom) {
  // object setup stores the handle in the object being set up; the area's owner is filled in from there
  areas.push_back({left, top, right, bottom, 0, -1, true});
  return kAreaTag | std::uint32_t(areas.size() - 1);
}
void ScriptHost::region_disable(std::uint32_t region) { if (ClickArea* c = area(region)) c->enabled = false; }
void ScriptHost::dispose_region(std::uint32_t region) { if (ClickArea* c = area(region)) { c->enabled = false; c->object = -1; } }

void ScriptHost::sprite_set_owner(std::uint32_t sprite, Object& o) {
  const std::int32_t id = r32(o.m, script::obj::kId);
  if (Actor* a = actor(sprite)) {
    a->object = id;
    a->obj_x = r32(o.m, script::obj::kWorldX);
    a->obj_y = r32(o.m, script::obj::kWorldY);
  }
}

}  // namespace afu::away

// ---------------------------------------------------------------------------------------------
// Saving: the diff list (newobj/diff.cpp) and the save file (main/adminmnu.cpp 0x10265)

namespace afu::away {
namespace {
void put32(std::vector<std::uint8_t>& v, std::uint32_t x) { v.insert(v.end(), reinterpret_cast<std::uint8_t*>(&x), reinterpret_cast<std::uint8_t*>(&x) + 4); }
void put_bytes(std::vector<std::uint8_t>& v, const std::uint8_t* p, std::size_t n) { v.insert(v.end(), p, p + n); }
std::size_t diff_size(std::uint32_t type) {
  switch (type) {
    case 1: return 0x34;
    case 2: return 0xe4;
    case 4: return 0x24;
    case 8: return 0x1c;
    case 0x10: return 0x38;
    default: return 0;
  }
}
// the object fields of a type-2 record (0xac8ab / 0xaf2cd)
void object_record(const Object& o, std::vector<std::uint8_t>& rec, std::int32_t clock) {
  const auto& m = o.m;
  auto cp = [&](std::size_t to, std::size_t from, std::size_t n) { std::memcpy(&rec[to], &m[from], n); };
  cp(0x10, 0x04, 4); cp(0x14, 0x08, 1); cp(0x16, 0x0a, 2); cp(0x18, 0x0c, 2); cp(0x1a, 0x0e, 2);
  cp(0x1c, 0x10, 24);
  cp(0x34, 0x28, 4); cp(0x38, 0x2c, 4); cp(0x3c, 0x30, 3); cp(0x40, 0x34, 4); cp(0x44, 0x38, 4);
  cp(0x48, 0x3c, 2); cp(0x4a, 0x3e, 2); cp(0x4c, 0x40, 2);
  const std::size_t name = strnlen(reinterpret_cast<const char*>(&m[0x48]), 0x14);  // strcpy (with its zero)
  std::memcpy(&rec[0x4e], &m[0x48], std::min<std::size_t>(name + 1, 0x14));
  cp(0x62, 0x5c, 100);
  cp(0xc6, 0xc0, 2); cp(0xc8, 0xc4, 4); cp(0xcc, 0xc8, 2); cp(0xd0, 0xcc, 4); cp(0xd4, 0xd0, 2); cp(0xd6, 0xd2, 2);
  cp(0xdc, 0xf0, 2);
  w32(rec, 0xe0, std::int32_t(r16(m, 0xd2)) - clock);  // (the original takes +0xd2 here, not the timer at +0x100)
}
}  // namespace

SaveDiff* ScriptHost::diff_find(std::int32_t id, std::uint32_t type) {
  if (!save_) return nullptr;
  const std::int32_t sector = r32(world_, 0x24);
  for (SaveDiff& d : save_->diffs) {
    if (d.type != type || d.id != id || d.rec.empty()) continue;
    if ((type == 8 || type == 0x10) && r32(d.rec, 0x10) != sector) continue;
    return &d;
  }
  return nullptr;
}

void ScriptHost::diff_remove(SaveDiff* d) {
  if (!save_ || !d) return;
  for (auto it = save_->diffs.begin(); it != save_->diffs.end(); ++it)
    if (&*it == d) { save_->diffs.erase(it); return; }
}

SaveDiff& ScriptHost::diff_add(std::int32_t id, std::uint32_t type, std::size_t size) {
  if (!save_) save_.emplace();
  SaveDiff d;
  d.id = id;
  d.type = type;
  d.rec.assign(size, 0);
  w32(d.rec, 0, id);
  w32(d.rec, 4, std::int32_t(type));
  save_->diffs.push_back(std::move(d));
  return save_->diffs.back();
}

void ScriptHost::flush_object(Object& o) {
  // 0xabe6a: a changed object (+0x104) keeps its state in the diff list
  const std::int32_t id = r32(o.m, script::obj::kId);
  if (id <= 0xf) return;
  const std::int32_t clock = r_.room.clock;
  const std::uint8_t changed = o.m[0x104];
  if (!(changed & 2) && !diff_find(id, 2)) {  // 0xac773: the state fields only
    SaveDiff* d = diff_find(id, 1);
    if (!d) d = &diff_add(id, 1, 0x34);
    auto& rec = d->rec;
    std::memcpy(&rec[0x10], &o.m[0x04], 4);
    rec[0x14] = o.m[0x08];
    std::memcpy(&rec[0x16], &o.m[0x0a], 2);
    std::memcpy(&rec[0x18], &o.m[0x0c], 2);
    std::memcpy(&rec[0x1a], &o.m[0x0e], 2);
    std::memcpy(&rec[0x1c], &o.m[0x10], 24);
  } else {  // 0xac8ab: everything
    if (SaveDiff* d1 = diff_find(id, 1)) diff_remove(d1);
    SaveDiff* d = diff_find(id, 2);
    if (!d) d = &diff_add(id, 2, 0xe4);
    object_record(o, d->rec, clock);
  }
  // (changed & 0x20: the result counters, type 0x20, which saves leave out)
  if (o.phaser && o.phaser->size() >= 0x28 && r32(*o.phaser, 0x24) != 0) faced6(o);
  w32(o.m, 0x104, 0);
}

void ScriptHost::faced6(Object& o) {
  // 0xaced6: the phaser state (health +7, stun level +9, ...) kept in the diff list as type 4, for any
  // object with phaser data - the crew too (it is how a stunned crew member stays down in a savegame)
  if (!o.phaser || o.phaser->size() < 0x28) return;
  const std::int32_t id = r32(o.m, script::obj::kId), clock = r_.room.clock;
  auto& p = *o.phaser;
  SaveDiff* d = diff_find(id, 4);
  if (!d) d = &diff_add(id, 4, 0x24);
  auto& rec = d->rec;
  std::memcpy(&rec[0x10], &p[4], 2);
  std::memcpy(&rec[0x12], &p[6], 7);
  w32(rec, 0x1c, r32(p, 0x20) - clock);
  w32(rec, 0x20, r32(p, 0x1c) - clock);
  w32(p, 0x24, 0);
}

std::int32_t ScriptHost::fad7e4(std::int32_t id) {
  const SaveDiff* d = diff_find(id, 8);
  return d ? r32(d->rec, 0x14) : -1;
}

void ScriptHost::fad1a8(std::int32_t id) {
  if (SaveDiff* d = diff_find(id, 8)) diff_remove(d);
}

void ScriptHost::fad301(Object& o, std::int32_t screen) {
  // 0xad301: the object is kept as moved to `screen` of this world; moving it back home forgets it
  const std::int32_t id = r32(o.m, script::obj::kId), sector = r32(world_, 0x24);
  if (SaveDiff* d = diff_find(id, 8)) {
    if (r32(d->rec, 0x18) == screen && r32(d->rec, 0x10) == sector && id > 0xf) {
      diff_remove(d);
      return;
    }
    w32(d->rec, 0x14, screen);
    w32(d->rec, 0x10, sector);
    return;
  }
  SaveDiff& d = diff_add(id, 8, 0x1c);
  w32(d.rec, 0x18, std::int8_t(o.m[0x30]) == -1 ? -1 : std::int32_t(std::int8_t(o.m[0x30])));
  w32(d.rec, 0x14, screen);
  w32(d.rec, 0x10, sector);
}

void ScriptHost::fad435(std::span<std::uint8_t> info) {
  // 0xad435: a screen's info (id short +0, +4, byte +8, +0xc..+0x18, shorts +0x1c +0x1e, bytes +0x20..+0x22;
  // -1 parts leave the kept value) kept as a type-0x10 diff
  const std::int32_t id = std::int16_t(info[0] | info[1] << 8), sector = r32(world_, 0x24);
  SaveDiff* d = diff_find(id, 0x10);
  if (!d) {
    d = &diff_add(id, 0x10, 0x38);
    auto& rec = d->rec;
    bool found = false;
    if (auto list = load_screen_list(sector, [&](const std::string& n) { return find_game_file(r_.folders, n); }))
      for (const ScreenEntry& e : list->screens)
        if (std::int16_t(e.f08) == id) {
          found = true;
          w32(rec, 0x14, std::int16_t(e.f08));
          w32(rec, 0x18, e.f0c);
          rec[0x1c] = e.f10;
          w32(rec, 0x20, e.f14);
          w32(rec, 0x24, e.f18);
          w32(rec, 0x28, e.f1c);
          w32(rec, 0x2c, e.f20);
          std::memcpy(&rec[0x30], &e.f24, 2);
          std::memcpy(&rec[0x32], &e.f26, 2);
          rec[0x34] = e.f28;
          rec[0x35] = e.f29;
          rec[0x36] = e.f2a;
          break;
        }
    if (!found) {
      rec[0x30] = rec[0x31] = rec[0x32] = rec[0x33] = 0xff;
    }
  }
  auto& rec = d->rec;
  w32(rec, 0x10, sector);
  w32(rec, 0x14, id);
  std::memcpy(&rec[0x18], &info[4], 4);
  rec[0x1c] = info[8];
  std::memcpy(&rec[0x20], &info[0xc], 16);
  if (std::int16_t(info[0x1c] | info[0x1d] << 8) != -1) std::memcpy(&rec[0x30], &info[0x1c], 2);
  if (std::int16_t(info[0x1e] | info[0x1f] << 8) != -1) std::memcpy(&rec[0x32], &info[0x1e], 2);
  if (std::int8_t(info[0x20]) != -1) rec[0x34] = info[0x20];
  if (std::int8_t(info[0x21]) != -1) rec[0x35] = info[0x21];
  if (std::int8_t(info[0x22]) != -1) rec[0x36] = info[0x22];
}

std::array<std::uint8_t, 36>* ScriptHost::screen_info(std::int32_t id) {
  const std::int32_t sector = r32(world_, 0x24);
  if (sector != screen_infos_sector_) {
    screen_infos_.clear();
    screen_infos_sector_ = sector;
    if (auto list = load_screen_list(sector, [&](const std::string& n) { return find_game_file(r_.folders, n); }))
      for (const ScreenEntry& e : list->screens) {
        std::array<std::uint8_t, 36> m{};
        const std::int16_t sid = std::int16_t(e.f08);
        std::memcpy(&m[0], &sid, 2);
        std::memcpy(&m[4], &e.f0c, 4);
        m[8] = std::uint8_t(e.f10);
        std::memcpy(&m[0xc], &e.f14, 4);
        std::memcpy(&m[0x10], &e.f18, 4);
        std::memcpy(&m[0x14], &e.f1c, 4);
        std::memcpy(&m[0x18], &e.f20, 4);
        std::memcpy(&m[0x1c], &e.f24, 2);
        std::memcpy(&m[0x1e], &e.f26, 2);
        m[0x20] = std::uint8_t(e.f28);
        m[0x21] = std::uint8_t(e.f29);
        m[0x22] = std::uint8_t(e.f2a);
        fad6d4(m);  // the kept changes
        screen_infos_[sid] = m;
      }
  }
  auto it = screen_infos_.find(id);
  return it == screen_infos_.end() ? nullptr : &it->second;
}

void ScriptHost::fad6d4(std::span<std::uint8_t> info) {
  const SaveDiff* d = diff_find(std::int16_t(info[0] | info[1] << 8), 0x10);
  if (!d) return;
  const auto& rec = d->rec;
  std::memcpy(&info[0], &rec[0x14], 2);
  std::memcpy(&info[4], &rec[0x18], 4);
  info[8] = rec[0x1c];
  std::memcpy(&info[0xc], &rec[0x20], 16);
  std::memcpy(&info[0x1c], &rec[0x30], 4);
  info[0x20] = rec[0x34];
  info[0x21] = rec[0x35];
  info[0x22] = rec[0x36];
}

void ScriptHost::restore_warp_film(std::span<const MovieEntry> movies) {
  if (warp_film_new || warp_films < 2) return;  // (one film and none seen: a new game)
  const std::string last = "warpout" + std::to_string(warp_films) + ".fvf";
  for (std::size_t k = 0; k < movies.size() && k < movie_seen.size(); ++k) {
    std::string file = movies[k].file;
    for (char& c : file) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (file != last || movie_seen[k]) continue;
    --warp_films;
    warp_film_new = true;
    return;
  }
}

std::vector<std::uint8_t> ScriptHost::save_file() {
  if (!save_) return {};
  const std::int32_t clock = r_.room.clock;
  // 0xa8a7a: the changed objects into the diff list
  for (auto& [id, o] : objects_)
    if (o && r32(o->m, 0x104) != 0) flush_object(*o);
  std::array<std::vector<std::uint8_t>, 9> blocks = save_->blocks;
  if (sensor_block) blocks[5] = *sensor_block;
  if (!computer.raw.empty()) blocks[0] = computer_block(computer);  // 0x574ee
  if (ship) blocks[7] = engineering::space_block(*ship);              // 0x8275a
  {  // the loader block (0x9e025): id 3 is the autowarp asked for (0x210350)
    std::vector<std::uint8_t>& l = blocks[8];
    for (std::size_t at = 0; at + 4 <= l.size();) {
      std::int32_t id;
      std::memcpy(&id, &l[at], 4);
      if (id == -1) break;
      const std::size_t n = id == 2 ? 0x20 : id == 4 ? 1 : 4;
      if (id == 3 && at + 8 <= l.size()) std::memcpy(&l[at + 4], &autowarp_pending, 4);
      if (id == 4 && at + 5 <= l.size()) l[at + 4] = std::uint8_t(warp_films + (warp_film_new && warp_films < 5 ? 1 : 0));
      at += 4 + n;
    }
  }
  if (!movie_seen.empty() && movie_seen.size() == blocks[2].size()) blocks[2] = movie_seen;
  // block 6 (0xad94e)
  std::vector<std::uint8_t> b;
  put32(b, 0x01010101);  // 0xabf14: the diff list
  put32(b, std::uint32_t(clock));
  for (const SaveDiff& d : save_->diffs) {
    const std::size_t n = diff_size(d.type);
    if (!n || d.rec.size() < n) continue;
    put32(b, d.type);
    put_bytes(b, d.rec.data(), n);
  }
  put32(b, 0xffffffff);
  put32(b, 0x10101010);
  b.push_back(world_[0]);
  for (std::size_t at : {0x18, 0x08, 0x04, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x34, 0x38}) put32(b, std::uint32_t(r32(world_, at)));
  // 0xaf75b: the waiting events (0x18 bytes: event, object id, other, who, x, y)
  for (auto [magic, queue] : {std::pair{0x40404040u, &events_.queue0}, std::pair{0x04040404u, &events_.queue1}}) {
    put32(b, magic);
    put32(b, std::uint32_t(queue->size()));
    for (const auto& q : *queue) {
      std::uint8_t e[0x18] = {};
      e[0] = q.ctx.event;
      const std::int32_t self = q.ctx.self ? r32(q.ctx.self->m, script::obj::kId) : -1;
      std::memcpy(&e[4], &self, 4);
      std::memcpy(&e[8], &q.ctx.other, 4);
      std::memcpy(&e[0xc], &q.ctx.who, 4);
      std::memcpy(&e[0x10], &q.ctx.x, 4);
      std::memcpy(&e[0x14], &q.ctx.y, 4);
      put_bytes(b, e, 0x18);
    }
  }
  put32(b, 0x02020202);
  std::vector<std::uint8_t> rec(0xe4, 0);
  for (std::size_t list : {std::size_t{0x7c}, std::size_t{0x78}, std::size_t{0xa4}}) {
    for (Object* o : lists_[list]) {  // 0xaf2cd: written whole; its type 1/2 diff leaves the list
      const std::int32_t id = r32(o->m, script::obj::kId);
      if (SaveDiff* d = diff_find(id, 2)) diff_remove(d);
      else if (SaveDiff* d1 = diff_find(id, 1)) diff_remove(d1);
      w32(rec, 0, id);
      w32(rec, 4, 2);
      object_record(*o, rec, clock);
      put_bytes(b, rec.data(), 0xe4);
    }
    w32(rec, 0, -1);  // the end: the last record with id -1
    put_bytes(b, rec.data(), 0xe4);
  }
  put32(b, 0x20202020);  // 0xadf3d: list members (kind, id)
  static const std::pair<int, std::size_t> kLists[] = {{0, 0x74}, {3, 0x80}, {4, 0x84}, {5, 0x88}, {6, 0x8c}, {7, 0x90}, {8, 0x94}, {9, 0x98},
                                                       {10, 0x9c}, {11, 0xa0}, {0xd, 0xa8}, {0xe, 0xac}, {0xf, 0xb0}, {0x10, 0xb4}};
  for (auto [kind, list] : kLists)
    for (Object* o : lists_[list]) {
      put32(b, std::uint32_t(kind));
      put32(b, std::uint32_t(r32(o->m, script::obj::kId)));
    }
  put32(b, 0x11);
  put32(b, 0xffffffff);
  // world +0x60.. as loaded, the triggers (0xa6a29), the strings as loaded
  const auto& tail = save_->tail;
  const std::size_t fields = 1 + 4 + 12 + 1 + 4 + 4 + 4 + 8 + 4;
  std::size_t strings_at = tail.size();
  {  // skip the loaded trigger part to find the strings
    std::size_t at = fields;
    auto u32 = [&](std::size_t p) { std::uint32_t v = 0; if (p + 4 <= tail.size()) std::memcpy(&v, &tail[p], 4); return v; };
    if (u32(at) == 0x30303030) {
      at += 8 + 8 * std::size_t(u32(at + 4)) + 4;  // states, 0x06060606
      if (u32(at) == 0x03030303) at += 8 + std::size_t(u32(at + 4)) + 4;  // dynamic data, 0x06060606
      strings_at = std::min(at, tail.size());
    }
  }
  put_bytes(b, tail.data(), std::min(fields, tail.size()));
  if (!triggers_loaded_) load_triggers();
  std::vector<std::uint8_t> states;
  std::uint32_t count = 0;
  for (const Trigger& t : triggers_)
    if (t.d[4] == 0 && t.d[5] != 0) {
      put_bytes(states, t.d.data(), 4);
      put32(states, t.d[0x10]);
      ++count;
    }
  put32(b, 0x30303030);
  put32(b, count);
  put_bytes(b, states.data(), states.size());
  put32(b, 0x06060606);
  put32(b, 0x03030303);
  put32(b, 0);  // dynamic triggers (+4 != 0): none here
  put32(b, 0x06060606);
  (void)strings_at;
  for (const std::string& line : screen_texts_) {  // 0xad94e: world +0xe8's list, each with its 0
    put32(b, std::uint32_t(line.size() + 1));
    put_bytes(b, reinterpret_cast<const std::uint8_t*>(line.c_str()), line.size() + 1);
  }
  put32(b, 0xffffffff);
  blocks[6] = std::move(b);
  // block 3: the walk regions (0x3ff9c): length, sector, screen, count, states, 3 more bytes; -1
  {
    std::vector<std::uint8_t> r;
    for (const RegionRecord& rr : region_records_) {
      std::vector<std::uint8_t> one;
      put32(one, std::uint32_t(rr.sector));
      put32(one, std::uint32_t(rr.screen));
      put32(one, std::uint32_t(rr.states.size()));
      put_bytes(one, rr.states.data(), rr.states.size());
      std::vector<std::uint8_t> extra = rr.extra;
      extra.resize(3, 0);
      put_bytes(one, extra.data(), 3);
      put32(r, std::uint32_t(one.size()));
      put_bytes(r, one.data(), one.size());
    }
    put32(r, 0xffffffff);
    blocks[3] = std::move(r);
  }
  // block 4: the conversations (0x9d98f), with the last three voices
  for (std::size_t k = 0; k < 3; ++k) {
    auto& buf = conversations_.buffers14[k];
    buf.fill(0);
    std::memcpy(buf.data(), last_voices[k].data(), std::min(last_voices[k].size(), buf.size() - 1));
  }
  blocks[4] = conversations_.save();
  // block 8 (0x9e025): as loaded, with the phaser bar's slot (id 5)
  {
    auto& l = blocks[8];
    for (std::size_t at = 0; at + 4 <= l.size();) {
      std::int32_t id;
      std::memcpy(&id, &l[at], 4);
      if (id == -1) break;
      const std::size_t n = id == 2 ? 0x20 : id == 4 ? 1 : 4;
      if (id == 5 && at + 8 <= l.size()) std::memcpy(&l[at + 4], &phaser_bar_slot, 4);
      if (id == 0 && at + 8 <= l.size()) {  // where the player left the choice list (0x102f14)
        std::memcpy(&l[at + 4], &choice_pos[0], 2);
        std::memcpy(&l[at + 6], &choice_pos[1], 2);
      }
      if (id == 1 && at + 8 <= l.size()) {  // and the speech box (0x102f18)
        std::memcpy(&l[at + 4], &speech_pos[0], 2);
        std::memcpy(&l[at + 6], &speech_pos[1], 2);
      }
      at += 4 + n;
    }
  }
  save_->blocks = blocks;
  return build_savegame(blocks);
}

}  // namespace afu::away

namespace afu::away {

void ScriptHost::travel_tick(std::int32_t clock) {
  for (std::size_t k = 0; k < travels.size(); ++k) {
    const Travel& t = travels[k];
    script::Object* o = object_find(t.id);
    if (!o) continue;  // (the original stops with "Internal Error")
    auto put = [&](std::size_t at, std::int32_t v) { std::memcpy(&o->m[at], &v, 4); };
    if (t.duration <= clock - t.start) {
      put(script::obj::kUnivX, t.to[0]);
      put(script::obj::kUnivY, t.to[1]);
      put(script::obj::kUnivZ, t.to[2]);
      travels.erase(travels.begin() + std::ptrdiff_t(k));
      return;
    }
    const double f = double(clock - t.start) / double(t.duration);
    put(script::obj::kUnivX, std::int32_t(double(t.to[0] - t.from[0]) * f) + t.from[0]);  // chopped (0xb6dca)
    put(script::obj::kUnivY, std::int32_t(double(t.to[1] - t.from[1]) * f) + t.from[1]);
    put(script::obj::kUnivZ, std::int32_t(double(t.to[2] - t.from[2]) * f) + t.from[2]);
  }
}

}  // namespace afu::away
