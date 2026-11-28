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
#include <string>
#include <vector>

#include "afu/conversation.h"
#include "afu/records.h"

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

// The parts of an object the conversation code looks at (offsets in the 0x108-byte image).
struct ConvObject {
  std::int32_t id = 0;               // +0x00
  std::uint32_t flags = 0;           // +0x04 (0x20 = active)
  std::int32_t x = 0, y = 0;         // +0x10, +0x14
  std::int8_t screen = 0;            // +0x30
  std::int32_t sprite = 0;           // +0xe8 (0 = none)
  std::int32_t sprite_kind = 0;      // +0xec (1 = sprite)
};

struct ConvSpriteInfo {              // what 0x20cec returns for a sprite
  std::int32_t id = 0, x = 0, y = 0;
};

struct ConvWorld {                   // the fields of the world structure (0x2115b8) used here
  bool flag = false;                 // +0: conversations are switched off
  std::int32_t default_speaker = 0;  // +8
  std::int32_t screen = 0;           // +0x20
  std::int32_t sector = 0;           // +0x24
};

struct ConvRunContext {              // the 0x18-byte record handed to the result runner 0xa26ec
  std::uint8_t event = 0;
  std::int32_t self_id = 0;          // 0 = none
  std::int32_t other = -1, who = -1, x = -1, y = -1;
};

// What the original calls out to while a conversation runs. Each method is one callee of 0x9d0fc / 0x9ac1c; the
// tests compare the call sequence with the original's. Defaults do nothing so that store-only tests need no host.
class ConversationHost {
 public:
  virtual ~ConversationHost() = default;
  // Contents of w<world>c<number>.bst (the engine file loader 0x2160c); empty when the file does not exist.
  virtual std::vector<std::uint8_t> file(std::int8_t world, std::int8_t number) = 0;

  virtual const ConvWorld& world() { static const ConvWorld w; return w; }
  virtual ConvObject* find_object(int) { return nullptr; }                       // 0xa908e
  virtual bool in_away_team(const ConvObject*) { return false; }                 // 0x2b80e on the away-team list
  virtual ConvObject* executing_object() { return nullptr; }                     // 0x2115c0
  virtual std::uint32_t sprite_flags(int) { return 0; }                          // 0x142c8
  virtual ConvSpriteInfo sprite_info(int) { return {}; }                         // 0x20cec
  virtual std::uint32_t sprite_state_flags(int) { return 0; }                    // 0x20d10
  virtual void sprite_play(int, int) {}                                          // 0x24492
  virtual int sprite_animation(int) { return 0; }                                // 0x275d0
  virtual int run_dialog(int, int) { return 0; }                                 // 0x1be4d(handle, mode)
  virtual void pump() {}                                                         // 0x2769f
  virtual void scroll_to(int) {}                                                 // 0x226b0(0, v)
  virtual int menu_create(const std::vector<std::string>&) { return 0; }         // 0x1f472
  virtual void menu_destroy(int) {}                                              // 0x1fd66
  virtual int voice(int, int, int, int, bool) { return 0; }                      // 0xb04fb(0, who, a, b, c); last: arguments defined
  virtual int dialog_create(const std::string&, int, int, int, int) { return 0; }  // 0x1e3d0(text, who, voice, anim a, anim b)
  virtual void dialog_destroy(int) {}                                            // 0x1ebda
  virtual int random() { return 0; }                                             // 0xb1b57
  virtual void run_results(const ConvRunContext&, const std::vector<ResultBlock>&) {}  // 0xa26ec
  virtual void log(const std::string&) {}                                        // 0x27eac messages (fatal errors too)
  virtual void settle() {}                                                       // 0x2678a(&0x20fa10, 2) at the end of a run
};

// Run-time state shared by the opener (0x9d0fc) and the step routine (0x9ac1c).
struct ConvSpeaker {
  std::int32_t sprite = 0;           // 0x2114dc
  std::int32_t anim = -1;            // 0x2114e0
  std::int32_t anim_a = -1;          // 0x1683ac
  std::int32_t anim_b = -1;          // 0x1683b0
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
  ConversationStore() = default;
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
  ConvSpeaker speaker;
  bool replay_enabled = false;                       // 0x1683c0: record spoken lines in the replay buffer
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

// 0x9ac1c: one step of a conversation. Returns the next situation, or -1 when nothing more is said.
int conversation_step(ConversationStore& store, ConversationHost& host, ConvEntry& entry, int situation, int who, bool& flag);

}  // namespace afu
