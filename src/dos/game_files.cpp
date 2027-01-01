// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/dos/game_files.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <functional>
#include <sstream>

namespace afu::dos {

namespace fs = std::filesystem;

namespace {
std::function<void(const std::string&)>& problem_log() {
  static auto* f = new std::function<void(const std::string&)>;
  return *f;
}
void problem(const std::string& what) {
  if (problem_log()) problem_log()(what);
}
}  // namespace

void set_problem_log(std::function<void(const std::string&)> log) { problem_log() = std::move(log); }

std::FILE* open_file(const fs::path& p, const char* mode) {
#ifdef _WIN32
  std::wstring m(mode, mode + std::strlen(mode));
  return _wfopen(p.wstring().c_str(), m.c_str());
#else
  return std::fopen(p.string().c_str(), mode);
#endif
}

namespace {

std::string lower(std::string s) {
  for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string utf8(const fs::path& p) {
  auto u = p.u8string();
  return std::string(u.begin(), u.end());
}

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

}  // namespace

// ---------------------------------------------------------------- disk files

void DiskFile::seek(int64_t pos) {
#ifdef _WIN32
  _fseeki64(f_, pos, SEEK_SET);
#else
  fseeko(f_, pos, SEEK_SET);
#endif
}
int64_t DiskFile::tell() const {
#ifdef _WIN32
  return _ftelli64(f_);
#else
  return ftello(f_);
#endif
}
int64_t DiskFile::size() const {
  const int64_t here = tell();
#ifdef _WIN32
  _fseeki64(f_, 0, SEEK_END);
  const int64_t end = _ftelli64(f_);
  _fseeki64(f_, here, SEEK_SET);
#else
  fseeko(f_, 0, SEEK_END);
  const int64_t end = ftello(f_);
  fseeko(f_, here, SEEK_SET);
#endif
  return end;
}

// ---------------------------------------------------------------- CD images (ISO 9660)

// A data track in a CD image file: 2048-byte sectors (.iso), or 2352-byte raw sectors with
// a 16-byte (mode 1) or 24-byte (mode 2) header before the 2048 bytes of data.
struct GameFiles::Image {
  std::FILE* f = nullptr;
  int64_t base = 0;  // where the track's first sector is in the file (not 0 in some Nero images)
  uint32_t sector = 2048, header = 0;
  ~Image() { if (f) std::fclose(f); }
  bool read_sector(uint32_t lba, uint8_t* out) const {
    const int64_t at = base + int64_t(lba) * sector + header;
#ifdef _WIN32
    if (_fseeki64(f, at, SEEK_SET) != 0) return false;
#else
    if (fseeko(f, at, SEEK_SET) != 0) return false;
#endif
    return std::fread(out, 1, 2048, f) == 2048;
  }
};

namespace {

class ImageFile : public File {
 public:
  ImageFile(std::shared_ptr<GameFiles::Image> img, uint32_t extent, int64_t size) : img_(std::move(img)), extent_(extent), size_(size) {}
  size_t read(void* out, size_t n) override {
    size_t done = 0;
    auto* o = static_cast<uint8_t*>(out);
    while (done < n && pos_ < size_) {
      const uint32_t lba = extent_ + uint32_t(pos_ / 2048);
      if (lba != cached_) {
        if (!img_->read_sector(lba, buf_)) break;
        cached_ = lba;
      }
      const size_t off = size_t(pos_ % 2048);
      const size_t take = size_t(std::min<int64_t>({int64_t(2048 - off), int64_t(n - done), size_ - pos_}));
      std::memcpy(o + done, buf_ + off, take);
      done += take;
      pos_ += int64_t(take);
    }
    return done;
  }
  void seek(int64_t pos) override { pos_ = std::max<int64_t>(0, pos); }
  int64_t tell() const override { return pos_; }
  int64_t size() const override { return size_; }

 private:
  std::shared_ptr<GameFiles::Image> img_;
  uint32_t extent_;
  int64_t size_, pos_ = 0;
  uint32_t cached_ = 0xffffffffu;
  uint8_t buf_[2048];
};

class MemoryFile : public File {
 public:
  explicit MemoryFile(std::shared_ptr<const std::vector<uint8_t>> d) : d_(std::move(d)) {}
  size_t read(void* out, size_t n) override {
    const size_t take = pos_ >= int64_t(d_->size()) ? 0 : std::min(n, size_t(int64_t(d_->size()) - pos_));
    std::memcpy(out, d_->data() + pos_, take);
    pos_ += int64_t(take);
    return take;
  }
  void seek(int64_t pos) override { pos_ = std::max<int64_t>(0, pos); }
  int64_t tell() const override { return pos_; }
  int64_t size() const override { return int64_t(d_->size()); }

 private:
  std::shared_ptr<const std::vector<uint8_t>> d_;
  int64_t pos_ = 0;
};

// The data file a cue sheet names (first FILE line), and its track mode.
bool parse_cue(const fs::path& cue, fs::path& data, uint32_t& sector, uint32_t& header) {
  std::ifstream in(cue);
  std::string line, file;
  bool have_track = false;
  sector = 2352;
  header = 16;
  while (std::getline(in, line)) {
    std::string l = line;
    while (!l.empty() && (l[0] == ' ' || l[0] == '\t')) l.erase(0, 1);
    std::string u = l;
    for (auto& c : u) c = char(std::toupper(static_cast<unsigned char>(c)));
    if (u.rfind("FILE", 0) == 0 && file.empty()) {
      auto a = l.find('"'), b = l.rfind('"');
      if (a != std::string::npos && b > a) file = l.substr(a + 1, b - a - 1);
      else {
        std::istringstream s(l.substr(4));
        s >> file;
      }
    } else if (u.rfind("TRACK", 0) == 0 && !have_track) {
      have_track = true;
      if (u.find("MODE1/2048") != std::string::npos) { sector = 2048; header = 0; }
      else if (u.find("MODE2/2352") != std::string::npos) { sector = 2352; header = 24; }
      else if (u.find("MODE2/2336") != std::string::npos) { sector = 2336; header = 8; }
    }
  }
  if (file.empty()) return false;
  data = cue.parent_path() / fs::path(std::u8string(file.begin(), file.end()));
  if (!fs::exists(data)) {  // cue sheets often name the data file differently from what is on disk
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(cue.parent_path(), ec))
      if (lower(utf8(e.path().filename())) == lower(file)) { data = e.path(); break; }
  }
  return fs::exists(data);
}

// A Nero image (.nrg) is the disc's tracks one after another, then a list of chunks (big-endian: a name of four
// letters, the size, the data) that says where the tracks are, then where that list starts: "NERO" and 32 bits,
// or "NER5" and 64 bits since Nero 5.5. Finds the first data track: where its first sector is and, unless it is of
// an unknown kind, the sector size. False if the file is no Nero image, or has no data track.
bool nero_data_track(const fs::path& image, int64_t& base, uint32_t& sector) {
  std::FILE* opened = open_file(image, "rb");
  if (!opened) return false;
  DiskFile f(opened);
  const int64_t size = f.size();
  auto read = [&](int64_t at, uint8_t* out, size_t n) {
    if (at < 0 || at > size - int64_t(n)) return false;
    f.seek(at);
    return f.read(out, n) == n;
  };
  auto be32 = [](const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]); };
  auto be64 = [&](const uint8_t* p) { return uint64_t(be32(p)) << 32 | be32(p + 4); };
  uint8_t end[12];
  if (!read(size - 12, end, 12)) return false;
  uint64_t list = 0;
  if (std::memcmp(end, "NER5", 4) == 0) list = be64(end + 4);
  else if (std::memcmp(end + 4, "NERO", 4) == 0) list = be32(end + 8);
  else return false;
  if (list >= uint64_t(size)) return false;
  int64_t at = int64_t(list);
  for (int chunk = 0; chunk < 1000; ++chunk) {
    uint8_t head[8];
    if (!read(at, head, 8) || std::memcmp(head, "END!", 4) == 0) return false;
    const uint32_t n = be32(head + 4);
    const std::string id(reinterpret_cast<const char*>(head), 4);
    at += 8;
    // Track at once: where the track is, its length, its mode... Disc at once: 22 bytes about the disc, then for
    // each track its code (12 bytes), sector size, mode, where the gap before it, the track and its end are.
    const bool tao = id == "ETNF" || id == "ETN2", wide = id == "ETN2" || id == "DAOX";
    if (tao || id == "DAOI" || id == "DAOX") {
      const size_t first = tao ? 0 : 22, each = tao ? (wide ? 32 : 20) : (wide ? 42 : 30);
      if (n > 65536) return false;
      std::vector<uint8_t> d(n);
      if (!read(at, d.data(), n)) return false;
      for (size_t k = first; k + each <= n; k += each) {
        const uint8_t* t = &d[k];
        const uint8_t mode = tao ? t[wide ? 19 : 11] : t[14];
        if (mode == 7 || mode == 0x10) continue;  // sound
        const uint8_t* start = tao ? t : t + (wide ? 26 : 22);
        const uint64_t where = wide ? be64(start) : be32(start);
        if (where >= uint64_t(size)) return false;
        base = int64_t(where);
        switch (mode) {
          case 0: case 2: sector = 2048; break;
          case 3: sector = 2336; break;
          case 5: case 6: sector = 2352; break;
          case 0x0f: case 0x11: sector = 2448; break;  // raw, with the subchannels
          default: sector = tao ? 0 : uint32_t(t[12]) << 8 | t[13];
        }
        return true;
      }
    }
    at += n;
  }
  return false;
}

bool looks_like_cue(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  char buf[512] = {};
  in.read(buf, sizeof buf);
  std::string s(buf, size_t(in.gcount()));
  for (auto& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s.find("FILE") != std::string::npos && s.find("TRACK") != std::string::npos;
}

}  // namespace

bool GameFiles::add_image(const fs::path& file, std::string& why) {
  fs::path data = file;
  uint32_t sector = 0, header = 0;
  if (looks_like_cue(file)) {
    if (!parse_cue(file, data, sector, header)) { why = "the cue sheet names a file that is not there"; return false; }
  }
  auto img = std::make_shared<Image>();
  img->f = open_file(data, "rb");
  if (!img->f) { why = "cannot open " + utf8(data); return false; }
  std::vector<std::pair<uint32_t, uint32_t>> layouts = {{sector, header}, {2048, 0}, {2352, 16}, {2352, 24}, {2336, 8}};
  if (uint32_t size = 0; nero_data_track(data, img->base, size))
    layouts.insert(layouts.begin(), {{size, 0}, {size, 8}, {size, 16}, {size, 24}});
  // Find the ISO 9660 volume descriptor ("CD001" at sector 16) with the known layouts.
  uint8_t pvd[2048];
  bool found = false;
  for (auto [s, h] : layouts) {
    if (!s) continue;
    img->sector = s;
    img->header = h;
    if (img->read_sector(16, pvd) && pvd[0] == 1 && std::memcmp(pvd + 1, "CD001", 5) == 0) { found = true; break; }
  }
  if (!found) { why = "not a readable CD image"; return false; }

  // Walk the directory tree from the root record (at +156 of the primary volume descriptor).
  std::function<void(uint32_t, uint32_t, const std::string&, int)> walk = [&](uint32_t extent, uint32_t size, const std::string& prefix, int depth) {
    std::vector<uint8_t> dir(size_t((size + 2047) / 2048) * 2048);
    for (uint32_t k = 0; k < dir.size() / 2048; ++k)
      if (!img->read_sector(extent + k, dir.data() + k * 2048)) return;
    size_t at = 0;
    while (at < size) {
      const uint8_t len = dir[at];
      if (len == 0) { at = (at / 2048 + 1) * 2048; continue; }  // records do not cross sectors
      if (at + len > dir.size() || len < 34) break;
      const uint8_t* r = &dir[at];
      const uint32_t ext = le32(r + 2), sz = le32(r + 10);
      const bool is_dir = (r[25] & 2) != 0;
      const uint8_t nlen = r[32];
      std::string name(reinterpret_cast<const char*>(r + 33), nlen);
      at += len;
      if (nlen == 1 && (name[0] == 0 || name[0] == 1)) continue;  // "." and ".."
      if (auto semi = name.find(';'); semi != std::string::npos) name.resize(semi);
      if (!name.empty() && name.back() == '.') name.pop_back();
      const std::string k = prefix + lower(name);
      if (is_dir) {
        if (depth < 6) walk(ext, sz, k + "/", depth + 1);
      } else if (!files_.count(k)) {
        Entry e;
        e.kind = 1;
        e.image = img;
        e.extent = ext;
        e.size = sz;
        files_[k] = e;
      }
    }
  };
  walk(le32(pvd + 156 + 2), le32(pvd + 156 + 10), "", 0);
  return true;
}

// ---------------------------------------------------------------- folders

void GameFiles::add_folder(const fs::path& folder) {
  std::function<void(const fs::path&, const std::string&, int)> walk = [&](const fs::path& dir, const std::string& prefix, int depth) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
      const std::string k = prefix + lower(utf8(e.path().filename()));
      std::error_code ec2;
      if (e.is_directory(ec2)) {
        if (depth < 2) walk(e.path(), k + "/", depth + 1);
      } else if (!files_.count(k)) {
        Entry en;
        en.kind = 0;
        en.path = e.path();
        en.size = int64_t(e.file_size(ec2));
        files_[k] = en;
      }
    }
  };
  walk(folder, "", 0);
}

// ---------------------------------------------------------------- the install archive

bool GameFiles::add_install_archive() {
  auto it = files_.find("sttngins.zip");
  if (it == files_.end()) return false;
  const std::vector<uint8_t> zip = read_all(it->second);
  // End of central directory record: the last "PK\5\6".
  size_t eocd = std::string::npos;
  for (size_t i = zip.size() >= 22 ? zip.size() - 22 : 0; i + 4 <= zip.size(); --i) {
    if (le32(&zip[i]) == 0x06054b50) { eocd = i; break; }
    if (i == 0) break;
  }
  if (eocd == std::string::npos) return false;
  const uint16_t count = le16(&zip[eocd + 10]);
  size_t at = le32(&zip[eocd + 16]);
  for (uint16_t k = 0; k < count && at + 46 <= zip.size(); ++k) {
    if (le32(&zip[at]) != 0x02014b50) break;
    const uint16_t method = le16(&zip[at + 10]);
    const uint32_t csize = le32(&zip[at + 20]), usize = le32(&zip[at + 24]);
    const uint16_t nlen = le16(&zip[at + 28]), xlen = le16(&zip[at + 30]), clen = le16(&zip[at + 32]);
    const uint32_t local = le32(&zip[at + 42]);
    std::string name(reinterpret_cast<const char*>(&zip[at + 46]), nlen);
    at += 46 + nlen + xlen + clen;
    if (local + 30 > zip.size() || le32(&zip[local]) != 0x04034b50) continue;
    const size_t data = local + 30 + le16(&zip[local + 26]) + le16(&zip[local + 28]);
    if (data + csize > zip.size()) continue;
    auto out = std::make_shared<std::vector<uint8_t>>();
    if (method == 0) out->assign(zip.begin() + long(data), zip.begin() + long(data + csize));
    else if (method != 8 || !inflate(&zip[data], csize, *out, usize)) continue;
    const std::string kname = lower(name);
    if (files_.count(kname)) continue;  // an installed copy wins
    Entry e;
    e.kind = 2;
    e.data = out;
    e.size = int64_t(out->size());
    files_[kname] = e;
  }
  return true;
}

// STTNG.DIR as the CD has it: the zip's end-of-directory record without its signature (18 bytes),
// two bytes 0x53 0x00, the zip's central directory, then the whole end record (22 bytes). The game
// (lib\dounzip.cpp) reads its first 20 bytes and then the directory.
bool GameFiles::add_zip_directory(const std::string& zip, const std::string& dir) {
  if (!exists(zip) || exists(dir)) return false;
  auto f = open(zip);
  if (!f) return false;
  const int64_t size = f->size();
  const int64_t tail_size = std::min<int64_t>(size, 65536 + 22);
  std::vector<uint8_t> tail(static_cast<size_t>(tail_size));
  f->seek(size - tail_size);
  if (f->read(tail.data(), tail.size()) != tail.size()) return false;
  for (int64_t i = tail_size - 22; i >= 0; --i) {
    const uint8_t* r = &tail[size_t(i)];
    if (!(r[0] == 'P' && r[1] == 'K' && r[2] == 5 && r[3] == 6)) continue;
    const uint32_t cd_size = le32(r + 12), cd_offset = le32(r + 16);
    if (int64_t(cd_offset) + cd_size > size) continue;
    auto out = std::make_shared<std::vector<uint8_t>>();
    out->reserve(20 + cd_size + 22);
    out->insert(out->end(), r + 4, r + 22);
    out->push_back(0x53);
    out->push_back(0x00);
    out->resize(20 + cd_size);
    f->seek(cd_offset);
    if (f->read(out->data() + 20, cd_size) != cd_size) return false;
    out->insert(out->end(), r, r + 22);
    Entry e;
    e.kind = 2;
    e.data = out;
    e.size = int64_t(out->size());
    files_[key(dir)] = e;
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- finding the game

std::string GameFiles::key(const std::string& dos_name) {
  std::string n = dos_name;
  std::replace(n.begin(), n.end(), '\\', '/');
  if (n.size() > 1 && n[1] == ':') n = n.substr(2);
  while (n.rfind("./", 0) == 0) n = n.substr(2);
  while (!n.empty() && n[0] == '/') n = n.substr(1);
  return lower(n);
}

std::shared_ptr<GameFiles> GameFiles::detect(const fs::path& picked, std::string& report) {
  auto g = std::shared_ptr<GameFiles>(new GameFiles);
  std::error_code ec;
  std::vector<std::string> found;
  auto is_image_name = [](const fs::path& p) {
    const std::string e = lower(utf8(p.extension()));
    return e == ".cue" || e == ".iso" || e == ".bin" || e == ".img" || e == ".gog" || e == ".inst" || e == ".dat" || e == ".nrg";
  };
  std::string why;
  if (fs::is_regular_file(picked, ec)) {  // a CD image or cue sheet
    if (!g->add_image(picked, why)) { report = utf8(picked.filename()) + ": " + why; return nullptr; }
    found.push_back("CD image " + utf8(picked.filename()));
    g->add_folder(picked.parent_path());  // an installed game next to it (GOG, Steam)
  } else if (fs::is_directory(picked, ec)) {
    // Installed files first (they win over the CD's), then any CD image found here or one level down.
    g->add_folder(picked);
    found.push_back("folder " + utf8(picked));
    if (!g->exists("sttng.zip")) {
      std::vector<fs::path> candidates;
      std::function<void(const fs::path&, int)> scan = [&](const fs::path& dir, int depth) {
        std::error_code e2;
        for (const auto& e : fs::directory_iterator(dir, e2)) {
          std::error_code e3;
          if (e.is_directory(e3)) { if (depth < 2) scan(e.path(), depth + 1); }
          else if (is_image_name(e.path())) candidates.push_back(e.path());
        }
      };
      scan(picked, 0);
      // Cue sheets before data files, so the track mode is known.
      std::stable_sort(candidates.begin(), candidates.end(), [](const fs::path& a, const fs::path& b) {
        return looks_like_cue(a) > looks_like_cue(b);
      });
      for (const auto& c : candidates) {
        auto trial = std::shared_ptr<GameFiles>(new GameFiles);
        std::string w;
        if (!trial->add_image(c, w) || !trial->exists("sttng.zip")) continue;
        g->add_image(c, w);
        found.push_back("CD image " + utf8(c.filename()));
        break;
      }
    }
  } else {
    report = "nothing found at " + utf8(picked);
    return nullptr;
  }
  g->add_install_archive();
  const bool made_dir = g->add_zip_directory("sttng.zip", "sttng.dir");
  if (made_dir) found.push_back("STTNG.DIR made from STTNG.ZIP");
  // What the game needs: its program, and its data (the CD's STTNG.ZIP, or an unpacked copy).
  if (!g->exists("sttng.ovl")) { report = "STTNG.OVL (the game program) was not found there, nor the CD's STTNGINS.ZIP."; return nullptr; }
  const bool cd_data = g->exists("sttng.zip") && g->exists("sttng.dir");
  const bool unpacked = g->exists("bridge.rm") && g->exists("standard.pal");
  if (!cd_data && !unpacked) { report = "the game program is there, but not its data: the CD's STTNG.ZIP is missing. Pick the folder that also holds the CD image, or the CD drive."; return nullptr; }
  std::string d;
  for (const auto& f : found) d += (d.empty() ? "" : " + ") + f;
  g->description_ = d;
  report = d;
  return g;
}

std::shared_ptr<GameFiles> GameFiles::from_folders(const fs::path& program, const std::vector<fs::path>& folders) {
  auto g = std::shared_ptr<GameFiles>(new GameFiles);
  Entry e;
  e.kind = 0;
  e.path = program;
  std::error_code ec;
  e.size = int64_t(fs::file_size(program, ec));
  g->files_["sttng.ovl"] = e;
  for (const auto& f : folders) g->add_folder(f);
  g->add_install_archive();
  g->add_zip_directory("sttng.zip", "sttng.dir");
  g->description_ = "program " + utf8(program);
  return g;
}

// ---------------------------------------------------------------- access

bool GameFiles::exists(const std::string& name) const { return files_.count(key(name)) != 0; }

std::unique_ptr<File> GameFiles::open(const std::string& name) const {
  auto it = files_.find(key(name));
  if (it == files_.end()) return nullptr;
  const Entry& e = it->second;
  switch (e.kind) {
    case 0: {
      std::FILE* f = open_file(e.path, "rb");
      if (!f) return nullptr;
      return std::make_unique<DiskFile>(f);
    }
    case 1: return std::make_unique<ImageFile>(e.image, e.extent, e.size);
    default: return std::make_unique<MemoryFile>(e.data);
  }
}

std::vector<uint8_t> GameFiles::read_all(const Entry& e) const {
  std::vector<uint8_t> out(size_t(e.size));
  std::unique_ptr<File> f;
  if (e.kind == 0) { if (std::FILE* fp = open_file(e.path, "rb")) f = std::make_unique<DiskFile>(fp); }
  else if (e.kind == 1) f = std::make_unique<ImageFile>(e.image, e.extent, e.size);
  else return *e.data;
  const std::string name = e.kind == 0 ? utf8(e.path) : "a file on the CD image";
  if (!f) {
    problem(name + " cannot be opened");
    return {};
  }
  const size_t whole = out.size();
  out.resize(f->read(out.data(), whole));
  if (out.size() != whole) problem(name + ": only " + std::to_string(out.size()) + " of its " + std::to_string(whole) + " bytes could be read");
  return out;
}

std::vector<uint8_t> GameFiles::program() const {
  auto it = files_.find("sttng.ovl");
  if (it == files_.end()) return {};
  return read_all(it->second);
}

std::vector<std::pair<std::string, int64_t>> GameFiles::list(const std::string& folder) const {
  std::string pre = key(folder);
  if (pre == ".") pre.clear();
  if (!pre.empty() && pre.back() != '/') pre += '/';
  std::vector<std::pair<std::string, int64_t>> out;
  for (auto it = files_.lower_bound(pre); it != files_.end() && it->first.compare(0, pre.size(), pre) == 0; ++it) {
    const std::string rest = it->first.substr(pre.size());
    if (rest.find('/') == std::string::npos) out.emplace_back(rest, it->second.size);
  }
  return out;
}

// ---------------------------------------------------------------- the game's data archive

void GameFiles::index_data_archive() const {
  indexed_ = true;
  auto f = open("sttng.zip");
  if (!f) return;
  const int64_t size = f->size();
  const int64_t tail_size = std::min<int64_t>(size, 65536 + 22);
  std::vector<uint8_t> tail(static_cast<size_t>(tail_size));
  f->seek(size - tail_size);
  if (f->read(tail.data(), tail.size()) != tail.size()) return;
  for (int64_t i = tail_size - 22; i >= 0; --i) {
    const uint8_t* r = &tail[size_t(i)];
    if (!(r[0] == 'P' && r[1] == 'K' && r[2] == 5 && r[3] == 6)) continue;
    const uint32_t cd_size = le32(r + 12), cd_offset = le32(r + 16);
    if (int64_t(cd_offset) + cd_size > size) continue;
    std::vector<uint8_t> cd(cd_size);
    f->seek(cd_offset);
    if (f->read(cd.data(), cd.size()) != cd.size()) return;
    for (size_t at = 0; at + 46 <= cd.size() && le32(&cd[at]) == 0x02014b50;) {
      const uint16_t nlen = le16(&cd[at + 28]), xlen = le16(&cd[at + 30]), clen = le16(&cd[at + 32]);
      if (at + 46 + nlen > cd.size()) break;
      std::string name = lower(std::string(reinterpret_cast<const char*>(&cd[at + 46]), nlen));
      if (const auto k = name.find_last_of("/\\"); k != std::string::npos) name = name.substr(k + 1);
      Member m;
      m.method = le16(&cd[at + 10]);
      m.csize = le32(&cd[at + 20]);
      m.usize = le32(&cd[at + 24]);
      m.local = le32(&cd[at + 42]);
      if (!name.empty()) members_.try_emplace(name, m);  // the first of a name, as ZipFind
      at += 46 + size_t(nlen) + xlen + clen;
    }
    return;
  }
}

std::vector<std::string> GameFiles::resource_names() const {
  std::lock_guard<std::mutex> lock(mu_);
  if (!indexed_) index_data_archive();
  std::vector<std::string> names;
  for (const auto& [name, entry] : files_) if (name.find('/') == name.npos) names.push_back(name);
  for (const auto& [name, member] : members_) if (!files_.count(name)) names.push_back(name);
  std::sort(names.begin(), names.end());
  return names;
}

std::optional<std::vector<uint8_t>> GameFiles::resource(const std::string& name) const {
  std::lock_guard<std::mutex> lock(mu_);  // (CD images are read through one shared file)
  const std::string k = key(name);
  if (auto it = files_.find(k); it != files_.end()) return read_all(it->second);
  if (!indexed_) index_data_archive();
  std::string base = k;
  if (const auto s = base.find_last_of('/'); s != std::string::npos) base = base.substr(s + 1);
  const auto m = members_.find(base);
  if (m == members_.end()) return std::nullopt;
  const auto damaged = [&](const char* why) -> std::optional<std::vector<uint8_t>> {
    problem(base + " in STTNG.ZIP " + why);
    return std::nullopt;
  };
  auto f = open("sttng.zip");
  if (!f) return damaged("cannot be read: the archive cannot be opened");
  uint8_t h[30];
  f->seek(m->second.local);
  if (f->read(h, 30) != 30 || le32(h) != 0x04034b50) return damaged("is not where the archive's list says (the game copy is cut off or damaged)");
  f->seek(int64_t(m->second.local) + 30 + le16(h + 26) + le16(h + 28));
  std::vector<uint8_t> packed(m->second.csize);
  if (f->read(packed.data(), packed.size()) != packed.size()) return damaged("cannot be read to its end (the game copy is cut off, or the disc was taken out)");
  if (m->second.method == 0) return packed;
  std::vector<uint8_t> out;
  if (m->second.method != 8 || !inflate(packed.data(), packed.size(), out, m->second.usize)) return damaged("is damaged");
  return out;
}

// ---------------------------------------------------------------- DEFLATE

namespace {

struct BitReader {
  const uint8_t* p;
  size_t n, pos = 0;
  uint32_t bitbuf = 0;
  int bitcnt = 0;
  bool bad = false;
  int bits(int need) {
    while (bitcnt < need) {
      if (pos >= n) { bad = true; return 0; }
      bitbuf |= uint32_t(p[pos++]) << bitcnt;
      bitcnt += 8;
    }
    const int v = int(bitbuf & ((1u << need) - 1));
    bitbuf >>= need;
    bitcnt -= need;
    return v;
  }
};

struct Huffman {
  uint16_t count[16] = {};
  uint16_t symbol[320] = {};
  bool build(const uint8_t* lengths, int n) {
    std::fill(std::begin(count), std::end(count), 0);
    for (int s = 0; s < n; ++s) ++count[lengths[s]];
    if (count[0] == n) return true;
    int left = 1;
    for (int len = 1; len < 16; ++len) { left <<= 1; left -= count[len]; if (left < 0) return false; }
    uint16_t offs[16] = {};
    for (int len = 1; len < 15; ++len) offs[len + 1] = uint16_t(offs[len] + count[len]);
    for (int s = 0; s < n; ++s) if (lengths[s]) symbol[offs[lengths[s]]++] = uint16_t(s);
    return true;
  }
  int decode(BitReader& br) const {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; ++len) {
      code |= br.bits(1);
      if (br.bad) return -1;
      const int c = count[len];
      if (code - c < first) return symbol[index + (code - first)];
      index += c;
      first += c;
      first <<= 1;
      code <<= 1;
    }
    return -1;
  }
};

const uint16_t kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool codes(BitReader& br, std::vector<uint8_t>& out, const Huffman& lit, const Huffman& dist) {
  for (;;) {
    int sym = lit.decode(br);
    if (sym < 0) return false;
    if (sym < 256) { out.push_back(uint8_t(sym)); continue; }
    if (sym == 256) return true;
    sym -= 257;
    if (sym >= 29) return false;
    const int len = kLenBase[sym] + br.bits(kLenExtra[sym]);
    const int ds = dist.decode(br);
    if (ds < 0 || ds >= 30) return false;
    const size_t d = size_t(kDistBase[ds] + br.bits(kDistExtra[ds]));
    if (br.bad || d > out.size()) return false;
    const size_t from = out.size() - d;
    for (int k = 0; k < len; ++k) out.push_back(out[from + size_t(k)]);
  }
}

}  // namespace

bool inflate(const uint8_t* in, size_t in_size, std::vector<uint8_t>& out, size_t expected_size) {
  out.clear();
  out.reserve(expected_size);
  BitReader br{in, in_size};
  int last;
  do {
    last = br.bits(1);
    const int type = br.bits(2);
    if (br.bad) return false;
    if (type == 0) {  // stored
      br.bitbuf = 0;
      br.bitcnt = 0;
      if (br.pos + 4 > in_size) return false;
      const uint16_t len = le16(in + br.pos);
      br.pos += 4;
      if (br.pos + len > in_size) return false;
      out.insert(out.end(), in + br.pos, in + br.pos + len);
      br.pos += len;
    } else if (type == 1) {  // fixed codes
      static Huffman lit, dist;
      static bool ready = false;
      if (!ready) {
        uint8_t l[288];
        int s = 0;
        for (; s < 144; ++s) l[s] = 8;
        for (; s < 256; ++s) l[s] = 9;
        for (; s < 280; ++s) l[s] = 7;
        for (; s < 288; ++s) l[s] = 8;
        lit.build(l, 288);
        uint8_t d[30];
        std::fill(std::begin(d), std::end(d), uint8_t(5));
        dist.build(d, 30);
        ready = true;
      }
      if (!codes(br, out, lit, dist)) return false;
    } else if (type == 2) {  // dynamic codes
      const int nlen = br.bits(5) + 257, ndist = br.bits(5) + 1, ncode = br.bits(4) + 4;
      static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
      uint8_t lengths[320] = {};
      for (int k = 0; k < ncode; ++k) lengths[order[k]] = uint8_t(br.bits(3));
      Huffman lencode;
      if (br.bad || !lencode.build(lengths, 19)) return false;
      int idx = 0;
      while (idx < nlen + ndist) {
        int sym = lencode.decode(br);
        if (sym < 0) return false;
        if (sym < 16) { lengths[idx++] = uint8_t(sym); continue; }
        uint8_t value = 0;
        int rep;
        if (sym == 16) { if (idx == 0) return false; value = lengths[idx - 1]; rep = 3 + br.bits(2); }
        else if (sym == 17) rep = 3 + br.bits(3);
        else rep = 11 + br.bits(7);
        if (idx + rep > nlen + ndist) return false;
        while (rep--) lengths[idx++] = value;
      }
      Huffman lit, dist;
      if (!lit.build(lengths, nlen) || !dist.build(lengths + nlen, ndist)) return false;
      if (!codes(br, out, lit, dist)) return false;
    } else {
      return false;
    }
  } while (!last && !br.bad);
  return !br.bad && (expected_size == 0 || out.size() == expected_size);
}

}  // namespace afu::dos
