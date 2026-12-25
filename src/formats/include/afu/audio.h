// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace afu {

// Sound files are 4-bit IMA ADPCM with the two nibbles of each byte swapped:
//   .vac  voice, mono        .mac  sound effects, mono        .rac  ambient, stereo
// All play at 22050 Hz, 16-bit.
struct AudioClip {
  int channels = 1;
  int sample_rate = 22050;
  std::vector<std::int16_t> samples;  // interleaved when channels == 2
};

// Decodes raw file bytes. In stereo files the bytes alternate left, right.
AudioClip decode_audio(std::span<const std::uint8_t> file, int channels);

// Picks mono or stereo from the file extension (".vac", ".mac", ".rac", any case, leading dot).
std::optional<AudioClip> decode_audio_by_extension(std::span<const std::uint8_t> file,
                                                   std::string_view extension);

// Makes a sound that repeats from frame `start` to its end go round without a click: its last frames
// (at most 1024, 46 ms) blend into the frames that lead up to the place it goes on from. Returns that
// place: `start`, or a little later when there is too little before it.
std::size_t smooth_loop(AudioClip& clip, std::size_t start);

}  // namespace afu
