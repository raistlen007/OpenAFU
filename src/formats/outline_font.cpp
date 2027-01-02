// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/outline_font.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <mutex>
#include <unordered_map>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H

#include "afu/letters.h"

namespace afu {
namespace fs = std::filesystem;

struct OutlineFonts::Impl {
  struct Face {
    std::vector<std::uint8_t> file;  // FreeType reads it as long as the face lives
    FT_Face face = nullptr;
  };
  FT_Library library = nullptr;
  std::vector<Face> faces;
  mutable std::mutex mutex;

  FT_Face face_of(char32_t c, FT_UInt& glyph) const {
    for (const Face& f : faces)
      if ((glyph = FT_Get_Char_Index(f.face, c)) != 0) return f.face;
    return nullptr;
  }
};

OutlineFonts::OutlineFonts() : impl_(std::make_unique<Impl>()) {
  if (FT_Init_FreeType(&impl_->library)) impl_->library = nullptr;
}

OutlineFonts::~OutlineFonts() {
  for (auto& f : impl_->faces) FT_Done_Face(f.face);
  if (impl_->library) FT_Done_FreeType(impl_->library);
}

bool OutlineFonts::add(std::vector<std::uint8_t> file) {
  if (!impl_->library || file.empty()) return false;
  const std::lock_guard lock(impl_->mutex);
  Impl::Face f{std::move(file)};
  if (FT_New_Memory_Face(impl_->library, f.file.data(), FT_Long(f.file.size()), 0, &f.face)) return false;
  if (!FT_IS_SCALABLE(f.face) || FT_Select_Charmap(f.face, FT_ENCODING_UNICODE)) {
    FT_Done_Face(f.face);
    return false;
  }
  // A variable font starts at its thinnest weight often: take the normal one.
  FT_MM_Var* axes = nullptr;
  if (FT_HAS_MULTIPLE_MASTERS(f.face) && !FT_Get_MM_Var(f.face, &axes)) {
    std::vector<FT_Fixed> at;
    for (FT_UInt k = 0; k < axes->num_axis; ++k) {
      const FT_Var_Axis& a = axes->axis[k];
      at.push_back(a.tag == FT_MAKE_TAG('w', 'g', 'h', 't') ? std::clamp(FT_Fixed(400) << 16, a.minimum, a.maximum) : a.def);
    }
    FT_Set_Var_Design_Coordinates(f.face, FT_UInt(at.size()), at.data());
    FT_Done_MM_Var(impl_->library, axes);
  }
  impl_->faces.push_back(std::move(f));
  return true;
}

bool OutlineFonts::add(const fs::path& path) {
  std::error_code ec;
  const auto size = fs::file_size(path, ec);
  if (ec || !size || size > 64 * 1024 * 1024) return false;
  std::ifstream in(path, std::ios::binary);
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
  in.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()));
  return in && add(std::move(bytes));
}

bool OutlineFonts::empty() const { return impl_->faces.empty(); }

bool OutlineFonts::has(char32_t c) const {
  const std::lock_guard lock(impl_->mutex);
  FT_UInt glyph;
  return impl_->face_of(c, glyph) != nullptr;
}

bool OutlineFonts::draw(char32_t c, float em, bool crisp, LetterPicture& out) const {
  const std::lock_guard lock(impl_->mutex);
  FT_UInt glyph;
  const FT_Face face = impl_->face_of(c, glyph);
  if (!face || !(em >= 1 && em <= 512)) return false;
  if (FT_Set_Char_Size(face, 0, FT_F26Dot6(std::lround(em * 64)), 72, 72)) return false;
  if (FT_Load_Glyph(face, glyph, crisp ? FT_LOAD_TARGET_MONO : FT_LOAD_TARGET_LIGHT)) return false;
  if (FT_Render_Glyph(face->glyph, crisp ? FT_RENDER_MODE_MONO : FT_RENDER_MODE_NORMAL)) return false;
  const FT_GlyphSlot slot = face->glyph;
  const FT_Bitmap& b = slot->bitmap;
  out.width = int(b.width);
  out.height = int(b.rows);
  out.left = slot->bitmap_left;
  out.top = slot->bitmap_top;
  out.advance = float(slot->advance.x) / 64.0f;
  out.coverage.assign(std::size_t(out.width) * std::size_t(out.height), 0);
  for (int y = 0; y < out.height; ++y) {
    const unsigned char* row = b.buffer + std::ptrdiff_t(y) * b.pitch;
    for (int x = 0; x < out.width; ++x)
      out.coverage[std::size_t(y) * std::size_t(out.width) + std::size_t(x)] =
          b.pixel_mode == FT_PIXEL_MODE_MONO ? (row[x >> 3] & (0x80 >> (x & 7)) ? 255 : 0) : row[x];
  }
  return true;
}

float OutlineFonts::capital_height() const {
  LetterPicture h;
  return draw('H', 100, false, h) && h.top > 20 ? float(h.top) / 100.0f : 0.72f;
}

std::shared_ptr<const OutlineFonts> load_outline_fonts(const fs::path& folder) {
  std::error_code ec;
  std::vector<fs::path> files;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    std::string ext = it->path().extension().string();
    for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    std::error_code e2;
    if ((ext == ".ttf" || ext == ".otf" || ext == ".ttc") && it->is_regular_file(e2)) files.push_back(it->path());
  }
  std::sort(files.begin(), files.end());
  auto fonts = std::make_shared<OutlineFonts>();
  for (const auto& f : files) fonts->add(f);
  return fonts->empty() ? nullptr : fonts;
}

namespace {

constexpr int kLeastIdeograph = 12;  // pixels; smaller, the strokes run into each other
constexpr int kLeastLetter = 10;

class OutlineLetters : public WideLetters {
 public:
  OutlineLetters(const Font& font, std::shared_ptr<const OutlineFonts> fonts) : fonts_(std::move(fonts)), height_(font.height), type_(font.type) {
    cell_ = type_ ? 128 : 0;  // the colour fonts use palette index 128 for black, not transparent zero
    // the font's colours: the most frequent is the letters', the others soften their edges, the darker the farther from it
    std::array<int, 256> count{};
    for (int c = 'A'; c <= 'z'; ++c)
      if (const FontGlyph* g = (c <= 'Z' || c >= 'a') ? font.glyph(static_cast<unsigned char>(c)) : nullptr)
        for (const std::uint8_t v : g->pixels)
          if (v && v != cell_) ++count[v];
    const int ink = int(std::max_element(count.begin(), count.end()) - count.begin());
    for (int v = 1; v < 256; ++v)
      if (count[std::size_t(v)] * 200 > count[std::size_t(ink)]) ramp_.push_back(std::uint8_t(v));
    std::sort(ramp_.begin(), ramp_.end(), [&](int a, int b) { return std::abs(a - ink) > std::abs(b - ink); });
    if (ramp_.empty()) ramp_.push_back(1);
    // where its capitals stand
    int top = 0, bottom = font.height;
    if (const FontGlyph* h = font.glyph('H'); h && h->width) {
      auto row = [&](int y) {
        return std::any_of(h->pixels.begin() + y * h->width, h->pixels.begin() + (y + 1) * h->width, [&](std::uint8_t v) { return v && v != cell_; });
      };
      while (top < bottom && !row(top)) ++top;
      while (bottom > top && !row(bottom - 1)) --bottom;
      if (top == bottom) top = 0, bottom = font.height;
    }
    baseline_ = bottom;
    em_ = std::max(float(kLeastLetter), float(bottom - top) / fonts_->capital_height());
  }

  const FontGlyph* letter(char32_t c) const override {
    const std::lock_guard lock(mutex_);
    auto [it, made] = letters_.try_emplace(c);
    if (made) make(c, it->second);
    return it->second.width ? &it->second : nullptr;  // (a map's entries stay where they are)
  }

 private:
  void make(char32_t c, FontGlyph& g) const {
    const bool square = is_ideographic(c) || (c >= 0x3130 && c < 0x3190) || (c >= 0xac00 && c < 0xd7b0);
    const int size = square ? std::max(kLeastIdeograph, height_ - 1) : 0;
    LetterPicture p;
    if (!fonts_->draw(c, square ? float(size) : em_, type_ == 0, p)) return;
    // the cell: as high as the font's, or as an ideograph where that does not fit (then around the same middle)
    int cell_height = height_, cell_top = 0, line = baseline_;
    if (square) {
      cell_height = std::max(height_, size);
      cell_top = (height_ - cell_height) / 2;
      line = cell_top + int(std::lround(size * 0.88));
    } else if (height_ < 12) {  // the smallest font leaves no room below its letters
      cell_top = std::min(0, line - p.top);
      cell_height = std::max(height_, line - p.top + p.height) - cell_top;
    }
    const int width = std::clamp(int(std::lround(p.advance)), std::min(1, p.width), 255);
    g.width = std::uint8_t(width);
    g.top = std::int8_t(cell_top);
    g.height = std::uint8_t(cell_height);
    g.pixels.assign(std::size_t(width) * std::size_t(cell_height), cell_);
    const int left = std::clamp(p.left, 0, std::max(0, width - p.width));
    for (int y = 0; y < p.height; ++y)
      for (int x = 0; x < p.width; ++x) {
        const int to_x = left + x, to_y = line - p.top + y - cell_top;
        if (to_x >= width || to_y < 0 || to_y >= cell_height) continue;
        const int v = p.coverage[std::size_t(y) * std::size_t(p.width) + std::size_t(x)];
        const int steps = int(ramp_.size()), level = (v * (steps + 1) + 127) / 255;  // 0: nothing of it
        if (level) g.pixels[std::size_t(to_y) * std::size_t(width) + std::size_t(to_x)] = ramp_[std::size_t(std::min(level, steps)) - 1];
      }
  }

  std::shared_ptr<const OutlineFonts> fonts_;
  int height_, type_, baseline_ = 0;
  float em_ = 0;
  std::uint8_t cell_ = 0;
  std::vector<std::uint8_t> ramp_;  // from the darkest to the letters' own colour
  mutable std::mutex mutex_;
  mutable std::unordered_map<char32_t, FontGlyph> letters_;
};

}  // namespace

void add_outline_letters(Font& font, std::shared_ptr<const OutlineFonts> fonts, bool all_latin) {
  if (!fonts || !font.height) return;
  auto wide = std::make_shared<OutlineLetters>(font, fonts);
  if (all_latin && font.height >= 12)
    for (unsigned c = 'A'; c < 0x100; ++c) {
      const bool letter = (c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xc0 && c != 0xd7 && c != 0xf7);
      if (!letter || c < font.first || c - font.first >= font.glyphs.size()) continue;
      if (const FontGlyph* g = wide->letter(c)) font.glyphs[c - font.first] = *g;
    }
  font.wide = std::move(wide);
}

}  // namespace afu
