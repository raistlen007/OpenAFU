// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

// The parts of the Smooth upscaling (undither.h) that take the time, built for every processor (plain) and for
// those with AVX2 (fast). Pictures are floats, 0 to 255; `work` is room for work_size() floats.
namespace afu::undither {
constexpr int kScale = 3;  // how much larger the cleaned pictures are
constexpr std::size_t work_size(int w, int h) { return std::size_t(w + 18) * std::size_t(h + 18) * 24 + 60000; }
constexpr std::size_t enlarge_size(int w, int h) { return std::size_t(w + 10) * std::size_t(h + 10) * kScale * kScale * 28 + 4 * std::size_t(w) * kScale + 1000; }
#define AFU_KERNEL_FUNCTIONS                                                                                        \
  void estimate(const float* rgb, int w, int h, float* out, float* work);                                           \
  void group(const float* rgb, float* pilot, int w, int h, int x0, int y0, int x1, int y1, int step, float* work);  \
  void enlarge(const float* rgba, int w, int h, int x0, int y0, int x1, int y1, uint32_t* out, int stride, float* work);
namespace plain { AFU_KERNEL_FUNCTIONS }
namespace fast { AFU_KERNEL_FUNCTIONS }
#undef AFU_KERNEL_FUNCTIONS
}  // namespace afu::undither
