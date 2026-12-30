// SPDX-License-Identifier: GPL-3.0-or-later
// The Smooth upscaling's arithmetic (undither.h). Compiled twice, with and without AVX2 (AFU_KERNEL names
// the namespace), so nothing here may use templates or inline functions shared with other files.
#include <math.h>
#include <string.h>

#include "undither_kernel.h"

namespace afu::undither::AFU_KERNEL {
namespace {
constexpr int P = 5, D = P * P * 3, kReach = 11, kGroup = 64;

inline int low(int a, int b) { return a < b ? a : b; }
inline int high(int a, int b) { return a > b ? a : b; }
inline int held(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float lowf(float a, float b) { return a < b ? a : b; }
inline float highf(float a, float b) { return a > b ? a : b; }

// How the dots' errors go together: between a pixel's red, green and blue and those of a pixel dx, dy away
// (dy 0..2, dx -2..2), measured on error-diffused pictures whose true colours are known; the strength is 1.
constexpr float kDots[3][5][3][3] = {
    {{{.076f, .021f, .016f}, {.021f, .052f, .011f}, {.016f, .011f, .077f}},
     {{-.108f, -.056f, -.020f}, {-.056f, -.022f, -.066f}, {-.020f, -.066f, -.045f}},
     {{.708f, .189f, .059f}, {.189f, .416f, .207f}, {.059f, .207f, .572f}},
     {{-.108f, -.056f, -.020f}, {-.056f, -.022f, -.066f}, {-.020f, -.066f, -.045f}},
     {{.076f, .021f, .016f}, {.021f, .052f, .011f}, {.016f, .011f, .077f}}},
    {{{.076f, .016f, .009f}, {.016f, .050f, .009f}, {.009f, .009f, .070f}},
     {{.022f, -.008f, .000f}, {-.008f, .030f, -.015f}, {.000f, -.015f, .038f}},
     {{-.046f, -.034f, -.010f}, {-.034f, .004f, -.043f}, {-.010f, -.043f, .000f}},
     {{.042f, .004f, .008f}, {.004f, .039f, -.004f}, {.008f, -.004f, .058f}},
     {{.024f, -.001f, .003f}, {-.001f, .024f, -.007f}, {.003f, -.007f, .037f}}},
    {{{.040f, .004f, .006f}, {.004f, .028f, -.004f}, {.006f, -.004f, .040f}},
     {{.044f, .008f, .007f}, {.008f, .034f, .000f}, {.007f, .000f, .050f}},
     {{.044f, .006f, .006f}, {.006f, .033f, -.002f}, {.006f, -.002f, .056f}},
     {{.036f, .002f, .003f}, {.002f, .026f, -.005f}, {.003f, -.005f, .038f}},
     {{.040f, .006f, .006f}, {.006f, .029f, -.001f}, {.006f, -.001f, .042f}}}};

// `line` becomes row `s` with its ends repeated `r` pixels further.
inline void widen(float* line, const float* s, int w, int r, int channels) {
  memcpy(line, s, sizeof(float) * size_t(w * channels));
  for (int i = 1; i <= r; ++i)
    for (int c = 0; c < channels; ++c) line[-i * channels + c] = s[c], line[(w - 1 + i) * channels + c] = s[(w - 1) * channels + c];
}

// (tmp: room for the picture, a row and 40 pixels more)
void blur(float* a, float* tmp, int w, int h, int channels, float sigma) {
  float k[16];
  const int r = low(15, int(3.f * sigma + 1.f));
  float total = 0;
  for (int i = 0; i <= r; ++i) k[i] = expf(-.5f * float(i * i) / (sigma * sigma)), total += i ? 2 * k[i] : k[i];
  for (int i = 0; i <= r; ++i) k[i] /= total;
  const int row = w * channels;
  for (int y = 0; y < h; ++y) {  // down the columns, then along the rows
    float* o = tmp + y * row;
    const float* c = a + y * row;
    for (int x = 0; x < row; ++x) o[x] = c[x] * k[0];
    for (int i = 1; i <= r; ++i) {
      const float *u = a + high(0, y - i) * row, *d = a + low(h - 1, y + i) * row;
      const float g = k[i];
      for (int x = 0; x < row; ++x) o[x] += (u[x] + d[x]) * g;
    }
  }
  float* line = tmp + h * row + r * channels;
  for (int y = 0; y < h; ++y) {
    const float* s = tmp + y * row;
    float* o = a + y * row;
    widen(line, s, w, r, channels);
    for (int x = 0; x < row; ++x) o[x] = line[x] * k[0];
    for (int i = 1; i <= r; ++i) {
      const float *u = line - i * channels, *d = line + i * channels;
      const float g = k[i];
      for (int x = 0; x < row; ++x) o[x] += (u[x] + d[x]) * g;
    }
  }
}

bool cholesky(float* a) {
  for (int j = 0; j < D; ++j) {
    for (int k = 0; k < j; ++k) {
      // (rows: a[i][j] -= a[i][k] a[j][k]; kept transposed, so that the inner loop runs along memory)
      const float l = a[k * D + j];
      const float* from = a + k * D;
      float* to = a + j * D;
      for (int i = j; i < D; ++i) to[i] -= l * from[i];
    }
    float d = a[j * D + j];
    if (!(d > 1e-6f)) return false;
    d = 1.f / sqrtf(d);
    for (int i = j; i < D; ++i) a[j * D + i] *= d;
  }
  return true;
}

// The nearest `keep` of `n` to the front (quickselect).
void nearest(float* d, int* at, int n, int keep) {
  int lo = 0, hi = n - 1;
  while (lo < hi) {
    const float pivot = d[(lo + hi) / 2];
    int i = lo, j = hi;
    while (i <= j) {
      while (d[i] < pivot) ++i;
      while (d[j] > pivot) --j;
      if (i <= j) {
        const float t = d[i];
        d[i] = d[j], d[j] = t;
        const int u = at[i];
        at[i++] = at[j], at[j--] = u;
      }
    }
    if (keep - 1 <= j) hi = j;
    else if (keep - 1 >= i) lo = i;
    else break;
  }
}
}  // namespace

// A first estimate: around each pixel, eight directions; in each the longest reach over which the averages
// still agree with one another (LPA-ICI, Foi and others). Works in brightness and two colour differences.
void estimate(const float* rgb, int w, int h, float* out, float* work) {
  constexpr int R = 9, kScales = 5;
  constexpr float reach[kScales] = {1, 2, 3, 5, 8};
  const int pw = w + 2 * R, ph = h + 2 * R, n = w * h;
  float *pad = work, *lo = pad + pw * ph * 3, *hi = lo + n * 3, *e = hi + n * 3, *best = e + n * 3;
  float *var = best + n * 3, *alive = var + n, *den = alive + n, *noise = den + n, *tmp = noise + n;  // (the last)
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const float* c = rgb + (y * w + x) * 3;
      float first = 1e30f, second = 1e30f;
      static constexpr int kAlong[4][2] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}};
      for (const auto& s : kAlong) {
        const float* a = rgb + (held(y + s[1], 0, h - 1) * w + held(x + s[0], 0, w - 1)) * 3;
        const float* b = rgb + (held(y - s[1], 0, h - 1) * w + held(x - s[0], 0, w - 1)) * 3;
        float q = 0;
        for (int k = 0; k < 3; ++k) q += (2 * c[k] - a[k] - b[k]) * (2 * c[k] - a[k] - b[k]);
        q = sqrtf(q) * .5f;
        if (q < first) second = first, first = q;
        else if (q < second) second = q;
      }
      noise[y * w + x] = (first + second) * (first + second) * .25f;
    }
  blur(noise, tmp, w, h, 1, 2.f);
  for (int i = 0; i < n; ++i) noise[i] = highf(2.f, lowf(20.f, sqrtf(noise[i]))) * .6f;
  for (int c = 0; c < 3; ++c)
    for (int y = 0; y < ph; ++y)
      for (int x = 0; x < pw; ++x) {
        const float* p = rgb + (held(y - R, 0, h - 1) * w + held(x - R, 0, w - 1)) * 3;
        pad[(c * ph + y) * pw + x] = c == 0 ? .299f * p[0] + .587f * p[1] + .114f * p[2]
                                   : c == 1 ? -.169f * p[0] - .331f * p[1] + .5f * p[2]
                                            : .5f * p[0] - .419f * p[1] - .081f * p[2];
      }
  memset(den, 0, sizeof(float) * size_t(n));
  memset(out, 0, sizeof(float) * size_t(n) * 3);
  for (int t = 0; t < 8; ++t) {
    const float cs = cosf(float(t) * .785398163f), sn = sinf(float(t) * .785398163f);
    for (int i = 0; i < n * 3; ++i) lo[i] = -1e9f, hi[i] = 1e9f;
    for (int i = 0; i < n; ++i) alive[i] = 1, var[i] = 1;
    for (int c = 0; c < 3; ++c)
      for (int y = 0; y < h; ++y) memcpy(best + (c * h + y) * w, pad + (c * ph + y + R) * pw + R, sizeof(float) * size_t(w));
    for (const float l : reach) {
      int off[361], taps = 0;
      float k[361], total = 0, square = 0;
      const float width = .55f + .22f * l;
      for (int dy = -R; dy <= R; ++dy)
        for (int dx = -R; dx <= R; ++dx) {
          const float u = float(dx) * cs + float(dy) * sn, v = -float(dx) * sn + float(dy) * cs, r = sqrtf(float(dx * dx + dy * dy));
          if (u <= -.01f || r > l + .5f) continue;
          float g = expf(-.5f * (v / width) * (v / width)) * expf(-.5f * (r / (l * .75f)) * (r / (l * .75f)));
          if (l == 1 && !dx && !dy) g = 1;
          if (g < .01f) continue;
          off[taps] = dy * pw + dx, k[taps++] = g, total += g;
        }
      for (int i = 0; i < taps; ++i) k[i] /= total, square += k[i] * k[i];
      memset(e, 0, sizeof(float) * size_t(n) * 3);
      for (int c = 0; c < 3; ++c)
        for (int y = 0; y < h; ++y) {
          float* o = e + (c * h + y) * w;
          const float* s = pad + (c * ph + y + R) * pw + R;
          for (int i = 0; i < taps; ++i) {
            const float g = k[i];
            const float* q = s + off[i];
            for (int x = 0; x < w; ++x) o[x] += q[x] * g;
          }
        }
      const float sd = sqrtf(square);
      const float *e0 = e, *e1 = e + n, *e2 = e + 2 * n;
      float *l0 = lo, *l1 = lo + n, *l2 = lo + 2 * n, *h0 = hi, *h1 = hi + n, *h2 = hi + 2 * n;
      float *b0 = best, *b1 = best + n, *b2 = best + 2 * n;
      for (int i = 0; i < n; ++i) {
        const float m = .8f * (sd * noise[i] + .35f), m2 = m * 1.3f;
        const float a0 = highf(l0[i], e0[i] - m), a1 = highf(l1[i], e1[i] - m2), a2 = highf(l2[i], e2[i] - m2);
        const float z0 = lowf(h0[i], e0[i] + m), z1 = lowf(h1[i], e1[i] + m2), z2 = lowf(h2[i], e2[i] + m2);
        const float ok = alive[i] * (a0 <= z0 ? 1.f : 0.f) * (a1 <= z1 ? 1.f : 0.f) * (a2 <= z2 ? 1.f : 0.f);
        alive[i] = ok;
        const bool on = ok > .5f;
        l0[i] = on ? a0 : l0[i], l1[i] = on ? a1 : l1[i], l2[i] = on ? a2 : l2[i];
        h0[i] = on ? z0 : h0[i], h1[i] = on ? z1 : h1[i], h2[i] = on ? z2 : h2[i];
        b0[i] = on ? e0[i] : b0[i], b1[i] = on ? e1[i] : b1[i], b2[i] = on ? e2[i] : b2[i];
        var[i] = on ? square : var[i];
      }
    }
    for (int i = 0; i < n; ++i) {
      const float g = 1.f / var[i];
      den[i] += g;
      for (int c = 0; c < 3; ++c) out[i * 3 + c] += best[c * n + i] * g;
    }
  }
  for (int i = 0; i < n; ++i) {  // back to red, green and blue
    const float y = out[i * 3] / den[i], u = out[i * 3 + 1] / den[i], v = out[i * 3 + 2] / den[i];
    out[i * 3] = highf(0, lowf(255, y + 1.4025f * v));
    out[i * 3 + 1] = highf(0, lowf(255, y - .3443f * u - .7144f * v));
    out[i * 3 + 2] = highf(0, lowf(255, y + 1.7730f * u));
  }
}

// One pass over the patches that reach into x0..x1, y0..y1: each is taken together with the patches most like
// it nearby (as `pilot` shows them), and what varies among them as the dots do is taken out (a Wiener filter;
// after Lebrun, Buades and Morel's NL-Bayes). The pilot is replaced by the result there.
void group(const float* z, float* pilot, int w, int h, int x0, int y0, int x1, int y1, int step, float* work) {
  const int n = w * h;
  float *sum = work, *count = sum + n * 3, *s2 = count + n, *tmp = s2 + n;
  float *S = tmp + n + w + 40, *L = S + D * D, *X = L + D * D, *B = X + kGroup * D, *C = B + kGroup * D, *dist = C + D * D;
  int* at = reinterpret_cast<int*>(dist + (2 * kReach + 1) * (2 * kReach + 1));
  for (int i = 0; i < n; ++i) {
    float q = 0;
    for (int k = 0; k < 3; ++k) q += (z[i * 3 + k] - pilot[i * 3 + k]) * (z[i * 3 + k] - pilot[i * 3 + k]);
    s2[i] = q / 3;
  }
  blur(s2, tmp, w, h, 1, 2.f);
  memset(C, 0, sizeof(float) * D * D);
  for (int a = 0; a < P * P; ++a)
    for (int b = 0; b < P * P; ++b) {
      int dy = b / P - a / P, dx = b % P - a % P;
      if (dy < 0) dy = -dy, dx = -dx;
      if (dy > 2 || dx > 2 || dx < -2) continue;
      for (int c = 0; c < 3; ++c)
        for (int d = 0; d < 3; ++d) C[(a * 3 + c) * D + b * 3 + d] = kDots[dy][dx + 2][c][d];
    }
  memset(sum, 0, sizeof(float) * size_t(n) * 4);
  const int right = w - P, bottom = h - P;
  const int px0 = high(0, x0 - P + 1), py0 = high(0, y0 - P + 1), px1 = low(right, x1 - 1), py1 = low(bottom, y1 - 1);
  for (int yy = py0; yy < py1 + step; yy += step)
    for (int xx = px0; xx < px1 + step; xx += step) {
      const int x = low(xx, px1), y = low(yy, py1);
      int found = 0;
      for (int v = high(0, y - kReach); v <= low(bottom, y + kReach); ++v)
        for (int u = high(0, x - kReach); u <= low(right, x + kReach); ++u) {
          float d = 0;
          for (int j = 0; j < P; ++j) {
            const float *p = pilot + ((y + j) * w + x) * 3, *q = pilot + ((v + j) * w + u) * 3;
            for (int k = 0; k < P * 3; ++k) d += (p[k] - q[k]) * (p[k] - q[k]);
          }
          dist[found] = d, at[found++] = v * w + u;
        }
      const int m = low(kGroup, found);
      nearest(dist, at, found, m);
      float mean[D] = {}, strength = 0;
      for (int i = 0; i < m; ++i) {
        float* a = X + i * D;
        for (int j = 0; j < P; ++j) memcpy(a + j * P * 3, pilot + (at[i] + j * w) * 3, sizeof(float) * P * 3);
        for (int k = 0; k < D; ++k) mean[k] += a[k];
        strength += s2[at[i] + (P / 2) * w + P / 2];
      }
      for (float& v : mean) v /= float(m);
      strength = strength / float(m) * 3.f + .05f;
      memset(S, 0, sizeof(float) * D * D);
      for (int i = 0; i < m; ++i) {
        float* a = X + i * D;
        for (int k = 0; k < D; ++k) a[k] -= mean[k];
        for (int p = 0; p < D; ++p) {
          const float v = a[p] / float(m);
          float* s = S + p * D;
          for (int q = p; q < D; ++q) s[q] += v * a[q];
        }
      }
      for (int p = 0; p < D; ++p)
        for (int q = p; q < D; ++q) {
          S[q * D + p] = S[p * D + q];
          L[p * D + q] = S[p * D + q] + strength * C[p * D + q] + (p == q ? .02f : 0.f);
        }
      if (!cholesky(L)) continue;
      // mean + S (S + dots)^-1 (picture - mean), for all of the group at once: a row of B for each value
      for (int i = 0; i < m; ++i)
        for (int j = 0; j < P; ++j)
          for (int k = 0; k < P * 3; ++k) B[(j * P * 3 + k) * m + i] = z[(at[i] + j * w) * 3 + k] - mean[j * P * 3 + k];
      for (int p = 0; p < D; ++p) {
        float* b = B + p * m;
        const float d = 1.f / L[p * D + p];
        for (int i = 0; i < m; ++i) b[i] *= d;
        for (int q = p + 1; q < D; ++q) {
          const float l = L[p * D + q];
          float* g = B + q * m;
          for (int i = 0; i < m; ++i) g[i] -= l * b[i];
        }
      }
      for (int p = D - 1; p >= 0; --p) {
        float* b = B + p * m;
        for (int q = p + 1; q < D; ++q) {
          const float l = L[p * D + q];
          const float* g = B + q * m;
          for (int i = 0; i < m; ++i) b[i] -= l * g[i];
        }
        const float d = 1.f / L[p * D + p];
        for (int i = 0; i < m; ++i) b[i] *= d;
      }
      for (int k = 0; k < D; ++k) {
        float r[kGroup];
        for (int i = 0; i < m; ++i) r[i] = mean[k];
        for (int q = 0; q < D; ++q) {
          const float s = S[k * D + q];
          const float* b = B + q * m;
          for (int i = 0; i < m; ++i) r[i] += s * b[i];
        }
        const int j = k / (P * 3), u = k % (P * 3);
        for (int i = 0; i < m; ++i) sum[(at[i] + j * w) * 3 + u] += r[i];
        if (u % 3 == 0)
          for (int i = 0; i < m; ++i) count[at[i] + j * w + u / 3] += 1;
      }
    }
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) {
      const int i = y * w + x;
      for (int k = 0; k < 3; ++k) pilot[i * 3 + k] = count[i] > 0 ? highf(0, lowf(255, sum[i * 3 + k] / count[i])) : z[i * 3 + k];
    }
}

// x0..x1, y0..y1 of `a` (red, green, blue, cover; premultiplied) kScale times as large: Lanczos, then the
// average along each edge's own direction, which takes its steps away, then the edge tightened across.
void enlarge(const float* a, int w, int h, int x0, int y0, int x1, int y1, uint32_t* out, int stride, float* work) {
  constexpr int s = kScale, kAround = 5;  // texels around the part that its result depends on
  const int cw = x1 - x0 + 2 * kAround, ch = y1 - y0 + 2 * kAround, W = cw * s, H = ch * s, n = W * H;
  float *e = work, *f = e + n * 4, *t = f + n * 4, *lo = t + (n + W + 40) * 4, *hi = lo + n * 4, *J = hi + n * 4, *dir = J + n * 3;
  float weight[s][4];
  for (int i = 0; i < s; ++i) {
    const float at = (float(i) + .5f) / s - .5f, frac = at - floorf(at);
    float total = 0;
    for (int j = 0; j < 4; ++j) {
      const float d = fabsf(float(j - 1) - frac), u = 3.14159265f * d;
      total += weight[i][j] = d >= 2 ? 0 : d < 1e-4f ? 1 : 2 * sinf(u) * sinf(u * .5f) / (u * u);
    }
    for (float& v : weight[i]) v /= total;
  }
  auto texel = [&](int x, int y) { return a + (held(y, 0, h - 1) * w + held(x, 0, w - 1)) * 4; };
  for (int Y = 0; Y < H; ++Y)
    for (int X = 0; X < W; ++X) {
      const int bx = x0 - kAround + X / s - (X % s * 2 + 1 < s), by = y0 - kAround + Y / s - (Y % s * 2 + 1 < s);
      const float *wx = weight[X % s], *wy = weight[Y % s];
      float v[4] = {}, l[4] = {1e9f, 1e9f, 1e9f, 1e9f}, g[4] = {-1e9f, -1e9f, -1e9f, -1e9f};
      for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i) {
          const float* c = texel(bx + i - 1, by + j - 1);
          const float k = wx[i] * wy[j];
          for (int q = 0; q < 4; ++q) v[q] += c[q] * k;
          if ((i == 1 || i == 2) && (j == 1 || j == 2))
            for (int q = 0; q < 4; ++q) l[q] = lowf(l[q], c[q]), g[q] = highf(g[q], c[q]);
        }
      for (int q = 0; q < 4; ++q) e[(Y * W + X) * 4 + q] = highf(l[q], lowf(g[q], v[q]));
    }
  // which way the edges run (the structure tensor)
  memcpy(f, e, sizeof(float) * size_t(n) * 4);
  blur(f, t, W, H, 4, s * .4f);
  for (int Y = 0; Y < H; ++Y)
    for (int X = 0; X < W; ++X) {
      const float *l = f + (Y * W + high(0, X - 1)) * 4, *r = f + (Y * W + low(W - 1, X + 1)) * 4;
      const float *u = f + (high(0, Y - 1) * W + X) * 4, *d = f + (low(H - 1, Y + 1) * W + X) * 4;
      float xx = 0, xy = 0, yy = 0;
      for (int q = 0; q < 4; ++q) {
        const float gx = (r[q] - l[q]) * .5f, gy = (d[q] - u[q]) * .5f;
        xx += gx * gx, xy += gx * gy, yy += gy * gy;
      }
      float* o = J + (Y * W + X) * 3;
      o[0] = xx, o[1] = xy, o[2] = yy;
    }
  blur(J, t, W, H, 3, s * 1.3f);
  for (int i = 0; i < n; ++i) {
    const float A = J[i * 3], b = J[i * 3 + 1], c = J[i * 3 + 2], d = sqrtf((A - c) * (A - c) + 4 * b * b);
    const float clear = d / (A + c + 3), th = .5f * atan2f(2 * b, A - c) + 1.57079633f;
    dir[i * 3] = cosf(th), dir[i * 3 + 1] = sinf(th);
    dir[i * 3 + 2] = highf(0, lowf(1, clear * clear * 1.5f - .35f));
  }
  constexpr int kSteps = 7;  // 2.2 texels each way
  float fall[kSteps + 1];
  for (int i = 0; i <= kSteps; ++i) fall[i] = expf(-.5f * (float(i) / (kSteps * .55f)) * (float(i) / (kSteps * .55f)));
  for (int Y = 0; Y < H; ++Y)
    for (int X = 0; X < W; ++X) {
      const int at = Y * W + X;
      const float mix = dir[at * 3 + 2];
      float* o = f + at * 4;
      for (int q = 0; q < 4; ++q) o[q] = e[at * 4 + q];
      if (mix <= 0) continue;
      float acc[4] = {o[0], o[1], o[2], o[3]}, total = 1;
      for (int side = -1; side <= 1; side += 2) {
        float px = float(X), py = float(Y), dx = float(side) * dir[at * 3], dy = float(side) * dir[at * 3 + 1];
        for (int i = 1; i <= kSteps; ++i) {
          px += dx, py += dy;
          const float cx = highf(0, lowf(float(W) - 1.001f, px)), cy = highf(0, lowf(float(H) - 1.001f, py));
          const int ix = int(cx), iy = int(cy);
          const float fx = cx - float(ix), fy = cy - float(iy);
          const float *p = e + (iy * W + ix) * 4, *r = p + W * 4;
          const float w00 = (1 - fx) * (1 - fy) * fall[i], w10 = fx * (1 - fy) * fall[i], w01 = (1 - fx) * fy * fall[i], w11 = fx * fy * fall[i];
          for (int q = 0; q < 4; ++q) acc[q] += p[q] * w00 + p[q + 4] * w10 + r[q] * w01 + r[q + 4] * w11;
          total += fall[i];
          const float* v = dir + (int(cy + .5f) * W + int(cx + .5f)) * 3;
          const float flip = v[0] * dx + v[1] * dy < 0 ? -1.f : 1.f;
          dx = v[0] * flip, dy = v[1] * flip;
        }
      }
      for (int q = 0; q < 4; ++q) o[q] += (acc[q] / total - o[q]) * mix;
    }
  for (int pass = 0; pass < 2; ++pass) {
    // the least and the most within two pixels: tightening stays between them
    for (int Y = 0; Y < H; ++Y) {
      const float* r[5];
      for (int j = 0; j < 5; ++j) r[j] = f + held(Y + j - 2, 0, H - 1) * W * 4;
      float *l = J + 8, *g = l + W * 4 + 16;
      for (int i = 0; i < W * 4; ++i) {
        l[i] = lowf(lowf(lowf(r[0][i], r[1][i]), lowf(r[2][i], r[3][i])), r[4][i]);
        g[i] = highf(highf(highf(r[0][i], r[1][i]), highf(r[2][i], r[3][i])), r[4][i]);
      }
      for (int j = 1; j <= 2; ++j)
        for (int q = 0; q < 4; ++q) {
          l[-j * 4 + q] = l[q], l[(W - 1 + j) * 4 + q] = l[(W - 1) * 4 + q];
          g[-j * 4 + q] = g[q], g[(W - 1 + j) * 4 + q] = g[(W - 1) * 4 + q];
        }
      float *a0 = lo + Y * W * 4, *b0 = hi + Y * W * 4;
      for (int i = 0; i < W * 4; ++i) {
        a0[i] = lowf(lowf(lowf(l[i - 8], l[i - 4]), lowf(l[i], l[i + 4])), l[i + 8]);
        b0[i] = highf(highf(highf(g[i - 8], g[i - 4]), highf(g[i], g[i + 4])), g[i + 8]);
      }
    }
    memcpy(e, f, sizeof(float) * size_t(n) * 4);
    blur(e, t, W, H, 4, s * .55f);
    for (int i = 0; i < n * 4; ++i) f[i] = highf(lo[i], lowf(hi[i], f[i] + 1.1f * (f[i] - e[i])));
  }
  for (int Y = 0; Y < (y1 - y0) * s; ++Y)
    for (int X = 0; X < (x1 - x0) * s; ++X) {
      const float* v = f + ((Y + kAround * s) * W + X + kAround * s) * 4;
      const float cover = highf(0, lowf(255, v[3]));
      auto byte = [&](float c) { return uint32_t(highf(0, lowf(cover, c)) + .5f); };
      out[Y * stride + X] = uint32_t(cover + .5f) << 24 | byte(v[0]) << 16 | byte(v[1]) << 8 | byte(v[2]);
    }
}
}  // namespace afu::undither::AFU_KERNEL
