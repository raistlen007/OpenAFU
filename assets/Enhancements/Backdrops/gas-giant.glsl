// SPDX-License-Identifier: GPL-3.0-or-later
// By Scavanger (https://github.com/Scavanger).
// The gas giant of the film 5THARRIV.FVF, as in the game's own picture: cream and rust-red cloud bands that sweep down to the right,
// night at the lower left and a thin violet haze along the edge.
// The camera only tilts in that film, so everything is placed by direction.
#pragma lattice
const vec3 MIDDLE = vec3(-.1250, .4478, .8854);  // the way to its middle
const float FAR = 1.4994;                        // its middle, in its radii (it fills 41.8 degrees to each side)
const vec2 EYE = vec2(.42, -.75);                // the bands are arcs about this place on the map
const vec2 EYE2 = vec2(1.05, -.80);              // and the pale clouds at the upper right about this one
// the sky as a map: x to the right, y down (an angle)
vec2 chart(vec3 d) { return vec2(-d.x / length(d.yz), atan(-d.y, d.z)); }
float hump(float d, float w) { d /= w; return exp(-d * d); }
float seg(vec2 q, vec2 a, vec2 b) {  // how far q is from the line a - b
  q -= a; b -= a;
  return length(q - b * clamp(dot(q, b) / dot(b, b), 0., 1.));
}
float way(vec2 q, vec2 a, vec2 b, vec2 c) { return min(seg(q, a, b), seg(q, b, c)); }
float way(vec2 q, vec2 a, vec2 b, vec2 c, vec2 e) { return min(way(q, a, b, c), seg(q, c, e)); }
// noise drawn out along the bands: how fine across, how fine along
vec3 drawn(vec2 m, vec2 eye, float across, float along, float seed) {
  vec2 r = m - eye;
  return vec3(length(r) * across, atan(r.x, r.y) * along, seed);
}
// 1 where the clouds run about EYE2: the pale ones and those to the right
float turned(vec2 m) { return max(smoothstep(-.04, .10, .62 - length(m - EYE)), smoothstep(.03, .15, m.x) * (1. - smoothstep(.03, .13, m.y))); }
vec2 stir(vec2 m) {  // the slow eddies
  return vec2(fbm(vec3(m * 7., 3.), 3), fbm(vec3(m * 7., 23.), 3)) - .44;
}
// the broad clouds, in a smaller picture: colour, and how torn the bands are
vec4 wide(vec2 p, vec3 d) {
  if (dot(d, MIDDLE) < .72) return vec4(0.);
  vec2 m = chart(d), w = stir(m);
  float torn = mix(fbm(drawn(m + w * .05, EYE, 22., 5., 7.), 4), fbm(drawn(m + w * .05, EYE2, 18., 6., 9.), 4), turned(m)), patchy = fbm(vec3(m * 11. + w * 2., 41.), 3);
  vec2 q = m + w * .050 + (torn - .47) * vec2(.040, -.050);
  float r = length(q - EYE);
  const vec3 CREAM = vec3(.0640, .0545, .0372), RUST = vec3(.0700, .0235, .0050), DIM = vec3(.0195, .0158, .0100), DARK = vec3(.0046, .0024, .0011),
             MOSS = vec3(.0125, .0115, .0062);
  vec3 c = mix(CREAM * (.80 + .45 * patchy), DIM, smoothstep(.60, .74, r + .10 * (torn - .47)));
  c = mix(c, vec3(.0430, .0375, .0245), .85 * smoothstep(.10, .30, m.x + .25 * (torn - .47)) * smoothstep(.56, .70, r));
  // the wide pale band
  float pale = hump(way(q, vec2(-.42, -.50), vec2(-.34, -.32), vec2(-.27, -.18), vec2(-.17, -.08)), .034);
  pale = max(pale, hump(way(q, vec2(-.17, -.08), vec2(-.07, .0), vec2(.04, .035), vec2(.16, .075)), .043) * .85);
  c = mix(c, vec3(.0500, .0425, .0305), clamp(pale * (.65 + .8 * torn), 0., 1.));
  // rust
  float rust = hump(way(q, vec2(-.23, -.50), vec2(-.15, -.385), vec2(-.03, -.285), vec2(.02, -.225)), .046);
  rust = max(rust, .42 * hump(seg(q, vec2(.02, -.225), vec2(.17, -.115)), .036));
  rust = max(rust, .75 * hump(way(q, vec2(-.38, -.47), vec2(-.29, -.375), vec2(-.25, -.31)), .028));
  rust = max(rust, .50 * hump(seg(q, vec2(-.055, -.17), vec2(.0, -.105)), .022));
  rust = max(rust, .40 * hump(seg(q, vec2(-.32, -.31), vec2(-.255, -.215)), .013));
  rust = max(rust, .36 * hump(way(q, vec2(-.235, -.085), vec2(-.16, -.025), vec2(-.10, .005)), .013));
  rust = max(rust, .36 * hump(seg(q, vec2(-.33, -.185), vec2(-.275, -.15)), .012));
  c = mix(c, RUST, clamp(rust * (.45 + 1.1 * torn), 0., 1.));
  // holes in the clouds
  float hole = hump(way(q, vec2(-.245, -.275), vec2(-.18, -.225), vec2(-.12, -.165)), .042);
  hole = max(hole, .70 * hump(seg(q, vec2(-.38, -.27), vec2(-.35, -.235)), .030));
  c = mix(c, DARK, clamp(hole * 1.15, 0., 1.));
  hole = .85 * hump(seg(q, vec2(.10, -.045), vec2(.20, -.065)), .040);
  c = mix(c, vec3(.0175, .0110, .0068), hole);
  hole = .8 * hump(seg(q, vec2(-.10, -.085), vec2(-.02, -.045)), .024);
  hole = max(hole, .7 * hump(seg(q, vec2(.09, .02), vec2(.17, .035)), .014));
  hole = max(hole, .92 * hump(way(q, vec2(.03, .07), vec2(.15, .105), vec2(.30, .115)), .036));
  hole = max(hole, .8 * hump(seg(q, vec2(.36, .015), vec2(.50, .06)), .022));
  c = mix(c, MOSS, hole);
  // the lower right lies in the light, though far out
  c = mix(c, vec3(.0310, .0260, .0170), .75 * smoothstep(.16, .34, m.x) * smoothstep(.10, .16, m.y));
  return vec4(c, torn);
}
vec3 backdrop(vec2 p, vec3 d) {
  vec3 o = -MIDDLE * FAR;
  float b = dot(d, MIDDLE) * FAR, h = b > 0. ? length(o + d * b) - 1. : 9.;  // how far above the clouds the look passes
  float px = 2. / (u_size.y * u_zoom) * FAR;
  vec2 m = chart(d);
  float right = smoothstep(-.25, .45, m.x);
  vec3 air = vec3(.0040, .0026, .0056) * right * exp(-max(h, 0.) * 260.);
  cover = 0.;
  if (h > px) return air;
  float solid = 1. - smoothstep(-px, px, h);
  cover = solid;
  // night comes from the lower left
  float s = dot(m - vec2(-.10, .06), vec2(.61, -.79));
  vec2 w = stir(m);
  s += (n3(vec3(m * 9., 77.)) - .5) * .035;
  float l = .045 + .955 * smoothstep(-.115, .125, s);
  vec4 far = wide_at(p);
  vec3 c = far.rgb;
  // wisps, finer and finer, all drawn out along the bands
  vec2 e = m + w * .040;
  e += (vec2(fbm(drawn(e, EYE, 22., 11., 5.), 3), fbm(drawn(e, EYE, 22., 11., 15.), 3)) - .44) * .045;
  float inner = smoothstep(-.04, .10, .62 - length(m - EYE));  // the quiet, pale part at the upper right
  float flow = turned(m), f1 = 0., f2 = 0., r1 = 0., curl = fbm(vec3(e * 46., 71.), 4);
  if (flow < 1.) {
    f1 = fbm(drawn(e, EYE, 38., 8., 51.), 5), f2 = fbm(drawn(e, EYE, 130., 34., 61.), 3);
    r1 = 1. - abs(2. * fbm(drawn(e, EYE, 20., 6., 81.), 3) / .875 - 1.);
  }
  if (flow > 0.) {
    f1 = mix(f1, fbm(drawn(e, EYE2, 24., 7., 53.), 5), flow);
    f2 = mix(f2, fbm(drawn(e, EYE2, 90., 34., 63.), 3), flow);
  }
  c *= 1. + (1. - .45 * inner) * ((f1 - .48) * 1.9 + (f2 - .44) * .45) + (curl - .47) * .40;
  c = mix(c, vec3(.050, .040, .027), smoothstep(.80, 1., r1) * .34 * (1. - flow) * (.3 + f2));
  // the pale threads
  vec2 q = m + (e - m) * .35;
  float t = hump(way(q, vec2(-.34, -.47), vec2(-.25, -.37), vec2(-.19, -.325), vec2(-.10, -.27)), .0055);
  t = max(t, hump(way(q, vec2(-.10, -.27), vec2(.0, -.20), vec2(.08, -.155), vec2(.14, -.09)), .0042));
  t = max(t, .85 * hump(way(q, vec2(-.23, -.46), vec2(-.19, -.40), vec2(-.15, -.34), vec2(-.11, -.29)), .0040));
  t = max(t, .55 * hump(way(q, vec2(-.02, -.175), vec2(.03, -.14), vec2(.07, -.09)), .0070));
  t = max(t, .75 * hump(way(q, vec2(-.42, -.21), vec2(-.36, -.165), vec2(-.28, -.13)), .0110));
  t = max(t, .55 * hump(way(q, vec2(-.41, -.25), vec2(-.36, -.205), vec2(-.32, -.20), vec2(-.265, -.15)), .0050));
  t = max(t, .65 * hump(way(q, vec2(-.11, -.135), vec2(-.08, -.12), vec2(-.03, -.125)), .0050));
  t = max(t, .40 * hump(way(q, vec2(.21, -.065), vec2(.28, -.025), vec2(.32, .035)), .0130));
  t = max(t, .70 * hump(way(q, vec2(.33, .045), vec2(.37, .08), vec2(.44, .098)), .0065));
  t *= 1. - max(max(hump(length(q - vec2(.14, -.09)), .045), hump(length(q - vec2(-.11, -.135)), .02)), hump(length(q - vec2(-.03, -.125)), .03));  // they end thin
  c = mix(c, vec3(.074, .058, .036), clamp(t * (.15 + 1.3 * f1), 0., 1.) * .80);
  t = hump(way(q, vec2(.09, .16), vec2(.14, .145), vec2(.17, .15)), .0032);
  t = max(t, hump(way(q, vec2(.21, .168), vec2(.26, .152), vec2(.31, .145)), .0036));
  t = max(t, hump(way(q, vec2(.28, .178), vec2(.35, .170), vec2(.44, .178)), .0050));
  c += vec3(.0110, .0096, .0066) * t * clamp(4. * (f1 - .36), 0., 1.) * smoothstep(.09, .13, m.x) * smoothstep(.0, .06, abs(m.x - .19));
  c = max(c, 0.) * l * (1. - .12 * smoothstep(.0, .2, m.y)) + vec3(.0011, .0007, .0009) * smoothstep(-.42, -.05, s);
  // the haze over the edge: violet, and pale where the sun reaches it
  float a = acos(clamp(dot(d, MIDDLE), -1., 1.));
  float deep = (.7300 - a) / .068 + (n3(vec3(m * 12., 91.)) - .5) * .25;  // 0 at the edge, 1 where the haze ends
  float haze = 1. - smoothstep(.55, 1.15, deep);
  vec3 veil = mix(vec3(.0009, .0006, .0012), vec3(.0052, .0030, .0076), smoothstep(-.20, .06, m.x));
  veil = mix(veil, vec3(.0230, .0210, .0225), smoothstep(.10, .36, m.x) * smoothstep(.02, .45, deep));
  c = mix(c, veil, haze * .92);
  return mix(air, c, solid);
}
