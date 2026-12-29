// SPDX-License-Identifier: GPL-3.0-or-later
// By Scavanger (https://github.com/Scavanger).
// Horst III below the ship, as in the game's own film of the arrival there: a dry, brown world with sandy ridges and snow
// in the hollows, the sun ahead of the ship and night behind it.
// The planet is so large and far that the camera's own moves do not shift it: only the way it looks counts.
#pragma lattice
const vec3 DOWN = vec3(-.2857, -.9273, .2406);  // the way to its middle
const float FAR = 1.372;                        // its middle, in its radii (it fills 46.8 degrees to each side)
const vec3 AHEAD = vec3(.0708, .2300, .9706);   // across DOWN, towards the bow
const vec3 SIDE = vec3(.9558, -.2944, .0002);
float hump(float d, float w) { d /= w; return exp(-d * d); }
// how far q is from the line a - b
float seg(vec2 q, vec2 a, vec2 b) {
  q -= a; b -= a;
  return length(q - b * clamp(dot(q, b) / dot(b, b), 0., 1.));
}
// what changes slowly over the ground, worked out in a smaller picture: how the lines wander (xyz) and the broad patches (w)
vec4 wide(vec2 p, vec3 d) {
  vec3 o = -DOWN * FAR;
  vec2 hit = sph(o, d, 1.);
  vec3 n = normalize(o + d * (hit.x > 0. ? hit.x : dot(d, DOWN) * FAR));
  if (dot(n, AHEAD) < -.62) return vec4(.44);  // night
  vec3 w = vec3(fbm(n * 9. + 3., 3), fbm(n * 9. + 17., 3), fbm(n * 9. + 31., 3));
  return vec4(w, fbm(n * 6. + (w - .44) * .5 + 9., 4));
}
vec3 backdrop(vec2 p, vec3 d) {
  vec3 o = -DOWN * FAR;
  float b = dot(d, DOWN) * FAR, m = b > 0. ? length(o + d * b) : 9.;  // how close the look passes to the middle
  float px = 2. / (u_size.y * u_zoom);
  vec3 across = normalize(d - DOWN * dot(d, DOWN) + 1e-5);
  float day = smoothstep(-.55, .75, dot(across, AHEAD));
  // the air: a thin, pale blue-grey band over the lit edge
  float h = (m - 1.) / .021;
  vec3 air = vec3(.042, .044, .047) * day * day * exp(-max(h, 0.) * 1.45) * smoothstep(6., 3., h);
  cover = 0.;
  if (m > 1.03) { cover = clamp(dot(air, vec3(9.)), 0., 1.); return air; }
  vec2 hit = sph(o, d, 1.);
  if (hit.x < 0.) { cover = clamp(dot(air, vec3(14.)), 0., 1.); return air; }
  cover = 1.;
  vec3 n = normalize(o + d * hit.x);
  vec2 q = vec2(dot(n, SIDE), dot(n, AHEAD));  // the ground as a map: the bow's way is up
  // day and night
  float s = q.y, l = smoothstep(-.47, .36, s);
  l = l * l * (.35 + .65 * l) + .14 * smoothstep(-.60, -.28, s);
  if (l < .002) return vec3(0.);
  vec4 far = wide_at(p);
  vec3 w = far.xyz - .44;
  vec3 v = vec3(n3(n * 60. + 5.), n3(n * 60. + 27.), n3(n * 60. + 49.)) - .5;
  vec2 k = q + w.xy * .075 + v.xy * .012;
  float broad = far.w, mid = fbm(n * 38. + w * .6 + 40., 4), fine = fbm(n * 170. + v, 3);
  // threads of sand, thin and frayed, more of them in some parts than in others
  float r1 = 1. - abs(2. * fbm(n * 9. + w * 1.1 + v * .15 + 60., 4) / .94 - 1.);
  float r2 = 1. - abs(2. * fbm(n * 27. + w * 2. + v * .4 + 80., 3) / .875 - 1.);
  float r3 = 1. - abs(2. * fbm(n * 80. + w * 2. + 100., 3) / .875 - 1.);
  float some = smoothstep(.40, .60, broad + .30 * (q.y - .1));
  float veins = smoothstep(.93, 1., r1) * .55 * some + .45 * smoothstep(.88, 1., r2) * some + .40 * smoothstep(.84, 1., r3) * (.35 + some);
  // the large ones of the film
  float sand = hump(min(min(seg(k, vec2(-.35,.119), vec2(-.203,.129)), seg(k, vec2(-.203,.129), vec2(-.134,.11))), seg(k, vec2(-.134,.11), vec2(-.053,.106))), .012);
  sand = max(sand, .9 * hump(min(seg(k, vec2(-.042,.136), vec2(.01,.119)), seg(k, vec2(.01,.119), vec2(.048,.066))), .007));
  sand = max(sand, .75 * hump(min(min(min(seg(k, vec2(-.234,.032), vec2(-.167,.094)), seg(k, vec2(-.167,.094), vec2(-.191,.134))), seg(k, vec2(-.191,.134), vec2(-.17,.208))), seg(k, vec2(-.17,.208), vec2(-.131,.285))), .006));
  sand = max(sand, .65 * hump(min(seg(k, vec2(-.234,.134), vec2(-.193,.204)), seg(k, vec2(-.193,.204), vec2(-.172,.254))), .006));
  sand = max(sand, .75 * hump(min(min(seg(k, vec2(-.107,.327), vec2(-.047,.336)), seg(k, vec2(-.047,.336), vec2(.026,.29))), seg(k, vec2(.026,.29), vec2(.086,.265))), .017));
  sand = max(sand, .50 * hump(min(seg(k, vec2(-.229,-.253), vec2(-.158,-.262)), seg(k, vec2(-.158,-.262), vec2(-.081,-.237))), .016));
  sand = clamp(max(veins, sand * 1.6) * (.05 + 1.25 * mid + 1.1 * (fine - .4)), 0., 1.);
  // snow and pale dust
  k = q + w.xy * .11 + v.xy * .02;
  float snow = hump(seg(k, vec2(.103,.387), vec2(.194,.581)), .040);
  snow = max(snow, .65 * hump(seg(k, vec2(.084,.245), vec2(.058,.154)), .013));
  snow = max(snow, .75 * hump(min(seg(k, vec2(-.008,-.182), vec2(-.034,-.376)), seg(k, vec2(.028,-.175), vec2(.05,-.243))), .016));
  snow = clamp(smoothstep(.25, .75, snow * (.05 + 1.6 * mid + 1.2 * (fine - .4))), 0., 1.);
  vec3 c = mix(vec3(.053, .0430, .0275), vec3(.075, .0560, .0335), smoothstep(.38, .62, broad)) * (.76 + .52 * mid) * (.74 + .60 * fine);
  c = mix(c, vec3(.175, .142, .090) * (.70 + .6 * fine), sand * .85);
  c = mix(c, vec3(.250, .238, .205) * (.70 + .6 * fine), snow * .9);
  // the hills' shading, from the noise a little nearer to the sun
  float e = max(.003, px * hit.x);
  c *= clamp(1. - (fbm((n + AHEAD * e) * 38. + w * .6 + 40., 4) - mid) * 2.6, .70, 1.35);
  // the haze towards the edge
  float edge = 1. - max(dot(n, -d), 0.);
  c *= l;
  c = mix(c, vec3(.090, .078, .062) * l, .55 * smoothstep(.55, 1., edge));
  return mix(c, air + c * .4, smoothstep(px, -px, (1. - m) - px));
}
