// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/audio.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace afu {

namespace {

constexpr int kIndexTable[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
constexpr int kStepTable[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,
    25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,
    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,   253,   279,
    307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,   876,   963,
    1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,
    3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493,  10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

struct AdpcmState {
  int predicted = 0;
  int index = 0;
  int step = kStepTable[0];

  std::int16_t decode(int nibble) {
    index = std::clamp(index + kIndexTable[nibble], 0, 88);
    int diff = step >> 3;
    if (nibble & 4) diff += step;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 1) diff += step >> 2;
    predicted += (nibble & 8) ? -diff : diff;
    predicted = std::clamp(predicted, -32768, 32767);
    step = kStepTable[index];
    return static_cast<std::int16_t>(predicted);
  }
};

// Each byte holds two samples; the low nibble comes first in these files.
void decode_stream(const std::uint8_t* data, std::size_t stride, std::size_t count,
                   std::int16_t* out, std::size_t out_stride) {
  AdpcmState st;
  for (std::size_t i = 0; i < count; ++i) {
    const std::uint8_t b = data[i * stride];
    out[(i * 2) * out_stride] = st.decode(b & 0x0F);
    out[(i * 2 + 1) * out_stride] = st.decode(b >> 4);
  }
}

}  // namespace

AudioClip decode_audio(std::span<const std::uint8_t> file, int channels) {
  AudioClip clip;
  clip.channels = channels;
  if (channels == 1) {
    clip.samples.resize(file.size() * 2);
    decode_stream(file.data(), 1, file.size(), clip.samples.data(), 1);
  } else {
    const std::size_t left_bytes = (file.size() + 1) / 2;   // even-indexed bytes
    const std::size_t right_bytes = file.size() / 2;        // odd-indexed bytes
    const std::size_t frames = left_bytes * 2;
    clip.samples.assign(frames * 2, 0);
    decode_stream(file.data(), 2, left_bytes, clip.samples.data(), 2);
    if (right_bytes) decode_stream(file.data() + 1, 2, right_bytes, clip.samples.data() + 1, 2);
  }
  return clip;
}

std::optional<AudioClip> decode_audio_by_extension(std::span<const std::uint8_t> file,
                                                   std::string_view extension) {
  std::string ext(extension);
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
  if (ext == ".vac" || ext == ".mac") return decode_audio(file, 1);
  if (ext == ".rac") return decode_audio(file, 2);
  return std::nullopt;
}

std::size_t smooth_loop(AudioClip& clip, std::size_t start) {
  const std::size_t channels = std::size_t(std::max(1, clip.channels)), frames = clip.samples.size() / channels;
  if (start >= frames) start = 0;
  const std::size_t n = std::min<std::size_t>(1024, (frames - start) / 8);
  if (n < 2) return start;
  start = std::max(start, n);
  std::int16_t* out = &clip.samples[(frames - n) * channels];
  const std::int16_t* in = &clip.samples[(start - n) * channels];
  // How alike the two parts are decides how loud their sum is; the blend keeps the loudness even.
  double both = 0, a2 = 0, b2 = 0;
  for (std::size_t i = 0; i < n * channels; ++i) {
    both += double(out[i]) * in[i];
    a2 += double(out[i]) * out[i];
    b2 += double(in[i]) * in[i];
  }
  const double alike = a2 > 0 && b2 > 0 ? std::max(0.0, both / std::sqrt(a2 * b2)) : 1.0;
  for (std::size_t i = 0; i < n; ++i) {
    const double b = double(i + 1) / double(n), a = 1.0 - b;
    const double level = 1.0 / std::sqrt(a * a + b * b + 2 * a * b * alike);
    for (std::size_t c = 0; c < channels; ++c) {
      const std::size_t k = i * channels + c;
      out[k] = std::int16_t(std::lround(std::clamp((out[k] * a + in[k] * b) * level, -32768.0, 32767.0)));
    }
  }
  return start;
}

}  // namespace afu
