// SPDX-License-Identifier: GPL-3.0-or-later
// openafu.log when things go wrong: this program starts itself, crashes in several ways, and reads what was written.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>

#include "log_file.h"
#include "watchdog.h"

#ifdef _WIN32
#include <crtdbg.h>
#include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace afu::platform;

#ifdef _MSC_VER
#define AFU_NOINLINE __declspec(noinline)
#else
#define AFU_NOINLINE __attribute__((noinline))
#endif

// (not inside a namespace without a name, so that the stacks can show their names)
volatile int afu_test_sink = 0;
int* volatile afu_test_nowhere = nullptr;
AFU_NOINLINE void afu_test_wrong_memory() { *afu_test_nowhere = 1; }
AFU_NOINLINE void afu_test_throws() { throw std::runtime_error("the test's own trouble"); }
AFU_NOINLINE int afu_test_full_stack(int n) {
  volatile char room[4096] = {};
  room[n % 4096] = char(n);
  return n < 0 ? 0 : afu_test_full_stack(n + 1) + room[n % 4096];
}
AFU_NOINLINE void afu_test_stands_still() {
  for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(7); std::chrono::steady_clock::now() < until;)
    afu_test_sink = afu_test_sink + 1;
}

namespace {

int run(const std::string& how, const fs::path& folder) {
#ifdef _WIN32
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // (no window that waits for a click)
#ifdef _MSC_VER
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
#endif
  if (!log_open(folder, "crash test " + how)) return 9;
  install_crash_log();
  log_line("about to: " + how);
  if (how == "memory") afu_test_wrong_memory();
  if (how == "throw") afu_test_throws();
  if (how == "thread") std::thread(afu_test_throws).join();
  if (how == "abort") std::abort();
  if (how == "stack") afu_test_sink = afu_test_full_stack(1);
  if (how == "freeze") {
    Watchdog dog([](const std::string& t) { log_line(t); }, current_thread_handle(), nullptr);
    dog.beat(1, false, false);
    afu_test_stands_still();
    for (int k = 0; k < 8; ++k) {
      dog.beat(k, false, false);
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  }
  log_close();
  return 0;
}

std::string text_of(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

int failures = 0;
void expect(bool ok, const std::string& what, const std::string& log) {
  if (ok) return;
  ++failures;
  std::printf("FAILED %s\n---- the log:\n%s----\n", what.c_str(), log.c_str());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3) return run(argv[1], fs::u8path(argv[2]));
  const fs::path folder = fs::temp_directory_path() / ("openafu-crash-log-tests-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
  fs::create_directories(folder);
  const fs::path log = folder / "openafu.log";
  auto start = [&](const std::string& how) {
    std::string command = "\"" + fs::absolute(argv[0]).string() + "\" " + how + " \"" + folder.string() + "\"";
#ifdef _WIN32
    command = "\"" + command + "\"";  // (cmd takes the outer ones off)
#endif
    const int rc = std::system(command.c_str());
    return std::pair{rc, text_of(log)};
  };
  auto has = [](const std::string& t, const char* s) { return t.find(s) != t.npos; };

  for (const char* how : {"memory", "throw", "thread", "abort", "stack"}) {
    const auto [rc, t] = start(how);
    std::printf("%s: %d\n%s\n", how, rc, t.c_str());
    expect(rc != 0, std::string(how) + ": still ends as a crash", t);
    expect(has(t, "system: ") && has(t, "started: "), std::string(how) + ": says what computer", t);
    expect(has(t, "CRASH ") && has(t, "  stack: "), std::string(how) + ": the crash and its stack", t);
    expect(!has(t, "closed normally"), std::string(how) + ": not a normal end", t);
  }
  const auto memory = start("memory").second;
#if defined(_WIN32) || defined(__APPLE__) || defined(__GLIBC__)
  expect(has(memory, "afu_test_wrong_memory"), "memory: the stack has the function's name", memory);
#endif
  const auto thrown = start("throw").second;
  expect(has(thrown, "the test's own trouble"), "throw: the exception's text", thrown);
  const auto other = start("thread").second;
  expect(has(other, "the test's own trouble"), "thread: the exception's text", other);

  // the next run keeps the crash's log; a normal end is kept apart from it
  const auto fine = start("nothing").second;
  expect(has(fine, "did not end normally") && has(fine, "closed normally"), "the next run tells of the crash", fine);
  expect(text_of(folder / "openafu-crash.log") == other, "the crash's log is kept", text_of(folder / "openafu-crash.log"));
  const auto again = start("nothing").second;
  expect(!has(again, "did not end normally"), "nothing to tell after a normal end", again);
  expect(text_of(folder / "openafu-previous.log") == fine, "the previous log is kept", text_of(folder / "openafu-previous.log"));
  expect(text_of(folder / "openafu-crash.log") == other, "the crash's log is still there", text_of(folder / "openafu-crash.log"));

  const auto frozen = start("freeze").second;
  std::printf("freeze:\n%s\n", frozen.c_str());
  expect(has(frozen, "FREEZE main loop") && has(frozen, "goes on after"), "a freeze and its end", frozen);
#if defined(_WIN32) || defined(__APPLE__) || defined(__GLIBC__)
  expect(has(frozen, "afu_test_stands_still"), "freeze: where it stands", frozen);
#endif

  // a folder that is not there: the log goes to the system's folder for temporary files, and says why
  {
    std::error_code ec;
    fs::remove(fs::temp_directory_path() / "openafu.log", ec);
    const std::string command = "\"" + fs::absolute(argv[0]).string() + "\" nothing \"" + (folder / "not there").string() + "\"";
#ifdef _WIN32
    std::system(("\"" + command + "\"").c_str());
#else
    (void)!std::system(command.c_str());
#endif
    const auto t = text_of(fs::temp_directory_path() / "openafu.log");
    expect(has(t, "nothing can be written in"), "no place for the log", t);
    fs::remove(fs::temp_directory_path() / "openafu.log", ec);
  }
  std::error_code ec;
  fs::remove_all(folder, ec);
  std::printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
