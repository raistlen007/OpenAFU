// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/enhance/lettering.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace afu::enhance {

namespace {

// Path data with the absolute commands M, L, C and Z.
bool read_path(const std::string& s, std::vector<std::vector<float>>& out) {
  const char* p = s.c_str();
  char cmd = 0;
  auto numbers = [&](float* v, int n) {
    for (int i = 0; i < n; ++i) {
      while (*p == ' ' || *p == ',') ++p;
      char* end = nullptr;
      v[i] = std::strtof(p, &end);
      if (end == p || !std::isfinite(v[i])) return false;
      p = end;
    }
    return true;
  };
  for (;;) {
    while (*p == ' ' || *p == ',') ++p;
    if (!*p) return true;
    if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) cmd = *p++;
    float v[6];
    if (cmd == 'M') {
      if (!numbers(v, 2)) return false;
      out.push_back({v[0], v[1]});
      cmd = 'L';
    } else if (cmd == 'Z') {
      cmd = 0;
    } else if (out.empty()) {
      return false;
    } else if (cmd == 'L') {
      if (!numbers(v, 2)) return false;
      out.back().insert(out.back().end(), {v[0], v[1]});
    } else if (cmd == 'C') {
      if (!numbers(v, 6)) return false;
      std::vector<float>& o = out.back();
      const float x = o[o.size() - 2], y = o[o.size() - 1];
      constexpr int kSteps = 16;
      for (int i = 1; i <= kSteps; ++i) {
        const float t = float(i) / kSteps, u = 1 - t;
        const float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
        o.push_back(a * x + b * v[0] + c * v[2] + d * v[4]);
        o.push_back(a * y + b * v[1] + c * v[3] + d * v[5]);
      }
    } else {
      return false;
    }
  }
}

std::vector<std::string> characters(const std::string& s) {
  std::vector<std::string> out;
  for (const char c : s) {
    if ((static_cast<unsigned char>(c) & 0xC0) == 0x80 && !out.empty()) out.back() += c;
    else out.emplace_back(1, c);
  }
  return out;
}

struct Placed { const Glyph* glyph; float x; };

// The letters of a line and its width, in glyph units.
float lay_out(const Lettering& l, const SceneTextLine& line, std::vector<Placed>& out) {
  Lettering::Style style;
  if (const auto it = l.styles.find(line.style); it != l.styles.end()) style = it->second;
  auto kern = [&](const std::string& pair) {
    const auto it = l.kerning.find(pair);
    return it == l.kerning.end() ? 0.0f : it->second;
  };
  std::vector<std::string> chars;
  if (line.glyph.empty()) chars = characters(line.text);
  else chars.push_back(line.glyph);
  float x = 0;
  const Glyph* before = nullptr;
  std::string last;
  bool space = false;
  for (const std::string& c : chars) {
    if (c == " ") { space = true; continue; }
    const auto it = l.glyphs.find(c);
    if (it == l.glyphs.end()) continue;
    if (before)
      x += before->advance + it->second.bearing + style.tracking + (space ? style.space + kern(last + " " + c) : kern(last + c));
    out.push_back({&it->second, x});
    before = &it->second;
    last = c;
    space = false;
  }
  return before ? x + before->right : 0;
}

struct Edge { float x0, y0, x1, y1; };  // y0 < y1

constexpr int kRows = 8;  // sample rows per pixel (across, the coverage is exact)

void add_glyph(const Glyph& g, float x, float y, float scale, TextPicture& pic, std::vector<float>& sum) {
  std::vector<Edge> edges;
  float top = 1e9f, bottom = -1e9f;
  for (const std::vector<float>& o : g.outlines)
    for (std::size_t i = 0, n = o.size() / 2; i < n; ++i) {
      const std::size_t k = (i + 1) % n;
      Edge e{x + o[i * 2] * scale, y + o[i * 2 + 1] * scale, x + o[k * 2] * scale, y + o[k * 2 + 1] * scale};
      if (e.y0 == e.y1) continue;
      if (e.y0 > e.y1) { std::swap(e.x0, e.x1); std::swap(e.y0, e.y1); }
      top = std::min(top, e.y0);
      bottom = std::max(bottom, e.y1);
      edges.push_back(e);
    }
  std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.y0 < b.y0; });
  std::vector<float> cuts;
  for (int row = std::max(0, int(std::floor(top))); row < std::min(pic.h, int(std::ceil(bottom))); ++row)
    for (int s = 0; s < kRows; ++s) {
      const float at = float(row) + (float(s) + 0.5f) / kRows;
      cuts.clear();
      for (const Edge& e : edges) {
        if (e.y0 > at) break;
        if (e.y1 > at) cuts.push_back(e.x0 + (e.x1 - e.x0) * (at - e.y0) / (e.y1 - e.y0));
      }
      std::sort(cuts.begin(), cuts.end());
      for (std::size_t i = 0; i + 1 < cuts.size(); i += 2) {
        const float a = std::clamp(cuts[i], 0.0f, float(pic.w)), b = std::clamp(cuts[i + 1], 0.0f, float(pic.w));
        for (int px = int(a); px < pic.w && float(px) < b; ++px)
          sum[std::size_t(row) * std::size_t(pic.w) + std::size_t(px)] +=
              (std::min(b, float(px + 1)) - std::max(a, float(px))) / kRows;
      }
    }
}

}  // namespace

bool parse_lettering(const Json& j, Lettering& out, std::string& error) {
  out = Lettering{};
  if (!j.is_object() || j.str("format") != "openafu-lettering") { error = "not a lettering file (\"format\": \"openafu-lettering\")"; return false; }
  for (const auto& [name, s] : j["styles"].members()) out.styles[name] = {float(s.num("space", 500)), float(s.num("tracking", 0))};
  for (const auto& [pair, v] : j["kerning"].members()) out.kerning[pair] = float(v.as_number());
  for (const auto& [name, g] : j["glyphs"].members()) {
    Glyph glyph;
    if (!read_path(g.str("path"), glyph.outlines)) {
      error = "glyph \"" + name + "\" (line " + std::to_string(g.line) + "): the path may use M, L, C and Z only";
      return false;
    }
    glyph.right = float(g.num("right", 1000));
    glyph.advance = float(g.num("advance", glyph.right));
    glyph.bearing = float(g.num("bearing", 0));
    out.glyphs[name] = std::move(glyph);
  }
  if (out.glyphs.empty()) { error = "the lettering has no glyphs"; return false; }
  return true;
}

bool read_lettering(const std::string& path, Lettering& out, std::string& error) {
  Json j;
  if (!Json::parse_file(path, j, error)) return false;
  if (!parse_lettering(j, out, error)) { error = path + ": " + error; return false; }
  return true;
}

std::string missing_glyph(const Lettering& l, const std::vector<SceneTextLine>& lines) {
  for (const SceneTextLine& line : lines) {
    if (!line.glyph.empty()) {
      if (!l.glyphs.count(line.glyph)) return line.glyph;
      continue;
    }
    for (const std::string& c : characters(line.text))
      if (c != " " && !l.glyphs.count(c)) return c;
  }
  return {};
}

TextPicture draw_text(const Lettering& l, const std::vector<SceneTextLine>& lines, float height) {
  struct Line { std::vector<Placed> letters; float x, y, scale; };
  std::vector<Line> placed;
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (const SceneTextLine& line : lines) {
    Line p;
    const float width = lay_out(l, line, p.letters);
    p.scale = line.size * height / 1000;
    p.x = line.x * height - width * p.scale / 2;
    p.y = (line.y - 0.5f) * height;
    for (const Placed& g : p.letters)
      for (const std::vector<float>& o : g.glyph->outlines)
        for (std::size_t i = 0; i + 1 < o.size(); i += 2) {
          x0 = std::min(x0, p.x + (g.x + o[i]) * p.scale);
          x1 = std::max(x1, p.x + (g.x + o[i]) * p.scale);
          y0 = std::min(y0, p.y + o[i + 1] * p.scale);
          y1 = std::max(y1, p.y + o[i + 1] * p.scale);
        }
    placed.push_back(std::move(p));
  }
  TextPicture pic;
  if (x0 > x1) return pic;
  // a clear border, so that the picture's own edges never show when it is scaled
  pic.left = int(std::floor(x0)) - 2;
  pic.top = int(std::floor(y0)) - 2;
  pic.w = int(std::ceil(x1)) + 2 - pic.left;
  pic.h = int(std::ceil(y1)) + 2 - pic.top;
  if (pic.w > 16384 || pic.h > 16384) return TextPicture{};
  std::vector<float> sum(std::size_t(pic.w) * std::size_t(pic.h));
  for (const Line& p : placed)
    for (const Placed& g : p.letters)
      add_glyph(*g.glyph, p.x + g.x * p.scale - float(pic.left), p.y - float(pic.top), p.scale, pic, sum);
  pic.coverage.resize(sum.size());
  for (std::size_t i = 0; i < sum.size(); ++i) pic.coverage[i] = std::uint8_t(std::min(1.0f, sum[i]) * 255 + 0.5f);
  return pic;
}

}  // namespace afu::enhance
