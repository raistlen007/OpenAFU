// SPDX-License-Identifier: GPL-3.0-or-later
#include "log_file.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>
#include <set>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <io.h>
#else
#include <sys/utsname.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <sys/sysctl.h>
#endif

#include "afu/dos/game_files.h"

namespace afu::platform {

namespace fs = std::filesystem;

namespace {

constexpr const char* kClosed = "OpenAFU closed normally";
constexpr const char* kStarted = "started: ";  // (logs of versions before this one have no such line)

struct Log {
  std::mutex lock;
  std::FILE* file = nullptr;
  std::set<std::string> told;
  bool fatal = false;
};
Log& log() {
  static Log* l = new Log;  // never freed: a thread may outlive main
  return *l;
}
#ifdef _WIN32
std::atomic<HANDLE> g_raw{INVALID_HANDLE_VALUE};
#else
std::atomic<int> g_raw{-1};
#endif

// The log before this one gets a name of its own. What it ended with is told in `note`.
bool keep_previous(const fs::path& file, std::string& note) {
  std::error_code ec;
  if (!fs::is_regular_file(file, ec)) return true;
  std::string head(4096, '\0'), tail(256, '\0');
  {
    std::ifstream in(file, std::ios::binary);
    in.read(head.data(), std::streamsize(head.size()));
    head.resize(std::size_t(in.gcount()));
    in.clear();
    in.seekg(0, std::ios::end);
    const auto size = std::streamoff(in.tellg());
    in.seekg(std::max<std::streamoff>(0, size - std::streamoff(tail.size())));
    in.read(tail.data(), std::streamsize(tail.size()));
    tail.resize(std::size_t(in.gcount()));
  }
  const bool crashed = head.find(kStarted) != head.npos && tail.find(kClosed) == tail.npos;
  const fs::path kept = file.parent_path() / (crashed ? "openafu-crash.log" : "openafu-previous.log");
  fs::rename(file, kept, ec);
  if (ec) {  // (Windows, while another OpenAFU writes it: that one's log is left alone)
    note = "openafu.log could not be put aside (" + ec.message() + "): is OpenAFU running twice?";
    return false;
  }
  if (crashed) note = "the run before this one did not end normally; its log is openafu-crash.log";
  return true;
}

#ifdef __APPLE__
std::string sysctl_text(const char* name) {
  char b[256] = {};
  std::size_t n = sizeof b - 1;
  return sysctlbyname(name, b, &n, nullptr, 0) == 0 ? std::string(b) : std::string();
}
#endif

std::string system_text() {
  std::string os, cpu;
#ifdef _WIN32
  using GetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);  // (GetVersionEx tells programs an old version)
  OSVERSIONINFOW v{};
  v.dwOSVersionInfoSize = sizeof v;
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  const auto get = ntdll ? reinterpret_cast<GetVersionFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion"))) : nullptr;
  os = "Windows";
  if (get && get(&v) == 0)
    os += " " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + "." + std::to_string(v.dwBuildNumber);
  // (Wine's own version, where the program runs in Wine or Proton)
  using WineFn = const char*(__cdecl*)();
  if (const auto wine = ntdll ? reinterpret_cast<WineFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "wine_get_version"))) : nullptr)
    os += std::string(" (Wine ") + wine() + ")";
  char name[128] = {};
  DWORD size = sizeof name;
  if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString",
                   RRF_RT_REG_SZ, nullptr, name, &size) == ERROR_SUCCESS) cpu = name;
#else
  utsname u{};
  uname(&u);
#ifdef __APPLE__
  os = "macOS " + sysctl_text("kern.osproductversion") + " (" + u.machine + ")";
  int translated = 0;
  std::size_t n = sizeof translated;
  if (sysctlbyname("sysctl.proc_translated", &translated, &n, nullptr, 0) == 0 && translated) os += " under Rosetta";
  cpu = sysctl_text("hw.model") + ", " + sysctl_text("machdep.cpu.brand_string");
#else
  std::ifstream release("/etc/os-release");
  for (std::string line; std::getline(release, line);)
    if (line.rfind("PRETTY_NAME=", 0) == 0) {
      os = line.substr(12);
      std::erase(os, '"');
    }
  os += std::string(os.empty() ? "" : ", ") + u.sysname + " " + u.release + " (" + u.machine + ")";
  std::ifstream info("/proc/cpuinfo");
  for (std::string line; cpu.empty() && std::getline(info, line);)
    if (line.rfind("model name", 0) == 0)
      if (const auto at = line.find(": "); at != line.npos) cpu = line.substr(at + 2);
#endif
#endif
  while (!cpu.empty() && cpu.back() == ' ') cpu.pop_back();
  return os + "; " + (cpu.empty() ? "processor unknown" : cpu) + ", " + std::to_string(SDL_GetNumLogicalCPUCores()) + " threads, " +
         std::to_string(SDL_GetSystemRAM()) + " MB memory";
}

void write(const std::string& text) {  // (the lock is held)
  if (!log().file) return;
  std::fputs((text + "\n").c_str(), log().file);
  std::fflush(log().file);
}

std::string stamp() {
  static const auto start = std::chrono::steady_clock::now();  // (SDL's own clock starts again when SDL ends)
  char b[32];
  std::snprintf(b, sizeof b, "%8.1f s  ", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
  return b;
}

}  // namespace

std::string path_text(const fs::path& p) {
  const auto u = p.u8string();
  return std::string(u.begin(), u.end());
}

bool log_open(const fs::path& folder, const std::string& title) {
  std::lock_guard<std::mutex> l(log().lock);
  if (log().file) return true;
  std::string note, trouble;
  fs::path file = folder / "openafu.log";
  if (!keep_previous(file, note)) file = folder / "openafu-2.log";
  log().file = dos::open_file(file, "w");
  if (!log().file) {
    trouble = "nothing can be written in " + path_text(folder) + " (" + std::strerror(errno) +
              "): settings and saved games cannot be kept there either";
    std::error_code ec;
    const fs::path temp = fs::temp_directory_path(ec);
    if (!ec) {
      file = temp / "openafu.log";
      keep_previous(file, note);
      log().file = dos::open_file(file, "w");
    }
  }
  if (!log().file) return false;
#ifdef _WIN32
  g_raw = reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(log().file)));
#else
  g_raw = fileno(log().file);
#endif
  stamp();  // (the times count from here)
  write(title);
  char when[64] = "?";
  const std::time_t now = std::time(nullptr);
  if (const std::tm* local = std::localtime(&now)) std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", local);
  write(kStarted + std::string(when));
  write("system: " + system_text());
  write("folder: " + path_text(folder));
  if (!note.empty()) write(note);
  if (!trouble.empty()) write(trouble);
  return true;
}

bool log_is_open() {
  std::lock_guard<std::mutex> l(log().lock);
  return log().file != nullptr;
}

void log_line(const std::string& text) {
  std::lock_guard<std::mutex> l(log().lock);
  if (text.rfind("FATAL", 0) == 0) log().fatal = true;
  write(stamp() + text);
}

void log_plain(const std::string& text) {
  std::lock_guard<std::mutex> l(log().lock);
  write(text);
}

void log_once(const std::string& text) {
  {
    std::lock_guard<std::mutex> l(log().lock);
    if (log().told.size() >= 500 || !log().told.insert(text).second) return;
  }
  SDL_Log("%s", text.c_str());
}

void log_close() {
  if (!log().fatal) log_line(kClosed);
}

void log_raw(const char* text) {
#ifdef _WIN32
  DWORD done = 0;
  if (const HANDLE h = g_raw; h != INVALID_HANDLE_VALUE) WriteFile(h, text, DWORD(std::strlen(text)), &done, nullptr);
#else
  if (const int fd = g_raw; fd >= 0)
    for (std::size_t n = std::strlen(text); n;) {
      const auto k = ::write(fd, text, n);
      if (k <= 0) break;
      text += k, n -= std::size_t(k);
    }
#endif
}

bool write_settings(const fs::path& ini, const std::string& text) {
  errno = 0;
  std::ofstream out(ini);
  out << text;
  out.close();
  if (out) return true;
  const int why = errno;
  log_line("the settings could not be written to " + path_text(ini) + (why ? std::string(" (") + std::strerror(why) + ")" : ""));
  return false;
}

}  // namespace afu::platform
