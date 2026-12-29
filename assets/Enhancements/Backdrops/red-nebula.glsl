// SPDX-License-Identifier: GPL-3.0-or-later
// A long red-brown bank of gas with a blue lower hem, as behind the Enterprise in one of the game's own films (FINALE2.FVF).
// It lies at a fixed place on the sky: q is the way from its middle (x along the bank, y down), as a slope. Stars show through.
// By Scavanger (https://github.com/Scavanger).
const vec3 ALONG = vec3(.34652, -.39573, -.85048), DOWN = vec3(.14938, -.87181, .46651), MIDDLE = vec3(-.92607, -.28870, -.24299);
vec4 soft(vec2 p, vec3 d) {
  float z = dot(d, MIDDLE);
  if (z < .2) return vec4(0.);
  vec2 q = vec2(dot(d, ALONG), dot(d, DOWN)) / z;
  if (abs(q.y) > .30 || q.x < -.40) return vec4(0.);
  // it is narrow at its end and widens along the way
  float t = smoothstep(-.10, .32, q.x);
  float mid = mix(-.040, -.030, t), high = mix(.052, .098, t), low = mix(.052, .104, t);
  vec3 s = vec3(q.x * 5.5, q.y * 15., 2.);
  vec3 w = vec3(fbm(s + 11., 4), fbm(s + 37., 4), fbm(s * .5 + 5., 3)) - .46;
  float y = q.y - mid + w.x * .055;
  float a = smoothstep(high, high * .35, -y) * smoothstep(low, low * .60, y) * smoothstep(-.250, -.175, q.x + w.y * .10);
  if (a <= 0.) return vec4(0.);
  // threads drawn out along the bank
  vec3 k = vec3(q.x * 13. + w.y * 1.6, q.y * 40. + w.x * 2.6, 7.);
  float big = fbm(k * .45 + 3., 5), fine = fbm(k * 1.3 + 50., 5), thread = 1. - abs(2. * fbm(k * .8 + 80., 4) / .94 - 1.);
  float l = clamp(.36 + 1.5 * (big - .46) + .7 * (fine - .46) + .22 * smoothstep(.70, 1., thread), 0., 1.3);
  vec3 c = mix(vec3(.012, .0040, .0050), vec3(.062, .0170, .0140), smoothstep(.0, .75, l));
  c = mix(c, vec3(.150, .052, .036), smoothstep(.55, 1.15, l));
  // violet shadows, and the cold hem below
  c = mix(c, vec3(.022, .0070, .024), .55 * smoothstep(.02, .20, w.z + .10) * smoothstep(.75, .3, l));
  float hem = smoothstep(low * .38, low * .85, y) * smoothstep(-.02, .20, q.x);
  c = mix(c, vec3(.0065, .0095, .021) * (.6 + 1.2 * big), hem * .85);
  return vec4(c * a, a * (.35 + .5 * clamp(l, 0., 1.)));
}
vec3 backdrop(vec2 p, vec3 d) {
  vec4 s = soft_layer();
  cover = clamp(s.a, 0., 1.);
  return s.rgb;
}
