// SPDX-License-Identifier: GPL-3.0-or-later
// Compares decoded output with reference hashes made from the original game files.
// Needs AFU_GAME_DIR (folder with the game's files) and AFU_GOLDEN_DIR (folder with manifest.tsv).
// Exits with 77 (skipped) when they are not set. Reference data is never committed to the repo.
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <vector>
#include <span>
#include <sstream>
#include <string>

#include "afu/audio.h"
#include "afu/background.h"
#include "afu/file_io.h"
#include "afu/palette.h"
#include "afu/sprite.h"
#include "afu/bitmaps.h"
#include "afu/textures.h"
#include "afu/records.h"
#include "afu/worldfiles.h"
#include "maps_text.h"
#include "phaser_text.h"
#include "conv_text.h"
#include "sha256.h"

namespace fs = std::filesystem;

int main() {
  const char* game_env = std::getenv("AFU_GAME_DIR");
  const char* gold_env = std::getenv("AFU_GOLDEN_DIR");
  if (!game_env || !gold_env) {
    std::puts("skipped: set AFU_GAME_DIR and AFU_GOLDEN_DIR");
    return 77;
  }
  const fs::path game = game_env, gold = gold_env;

  auto std_pal_bytes = afu::read_file(game / "standard.pal");
  if (!std_pal_bytes) { std::puts("cannot read standard.pal"); return 1; }
  auto global = afu::parse_half_palette(*std_pal_bytes);
  if (!global) { std::puts("bad standard.pal"); return 1; }

  std::ifstream manifest(gold / "manifest.tsv");
  if (!manifest) { std::puts("cannot read manifest.tsv"); return 1; }

  int checked = 0, failed = 0;
  std::string line;
  while (std::getline(manifest, line)) {
    std::istringstream ls(line);
    std::string kind, name, size_s, hash;
    std::getline(ls, kind, '\t'); std::getline(ls, name, '\t');
    std::getline(ls, size_s, '\t'); std::getline(ls, hash, '\t');
    if (kind != "pal" && kind != "rgb" && kind != "pcm") continue;

    auto file = afu::read_file(game / name);
    if (!file) { std::printf("MISSING %s\n", name.c_str()); ++failed; continue; }

    std::vector<std::uint8_t> out;
    if (kind == "pal") {
      auto h = afu::parse_half_palette(*file);
      if (h) for (const auto& c : *h) { out.push_back(c.r); out.push_back(c.g); out.push_back(c.b); }
    } else if (kind == "rgb") {
      auto bg = afu::parse_background(*file, *global);
      if (bg) out = bg->to_rgb();
    } else {
      auto clip = afu::decode_audio_by_extension(*file, fs::path(name).extension().string());
      if (clip) {
        for (std::int16_t s : clip->samples) {  // little-endian 16-bit
          out.push_back(static_cast<std::uint8_t>(s & 0xFF));
          out.push_back(static_cast<std::uint8_t>((s >> 8) & 0xFF));
        }
      }
    }
    ++checked;
    if (sha::sha256_hex(out.data(), out.size()) != hash || out.size() != std::stoull(size_s)) {
      if (failed < 20) std::printf("MISMATCH %s %s\n", kind.c_str(), name.c_str());
      ++failed;
    }
  }

  // ---- Sprites: structure of every sprite file, and picture hashes where reference exists ----
  {
    std::map<std::string, std::map<std::uint32_t, std::string>> ref;  // file -> offset -> hash
    std::ifstream sm(gold / "sprites.tsv");
    while (sm && std::getline(sm, line)) {
      std::istringstream ls(line);
      std::string name, a, b, c;
      std::getline(ls, name, '\t'); std::getline(ls, a, '\t');
      std::getline(ls, b, '\t'); std::getline(ls, c, '\t');
      if (a == "ok" || a == "error") continue;
      ref[name][static_cast<std::uint32_t>(std::stoul(a))] = c;
    }
    // Authoritative reference: index-pixel hashes produced by running the original machine code
    // (decoder at 0x333ad in STTNG.OVL) in an emulator. See docs/formats/sprites.md.
    std::map<std::string, std::map<std::uint32_t, std::string>> orig;
    {
      std::ifstream om(gold / "sprites_pixels.tsv");
      while (om && std::getline(om, line)) {
        std::istringstream ls(line);
        std::string name, a, b, c;
        std::getline(ls, name, '\t'); std::getline(ls, a, '\t'); std::getline(ls, b, '\t'); std::getline(ls, c, '\t');
        orig[name][static_cast<std::uint32_t>(std::stoul(a))] = c;
      }
    }
    int orig_checked = 0, orig_bad = 0;
    auto local = afu::read_file(game / "bridge.rm");
    auto local_pal = local ? afu::parse_half_palette(*local) : std::nullopt;
    int files = 0, images = 0, compared = 0, bad_struct = 0, bad_decode = 0, mismatch = 0;
    for (const auto& entry : fs::directory_iterator(game)) {
      std::string ext = entry.path().extension().string();
      for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      if (ext != ".spr" && ext != ".spt") continue;
      auto bytes = afu::read_file(entry.path());
      if (!bytes) continue;
      ++files;
      auto spr = afu::parse_sprite(*bytes);
      if (!spr) { std::printf("NOT A SPRITE %s\n", entry.path().filename().string().c_str()); ++bad_struct; continue; }
      for (const auto& b : spr->blocks)
        if (!b.well_formed) { if (bad_struct < 20) std::printf("ODD BLOCK %s %s\n", entry.path().filename().string().c_str(), b.name.c_str()); ++bad_struct; }
      for (std::uint32_t off : spr->list_offsets) {
        bool found = false;
        for (const auto& b : spr->blocks) if (b.offset == off) found = true;
        if (!found) { if (bad_struct < 20) std::printf("LIST TARGET %s %u\n", entry.path().filename().string().c_str(), off); ++bad_struct; }
      }
      afu::FullPalette pal{};
      if (spr->palette) pal = *spr->palette;
      else if (local_pal) pal = afu::combine_palettes(*local_pal, *global);
      auto it = ref.find(entry.path().filename().string());
      for (const auto& b : spr->blocks) {
        if (b.name != "COMP" && b.name != "SCOM") continue;
        ++images;
        auto img = afu::decode_sprite_image(*bytes, b.offset);
        if (!img) { if (bad_decode < 20) std::printf("DECODE FAIL %s @%u\n", entry.path().filename().string().c_str(), b.offset); ++bad_decode; continue; }
        if (auto oi = orig.find(entry.path().filename().string()); oi != orig.end())
          if (auto ob = oi->second.find(b.offset); ob != oi->second.end()) {
            ++orig_checked;
            if (sha::sha256_hex(img->pixels.data(), img->pixels.size()) != ob->second) {
              if (orig_bad < 20) std::printf("PICTURE != ORIGINAL CODE %s @%u\n", entry.path().filename().string().c_str(), b.offset);
              ++orig_bad;
            }
          }
        if (it == ref.end()) continue;
        auto r = it->second.find(b.offset);
        if (r == it->second.end()) continue;
        std::vector<std::uint8_t> rgba;
        rgba.reserve(img->pixels.size() * 4);
        for (std::uint8_t px : img->pixels) {
          if (px == img->blank()) { rgba.insert(rgba.end(), {0, 0, 0, 0}); continue; }
          const afu::Rgb& c = pal[px];
          rgba.insert(rgba.end(), {c.r, c.g, c.b, 255});
        }
        ++compared;
        if (sha::sha256_hex(rgba.data(), rgba.size()) != r->second) {
          if (mismatch < 3) std::printf("(info) differs from third-party extractor %s @%u type %u enc %u %ux%u\n", entry.path().filename().string().c_str(), b.offset, img->type, img->encoding, img->width, img->height);
          ++mismatch;
        }
      }
    }
    std::printf("sprites: %d files, %d pictures, %d compared, structure problems %d, decode failures %d, differ from third-party extractor %d (informational)\n", files, images, compared, bad_struct, bad_decode, mismatch);
    std::printf("sprites vs original machine code: %d pictures checked, %d mismatches\n", orig_checked, orig_bad);
    failed += bad_struct + bad_decode + orig_bad;
  }
  // ---- Bitmaps: .mrg collections, cursor.dat, .fon fonts (reference from tools/verify/make_golden_bitmaps.py) ----
  {
    std::map<std::string, std::map<unsigned, std::string>> ref;  // file -> index -> "WxH hash"
    std::ifstream bm(gold / "bitmaps.tsv");
    while (bm && std::getline(bm, line)) {
      std::istringstream ls(line);
      std::string name, a, b, c;
      std::getline(ls, name, '\t'); std::getline(ls, a, '\t'); std::getline(ls, b, '\t'); std::getline(ls, c, '\t');
      ref[name][static_cast<unsigned>(std::stoul(a))] = b + " " + c;
    }
    int files = 0, items = 0, bad = 0;
    auto check = [&](const std::string& name, unsigned idx, unsigned w, unsigned h, const std::vector<std::uint8_t>& px) {
      ++items;
      auto f = ref.find(name);
      auto r = f == ref.end() ? decltype(f->second.end()){} : f->second.find(idx);
      std::string got = std::to_string(w) + "x" + std::to_string(h) + " " + sha::sha256_hex(px.data(), px.size());
      if (f == ref.end() || r == f->second.end() || r->second != got) { if (bad < 20) std::printf("BITMAP MISMATCH %s #%u\n", name.c_str(), idx); ++bad; }
    };
    for (const auto& entry : fs::directory_iterator(game)) {
      std::string ext = entry.path().extension().string(), name = entry.path().filename().string();
      for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      for (auto& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      if (ext != ".mrg" && ext != ".fon" && name != "cursor.dat") continue;
      auto bytes = afu::read_file(entry.path());
      if (!bytes) continue;
      ++files;
      if (ext == ".fon") {
        auto f = afu::parse_font(*bytes);
        if (!f) { std::printf("FONT PARSE FAIL %s\n", name.c_str()); ++bad; continue; }
        for (std::size_t i = 0; i < f->glyphs.size(); ++i) check(name, f->first + static_cast<unsigned>(i), f->glyphs[i].width, f->height, f->glyphs[i].pixels);
      } else {
        auto v = ext == ".mrg" ? afu::parse_mrg(*bytes) : afu::parse_cursors(*bytes);
        if (!v) { std::printf("BITMAP PARSE FAIL %s\n", name.c_str()); ++bad; continue; }
        for (std::size_t i = 0; i < v->size(); ++i) check(name, static_cast<unsigned>(i), (*v)[i].width, (*v)[i].height, (*v)[i].pixels);
      }
    }
    std::printf("bitmaps: %d files, %d items, %d bad\n", files, items, bad);
    failed += bad;
  }
  // ---- Textures, materials, models (reference from tools/verify/make_golden_textures.py) ----
  {
    std::map<std::string, std::map<unsigned, std::string>> ref;
    std::ifstream tm(gold / "textures.tsv");
    while (tm && std::getline(tm, line)) {
      std::istringstream ls(line);
      std::string name, a, b, c;
      std::getline(ls, name, '\t'); std::getline(ls, a, '\t'); std::getline(ls, b, '\t'); std::getline(ls, c, '\t');
      ref[name][static_cast<unsigned>(std::stoul(a))] = b + " " + c;
    }
    int files = 0, items = 0, bad = 0;
    auto check = [&](const std::string& name, unsigned idx, const std::string& desc, const std::vector<std::uint8_t>& bytes) {
      ++items;
      auto f = ref.find(name);
      std::string got = desc + " " + sha::sha256_hex(bytes.data(), bytes.size());
      bool ok = false;
      if (f != ref.end()) { auto r = f->second.find(idx); ok = r != f->second.end() && r->second == got; }
      if (!ok) { if (bad < 20) std::printf("TEXTURE MISMATCH %s #%u\n", name.c_str(), idx); ++bad; }
    };
    auto put_f = [](std::vector<std::uint8_t>& o, float v) { std::uint8_t b[4]; std::memcpy(b, &v, 4); o.insert(o.end(), b, b + 4); };
    auto put_u32 = [](std::vector<std::uint8_t>& o, std::uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back(static_cast<std::uint8_t>(v >> (8 * i))); };
    auto put_u16 = [](std::vector<std::uint8_t>& o, std::uint16_t v) { o.push_back(static_cast<std::uint8_t>(v)); o.push_back(static_cast<std::uint8_t>(v >> 8)); };
    for (const auto& entry : fs::directory_iterator(game)) {
      std::string ext = entry.path().extension().string(), name = entry.path().filename().string();
      for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      for (auto& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      bool pc = ext.size() == 4 && ext.compare(0, 3, ".pc") == 0 && std::isdigit(static_cast<unsigned char>(ext[3]));
      bool known = ext == ".img" || ext == ".lbm" || ext == ".mtl" || ext == ".mtr" || ext == ".dmg" || ext == ".3dv" || ext == ".3dr" || pc;
      if (!known) continue;
      auto bytes = afu::read_file(entry.path());
      if (!bytes) continue;
      ++files;
      if (ext == ".img" || ext == ".lbm") {
        auto t = ext == ".img" ? afu::parse_gif(*bytes) : afu::parse_lbm(*bytes);
        if (!t) { std::printf("TEXTURE PARSE FAIL %s\n", name.c_str()); ++bad; continue; }
        check(name, 0, std::to_string(t->width) + "x" + std::to_string(t->height), t->pixels);
        if (ext == ".lbm") { std::vector<std::uint8_t> cm; for (auto& c : t->palette) cm.insert(cm.end(), c.begin(), c.end()); check(name, 1, "cmap", cm); }
      } else if (ext == ".mtl" || ext == ".mtr" || ext == ".dmg") {
        auto m = afu::parse_material(*bytes);
        if (!m) { std::printf("MATERIAL PARSE FAIL %s\n", name.c_str()); ++bad; continue; }
        std::string s;
        for (std::size_t i = 0; i < m->entries.size(); ++i) { if (i) s += "\n"; s += std::to_string(m->entries[i].type) + "|" + m->entries[i].image_file + "|" + m->entries[i].object_name; }
        check(name, 0, std::to_string(m->entries.size()), std::vector<std::uint8_t>(s.begin(), s.end()));
      } else {
        auto m = afu::parse_model(*bytes);
        if (!m) { std::printf("MODEL PARSE FAIL %s\n", name.c_str()); ++bad; continue; }
        for (std::size_t i = 0; i < m->meshes.size(); ++i) {
          const auto& me = m->meshes[i];
          std::vector<std::uint8_t> o;
          for (auto& v : me.vertices) for (float f : v) put_f(o, f);
          for (auto& u : me.uvs) { put_u32(o, u[0]); put_u32(o, u[1]); }
          for (auto& f : me.faces) { put_u16(o, static_cast<std::uint16_t>(f.material | (f.flag ? 0x8000 : 0))); for (auto v : f.v) put_u16(o, v); }
          for (auto& v : me.vertex_normals) for (float f : v) put_f(o, f);
          for (auto& v : me.face_normals) for (float f : v) put_f(o, f);
          for (float f : me.face_distances) put_f(o, f);
          check(name, static_cast<unsigned>(i), std::to_string(me.vertices.size()) + "v" + std::to_string(me.faces.size()) + "f", o);
        }
      }
    }
    std::printf("textures/materials/models: %d files, %d items, %d bad\n", files, items, bad);
    failed += bad;
  }
  // ---- Script records: every record image must equal what the original parser builds (emulator reference) ----
  {
    std::map<std::string, std::map<unsigned, std::string>> ref;
    std::ifstream rm(gold / "records.tsv");
    while (rm && std::getline(rm, line)) {
      std::istringstream ls(line);
      std::string name, a, b, c;
      std::getline(ls, name, '\t'); std::getline(ls, a, '\t'); std::getline(ls, b, '\t'); std::getline(ls, c, '\t');
      ref[name][static_cast<unsigned>(std::stoul(a))] = c;
    }
    int files = 0, recs = 0, compared = 0, bad = 0;
    for (const auto& entry : fs::directory_iterator(game)) {
      std::string name = entry.path().filename().string();
      for (auto& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      if (name.rfind("o_", 0) != 0 || entry.path().extension() != ".bst") continue;
      auto bytes = afu::read_file(entry.path());
      if (!bytes) continue;
      ++files;
      auto obj = afu::parse_object_file(*bytes);
      if (!obj) { if (bad < 20) std::printf("OBJECT PARSE FAIL %s\n", name.c_str()); ++bad; continue; }
      auto f = ref.find(name);
      for (std::size_t i = 0; i < obj->flat.size(); ++i) {
        ++recs;
        if (f == ref.end()) continue;
        auto r = f->second.find(static_cast<unsigned>(i));
        if (r == f->second.end()) continue;
        ++compared;
        auto img = afu::decode_record(obj->flat[i].type, std::span<const std::uint8_t>(*bytes).subspan(obj->flat[i].offset, obj->flat[i].length));
        if (!img || sha::sha256_hex(img->data(), img->size()) != r->second) { if (bad < 20) std::printf("RECORD MISMATCH %s #%zu type %x\n", name.c_str(), i, obj->flat[i].type); ++bad; }
      }
    }
    std::printf("script records: %d object files, %d records, %d compared with original parser output, %d bad\n", files, recs, compared, bad);
    failed += bad;
  }
  // ---- Screen lists: w_XXscrn/strt/obj.bst through the loader at 0xa0da4 (reference: tools/verify/screenlist_golden.py) ----
  {
    std::ifstream sm(gold / "screenlist.txt");
    std::map<std::string, fs::path> by_name;
    for (const auto& entry : fs::directory_iterator(game)) {
      std::string n = entry.path().filename().string();
      for (auto& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      by_name[n] = entry.path();
    }
    afu::FileLoader loader = [&](const std::string& n) -> std::optional<std::vector<std::uint8_t>> {
      auto it = by_name.find(n);
      if (it == by_name.end()) return std::nullopt;
      return afu::read_file(it->second);
    };
    int worlds = 0, recs = 0, bad = 0;
    std::optional<afu::ScreenList> cur;
    std::size_t next_rec = 0;
    auto put = [](std::string& h, std::uint64_t v, int bytes) { for (int i = 0; i < bytes; ++i) { char b[3]; std::snprintf(b, 3, "%02x", static_cast<unsigned>((v >> (8 * i)) & 0xff)); h += b; } };
    while (sm && std::getline(sm, line)) {
      std::istringstream ls(line);
      std::string tag;
      ls >> tag;
      if (tag == "world") {
        int w; ls >> w; ++worlds;
        std::string err;
        cur = afu::load_screen_list(w, loader, &err);
        next_rec = 0;
        if (!cur) { std::printf("SCREEN LIST FAIL world %d: %s\n", w, err.c_str()); ++bad; }
      } else if (tag == "rec" && cur) {
        std::string want; ls >> want;
        if (next_rec >= cur->screens.size()) { ++bad; continue; }
        const auto& e = cur->screens[next_rec++];
        std::string h;
        put(h, static_cast<std::uint32_t>(e.id), 4); put(h, static_cast<std::uint32_t>(e.object_count), 4);
        put(h, e.f08, 4); put(h, static_cast<std::uint32_t>(e.f0c), 4); put(h, e.f10, 4);
        put(h, static_cast<std::uint32_t>(e.f14), 4); put(h, static_cast<std::uint32_t>(e.f18), 4);
        put(h, static_cast<std::uint32_t>(e.f1c), 4); put(h, static_cast<std::uint32_t>(e.f20), 4);
        put(h, e.f24, 2); put(h, e.f26, 2); put(h, e.f28, 1); put(h, e.f29, 1); put(h, e.f2a, 1); put(h, 0, 1);
        for (std::int32_t o : e.objects) put(h, static_cast<std::uint32_t>(o), 4);
        put(h, 0, 4);  // the original allocates 4 spare bytes after the last id
        ++recs;
        if (h != want) { if (bad < 20) std::printf("SCREEN RECORD MISMATCH id %d\n", e.id); ++bad; }
      } else if (tag == "advicesize" && cur) {
        std::size_t n; ls >> n;
        if (cur->advice.size() != n) { std::printf("ADVICE SIZE MISMATCH\n"); ++bad; }
        if (next_rec != cur->screens.size()) { std::printf("SCREEN COUNT MISMATCH\n"); ++bad; }
      }
    }
    std::printf("screen lists: %d worlds, %d records compared with original loader output, %d bad\n", worlds, recs, bad);
    failed += bad;
  }
  // ---- Text maps: phaser.map, icon.map, movie.map on the real files (reference: tools/verify/maps_vectors.py) ----
  {
    std::ifstream mm(gold / "maps.txt");
    int n = 0, bad = 0;
    std::string kind, fname, fl;
    while (mm && std::getline(mm, line)) {
      if (line.rfind("file ", 0) != 0) continue;
      std::istringstream ls(line);
      std::string tag;
      ls >> tag >> kind >> fl >> fname;
      std::string out_line;
      std::getline(mm, out_line);
      auto data = afu::read_file(game / fname);
      ++n;
      if (!data || mapstext::run(kind, std::stoi(fl) == 0x7e, *data) != out_line.substr(4)) { std::printf("TEXT MAP MISMATCH %s\n", fname.c_str()); ++bad; }
    }
    std::printf("text maps: %d real files compared with original loader output, %d bad\n", n, bad);
    failed += bad;
  }
  // ---- Phaser data: p_*.bst on the real files (reference: tools/verify/phaser_vectors.py) ----
  {
    std::ifstream pm(gold / "phaser.txt");
    int n = 0, bad = 0;
    while (pm && std::getline(pm, line)) {
      if (line.rfind("file ", 0) != 0) continue;
      const std::string fname = line.substr(5);
      std::string out_line;
      std::getline(pm, out_line);
      std::optional<std::vector<std::uint8_t>> data;
      for (const auto& entry : fs::directory_iterator(game)) {
        std::string nm = entry.path().filename().string();
        for (auto& ch : nm) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (nm == fname) data = afu::read_file(entry.path());
      }
      ++n;
      if (!data || phasertext::run(*data) != out_line.substr(4)) { if (bad < 20) std::printf("PHASER FILE MISMATCH %s\n", fname.c_str()); ++bad; }
    }
    std::printf("phaser files: %d real files compared with original loader output, %d bad\n", n, bad);
    failed += bad;
  }
  // ---- Conversations: w<world>c<number>.bst on the real files (reference: tools/verify/conv_vectors.py) ----
  {
    std::ifstream cm(gold / "conversation.txt");
    std::map<std::string, fs::path> by_name;
    for (const auto& entry : fs::directory_iterator(game)) {
      std::string nm = entry.path().filename().string();
      for (auto& ch : nm) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      by_name[nm] = entry.path();
    }
    int n = 0, bad = 0;
    while (cm && std::getline(cm, line)) {
      if (line.rfind("file ", 0) != 0) continue;
      std::istringstream ls(line);
      std::string tag, fname, want; std::size_t len = 0;
      ls >> tag >> fname >> want >> len;
      auto it = by_name.find(fname);
      auto data = it == by_name.end() ? std::nullopt : afu::read_file(it->second);
      ++n;
      afu::Conversation conv;
      std::string got = "fatal";
      if (data && afu::load_conversation(conv, *data, true)) { std::string d = convtext::dump(conv); got = d.size() == len ? sha::sha256_hex(reinterpret_cast<const std::uint8_t*>(d.data()), d.size()) : "length"; }
      if (got != want) { if (bad < 20) std::printf("CONVERSATION MISMATCH %s\n", fname.c_str()); ++bad; }
    }
    std::printf("conversations: %d real files compared with original loader output, %d bad\n", n, bad);
    failed += bad;
  }
  std::printf("checked %d, failed %d\n", checked, failed);
  return failed ? 1 : 0;
}
