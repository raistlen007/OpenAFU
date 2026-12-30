// SPDX-License-Identifier: GPL-3.0-or-later
// A red star as on the game's own viewscreen (vwwonk.spr): a white-hot middle in a peach glow with faint rays, a
// deep red corona that ends in a thin brighter ring, haze round it, and a lens's faint blue ghosts opposite it.
// "sun" is the way to it. "progress" (0 to 1) lets the rays shimmer, and ends as it began.
#pragma lattice
const float R = .1125;  // the ring's radius, as a slope
float ghost(vec2 q, vec2 at, float r) { return smoothstep(r, r * .80, length(q - at)); }
vec4 soft(vec2 p, vec3 d) {
  vec3 z = normalize(u_sun), x = normalize(cross(vec3(0, 1, 0), z)), y = cross(z, x);
  float c = dot(d, z);
  if (c < .3) return vec4(0.);
  vec2 q = vec2(dot(d, x), dot(d, y)) / c / R;
  float r = length(q);
  vec2 e = q / max(r, 1e-4);
  float t = u_progress * 2. * PI;
  // rays: many of uneven length, each slowly longer and shorter
  float a = atan(e.y, e.x), rays = 0.;
  for (int i = 0; i < 3; i++) {
    float n = float(12 + i * 5), k = float(i);
    float w = abs(sin(a * n * .5 + k * 1.3 + .10 * sin(t * (2. + k) + k)));
    float len = .5 + .5 * sin(a * (3. + 2. * k) + k * 2.1 + .5 * sin(t * (3. - k) + k));
    rays += exp(-w * w * (24. + 150. * r * r)) * (.35 + .65 * len);
  }
  rays *= exp(-r * 3.1) * smoothstep(.12, .32, r);
  vec3 l = vec3(1., .97, .94) * 1.7 * exp(-pow(r / .185, 2.4));
  l += vec3(1., .60, .42) * .50 * exp(-pow(r / .30, 1.7));
  l += vec3(.62, .13, .12) * .12 * exp(-pow(r / .62, 2.2));
  l += vec3(1., .62, .50) * rays * .34;
  float in_ = smoothstep(1.03, .97, r);
  l += vec3(.085, .0040, .0125) * in_ * (1. - .52 * smoothstep(.72, .93, r));
  l += vec3(.050, .0035, .0040) * exp(-pow((r - .985) / .030, 2.));
  l += vec3(.030, .0026, .0048) * exp(-max(r - 1., 0.) * 2.2) * (1. - in_);
  return vec4(l, 1.);
}
vec3 backdrop(vec2 p, vec3 d) {
  vec3 z = normalize(u_sun);
  vec3 s = sqrt(stars(d, .27 / min(u_size.y, 1080.))) * .26;
  vec3 glow = soft_layer().rgb;
  // the ghosts lie on the line from the star through the picture's middle
  vec3 x = normalize(cross(vec3(0, 1, 0), z)), y = cross(z, x);
  float c = max(dot(d, z), .2);
  vec2 q = vec2(dot(d, x), dot(d, y)) / c / R;
  vec3 g = vec3(.0012, .0016, .0055) * ghost(q, vec2(1.82, -.09), .58) + vec3(.0010, .0032, .0060) * ghost(q, vec2(1.74, -.06), .40)
         + vec3(.0010, .0045, .0075) * ghost(q, vec2(-2.05, .07), .27) + vec3(.002, .010, .024) * ghost(q, vec2(-2.05, .07), .11);
  return s * (1. - clamp(glow.r * 2.2, 0., 1.)) + glow + g;
}
