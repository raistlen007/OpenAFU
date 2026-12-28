// SPDX-License-Identifier: GPL-3.0-or-later
// By Scavanger.
// Allanor, as in the game's own film of the arrival there (ADMARRIV.FVF): a soft, cloudy green day side with torn
// ground along the edge of night, and a night side that is not quite dark.
// The ship's camera stays at the origin. "progress" (0 to 1 over the film) moves the eye past the planet in a straight line instead. (Its moon is an object of the scene, on the same course: see admarriv.json.)
// Lengths are in radii of the planet, whose middle is the origin.
const vec3 FROM = vec3(1.06314, -.13743, -3.14994), WAY = vec3(-.1030, .0675, .5396);  // where the eye starts, and its way
// the lamp of the film stands close to the planet, so that it lights less than half: day begins where dot(n, SUN) is DAWN
const vec3 SUN = vec3(.8048, .5823, .1150), DARK = vec3(-.5760, -.6980, -.4250);  // DARK: the way to the weak light on the night side
const float DAWN = .200;
const vec3 ALONG = vec3(-.5507, .8050, -.2223);  // along the edge of night, towards the upper right
const vec3 RIGHT = vec3(-.9436, -.0119, -.3310), UP = vec3(0., .9994, -.0359);  // the ground as a map, seen from the eye
float blot(vec2 q, vec2 a, float r) { q -= a; return exp(-dot(q, q) / (r * r)); }
// the ground's height: hills drawn out along the edge of night
float hills(vec3 n, int o) {
  vec3 s = n - ALONG * dot(n, ALONG) * .55;
  return fbm(s * 21. + 3., o) + .55 * ridge(s * 9. + 31., 3);
}
vec3 planet(vec3 n) {
  float s = dot(n, SUN) - DAWN;
  // night: a weak light from the other side
  vec3 night = vec3(.0118, .0116, .0082) * smoothstep(.20, .85, dot(n, DARK)) * (.85 + .3 * n3(n * 5.));
  if (s < -.12) return night;
  vec2 q = vec2(dot(n, RIGHT), dot(n, UP));
  vec3 g = n - ALONG * dot(n, ALONG) * .45;
  vec3 w = vec3(n3(g * 6. + 3.), n3(g * 6. + 17.), n3(g * 6. + 31.)) - .5;
  float broad = fbm(g * 5. + w * .8 + 9., 4), mid = fbm(g * 17. + w * 1.6 + 50., 5), fine = fbm(g * 90. + w * 3. + 70., 4);
  // the slope towards the sun; the ground is torn where the film's is
  float torn = smoothstep(-.10, .10, q.y + .3 * q.x + .5 * (broad - .47)) * (1. - .6 * smoothstep(.50, .80, q.y)) * smoothstep(.40, .56, fbm(g * 8. + w + 120., 3) + .06);
  float e = .0035, h = hills(n, 6);
  float slope = (hills(normalize(n + SUN * e), 6) - h) / e;
  float near = 1. - smoothstep(-.02, .19, s);  // low sun, long shadows
  float t = max(s - slope * (.0015 + .0125 * near * torn), 0.);
  float l = 1. - exp(-t * t / (t + .014) * 3.);
  vec3 c = mix(vec3(.0770, .1410, .0670), vec3(.0790, .1350, .0750), smoothstep(.35, .62, broad));
  c *= .55 + .62 * mid + .34 * fine;
  // dark spots and bluish veils
  float dark = max(max(blot(q, vec2(-.53, -.05), .13), .8 * blot(q, vec2(-.60, -.51), .09)), .5 * blot(q, vec2(-.30, .18), .14));
  c *= 1. - .62 * clamp(dark * smoothstep(.30, .72, fbm(g * 30. + w * 5. + 140., 5) + .08), 0., 1.);
  c *= 1. - .20 * smoothstep(.52, .72, fbm(g * 24. + w * 4. + 180., 5));  // small smudges everywhere
  c = mix(c, vec3(.0720, .1240, .0920), .7 * max(blot(q, vec2(-.75, .36), .17), blot(q, vec2(-.54, .63), .20)));
  c = mix(c, c * vec3(1.06, 1.10, .92), max(blot(q, vec2(-.55, .20), .14), blot(q, vec2(-.78, -.25), .15)) * .5);
  return c * l * 1.10 + night;
}
vec3 backdrop(vec2 p, vec3 d) {
  vec3 o = FROM + WAY * u_progress, c = vec3(0.);
  float px = 2. / (u_size.y * u_zoom);
  cover = 0.;
  // a smooth edge one point wide
  float b = -dot(o, d), h = length(o + d * b);
  float a = b > 0. ? smoothstep(.75, -.75, (h - 1.) / (px * b)) : 0.;
  if (a > 0.) {
    vec2 hit = sph(o, d, 1.);
    c = planet(normalize(o + d * (hit.x > 0. ? hit.x : b))) * a;
    cover = a;
  }
  return c;
}
