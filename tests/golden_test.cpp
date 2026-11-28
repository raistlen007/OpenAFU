// SPDX-License-Identifier: GPL-3.0-or-later
// Compares decoded output with reference hashes made from the original game files.
// Needs AFU_GAME_DIR (folder with the game's files) and AFU_GOLDEN_DIR (folder with manifest.tsv).
// Exits with 77 (skipped) when they are not set. Reference data is never committed to the repo.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "afu/audio.h"
#include "afu/background.h"
#include "afu/file_io.h"
#include "afu/palette.h"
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
  std::printf("checked %d, failed %d\n", checked, failed);
  return failed ? 1 : 0;
}
