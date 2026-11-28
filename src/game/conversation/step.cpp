// SPDX-License-Identifier: GPL-3.0-or-later
// One step of a conversation: port of 0x9ac1c (newobj/converse.cpp). See docs/engine/conversations.md.
#include <algorithm>
#include <cstring>

#include "afu/conversation/store.h"

namespace afu {
namespace {

// The text of a response is a raw C buffer in the original: the "@...@" cut writes a NUL and 0x7f into it, and later
// code looks at offsets past that NUL. std::string keeps the bytes; at() reads zero past the end.
char at(const std::string& s, std::size_t i) { return i < s.size() ? s[i] : '\0'; }
std::string cstr(const std::string& s) { return s.substr(0, std::min(s.find('\0'), s.size())); }

bool is_hex_digit(unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int hex_value(unsigned char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; }

// sscanf(p, "%1x%02x", &a, &b): the number of conversions made; targets stay untouched when one fails.
int scan_voice(const std::string& s, std::size_t pos, int& a, int& b) {
  auto skip_space = [&] { while (pos < s.size() && (at(s, pos) == ' ' || (at(s, pos) >= '\t' && at(s, pos) <= '\r'))) ++pos; };
  skip_space();
  if (!is_hex_digit(static_cast<unsigned char>(at(s, pos)))) return 0;
  a = hex_value(static_cast<unsigned char>(at(s, pos++)));
  skip_space();
  if (!is_hex_digit(static_cast<unsigned char>(at(s, pos)))) return 1;
  int v = hex_value(static_cast<unsigned char>(at(s, pos++)));
  if (is_hex_digit(static_cast<unsigned char>(at(s, pos)))) v = v * 16 + hex_value(static_cast<unsigned char>(at(s, pos++)));
  b = v;
  return 2;
}

struct Candidate {
  std::size_t index;   // into the situation's response list
  std::string text;    // as shown: up to the first NUL
};

}  // namespace

int conversation_step(ConversationStore& store, ConversationHost& host, ConvEntry& entry, int situation, int who, bool& flag) {
  const ConvWorld world = host.world();
  if (world.flag) return -1;
  if (entry.situation_count() <= situation || situation < 0) {
    host.log("Situation not found");
    return -1;
  }
  const std::int32_t entry_world = entry.conv.world;
  const std::int32_t entry_number = entry.conv.number;
  auto& sit = entry.conv.situations[static_cast<std::size_t>(situation)];
  auto& responses = sit.responses;
  const std::uint32_t who_mask = (who < 0x10 && who != -1) ? (1u << (static_cast<unsigned>(who) & 0x1f)) : 0x10000u;

  ConvObject* who_obj = nullptr;
  bool can_say = true;
  if (who >= 0) {
    who_obj = host.find_object(who);
    can_say = host.in_away_team(who_obj);
  }
  const bool in_world_range = entry_world > 0 && entry_world < 0x10;

  ConvObject* responder = nullptr;   // the original's variable keeps the value of the last response looked at
  std::vector<Candidate> cands;
  for (std::size_t r = 0; r < responses.size(); ++r) {
    ConvResponse& resp = responses[r];
    bool candidate = false;
    if (resp.who_can_say == 0xffffffffu && (at(resp.text, 0) == ' ' || at(resp.text, 0) == '\0')) {
      candidate = true;
    } else if ((who_mask & resp.who_can_say) != 0) {
      candidate = true;
      if (world.sector != 0 && world.sector != 0x5f) {
        const bool ok = who < 0x11 ? can_say : true;
        if (!ok) candidate = false;
      }
    }
    if (!candidate) continue;

    if (store.state(entry, situation, resp.id) == 1 && flag) store.put_state(entry, situation, resp.id, 2);

    const std::int32_t rf = resp.f34;
    if (rf == -1) {
      responder = nullptr;
    } else {
      const std::int32_t speaker = rf == 0x10 ? world.default_speaker : rf;
      std::int32_t id = speaker;
      if (speaker < 0x30 || speaker > 0x40) {
        if (speaker > 0x1f && speaker < 0x31) id = speaker - 0x20;
        responder = host.find_object(id);
        if (id < 0x10 && rf < 0x10 && !host.in_away_team(responder) && in_world_range) continue;
      } else {
        id = speaker - 0x30;
        responder = host.find_object(id);
        if (!host.in_away_team(responder) && in_world_range) responder = nullptr;
      }
    }
    if (store.state(entry, situation, resp.id) == 2 && (responder == nullptr || (responder->flags & 0x20) != 0)) {
      // a line that ends in an "@...@" tail is cut in front of it (the tail carries voice codes)
      if (at(resp.text, 0xfd) == '@' && cstr(resp.text).size() == 0xfe) {
        std::size_t p = 0xfd;
        do { --p; } while (at(resp.text, p) != '@' && p > 0);   // bounded: the original runs off the buffer without an opening '@'
        std::size_t q = p >= 1 ? p - 1 : 0;
        while (q > 0 && at(resp.text, q) == ' ') --q;
        if (q + 2 < resp.text.size()) { resp.text[q + 1] = '\0'; resp.text[q + 2] = '\x7f'; }
      }
      cands.push_back({r, cstr(resp.text)});
    }
  }
  if (cands.empty()) return -1;

  ConvSpeaker& sp = store.speaker;
  // Speaker animation: the speaker turns towards the responder when the responder stands on the same screen.
  if (who_obj != nullptr && sp.sprite == 0) {
    if (cands.size() < 2 && cands[0].text.empty()) {
      // nothing to do (the original's inner test can never be true here)
    } else if (entry_world < 1 || entry_world > 0x0f) {
      sp.anim = 0; sp.anim_a = 2; sp.anim_b = 1;
    } else if (responder != nullptr && responder->screen == world.screen &&
               (sp.sprite = who_obj->sprite) != 0 && (host.sprite_flags(sp.sprite) & 1) != 0) {
      if (host.sprite_info(sp.sprite).y < responder->y - 3) {
        sp.anim = 0x4d; sp.anim_a = 0x1e; sp.anim_b = 0x20;
      } else {
        int turn;
        if (host.sprite_info(sp.sprite).x < responder->x) { turn = 0x29; sp.anim = 0x21; sp.anim_a = 0x25; sp.anim_b = 0x24; }
        else { turn = 0x2a; sp.anim = 0x1b; sp.anim_a = 0x2f; sp.anim_b = 0x2e; }
        host.sprite_play(sp.sprite, turn);
        while (host.sprite_animation(sp.sprite) == turn) { host.run_dialog(sp.sprite, 8); host.pump(); }
      }
    }
  }

  std::size_t chosen = 0;
  if (cands.size() >= 2) {
    std::vector<std::string> texts;
    for (const auto& c : cands) texts.push_back(c.text);
    const int menu = host.menu_create(texts);
    const int pick = static_cast<std::int16_t>(host.run_dialog(menu, 6));
    host.menu_destroy(menu);
    chosen = static_cast<std::size_t>(std::clamp(pick, 0, static_cast<int>(cands.size()) - 1));
  }
  const std::size_t chosen_index = cands[chosen].index;
  const std::string chosen_text = cands[chosen].text;

  // Copy what the rest of the step needs: the lists in the original live in memory that a nested run may free.
  const ConvResponse resp = responses[chosen_index];
  const std::string& raw_text = responses[chosen_index].text;

  // Voice arguments (a, b, c); "defined" is false where the original passes uninitialised stack values.
  int va = 0, vb = 0, vc = 0;
  bool defined = true;
  const std::uint32_t f0c = static_cast<std::uint32_t>(resp.f0c);
  auto turn = [&](int anim_id, int a, int b, int play_id, bool guarded) {
    sp.anim = anim_id; sp.anim_a = a; sp.anim_b = b;
    if (sp.sprite == 0) sp.sprite = who_obj ? who_obj->sprite : 0;
    host.sprite_play(sp.sprite, play_id);
    if (!guarded || (sp.sprite != 0 && (host.sprite_flags(sp.sprite) & 1) != 0))
      while (host.sprite_animation(sp.sprite) == play_id) { host.run_dialog(sp.sprite, 8); host.pump(); }
    defined = false;
  };
  if (f0c == 0xfb) turn(0x21, 0x25, 0x24, 0x29, true);
  else if (f0c == 0xfc) turn(0x1b, 0x2f, 0x2e, 0x2a, false);
  else if (f0c == 0xfd) {
    va = vb = vc = -1;
    if (at(raw_text, 0xfd) == '@' && at(raw_text, 0xfe) == '\0') {
      if (is_hex_digit(static_cast<unsigned char>(at(raw_text, 0xf9)))) {
        std::size_t cur = 0xfd;
        bool found = true;
        for (;;) {
          if (static_cast<signed char>(at(raw_text, cur - 4)) == who + 0x30) break;
          cur -= 4;
          if (at(raw_text, cur - 1) == '@') break;
          if (cur < 5) { found = false; break; }   // the original runs off the front of the buffer here
        }
        if (found && at(raw_text, cur - 1) != '@') {
          va = 0xfe;
          scan_voice(raw_text, cur - 3, vb, vc);
        }
      }
    } else {
      host.log("Invalid escape code for converse string\n");
    }
  } else {
    va = resp.f0c;
    vb = static_cast<std::int16_t>(resp.f10);
    vc = resp.f08;
  }

  auto speak = [&](const std::string& text, int speaker_id, int a, int b, int c, bool defined_args, int anim_a, int anim_b, const ConvObject* at_obj) {
    if (at_obj != nullptr) host.scroll_to((at_obj->x - 0x140) * 0x4c + 0x8000);
    host.run_dialog(0x18aa44, 8);
    const int v = host.voice(speaker_id, a, b, c, defined_args);
    const int dlg = host.dialog_create(text, speaker_id, v, anim_a, anim_b);
    host.run_dialog(dlg, 6);
    host.dialog_destroy(dlg);
  };
  if (!chosen_text.empty()) speak(chosen_text, who, va, vb, vc, defined, sp.anim_a, sp.anim_b, who_obj);

  // Replay entry.
  std::vector<std::uint8_t>* replay = store.replay();
  std::size_t entry_at = 0;
  bool made_entry = false;
  const bool reply_nonempty = !resp.texts.empty() && !cstr(resp.texts.front().text).empty();
  if (replay && ((store.replay_enabled && !chosen_text.empty()) || reply_nonempty)) {
    entry_at = replay->size();
    replay->push_back(static_cast<std::uint8_t>(entry_world));
    replay->push_back(static_cast<std::uint8_t>(entry_number));
    replay->push_back(static_cast<std::uint8_t>(situation));
    replay->push_back(static_cast<std::uint8_t>(resp.id));
    replay->push_back(who < 0x10 ? static_cast<std::uint8_t>(who) : 0xff);
    replay->push_back(0);
    made_entry = true;
  }

  // The reply of the other side.
  if (!resp.texts.empty()) {
    const int count = static_cast<int>(resp.texts.size());
    std::size_t node = 0;
    std::string buf = cstr(resp.texts.front().text);
    const int last = count - 1;
    if (buf.size() < 0xfd || at(resp.texts.front().text, 0xfd) != '>') {
      if (last != 0) {
        const int r = host.random();
        int k = (r >> 3) % count;
        node = static_cast<std::size_t>(k < 0 ? 0 : k);
        buf = cstr(resp.texts.front().text);   // the original copies the first text again, not the picked one
      }
      if (store.replay_enabled && !buf.empty() && made_entry) (*replay)[entry_at + 5] = static_cast<std::uint8_t>(last);
    } else {
      if (resp.texts.size() > 1) {   // the original reads through a null pointer when there is no second text
        buf.resize(buf.size() - 1);
        buf += cstr(resp.texts[1].text);
      }
    }
    if (!buf.empty()) {
      std::int32_t id = resp.f34;
      if (id > 0x1f && id < 0x31) id -= 0x20;
      ConvObject* robj;
      if (id < 0x30 || id > 0x40) {
        robj = host.find_object(id);
      } else {
        id -= 0x30;
        robj = host.find_object(id);
        if (!host.in_away_team(robj) && in_world_range) robj = nullptr;
      }
      if (id == -1) {
        host.log("Responder for ACTIONID %x is EMPTY!!!!!\n");
      } else if (robj != nullptr) {
        int a = -1, b = -1;
        if (robj->sprite != 0 && robj->sprite_kind == 1) {
          a = 2; b = 0;
          const std::uint32_t fl = host.sprite_state_flags(robj->sprite);
          if ((fl & 2) == 0) {
            if ((fl & 4) == 0) {
              if ((fl & 0x10) != 0) {
                const int cur = host.sprite_animation(robj->sprite);
                a = -1; b = -1;
                if ((cur > 0xc || (cur > 3 && cur < 9)) && (sp.sprite == 0 || robj->id != host.sprite_info(sp.sprite).id)) { a = 0x1e; b = 0x20; }
              }
            } else b = 1;
          } else b = 3;
        }
        const auto& t = resp.texts[node];
        speak(buf, id, t.f08, static_cast<std::int16_t>(t.f0c), t.f04, true, a, b, robj);
      }
    }
  }

  // State changes (values 3, 1, 2, 4), then the results.
  static const int values[4] = {3, 1, 2, 4};
  for (int k = 0; k < 4; ++k)
    for (const auto& c : resp.changes[static_cast<std::size_t>(k)])
      store.set_state(host, entry_world, entry_number, static_cast<std::int16_t>(c.a), static_cast<std::int16_t>(c.b), static_cast<std::uint8_t>(values[k]));

  if (!resp.results.empty()) {
    ConvRunContext ctx;
    ctx.event = 0;
    ConvObject* self = host.executing_object() ? host.executing_object() : who_obj;
    ctx.self_id = self ? self->id : 0;
    ctx.other = -1; ctx.who = who; ctx.x = -1; ctx.y = -1;
    host.run_results(ctx, resp.results);
  }
  host.run_dialog(0x18aa44, 8);
  host.pump();
  flag = false;
  return resp.f1c;
}

}  // namespace afu
