// SPDX-License-Identifier: GPL-3.0-or-later
// openafu.log: what happened, for bug reports. Opened once, at the start of the program, and written line by
// line, so that it is complete up to the moment of a crash. The log before this one is kept beside it:
// openafu-previous.log, or openafu-crash.log when that run did not end by itself (a crash, a freeze the player
// ended, the computer going off).
#pragma once
#include <filesystem>
#include <string>

namespace afu::platform {

// Opens openafu.log in `folder` (if nothing can be written there, in the system's folder for temporary files) and
// writes `title` and what computer this is. False if no log could be opened at all.
bool log_open(const std::filesystem::path& folder, const std::string& title);
bool log_is_open();
void log_line(const std::string& text);   // with the time: "    12.3 s  text"
void log_plain(const std::string& text);  // without
// For what can go wrong again with every picture or sound: only the first time. Goes through SDL's log, so the
// tools without an openafu.log show it too.
void log_once(const std::string& text);
// The last line of a run that ended by itself (left out after a FATAL line: that log is kept as a crash's is).
void log_close();

// For the crash handlers: straight to the file, without locks or memory of its own.
void log_raw(const char* text);

// The settings' lines into openafu.ini. False if it could not be written (and the log says so).
bool write_settings(const std::filesystem::path& ini, const std::string& text);

// Any path as UTF-8, for the log.
std::string path_text(const std::filesystem::path& p);

}  // namespace afu::platform
