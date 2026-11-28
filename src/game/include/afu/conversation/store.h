// SPDX-License-Identifier: GPL-3.0-or-later
// The conversation store: the table of loaded conversations and the pools that keep their state between visits.
// Port of 0x9d0fc (open), 0x9ccb4, 0x9c9fd (put away), 0x9cd76 (set state), 0x9d98f (savegame part), the replay
// buffer bookkeeping 0x9cf54 / 0x9ce64 and the growth helper 0x14ae8 (newobj/converse.cpp, lib/cpputils.cpp).
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <span>
#include <vector>

#include "afu/conversation.h"

namespace afu {

// One 0xc-byte situation-pool entry {i16 state count, i16 offset into the state pool}.
struct PoolSituation {
  std::int16_t count = 0;
  std::int16_t offset = 0;
  bool operator==(const PoolSituation&) const = default;
};

// One 0xc-byte table entry {i8 world, i8 number, i16 situation count, i16 index into the situation pool (-1 = never put away)}.
struct ConvEntry {
  Conversation conv;                  // situations are materialised from the pools when the entry is pooled
  std::int16_t pool_index = -1;
  std::int16_t situation_count() const { return static_cast<std::int16_t>(conv.situations.size()); }
};

// What the original calls out to while a conversation runs.
class ConversationHost {
 public:
  virtual ~ConversationHost() = default;
  // Contents of w<world>c<number>.bst (the engine file loader 0x2160c); empty when the file does not exist.
  virtual std::vector<std::uint8_t> file(std::int8_t world, std::int8_t number) = 0;
  // One step of the conversation (0x9ac1c): returns the next situation, or a negative value when it is over.
  virtual int step(class ConversationStore& store, ConvEntry& entry, int situation, int who, bool& flag) = 0;
  // Outermost run only: speaker and animation reset on entry and restore on exit.
  virtual void begin_outer() {}
  virtual void end_outer() {}
};

// Growth of a pool as 0x14ae8 does it: capacity grows in steps of 0x1ff bytes (rounded down to whole elements).
std::int32_t grow_capacity(std::int32_t capacity, std::int32_t needed, std::int32_t element_size);

class ConversationStore {
 public:
  enum class SetState { ok, bad_action_id, situation_not_found };

  // 0x9d0fc. Opens (loading if necessary) the conversation, optionally runs it, and returns its table entry.
  // `out_flag` is the original's last argument: 0 when a run said nothing, else 1.
  ConvEntry& open(ConversationHost& host, int world, int number, int situation, int who, bool run, bool& out_flag);

  // 0x9cd76: set one state byte (a state of 4 is never overwritten).
  SetState set_state(ConversationHost& host, int world, int number, int situation, int response, std::uint8_t value);

  // Reads one state byte through the pools (what the step routine looks at). Returns 0 when out of range.
  std::uint8_t state(const ConvEntry& entry, int situation, int response) const;
  void put_state(ConvEntry& entry, int situation, int response, std::uint8_t value);

  // Replay buffer (0x9cf54 begin, 0x9ce64 close). The current buffer starts with a 4-byte length.
  void replay_begin();
  void replay_close();
  std::vector<std::uint8_t>* replay() { return has_replay_ ? &replay_ : nullptr; }
  const std::deque<std::vector<std::uint8_t>>& replay_list() const { return replay_list_; }

  // 0x9d98f: the savegame part. save() writes the pools; load() returns false on a bad marker or truncated data.
  std::vector<std::uint8_t> save() const;
  bool load(std::span<const std::uint8_t> data);

  // Inspection for tests.
  const std::deque<ConvEntry>& table() const { return table_; }
  const std::vector<PoolSituation>& situation_pool() const { return situation_pool_; }
  const std::vector<std::uint8_t>& state_pool() const { return state_pool_; }
  std::int32_t table_capacity() const { return table_cap_; }
  std::int32_t situation_capacity() const { return situation_cap_; }
  std::int32_t state_capacity() const { return state_cap_; }
  std::array<std::array<std::uint8_t, 14>, 3> buffers14{};   // the three 14-byte buffers saved with the pools

 private:
  ConvEntry* find(int world, int number);
  void put_away(ConvEntry& entry);                  // 0x9c9fd
  void run_loop(ConversationHost& host, ConvEntry& entry, int situation, int who, bool run, bool& flag);  // 0x9ccb4

  std::deque<ConvEntry> table_;
  std::int32_t table_cap_ = 0;
  std::vector<PoolSituation> situation_pool_;
  std::int32_t situation_cap_ = 0;
  std::vector<std::uint8_t> state_pool_;
  std::int32_t state_cap_ = 0;
  bool nested_ = false;                             // 0x2114d8
  bool has_replay_ = false;
  std::vector<std::uint8_t> replay_;
  std::deque<std::vector<std::uint8_t>> replay_list_;   // newest first
};

}  // namespace afu
