// SPDX-License-Identifier: GPL-3.0-or-later
// The player's own copy of the game, read where it is: an installed DOS folder, a CD drive or
// folder copy of the CD, a CD image (.cue/.bin/.iso, Nero's .nrg, GOG's .gog/.inst/.dat), or any
// mix of them in one folder (GOG and Steam ship an installed folder plus a CD image). Nothing is unpacked to
// disk: CD images are read in place (ISO 9660), and the program files are taken out of the CD's
// install archive (STTNGINS.ZIP) into memory. The game itself reads its data from the CD's
// STTNG.ZIP, as a "minimal" install of the original does.
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace afu::dos {

// An open file: on disk (writable if opened so), inside a CD image, or in memory.
class File {
 public:
  virtual ~File() = default;
  virtual size_t read(void* out, size_t n) = 0;
  virtual size_t write(const void*, size_t) { return 0; }
  virtual void seek(int64_t pos) = 0;
  virtual int64_t tell() const = 0;
  virtual int64_t size() const = 0;
};

class DiskFile : public File {
 public:
  DiskFile(std::FILE* f) : f_(f) {}
  ~DiskFile() override { if (f_) std::fclose(f_); }
  size_t read(void* out, size_t n) override { return std::fread(out, 1, n, f_); }
  size_t write(const void* in, size_t n) override { return std::fwrite(in, 1, n, f_); }
  void seek(int64_t pos) override;
  int64_t tell() const override;
  int64_t size() const override;
 private:
  std::FILE* f_;
};

class GameFiles {
 public:
  // Looks at what the player picked (a folder, a CD drive, or a CD image or cue file) and
  // finds the game in it. On failure returns nullptr and says why in `report`; on success
  // `report` says what was found.
  static std::shared_ptr<GameFiles> detect(const std::filesystem::path& picked, std::string& report);
  // Developer layout: STTNG.OVL given directly, data folders searched in order.
  static std::shared_ptr<GameFiles> from_folders(const std::filesystem::path& program,
                                                 const std::vector<std::filesystem::path>& folders);

  // STTNG.OVL, the protected-mode game program.
  std::vector<uint8_t> program() const;
  // Opens a game file by its relative DOS name (any case, '\' or '/'); nullptr if there is none.
  std::unique_ptr<File> open(const std::string& name) const;
  bool exists(const std::string& name) const;
  // Names (lower case, '/'-separated, relative) and sizes of the files in a folder ("" = top).
  std::vector<std::pair<std::string, int64_t>> list(const std::string& folder) const;
  // A data file as the game itself finds it (ResourceOpen 0x1636c / ZipFind): a loose file of that name
  // (installed folder or CD) before the copy inside the CD's STTNG.ZIP. Whole file; nullopt if there is
  // none. Safe to call from several threads.
  std::optional<std::vector<uint8_t>> resource(const std::string& name) const;
  std::vector<std::string> resource_names() const;
  // A short description of where the game was found, for the log and the settings screen.
  const std::string& description() const { return description_; }

  struct Image;  // a CD image being read in place (internal)

 private:
  struct Entry {
    int kind = 0;                          // 0 disk, 1 CD image, 2 memory
    std::filesystem::path path;            // disk
    std::shared_ptr<Image> image;          // CD image
    uint32_t extent = 0;                   // CD image: first sector
    std::shared_ptr<const std::vector<uint8_t>> data;  // memory
    int64_t size = 0;
  };
  // Adds the files of a source; files already present win (earlier sources have priority).
  void add_folder(const std::filesystem::path& folder);
  bool add_image(const std::filesystem::path& file, std::string& why);
  bool add_install_archive();  // the program files out of STTNGINS.ZIP, if it is among the files
  // Some CD releases have no STTNG.DIR next to STTNG.ZIP; the game reads the archive's list from
  // it, so make it (in memory) from the archive itself. True if made.
  bool add_zip_directory(const std::string& zip, const std::string& dir);
  std::vector<uint8_t> read_all(const Entry& e) const;
  static std::string key(const std::string& dos_name);

  struct Member { uint32_t local = 0, csize = 0, usize = 0; uint16_t method = 0; };
  void index_data_archive() const;  // STTNG.ZIP's directory, read on first use

  std::map<std::string, Entry> files_;  // key: lower-case relative path with '/'
  mutable std::mutex mu_;
  mutable bool indexed_ = false;
  mutable std::unordered_map<std::string, Member> members_;  // STTNG.ZIP: lower-case name -> where
  std::string description_;
};

// What goes wrong while the game's files are read (a CD image that is cut off, a disc taken out, damaged data)
// is told here, each time it happens, with the file's name. May be called from any thread.
void set_problem_log(std::function<void(const std::string& what)> log);

// fopen for any path (Unicode folder names on Windows).
std::FILE* open_file(const std::filesystem::path& p, const char* mode);

// Raw DEFLATE (RFC 1951) decompression. Returns false on damaged data.
bool inflate(const uint8_t* in, size_t in_size, std::vector<uint8_t>& out, size_t expected_size);

}  // namespace afu::dos
