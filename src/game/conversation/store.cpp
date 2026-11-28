// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/conversation/store.h"

#include <cstring>

namespace afu {

std::int32_t grow_capacity(std::int32_t capacity, std::int32_t needed, std::int32_t element_size) {
  while (capacity <= needed) capacity = (capacity * element_size + 0x1ff) / element_size;
  return capacity;
}

namespace {
void put32(std::vector<std::uint8_t>& o, std::uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
void put16(std::vector<std::uint8_t>& o, std::uint16_t v) { o.push_back(static_cast<std::uint8_t>(v)); o.push_back(static_cast<std::uint8_t>(v >> 8)); }

struct Reader {
  std::span<const std::uint8_t> d;
  std::size_t pos = 0;
  bool ok = true;
  const std::uint8_t* take(std::size_t n) {
    if (!ok || d.size() - pos < n) { ok = false; return nullptr; }
    const auto* p = d.data() + pos; pos += n; return p;
  }
  std::uint32_t u32() { const auto* p = take(4); return p ? p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24 : 0; }
  std::uint16_t u16() { const auto* p = take(2); return p ? static_cast<std::uint16_t>(p[0] | p[1] << 8) : 0; }
};
}  // namespace

ConvEntry* ConversationStore::find(int world, int number) {
  for (auto& e : table_)
    if (e.conv.world == static_cast<std::int8_t>(world) && e.conv.number == static_cast<std::int8_t>(number)) return &e;
  return nullptr;
}

std::uint8_t ConversationStore::state(const ConvEntry& entry, int situation, int response) const {
  if (situation < 0 || situation >= entry.situation_count()) return 0;
  const auto& s = entry.conv.situations[static_cast<std::size_t>(situation)];
  if (response < 0 || response >= s.state_count) return 0;
  if (entry.pool_index != -1) {
    const auto at = static_cast<std::size_t>(s.pool_offset) + static_cast<std::size_t>(response);
    return at < state_pool_.size() ? state_pool_[at] : 0;
  }
  return static_cast<std::size_t>(response) < s.states.size() ? s.states[static_cast<std::size_t>(response)] : 0;
}

void ConversationStore::put_state(ConvEntry& entry, int situation, int response, std::uint8_t value) {
  if (situation < 0 || situation >= entry.situation_count()) return;
  auto& s = entry.conv.situations[static_cast<std::size_t>(situation)];
  if (response < 0 || response >= s.state_count) return;
  if (entry.pool_index != -1) {
    const auto at = static_cast<std::size_t>(s.pool_offset) + static_cast<std::size_t>(response);
    if (at < state_pool_.size()) state_pool_[at] = value;
  } else {
    if (s.states.size() <= static_cast<std::size_t>(response)) s.states.resize(static_cast<std::size_t>(response) + 1);
    s.states[static_cast<std::size_t>(response)] = value;
  }
}

void ConversationStore::put_away(ConvEntry& entry) {
  const int count = entry.situation_count();
  if (entry.pool_index == -1) {
    entry.pool_index = static_cast<std::int16_t>(situation_pool_.size());
    situation_cap_ = grow_capacity(situation_cap_, count + static_cast<std::int32_t>(situation_pool_.size()), 12);
    for (auto& s : entry.conv.situations) {
      const auto offset = static_cast<std::int16_t>(state_pool_.size());
      if (s.state_count != 0) {
        state_cap_ = grow_capacity(state_cap_, s.state_count + static_cast<std::int32_t>(state_pool_.size()), 1);
        std::vector<std::uint8_t> st = s.states;
        st.resize(static_cast<std::size_t>(s.state_count));
        state_pool_.insert(state_pool_.end(), st.begin(), st.end());
      }
      situation_pool_.push_back({s.state_count, offset});
      s.pool_offset = offset;
      s.states.clear();
      s.has_states = false;
    }
  }
  for (auto& s : entry.conv.situations) s.responses.clear();
}

void ConversationStore::run_loop(ConversationHost& host, ConvEntry& entry, int situation, int who, bool run, bool& flag) {
  bool loaded = false;
  auto reload = [&](bool initial) {
    const auto file = host.file(entry.conv.world, entry.conv.number);
    if (!file.empty()) load_conversation(entry.conv, file, initial);
    loaded = true;
  };
  if (entry.situation_count() < 1) reload(true);
  else if (run) {
    const bool empty = situation < 0 || situation >= entry.situation_count() ||
                       entry.conv.situations[static_cast<std::size_t>(situation)].responses.empty();
    if (empty) reload(false);
  }
  while (run) {
    situation = conversation_step(*this, host, entry, situation, who, flag);
    if (situation < 0) run = false;
  }
  if (loaded) put_away(entry);
}

ConvEntry& ConversationStore::open(ConversationHost& host, int world, int number, int situation, int who, bool run, bool& out_flag) {
  const bool previous = nested_;
  if (world == 0) world = 0x5f;
  if (run && !nested_) {
    speaker = ConvSpeaker{};
    replay_begin();
  }
  nested_ = true;
  ConvEntry* e = find(world, number);
  if (!e) {
    table_cap_ = grow_capacity(table_cap_, static_cast<std::int32_t>(table_.size()) + 1, 12);
    table_.emplace_back();
    e = &table_.back();
    e->conv.world = static_cast<std::int8_t>(world);
    e->conv.number = static_cast<std::int8_t>(number);
  }
  bool flag = true;
  run_loop(host, *e, situation, who, run, flag);
  nested_ = previous;
  out_flag = true;
  if (run && !nested_) {
    if (replay_.size() == 4) { has_replay_ = false; replay_.clear(); out_flag = false; }
    else replay_close();
    if (speaker.sprite != 0 && speaker.anim != -1) {          // put the speaker back into the animation it was in
      host.sprite_play(speaker.sprite, speaker.anim);
      if (speaker.anim > 0xb && speaker.sprite != 0 && (host.sprite_flags(speaker.sprite) & 1) != 0)
        while (host.sprite_animation(speaker.sprite) == speaker.anim) {
          host.run_dialog(speaker.sprite, 4);
          host.pump();
        }
      speaker = ConvSpeaker{};
    }
    host.settle();
  }
  return *find(world, number);
}

ConversationStore::SetState ConversationStore::set_state(ConversationHost& host, int world, int number, int situation, int response, std::uint8_t value) {
  bool flag = false;
  ConvEntry& e = open(host, world, number, situation, 0, false, flag);
  if (e.situation_count() <= situation) return SetState::situation_not_found;
  const auto& s = e.conv.situations[static_cast<std::size_t>(situation)];
  if (response < s.state_count && response >= 0) {
    if (state(e, situation, response) != 4) put_state(e, situation, response, value);
    return SetState::ok;
  }
  host.log("Bad ACTIONID (World %d, @%d,%d,%d\n");
  return SetState::bad_action_id;
}

void ConversationStore::replay_begin() {
  replay_.assign(4, 0);
  has_replay_ = true;
}

void ConversationStore::replay_close() {
  if (!has_replay_) return;
  replay_.push_back(0xff);
  replay_.push_back(0xff);
  const auto len = static_cast<std::uint32_t>(replay_.size());
  for (int i = 0; i < 4; ++i) replay_[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(len >> (8 * i));
  replay_list_.push_front(std::move(replay_));
  replay_.clear();
  has_replay_ = false;
  while (replay_list_.size() > 9) replay_list_.pop_back();
}

std::vector<std::uint8_t> ConversationStore::save() const {
  std::vector<std::uint8_t> o;
  o.push_back(0);
  put32(o, static_cast<std::uint32_t>(table_.size()));
  put32(o, static_cast<std::uint32_t>(table_cap_));
  put32(o, static_cast<std::uint32_t>(situation_pool_.size()));
  put32(o, static_cast<std::uint32_t>(situation_cap_));
  put32(o, static_cast<std::uint32_t>(state_pool_.size()));
  put32(o, static_cast<std::uint32_t>(state_cap_));
  for (const auto& e : table_) {
    o.push_back(static_cast<std::uint8_t>(e.conv.world));
    o.push_back(static_cast<std::uint8_t>(e.conv.number));
    put16(o, static_cast<std::uint16_t>(e.situation_count()));
    put16(o, static_cast<std::uint16_t>(e.pool_index));
    put16(o, 0);
    put32(o, 0);
  }
  for (const auto& s : situation_pool_) {
    put16(o, static_cast<std::uint16_t>(s.count));
    put16(o, static_cast<std::uint16_t>(s.offset));
    put32(o, 0);
    put32(o, 0);
  }
  o.insert(o.end(), state_pool_.begin(), state_pool_.end());
  put32(o, static_cast<std::uint32_t>(replay_list_.size()));
  for (const auto& b : replay_list_) {
    put32(o, static_cast<std::uint32_t>(b.size()));
    o.insert(o.end(), b.begin(), b.end());
  }
  for (const auto& b : buffers14) o.insert(o.end(), b.begin(), b.end());
  return o;
}

bool ConversationStore::load(std::span<const std::uint8_t> data) {
  Reader r{data};
  if (const auto* m = r.take(1); !m || *m != 0) return false;
  const auto table_used = r.u32(), table_cap = r.u32(), sit_used = r.u32(), sit_cap = r.u32(), state_used = r.u32(), state_cap = r.u32();
  if (!r.ok || table_used > table_cap || sit_used > sit_cap || state_used > state_cap) return false;
  std::deque<ConvEntry> table;
  struct Raw { std::int8_t world, number; std::int16_t count, index; };
  std::vector<Raw> raw;
  for (std::uint32_t i = 0; i < table_used; ++i) {
    const auto* p = r.take(12);
    if (!p) return false;
    raw.push_back({static_cast<std::int8_t>(p[0]), static_cast<std::int8_t>(p[1]),
                   static_cast<std::int16_t>(p[2] | p[3] << 8), static_cast<std::int16_t>(p[4] | p[5] << 8)});
  }
  std::vector<PoolSituation> sits;
  for (std::uint32_t i = 0; i < sit_used; ++i) {
    const auto* p = r.take(12);
    if (!p) return false;
    sits.push_back({static_cast<std::int16_t>(p[0] | p[1] << 8), static_cast<std::int16_t>(p[2] | p[3] << 8)});
  }
  std::vector<std::uint8_t> states;
  if (const auto* p = r.take(state_used)) states.assign(p, p + state_used); else return false;
  const auto lists = r.u32();
  if (!r.ok) return false;
  std::deque<std::vector<std::uint8_t>> replays;
  for (std::uint32_t i = 0; i < lists; ++i) {
    const auto len = r.u32();
    const auto* p = r.take(len);
    if (!p) return false;
    replays.emplace_back(p, p + len);
  }
  std::array<std::array<std::uint8_t, 14>, 3> b14{};
  for (auto& b : b14) {
    const auto* p = r.take(14);
    if (!p) return false;
    std::memcpy(b.data(), p, 14);
  }
  for (const auto& rw : raw) {
    ConvEntry e;
    e.conv.world = rw.world;
    e.conv.number = rw.number;
    e.pool_index = rw.index;
    e.conv.situations.resize(static_cast<std::size_t>(rw.count));
    if (rw.index != -1)
      for (int k = 0; k < rw.count; ++k) {
        const auto at = static_cast<std::size_t>(rw.index) + static_cast<std::size_t>(k);
        if (at >= sits.size()) return false;
        e.conv.situations[static_cast<std::size_t>(k)].state_count = sits[at].count;
        e.conv.situations[static_cast<std::size_t>(k)].pool_offset = sits[at].offset;
      }
    table.push_back(std::move(e));
  }
  table_ = std::move(table);
  table_cap_ = static_cast<std::int32_t>(table_cap);
  situation_pool_ = std::move(sits);
  situation_cap_ = static_cast<std::int32_t>(sit_cap);
  state_pool_ = std::move(states);
  state_cap_ = static_cast<std::int32_t>(state_cap);
  replay_list_ = std::move(replays);
  buffers14 = b14;
  nested_ = false;
  return true;
}

}  // namespace afu
