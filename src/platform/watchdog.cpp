// Sweep tools: backtraces (DbgHelp, names from the PDB next to the program when there is one, else
// module offsets) and the freeze watchdog. See watchdog.h.
#include "watchdog.h"

#include <atomic>
#include <chrono>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <mutex>

#include "log_file.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#else
#include <pthread.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/ucontext.h>
#endif
#if __has_include(<execinfo.h>)
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#define AFU_BACKTRACE 1
#endif
#endif

namespace afu::platform {

#ifdef _WIN32
namespace {
std::mutex g_sym;  // DbgHelp is single-threaded
bool g_sym_ready = false;

void sym_init() {
  if (g_sym_ready) return;
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
  SymInitialize(GetCurrentProcess(), nullptr, TRUE);
  g_sym_ready = true;
}

std::string name_of(DWORD64 addr) {
  alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
  auto* s = reinterpret_cast<SYMBOL_INFO*>(buf);
  s->SizeOfStruct = sizeof(SYMBOL_INFO);
  s->MaxNameLen = 255;
  DWORD64 disp = 0;
  char out[400];
  if (SymFromAddr(GetCurrentProcess(), addr, &disp, s)) {
    IMAGEHLP_LINE64 line{};
    line.SizeOfStruct = sizeof line;
    DWORD ld = 0;
    if (SymGetLineFromAddr64(GetCurrentProcess(), addr, &ld, &line)) {
      const char* f = line.FileName;
      for (const char* p = f; *p; ++p)
        if (*p == '\\' || *p == '/') f = p + 1;
      std::snprintf(out, sizeof out, "%s (%s:%lu)", s->Name, f, line.LineNumber);
    } else {
      std::snprintf(out, sizeof out, "%s+0x%llx", s->Name, static_cast<unsigned long long>(disp));
    }
    return out;
  }
  HMODULE m = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCSTR>(addr), &m);
  char mod[MAX_PATH] = "?";
  if (m) {
    GetModuleFileNameA(m, mod, MAX_PATH);
    char* b = mod;
    for (char* p = mod; *p; ++p)
      if (*p == '\\') b = p + 1;
    std::snprintf(out, sizeof out, "%s+0x%llx", b, static_cast<unsigned long long>(addr - reinterpret_cast<DWORD64>(m)));
  } else {
    std::snprintf(out, sizeof out, "0x%llx", static_cast<unsigned long long>(addr));
  }
  return out;
}

std::string walk(HANDLE thread, CONTEXT& c, int skip) {
  STACKFRAME64 f{};
  DWORD machine = IMAGE_FILE_MACHINE_AMD64;
  f.AddrPC.Offset = c.Rip;
  f.AddrFrame.Offset = c.Rbp;
  f.AddrStack.Offset = c.Rsp;
  f.AddrPC.Mode = f.AddrFrame.Mode = f.AddrStack.Mode = AddrModeFlat;
  std::string out;
  for (int n = 0; n < 40; ++n) {
    if (!StackWalk64(machine, GetCurrentProcess(), thread, &f, &c, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
      break;
    if (f.AddrPC.Offset == 0) break;
    if (n < skip) continue;
    if (!out.empty()) out += " <- ";
    out += name_of(f.AddrPC.Offset);
  }
  return out;
}
}  // namespace

std::string backtrace_here(int skip) {
  std::lock_guard<std::mutex> lk(g_sym);
  sym_init();
  CONTEXT c{};
  RtlCaptureContext(&c);
  return walk(GetCurrentThread(), c, skip);
}

std::string backtrace_thread(void* h) {
  if (!h) return "(no thread)";
  std::lock_guard<std::mutex> lk(g_sym);
  sym_init();
  HANDLE t = static_cast<HANDLE>(h);
  if (SuspendThread(t) == DWORD(-1)) return "(cannot suspend)";
  CONTEXT c{};
  c.ContextFlags = CONTEXT_FULL;
  std::string out = GetThreadContext(t, &c) ? walk(t, c, 0) : "(no context)";
  ResumeThread(t);
  return out;
}

void* current_thread_handle() {
  HANDLE h = nullptr;
  DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS);
  return h;
}
namespace {
// The last C++ exception thrown on this thread, and where: by the time nobody has caught it, its stack is gone.
struct Thrown {
  char what[400] = "";
  void* at[32] = {};
  int count = 0;
};
thread_local Thrown t_thrown;
std::atomic<bool> g_crashed{false};
constexpr DWORD kCppException = 0xE06D7363;

// The exception's text, if it is a std::exception: found through the list of types it can be caught as.
const char* what_of(const EXCEPTION_RECORD& r) {
  if (r.NumberParameters < 4 || !r.ExceptionInformation[1] || !r.ExceptionInformation[2]) return "a C++ exception";
  const auto base = r.ExceptionInformation[3];
  const auto at = [&](int offset) { return reinterpret_cast<const int*>(base + ULONG_PTR(unsigned(offset))); };
  const int* const list = at(reinterpret_cast<const int*>(r.ExceptionInformation[2])[3]);
  for (int k = 0; k < list[0]; ++k) {
    const int* const type = at(list[1 + k]);  // properties, type descriptor, place of this base in the object, ...
    const char* const name = reinterpret_cast<const char*>(at(type[1])) + 2 * sizeof(void*);
    if (std::strcmp(name, ".?AVexception@std@@") == 0)
      return reinterpret_cast<const std::exception*>(r.ExceptionInformation[1] + ULONG_PTR(type[2]))->what();
  }
  return "a C++ exception that is not a std::exception";
}

LONG CALLBACK note_thrown(EXCEPTION_POINTERS* e) {
  if (e->ExceptionRecord->ExceptionCode == kCppException) {
    std::snprintf(t_thrown.what, sizeof t_thrown.what, "%s", what_of(*e->ExceptionRecord));
    t_thrown.count = CaptureStackBackTrace(0, 32, t_thrown.at, nullptr);
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

// The stack is read by a thread of its own: the one that crashed may have no room left, and reading may hang.
void write_stack(const char* title, std::string (*read)(void*), void* arg) {
  struct Job { std::string (*read)(void*); void* arg; const char* title; };
  static Job job;
  job = {read, arg, title};
  const HANDLE t = CreateThread(nullptr, 0, [](void*) -> DWORD {
    const std::string s = job.read(job.arg);
    log_raw(job.title);
    log_raw(s.c_str());
    log_raw("\n");
    return 0;
  }, nullptr, 0, nullptr);
  if (!t) return;
  WaitForSingleObject(t, 10000);
  CloseHandle(t);
}

std::string thrown_stack(void* p) {
  const Thrown& t = *static_cast<Thrown*>(p);
  std::lock_guard<std::mutex> lk(g_sym);
  sym_init();
  std::string out;
  for (int n = 0; n < t.count; ++n) out += (n ? " <- " : "") + name_of(DWORD64(t.at[n]));
  return out;
}

struct Crashed { HANDLE thread; CONTEXT context; };
std::string crashed_stack(void* p) {
  auto& c = *static_cast<Crashed*>(p);
  std::lock_guard<std::mutex> lk(g_sym);
  sym_init();
  return walk(c.thread, c.context, 0);
}

void write_thrown() {
  if (!t_thrown.count) return;
  char b[500];
  std::snprintf(b, sizeof b, "  the last C++ exception on this thread: %s\n", t_thrown.what);
  log_raw(b);
  write_stack("  thrown at: ", thrown_stack, &t_thrown);
}

LONG WINAPI on_crash(EXCEPTION_POINTERS* e) {
  if (g_crashed.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;
  const EXCEPTION_RECORD& r = *e->ExceptionRecord;
  const char* name = r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION ? "access to wrong memory"
                     : r.ExceptionCode == EXCEPTION_STACK_OVERFLOW ? "the stack is full"
                     : r.ExceptionCode == EXCEPTION_ILLEGAL_INSTRUCTION ? "an instruction this processor does not have"
                     : r.ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO ? "division by zero"
                     : r.ExceptionCode == EXCEPTION_IN_PAGE_ERROR ? "a file in use could not be read"
                     : r.ExceptionCode == kCppException ? "a C++ exception nobody caught"
                                                        : "exception";
  char b[300];
  std::snprintf(b, sizeof b, "CRASH %s (0x%08lx) at %p", name, static_cast<unsigned long>(r.ExceptionCode), r.ExceptionAddress);
  log_raw(b);
  if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2) {
    std::snprintf(b, sizeof b, ", %s 0x%llx", r.ExceptionInformation[0] == 1 ? "writing" : r.ExceptionInformation[0] == 8 ? "running" : "reading",
                  static_cast<unsigned long long>(r.ExceptionInformation[1]));
    log_raw(b);
  }
  log_raw("\n");
  static Crashed c;
  c.thread = static_cast<HANDLE>(current_thread_handle());
  c.context = *e->ContextRecord;
  write_stack("  stack: ", crashed_stack, &c);
  if (r.ExceptionCode == kCppException) write_thrown();
  return EXCEPTION_CONTINUE_SEARCH;  // (Windows goes on as it would have)
}

void on_abort(const char* how) {
  if (g_crashed.exchange(true)) return;
  log_raw("CRASH ");
  log_raw(how);
  log_raw("\n");
  static Crashed c;
  c.thread = static_cast<HANDLE>(current_thread_handle());
  RtlCaptureContext(&c.context);
  write_stack("  stack: ", crashed_stack, &c);
  write_thrown();
}
}  // namespace

void install_crash_log() {
  AddVectoredExceptionHandler(0, note_thrown);
  SetUnhandledExceptionFilter(on_crash);
  ULONG room = 64 * 1024;  // (left for on_crash when the stack is full)
  SetThreadStackGuarantee(&room);
  std::signal(SIGABRT, [](int) { on_abort("the program gave up (abort)"); });
  std::set_terminate([] {
    on_abort("a C++ exception nobody caught");
    std::abort();
  });
#ifdef _MSC_VER
  _set_invalid_parameter_handler([](const wchar_t*, const wchar_t*, const wchar_t*, unsigned, std::uintptr_t) {
    on_abort("a library function got a wrong value");
    std::abort();
  });
  _set_purecall_handler([] {
    on_abort("a pure virtual function was called");
    std::abort();
  });
#endif
}
#else
namespace {
#ifdef AFU_BACKTRACE
// "function+0x12" where the program's own names are known, else "module+0x1234" (for addr2line or atos).
// For the crash handler it writes into `out` without taking memory (names stay as the compiler writes them).
void name_of(void* addr, char* out, std::size_t size) {
  Dl_info d{};
  if (!dladdr(addr, &d) || !d.dli_fname) {
    std::snprintf(out, size, "%p", addr);
    return;
  }
  const char* file = std::strrchr(d.dli_fname, '/');
  file = file ? file + 1 : d.dli_fname;
  const auto from = [&](const void* p) { return static_cast<unsigned long>(static_cast<const char*>(addr) - static_cast<const char*>(p)); };
  if (d.dli_sname) std::snprintf(out, size, "%s+0x%lx (%s+0x%lx)", d.dli_sname, from(d.dli_saddr), file, from(d.dli_fbase));
  else std::snprintf(out, size, "%s+0x%lx", file, from(d.dli_fbase));
}

std::string stack_text(void* const* at, int count, int skip) {
  std::string out;
  for (int n = skip; n < count; ++n) {
    char b[600];
    name_of(at[n], b, sizeof b);
    std::string s = b;
    if (const auto plus = s.find("+0x"); plus != s.npos && s[0] == '_') {
      int status = 0;
      if (char* plain = abi::__cxa_demangle(s.substr(0, plus).c_str(), nullptr, nullptr, &status)) {
        s = plain + s.substr(plus);
        std::free(plain);
      }
    }
    out += (out.empty() ? "" : " <- ") + s;
  }
  return out;
}

// Another thread's stack: that thread reads it itself, in a signal handler.
struct Asked {
  std::atomic<int> state{0};  // 1 asked, 2 answered
  void* at[40];
  int count = 0;
} g_asked;
void on_asked(int) {
  const int e = errno;
  int asked = 1;
  if (g_asked.state.compare_exchange_strong(asked, 3)) {
    g_asked.count = backtrace(g_asked.at, 40);
    g_asked.state = 2;
  }
  errno = e;
}
#endif

std::atomic<bool> g_crashed{false};
pthread_t g_main;

// Where the program was when a signal stopped it, where backtrace() leaves that out (macOS steps over the function
// that crashed when it called no other). Null elsewhere.
void* stopped_at([[maybe_unused]] void* context) {
#if defined(__APPLE__) && defined(__aarch64__)
  return context ? reinterpret_cast<void*>(arm_thread_state64_get_pc(static_cast<ucontext_t*>(context)->uc_mcontext->__ss)) : nullptr;
#else
  return nullptr;
#endif
}

void write_stack([[maybe_unused]] void* crashed = nullptr) {
#ifdef AFU_BACKTRACE
  void* at[48];
  const int count = backtrace(at, 48);
  log_raw("  stack: ");
  if (crashed) {
    char b[600];
    name_of(crashed, b, sizeof b);
    log_raw("at ");
    log_raw(b);
    log_raw("; ");
  }
  for (int n = 0; n < count; ++n) {
    char b[600];
    name_of(at[n], b, sizeof b);
    if (n) log_raw(" <- ");
    log_raw(b);
  }
  log_raw("\n");
#endif
}

void on_crash(int signal, siginfo_t* info, void* context) {
  std::signal(signal, SIG_DFL);  // (comes again as this handler returns: the system's own crash report follows)
  if (!g_crashed.exchange(true)) {
    std::signal(SIGALRM, SIG_DFL);
    alarm(10);  // (if even this hangs, the program still ends)
    const char* name = signal == SIGSEGV || signal == SIGBUS ? "access to wrong memory"
                       : signal == SIGILL ? "an instruction this processor does not have"
                       : signal == SIGFPE ? "division by zero"
                                          : "the program gave up (abort)";
    char b[200];
    std::snprintf(b, sizeof b, "CRASH %s (signal %d, address %p) on %s\n", name, signal, signal == SIGABRT ? nullptr : info->si_addr,
                  pthread_equal(pthread_self(), g_main) ? "the main thread" : "another thread");
    log_raw(b);
    write_stack(stopped_at(context));
    alarm(0);
  }
  if (signal == SIGABRT || info->si_code <= 0) raise(signal);  // (sent, not caused: it would not come again)
}

[[noreturn]] void on_terminate() {
  if (!g_crashed.exchange(true)) {
    log_raw("CRASH a C++ exception nobody caught: ");
    std::string what = "of an unknown type";
    if (const auto e = std::current_exception()) {
      try {
        std::rethrow_exception(e);
      } catch (const std::exception& x) {
        what = x.what();
      } catch (...) {
      }
    } else what = "(none; std::terminate)";
    log_raw(what.c_str());
    log_raw(pthread_equal(pthread_self(), g_main) ? " on the main thread\n" : " on another thread\n");
    write_stack();
  }
  std::abort();
}
}  // namespace

std::string backtrace_here([[maybe_unused]] int skip) {
#ifdef AFU_BACKTRACE
  void* at[48];
  return stack_text(at, backtrace(at, 48), skip);
#else
  return "(no backtrace)";
#endif
}

std::string backtrace_thread([[maybe_unused]] void* h) {
#ifdef AFU_BACKTRACE
  if (!h) return "(no thread)";
  static std::mutex one;
  std::lock_guard<std::mutex> lk(one);
  static const bool ready = [] {
    void* at[1];
    backtrace(at, 1);  // (the first call may load a library, which a signal handler must not)
    struct sigaction a{};
    a.sa_handler = on_asked;
    a.sa_flags = SA_RESTART;
    return sigaction(SIGUSR2, &a, nullptr) == 0;
  }();
  g_asked.state = 1;
  if (!ready || pthread_kill(reinterpret_cast<pthread_t>(h), SIGUSR2) != 0) return "(cannot be asked)";
  for (int k = 0; k < 100 && g_asked.state != 2; ++k) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  int asked = 1;
  if (g_asked.state != 2) return g_asked.state.compare_exchange_strong(asked, 0) ? "(no answer: the thread is inside the system)" : "(unfinished)";
  return stack_text(g_asked.at, g_asked.count, 2);  // (without the handler and the signal's own frame)
#else
  return "(no backtrace)";
#endif
}

void* current_thread_handle() { return reinterpret_cast<void*>(pthread_self()); }

void install_crash_log() {
  g_main = pthread_self();
#ifdef AFU_BACKTRACE
  void* at[1];
  backtrace(at, 1);  // (as above)
#endif
  static char room[128 * 1024];  // a stack of its own, for when the main thread's is full
  stack_t st{};
  st.ss_sp = room;
  st.ss_size = sizeof room;
  sigaltstack(&st, nullptr);
  struct sigaction a{};
  a.sa_sigaction = on_crash;
  a.sa_flags = SA_SIGINFO | SA_ONSTACK;
  for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(s, &a, nullptr);
  std::set_terminate(on_terminate);
}
#endif

Watchdog::Watchdog(Report on_freeze, void* main_thread, void* runner_thread)
    : on_freeze_(std::move(on_freeze)), main_(main_thread), runner_(runner_thread) {
  thread_ = std::thread([this] { run(); });
}

Watchdog::~Watchdog() {
  quit_ = true;
  if (thread_.joinable()) thread_.join();
}

void Watchdog::run() {
  using clk = std::chrono::steady_clock;
  std::uint64_t last_frames = frames_.load();
  std::int32_t last_clock = clock_.load();
  auto frame_at = clk::now(), clock_at = clk::now();
  bool frame_reported = false, clock_reported = false;
  while (!quit_) {
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    const auto now = clk::now();
    const std::uint64_t f = frames_.load();
    const std::int32_t c = clock_.load();
    if (f != last_frames || hold_) {
      if (frame_reported)
        on_freeze_("the main loop goes on after " + std::to_string(std::chrono::duration_cast<std::chrono::seconds>(now - frame_at).count()) + " s");
      last_frames = f;
      frame_at = now;
      frame_reported = false;
    }
    if (c != last_clock || !busy_ || paused_ || hold_) {
      last_clock = c;
      clock_at = now;
      clock_reported = false;
    }
    if (!frame_reported && now - frame_at > std::chrono::seconds(5)) {
      frame_reported = true;
      on_freeze_("FREEZE main loop: no frame for 5 s; main: " + backtrace_thread(main_) +
                 (busy_ ? "; script: " + backtrace_thread(runner_) : std::string()));
    }
    if (!clock_reported && !frame_reported && now - clock_at > std::chrono::seconds(10)) {
      clock_reported = true;
      on_freeze_("FREEZE script busy and the clock stopped for 10 s; script: " + backtrace_thread(runner_));
    }
  }
}

}  // namespace afu::platform
