// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "undither_kernel.h"

// The Smooth upscaling (upscaling=smooth): the dots with which the game's artists mixed 256 colours are taken
// out, then the picture is enlarged along its edges. No trained model: only arithmetic on the picture itself.
// This takes seconds for a whole room, so other threads do it, a small part at a time, and every part is kept
// for when it is shown again. Until a part is ready a quick first estimate stands in for it.
// docs/agent-notes/upscaling-crt.md.
namespace afu::undither {

using Clock = std::chrono::steady_clock;

class Cleaner {
 public:
  explicit Cleaner(int threads = 0);  // 0: as many as the processor has to spare
  ~Cleaner();
  Cleaner(const Cleaner&) = delete;
  Cleaner& operator=(const Cleaner&) = delete;

  // One piece, cleaned: first quickly, then properly. Its pictures are written before `state` says so.
  struct Piece {
    std::vector<uint32_t> quick, done;  // kScale times as large, premultiplied ARGB
    int state = 0;                      // 0: nothing yet, 1: quick, 2: done (under the lock)
    bool queued = false;
    uint64_t used = 0;
  };
  using PieceRef = std::shared_ptr<Piece>;

  // A picture shown again and again with small changes: a room, the bridge, a side panel.
  struct Picture {
    static constexpr int kTile = 32;
    struct Rect { int x, y, w, h; };
    int w = 0, h = 0;
    std::vector<uint32_t> out;  // kScale times as large
    std::vector<Rect> changed;  // what the last update() altered in `out`
    bool settled = false;       // everything shown is properly cleaned
   private:
    friend class Cleaner;
    struct Tile {
      PieceRef piece;            // what is shown or waited for (none: `base` as it is)
      int shown = -1;            // its state when it was last put into `out`
      std::vector<uint32_t> base_from, base;  // the first proper one: parts that have not changed since keep to it
    };
    std::vector<uint32_t> from;
    std::vector<Tile> tiles;
  };
  // Brings picture.out up to date with `argb` (w x h, `stride` apart).
  void update(Picture& picture, const uint32_t* argb, int stride, int w, int h);
  // A sprite: `argb` with 0 where it is see-through. The best picture of it there is so far (null: none yet;
  // ask for all of a frame's sprites, then wait_quick, then ask again).
  const uint32_t* sprite(const uint32_t* argb, int w, int h, uint64_t& version);

  void wait_quick(Clock::duration most);  // until every first estimate is there; helps to make them
  void finish();  // waits until all the work is done (tests, pictures of the screen)

 private:
  struct Part { PieceRef piece; int x, y, w, h; bool has_quick = false; };  // in the job's own picture
  struct Job {
    int w = 0, h = 0;
    std::vector<uint32_t> from;
    std::vector<float> rgb, clean;
    std::vector<Part> parts;
    bool quick_done = false;
  };
  using JobRef = std::shared_ptr<Job>;
  PieceRef piece(uint64_t key);
  void add(JobRef job);
  void work(bool only_quick);
  void take(std::unique_lock<std::mutex>& lock, bool quick, std::vector<float>& room);
  void run(Job& job, std::vector<float>& room);
  void trim();

  std::mutex mutex_;
  std::condition_variable wake_, ready_;
  std::deque<JobRef> quick_, proper_;  // the newest proper job comes first: it is what is on the screen
  int quick_running_ = 0, running_ = 0;
  bool stop_ = false;
  std::unordered_map<uint64_t, PieceRef> pieces_;
  uint64_t tick_ = 0;
  std::vector<std::thread> threads_;
  std::vector<float> room_;  // (the caller's own)
  bool fast_ = false;
};

}  // namespace afu::undither
