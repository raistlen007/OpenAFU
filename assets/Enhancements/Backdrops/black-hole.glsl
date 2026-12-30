// SPDX-License-Identifier: GPL-3.0-or-later
// A black hole as on the game's own viewscreen (vwsthole.spr): a dark disc in a white halo that fades outwards.
// "sun" is the way to it. Its gravity bends the light of the stars behind, so near it they are drawn out into
// arcs and the innermost show a second time on the far side. "progress" (0 to 1) turns the halo once round.
#pragma lattice
const float DISC = .0505;                // the dark disc's radius, as a slope
const float RING = DISC * 1.42;          // where a star exactly behind it would be seen as a ring
vec4 soft(vec2 p, vec3 d) {
  vec3 z = normalize(u_sun), x = normalize(cross(vec3(0, 1, 0), z)), y = cross(z, x);
  float c = dot(d, z);
  if (c < .3) return vec4(0.);
  vec2 q = vec2(dot(d, x), dot(d, y)) / c / DISC;
  float r = length(q);
  if (r > 6.) return vec4(0.);
  // glowing gas on its way round, drawn out along its orbit
  float a = atan(q.y, q.x) - u_progress * 2. * PI, turn = log(max(r, .5)) * 1.6;
  vec2 e = vec2(cos(a + turn), sin(a + turn));
  float n = fbm(vec3(e * 1.7, r * 1.9 + 4.), 4) - .47, fine = fbm(vec3(e * 3.4 + 20., r * 6.5), 4) - .47;
  float s = max(r - 1., 0.);
  float l = .66 * exp(-s * 3.1) + .08 * exp(-s * 1.15);
  l *= 1. + (.50 * n + .42 * fine) * smoothstep(0., .35, s);
  l *= smoothstep(5.8, 2.6, r);
  return vec4(vec3(.97, .985, 1.) * l, 1.);
}
vec3 backdrop(vec2 p, vec3 d) {
  vec3 z = normalize(u_sun);
  float c = dot(d, z), px = 2. / (u_size.y * u_zoom);
  vec3 side = d - z * c;
  float t = length(side) / max(c, .05);      // the way from its middle, as a slope
  vec3 from = d;
  if (c > .05 && t > 1e-5) from = normalize(z + side / length(side) * (t - RING * RING / t));
  vec3 s = sqrt(stars(from, .27 / min(u_size.y, 1080.))) * .34;
  float edge = smoothstep(DISC - px, DISC + px, t);
  if (c <= .05) edge = 1.;
  // light that went round it: a thin bright line at the edge
  float w = max(DISC * .022, px), line = (t - DISC * 1.03) / w;
  vec3 glow = soft_layer().rgb;
  return (s * (1. - clamp(glow.g * 1.3, 0., 1.)) + glow + vec3(.45, .46, .47) * exp(-line * line)) * edge;
}
