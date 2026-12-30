// SPDX-License-Identifier: GPL-3.0-or-later
#include "undither.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>

namespace afu::undither {
namespace {
constexpr int kAround = 20;        // pixels around a part that its proper cleaning looks at
constexpr int kNear = 4;           // ...and that can visibly alter it
constexpr int kStep = 4;           // between the patches that are cleaned with their groups
constexpr std::size_t kMostWaiting = 400, kMostPieces = 6000;

uint64_t mix(uint64_t h, uint64_t v) {
  h = (h ^ v) * 0x9e3779b97f4a7c15ull;
  return h ^ h >> 29;
}
uint64_t hash(const uint32_t* p, int stride, int w, int h, uint64_t seed) {
  uint64_t a = mix(seed, uint64_t(w) << 32 | uint32_t(h));
  for (int y = 0; y < h; ++y, p += stride) {
    int x = 0;
    for (; x + 1 < w; x += 2) a = mix(a, uint64_t(p[x]) << 32 | p[x + 1]);
    if (x < w) a = mix(a, p[x]);
  }
  return a;
}
}  // namespace

Cleaner::Cleaner(int threads) {
  fast_ = SDL_HasAVX2();
  if (threads <= 0) threads = std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 10);
  for (int i = 0; i < threads; ++i) threads_.emplace_back([this, spare = i == 0 && threads > 2] { work(spare); });
}

Cleaner::~Cleaner() {
  {
    std::lock_guard lock(mutex_);
    stop_ = true;
  }
  wake_.notify_all();
  for (auto& t : threads_) t.join();
}

Cleaner::PieceRef Cleaner::piece(uint64_t key) {  // (under the lock)
  auto& p = pieces_[key];
  if (!p) p = std::make_shared<Piece>();
  p->used = tick_;
  return p;
}

void Cleaner::trim() {  // (under the lock) forgets the pieces not shown for longest
  if (pieces_.size() <= kMostPieces) return;
  std::vector<uint64_t> ages;
  for (const auto& [key, p] : pieces_) ages.push_back(p->used);
  std::nth_element(ages.begin(), ages.begin() + long(ages.size() / 3), ages.end());
  const uint64_t old = ages[ages.size() / 3];
  std::erase_if(pieces_, [&](const auto& e) { return e.second->used <= old && !e.second->queued && e.second->used != tick_; });
}

void Cleaner::add(JobRef job) {  // (under the lock)
  bool quick = false;
  for (auto& p : job->parts) p.piece->queued = true, p.has_quick = p.piece->state > 0, quick |= !p.has_quick;
  if (quick) quick_.push_back(std::move(job));
  else proper_.push_front(std::move(job));
}

void Cleaner::work(bool only_quick) {  // (one is kept free for what is wanted at once)
  SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
  std::vector<float> room;
  std::unique_lock lock(mutex_);
  for (;;) {
    wake_.wait(lock, [&] { return stop_ || !quick_.empty() || (!only_quick && !proper_.empty()); });
    if (stop_) return;
    take(lock, !quick_.empty(), room);
  }
}

void Cleaner::take(std::unique_lock<std::mutex>& lock, bool quick, std::vector<float>& room) {
  {
    auto& queue = quick ? quick_ : proper_;
    const JobRef job = queue.front();
    queue.pop_front();
    ++running_;
    quick_running_ += quick;
    lock.unlock();
    run(*job, room);
    lock.lock();
    --running_;
    quick_running_ -= quick;
    if (!job->quick_done) {
      job->quick_done = true;
      for (auto& p : job->parts) p.piece->state = std::max(p.piece->state, 1);
      proper_.push_front(job);
      while (proper_.size() > kMostWaiting) {  // what was only seen for a moment; asked for again when it returns
        for (auto& p : proper_.back()->parts) p.piece->queued = false;
        proper_.pop_back();
      }
      wake_.notify_all();
    } else {
      for (auto& p : job->parts) p.piece->state = 2, p.piece->queued = false;
    }
    ready_.notify_all();
  }
}

void Cleaner::run(Job& job, std::vector<float>& room) {
  const int w = job.w, h = job.h;
  const auto n = std::size_t(w) * std::size_t(h);
  room.resize(std::max(room.size(), work_size(w, h)));
  bool clear = false;
  if (!job.quick_done) {
    std::vector<uint32_t> c = job.from;
    clear = std::any_of(c.begin(), c.end(), [](uint32_t v) { return !(v >> 24); });
    // See-through pixels take the colours beside them, so that the outline does not count as an edge.
    for (int pass = 0; clear && pass < w + h; ++pass) {
      clear = false;
      std::vector<uint32_t> next = c;
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
          const auto i = std::size_t(y * w + x);
          if (c[i] >> 24) continue;
          unsigned r = 0, g = 0, b = 0, k = 0;
          for (int v = std::max(0, y - 1); v <= std::min(h - 1, y + 1); ++v)
            for (int u = std::max(0, x - 1); u <= std::min(w - 1, x + 1); ++u)
              if (const uint32_t p = c[std::size_t(v * w + u)]; p >> 24) r += p >> 16 & 255, g += p >> 8 & 255, b += p & 255, ++k;
          if (k) next[i] = 255u << 24 | r / k << 16 | g / k << 8 | b / k;
          else clear = true;
        }
      if (pass >= kAround) {  // too far from the figure to matter
        for (auto& p : next) if (!(p >> 24)) p = 255u << 24;
        clear = false;
      }
      c.swap(next);
    }
    job.rgb.resize(n * 3);
    job.clean.resize(n * 3);
    for (std::size_t i = 0; i < n; ++i)
      for (std::size_t k = 0; k < 3; ++k) job.rgb[i * 3 + k] = float(c[i] >> (16 - 8 * k) & 255);
    (fast_ ? fast::estimate : plain::estimate)(job.rgb.data(), w, h, job.clean.data(), room.data());
  } else {
    int x0 = w, y0 = h, x1 = 0, y1 = 0;
    for (const auto& p : job.parts)
      x0 = std::min(x0, p.x), y0 = std::min(y0, p.y), x1 = std::max(x1, p.x + p.w), y1 = std::max(y1, p.y + p.h);
    for (const int around : {kAround, 2 * kNear}) {
      const auto pass = fast_ ? fast::group : plain::group;
      pass(job.rgb.data(), job.clean.data(), w, h, std::max(0, x0 - around), std::max(0, y0 - around),
           std::min(w, x1 + around), std::min(h, y1 + around), kStep, room.data());
    }
  }
  // Shadows are a chequerboard of black and see-through pixels: an even half-shadow instead.
  std::vector<uint8_t> lone(n);
  auto solid = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && job.from[std::size_t(y * w + x)] >> 24; };
  auto is_lone = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && lone[std::size_t(y * w + x)]; };
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      lone[std::size_t(y * w + x)] = solid(x, y) && !solid(x - 1, y) && !solid(x + 1, y) && !solid(x, y - 1) && !solid(x, y + 1) &&
                                     solid(x - 1, y - 1) + solid(x + 1, y - 1) + solid(x - 1, y + 1) + solid(x + 1, y + 1) >= 2;
  std::vector<float> rgba(n * 4);
  for (std::size_t i = 0; i < n; ++i) {
    const int x = int(i) % w, y = int(i) / w;
    const bool shade = lone[i] || (!(job.from[i] >> 24) && is_lone(x - 1, y) + is_lone(x + 1, y) + is_lone(x, y - 1) + is_lone(x, y + 1) >= 2);
    const float cover = shade ? .5f : job.from[i] >> 24 ? 1.f : 0.f;
    for (std::size_t k = 0; k < 3; ++k) rgba[i * 4 + k] = job.clean[i * 3 + k] * cover;
    rgba[i * 4 + 3] = 255.f * cover;
  }
  for (auto& p : job.parts) {
    if (!job.quick_done && p.has_quick) continue;  // (it may be on the screen)
    auto& out = job.quick_done ? p.piece->done : p.piece->quick;
    out.resize(std::size_t(p.w * p.h * kScale * kScale));
    room.resize(std::max(room.size(), enlarge_size(p.w, p.h)));
    (fast_ ? fast::enlarge : plain::enlarge)(rgba.data(), w, h, p.x, p.y, p.x + p.w, p.y + p.h, out.data(), p.w * kScale, room.data());
  }
}

void Cleaner::wait_quick(Clock::duration most) {
  std::unique_lock lock(mutex_);
  const auto end = Clock::now() + most;
  while (!quick_.empty() && Clock::now() < end) take(lock, true, room_);
  ready_.wait_until(lock, end, [&] { return quick_.empty() && !quick_running_; });
}

void Cleaner::finish() {
  std::unique_lock lock(mutex_);
  ready_.wait(lock, [&] { return quick_.empty() && proper_.empty() && !running_; });
}

void Cleaner::update(Picture& pic, const uint32_t* argb, int stride, int w, int h) {
  constexpr int T = Picture::kTile, S = kScale;
  const int cols = (w + T - 1) / T, rows = (h + T - 1) / T;
  pic.changed.clear();
  const bool fresh = pic.w != w || pic.h != h;
  if (fresh) {
    pic.w = w, pic.h = h;
    pic.from.assign(std::size_t(w * h), 0);
    pic.out.assign(std::size_t(w * h * S * S), 0);
    pic.tiles.assign(std::size_t(cols * rows), {});
  }
  // Which tiles' pixels, or pixels near enough to alter them, are not those of the last time?
  std::vector<uint8_t> stale(pic.tiles.size(), fresh);
  bool any = fresh;
  for (int y = 0; y < h; ++y) {
    const uint32_t* now = argb + y * stride;
    uint32_t* was = pic.from.data() + y * w;
    if (!std::memcmp(now, was, std::size_t(w) * 4)) continue;
    any = true;
    for (int x = 0; x < w; ++x)
      if (now[x] != was[x])
        for (int v = std::max(0, y - kNear) / T; v <= std::min(h - 1, y + kNear) / T; ++v)
          for (int u = std::max(0, x - kNear) / T; u <= std::min(w - 1, x + kNear) / T; ++u) stale[std::size_t(v * cols + u)] = 1;
    std::memcpy(was, now, std::size_t(w) * 4);
  }
  if (!any && pic.settled) return;

  auto tile_rect = [&](int i) {
    const int x = i % cols * T, y = i / cols * T;
    return Picture::Rect{x, y, std::min(T, w - x), std::min(T, h - y)};
  };
  // The tile and kNear pixels around it, always T + 2 kNear square.
  auto surroundings = [&](const Picture::Rect& r) {
    std::vector<uint32_t> s;
    s.reserve((T + 2 * kNear) * (T + 2 * kNear));
    for (int y = r.y - kNear; y < r.y + T + kNear; ++y)
      for (int x = r.x - kNear; x < r.x + T + kNear; ++x)
        s.push_back(pic.from[std::size_t(std::clamp(y, 0, h - 1) * w + std::clamp(x, 0, w - 1))]);
    return s;
  };
  std::vector<int> missing;
  {
    std::lock_guard lock(mutex_);
    ++tick_;
    for (int i = 0; i < cols * rows; ++i) {
      auto& t = pic.tiles[std::size_t(i)];
      if (stale[std::size_t(i)]) {
        t.shown = -1;
        const auto r = tile_rect(i);
        if (!t.base.empty() && surroundings(r) == t.base_from) t.piece = nullptr;
        else {
          const int x0 = std::max(0, r.x - kAround), y0 = std::max(0, r.y - kAround);
          const int x1 = std::min(w, r.x + r.w + kAround), y1 = std::min(h, r.y + r.h + kAround);
          t.piece = piece(hash(&pic.from[std::size_t(y0 * w + x0)], w, x1 - x0, y1 - y0, uint64_t((r.x - x0) * 64 + r.y - y0 + 1)));
        }
      }
      if (t.piece) {
        t.piece->used = tick_;
        if (t.piece->state < 2 && !t.piece->queued) {
          missing.push_back(i);
          t.piece->queued = true;  // (two equal tiles are one piece)
        }
      }
    }
    trim();
    // Neighbours together, as what they look at around them overlaps: 4 x 4 tiles, or 2 x 2 when only something
    // moves and must be ready soon.
    const int block = missing.size() * 2 > pic.tiles.size() ? 4 : 2;
    std::vector<uint8_t> wanted(pic.tiles.size());
    for (const int i : missing) wanted[std::size_t(i)] = 1;
    for (int by = 0; by < rows; by += block)
      for (int bx = 0; bx < cols; bx += block) {
        int x0 = w, y0 = h, x1 = 0, y1 = 0;
        std::vector<int> mine;
        for (int y = by; y < std::min(rows, by + block); ++y)
          for (int x = bx; x < std::min(cols, bx + block); ++x)
            if (const int i = y * cols + x; wanted[std::size_t(i)]) {
              const auto r = tile_rect(i);
              mine.push_back(i);
              x0 = std::min(x0, r.x), y0 = std::min(y0, r.y), x1 = std::max(x1, r.x + r.w), y1 = std::max(y1, r.y + r.h);
            }
        if (mine.empty()) continue;
        x0 = std::max(0, x0 - kAround), y0 = std::max(0, y0 - kAround), x1 = std::min(w, x1 + kAround), y1 = std::min(h, y1 + kAround);
        auto job = std::make_shared<Job>();
        job->w = x1 - x0, job->h = y1 - y0;
        for (int y = y0; y < y1; ++y)
          for (int x = x0; x < x1; ++x) job->from.push_back(pic.from[std::size_t(y * w + x)] | 255u << 24);
        for (const int i : mine) {
          const auto r = tile_rect(i);
          job->parts.push_back({pic.tiles[std::size_t(i)].piece, r.x - x0, r.y - y0, r.w, r.h});
        }
        add(std::move(job));
      }
  }
  if (!missing.empty()) {
    wake_.notify_all();
    // A new room may take a moment, as loading one does; a moving figure may not.
    wait_quick(std::chrono::milliseconds(missing.size() * 2 > pic.tiles.size() ? 500 : 25));
  }

  pic.settled = true;
  for (int i = 0; i < cols * rows; ++i) {
    auto& t = pic.tiles[std::size_t(i)];
    int state = 2;
    if (t.piece) {
      std::lock_guard lock(mutex_);
      state = t.piece->state;
    }
    if (state < 2) pic.settled = false;
    if (state == t.shown) continue;
    t.shown = state;
    const auto r = tile_rect(i);
    pic.changed.push_back(r);
    auto put = [&](int x, int y, const std::vector<uint32_t>& p) {  // one of the game's pixels
      for (int v = 0; v < S; ++v)
        std::memcpy(&pic.out[std::size_t(((r.y + y) * S + v) * w * S + (r.x + x) * S)], &p[std::size_t((y * S + v) * r.w * S + x * S)], S * 4);
    };
    if (!t.piece) {
      for (int y = 0; y < r.h; ++y) for (int x = 0; x < r.w; ++x) put(x, y, t.base);
      continue;
    }
    std::vector<uint32_t> bare;
    if (state == 0) {  // not even the estimate in time: the pixels as they are
      bare.resize(std::size_t(r.w * r.h * S * S));
      for (int y = 0; y < r.h * S; ++y)
        for (int x = 0; x < r.w * S; ++x)
          bare[std::size_t(y * r.w * S + x)] = pic.from[std::size_t((r.y + y / S) * w + r.x + x / S)] | 255u << 24;
    }
    const auto& p = state == 2 ? t.piece->done : state == 1 ? t.piece->quick : bare;
    // Where nothing near has changed since the first proper picture, keep to that one: cleaned anew it would
    // differ by a shade, and the wall behind a moving figure would seem to crawl.
    const auto now = surroundings(r);
    constexpr int N = T + 2 * kNear;
    int differ = 0;
    std::vector<uint8_t> other(std::size_t(N * N), t.base.empty());
    if (!t.base.empty())
      for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x)
          if (now[std::size_t(y * N + x)] != t.base_from[std::size_t(y * N + x)]) {
            ++differ;
            for (int v = std::max(0, y - kNear); v <= std::min(N - 1, y + kNear); ++v)
              for (int u = std::max(0, x - kNear); u <= std::min(N - 1, x + kNear); ++u) other[std::size_t(v * N + u)] = 1;
          }
    const bool anew = t.base.empty() || differ * 5 > N * N * 3;
    for (int y = 0; y < r.h; ++y)
      for (int x = 0; x < r.w; ++x) put(x, y, anew || other[std::size_t((y + kNear) * N + x + kNear)] ? p : t.base);
    if (anew && state == 2) t.base = p, t.base_from = now;
  }
}

const uint32_t* Cleaner::sprite(const uint32_t* argb, int w, int h, uint64_t& version) {
  const uint64_t key = hash(argb, w, w, h, 0x5b7e);
  PieceRef p;
  int state = 0;
  {
    std::lock_guard lock(mutex_);
    ++tick_;
    p = piece(key);
    trim();
    state = p->state;
    if (state < 2 && !p->queued) {
      auto job = std::make_shared<Job>();
      job->w = w, job->h = h;
      job->from.assign(argb, argb + w * h);
      job->parts.push_back({p, 0, 0, w, h});
      add(std::move(job));
      wake_.notify_all();
    }
  }
  version = key * 2 + uint64_t(state == 2);
  return state == 2 ? p->done.data() : state == 1 ? p->quick.data() : nullptr;
}

}  // namespace afu::undither
