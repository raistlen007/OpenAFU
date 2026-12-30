// SPDX-License-Identifier: GPL-3.0-or-later
// A shining red sun where the game's own viewscreen has one (vwwonk.spr): a white-hot middle in a smooth red glow, with
// a few short, soft rays of uneven length, as the sun over Morassia has (sunrise.glsl).
// "sun" is the way to it. "progress" (0 to 1) lets the rays shimmer, and ends as it began.
const float R = .1125;  // how far the red glow reaches, as a slope
vec4 soft(vec2 p, vec3 d) {
  vec3 z = normalize(u_sun), x = normalize(cross(vec3(0, 1, 0), z)), y = cross(z, x);
  float c = dot(d, z);
  if (c < .3) return vec4(0.);
  vec2 q = vec2(dot(d, x), dot(d, y)) / c / R;
  float r = length(q), a = atan(q.y, q.x), t = u_progress * 2. * PI, rays = 0.;
  const float RAY[8] = float[](.32, 1.15, 1.72, 2.38, 3.30, 4.02, 4.83, 5.83);
  const float LONG[8] = float[](.9, .7, 1.15, .65, 1.05, .8, 1.2, .7);
  for (int i = 0; i < 8; i++) {
    float o = mod(a - RAY[i] + PI, 2. * PI) - PI, k = float(i);
    float len = LONG[i] * (1. + .10 * sin(t * (5. + mod(k * 3., 7.)) + k * 2.1));
    if (abs(o) < 1.2) rays += exp(-pow(r * sin(o) / (.020 + .045 * r), 2.)) * exp(-r / (.155 * len));
  }
  vec3 l = vec3(1.6, 1.25, 1.0) * exp(-pow(r / .135, 2.6));                                    // the sun itself
  l += vec3(1., .22, .13) * .80 * exp(-pow(r / .20, 1.5)) + vec3(1., .15, .085) * 1.0 * rays;
  l += vec3(.36, .017, .013) * exp(-r / .24) + vec3(.062, .0026, .0032) * exp(-r / .55);      // its glow
  return vec4(l, 1.);
}
vec3 backdrop(vec2 p, vec3 d) {
  vec3 l = soft_layer().rgb;
  return sqrt(stars(d, .27 / min(u_size.y, 1080.))) * .26 * (1. - clamp(l.r * 9., 0., 1.)) + l;
}
