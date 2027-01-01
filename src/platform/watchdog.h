// Sweep tools (docs/agent-notes/sweep-plan.md, Phase 0.2): backtraces and a freeze watchdog for
// the game (openafu). Not part of the original game.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

namespace afu::platform {

// "function+0x12 <- function+0x40 <- ..." for the calling thread (skip: frames left out at the top).
std::string backtrace_here(int skip = 1);
// The same for another thread (a native thread handle): suspended while it is read.
std::string backtrace_thread(void* thread_handle);
// The calling thread's native handle (duplicated, usable from any thread).
void* current_thread_handle();
// From now on a crash (an access to wrong memory, an uncaught C++ exception, abort(), a full stack) is written to
// openafu.log with its stack before the program ends as it would have: "CRASH ...". Called once, on the main thread.
void install_crash_log();

// The main loop beats once per frame with the game clock and whether a script runs. A watchdog
// thread writes FREEZE (with both threads' stacks) when no frame finished for 5 s, or a script runs
// and the clock has not moved for 10 s while frames go on. `on_freeze` is called once per freeze.
class Watchdog {
 public:
  using Report = std::function<void(const std::string& what)>;
  Watchdog(Report on_freeze, void* main_thread, void* runner_thread);
  ~Watchdog();
  void beat(std::int32_t clock, bool script_busy, bool paused) {
    frames_.fetch_add(1, std::memory_order_relaxed);
    clock_.store(clock, std::memory_order_relaxed);
    busy_.store(script_busy, std::memory_order_relaxed);
    paused_.store(paused, std::memory_order_relaxed);
  }
  // A long wait the main loop does on purpose (loading, a film): no freeze is reported meanwhile.
  void hold(bool on) { hold_.store(on, std::memory_order_relaxed); }

 private:
  void run();
  Report on_freeze_;
  void* main_;
  void* runner_;
  std::atomic<std::uint64_t> frames_{0};
  std::atomic<std::int32_t> clock_{0};
  std::atomic<bool> busy_{false}, paused_{false}, hold_{false}, quit_{false};
  std::thread thread_;
};

}  // namespace afu::platform
