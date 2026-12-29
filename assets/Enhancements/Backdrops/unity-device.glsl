// SPDX-License-Identifier: GPL-3.0-or-later
// By Scavanger (https://github.com/Scavanger).
// The surface of the Unity Device, as in one of the game's own films (UDARRIV2.FVF): fibrous ridges with glowing signs, one square
// pattern that repeats every 17 km, under a strip of haze. The first shot also shows a curtain of light, a red sun and still stars.
// The ground lies 4034 m below y = 0; +Z is ahead, +X to the left. "progress" is the way flown over it, in patterns, from 2 on. Below zero it
// means the first shot (the ground then stands still and curves away faster).
// The places of the signs and the run of the ridges were read off the film; everything is drawn by the code below.
#pragma lattice
const float TILE = 17020., GROUND = 4034.;
vec3 to_light(vec3 c) {  // the tone curve backwards: colours below are what the screen shows
  c = pow(clamp(c, 0., .985), vec3(2.2));
  vec3 a = 2.43 * c - 2.51, b = .59 * c - .03;
  return (-b - sqrt(b * b - 4. * a * .14 * c)) / (2. * a);
}
// ---- the chart: 1024 units each way, x to the right of the flight, y back. r: height, g: tone, b: dark hollows, a: glow
vec2 near(vec2 d) { return mod(d + 512., 1024.) - 512.; }
float pn(vec2 p, float n, float z) {  // noise that repeats after n cells
  vec2 i = floor(p), f = p - i;
  f = f * f * (3. - 2. * f);
  vec2 a = mod(i, n), b = mod(i + 1., n);
  return mix(mix(h1(vec3(a, z)), h1(vec3(b.x, a.y, z)), f.x), mix(h1(vec3(a.x, b.y, z)), h1(vec3(b, z)), f.x), f.y);
}
float pf(vec2 q, float n, float z, int o) {
  float s = 0., a = .5;
  for (int i = 0; i < o; i++) {
    s += a * pn(q / 1024. * n, n, z + float(i) * 7.);
    n *= 2.;
    a *= .5;
  }
  return s;
}
// what the ridges run away from (z: reach; w: 1) or around (w: -1)
const int KNOTS = 15;
const vec4 KNOT[KNOTS] = vec4[](vec4(867, 664, 150, 1), vec4(872, 8, 130, 1), vec4(690, 325, 60, -1), vec4(752, 212, 60, 1), vec4(935, 215, 62, 1), vec4(640, 925, 50, 1),
                                vec4(960, 420, 70, 1), vec4(560, 480, 60, 1), vec4(205, 300, 80, 1), vec4(385, 640, 85, 1), vec4(300, 120, 60, -1), vec4(90, 820, 90, 1),
                                vec4(120, 540, 60, -1), vec4(400, 900, 70, 1), vec4(60, 120, 80, 1));
vec2 flow(vec2 q) {
  float t = 1.9 + 3.8 * (pf(q, 8., 3., 3) - .44);
  vec2 s = vec2(cos(2. * t), sin(2. * t)) * .22;  // (twice the angle: a direction and its opposite are the same)
  for (int i = 0; i < KNOTS; i++) {
    vec2 d = near(q - KNOT[i].xy);
    float r2 = dot(d, d);
    s += vec2(d.x * d.x - d.y * d.y, 2. * d.x * d.y) / (r2 + 260.) * KNOT[i].w * exp(-r2 / (KNOT[i].z * KNOT[i].z));
  }
  float a = .5 * atan(s.y, s.x + 1e-5);
  return vec2(cos(a), sin(a));
}
// lines: from, to; half width, length of a dash (0: whole)
struct Line { vec4 at; vec2 w; };
const int LINES = 82;
const Line LINE[LINES] = Line[](
  Line(vec4(859, 430, 859, 455), vec2(1.1, 0)), Line(vec4(879, 437, 867, 457), vec2(1.1, 0)), Line(vec4(884, 467, 912, 504), vec2(1.2, 0)), Line(vec4(853, 546, 853, 594), vec2(1., 3)),
  Line(vec4(859, 546, 859, 594), vec2(1., 3)), Line(vec4(810, 501, 832, 501), vec2(1., 0)), Line(vec4(872, 488, 884, 483), vec2(1., 0)), Line(vec4(874, 498, 889, 496), vec2(1., 0)),
  Line(vec4(777, 272, 807, 272), vec2(1.2, 0)), Line(vec4(807, 263, 807, 280), vec2(1.2, 0)), Line(vec4(815, 306, 831, 376), vec2(.9, 4)), Line(vec4(820, 305, 836, 375), vec2(.9, 4)),
  Line(vec4(762, 238, 782, 231), vec2(1.6, 0)), Line(vec4(766, 246, 763, 236), vec2(1.3, 0)), Line(vec4(597, 327, 662, 327), vec2(1.3, 0)), Line(vec4(549, 326, 597, 314), vec2(1., 6)),
  Line(vec4(587, 287, 598, 347), vec2(1., 5)), Line(vec4(562, 272, 577, 281), vec2(1.2, 0)), Line(vec4(767, 652, 867, 665), vec2(.9, 5)), Line(vec4(767, 657, 867, 665), vec2(.8, 0)),
  Line(vec4(614, 772, 634, 792), vec2(1.2, 0)), Line(vec4(634, 792, 662, 839), vec2(1.4, 0)), Line(vec4(599, 854, 662, 834), vec2(.9, 0)), Line(vec4(600, 859, 663, 840), vec2(.9, 3)),
  Line(vec4(652, 828, 684, 819), vec2(1., 0)), Line(vec4(662, 752, 672, 760), vec2(1., 0)), Line(vec4(742, 757, 732, 792), vec2(1., 6)), Line(vec4(739, 750, 755, 778), vec2(1.5, 0)),
  Line(vec4(692, 733, 692, 742), vec2(1., 0)), Line(vec4(511, 750, 569, 814), vec2(1., 0)), Line(vec4(514, 746, 572, 812), vec2(1., 3)), Line(vec4(569, 815, 544, 837), vec2(1., 3)),
  Line(vec4(572, 819, 547, 843), vec2(1., 3)), Line(vec4(602, 634, 627, 697), vec2(1.2, 0)), Line(vec4(598, 636, 618, 690), vec2(.8, 4)), Line(vec4(737, 904, 747, 873), vec2(1.2, 6)),
  Line(vec4(747, 873, 793, 856), vec2(1.2, 6)), Line(vec4(793, 856, 807, 864), vec2(1.3, 0)), Line(vec4(622, 2, 626, 60), vec2(1., 5)), Line(vec4(630, 0, 632, 60), vec2(1., 0)),
  Line(vec4(650, 28, 650, 62), vec2(1., 0)), Line(vec4(632, 62, 652, 62), vec2(1.1, 0)), Line(vec4(599, 990, 613, 1020), vec2(1., 5)), Line(vec4(640, 982, 632, 1022), vec2(1., 5)),
  Line(vec4(592, 96, 682, 67), vec2(1., 5)), Line(vec4(652, 145, 694, 135), vec2(1., 0)), Line(vec4(671, 126, 672, 144), vec2(1., 0)), Line(vec4(864, 115, 862, 137), vec2(1., 5)),
  Line(vec4(862, 156, 856, 176), vec2(1., 5)), Line(vec4(837, 90, 842, 156), vec2(1., 5)), Line(vec4(892, 40, 924, 100), vec2(1.1, 6)), Line(vec4(924, 100, 928, 146), vec2(1.1, 6)),
  Line(vec4(897, 40, 929, 98), vec2(.8, 4)), Line(vec4(952, 20, 929, 52), vec2(1.1, 0)), Line(vec4(929, 52, 938, 68), vec2(1.1, 0)), Line(vec4(660, 418, 680, 424), vec2(1.3, 5)),
  Line(vec4(664, 430, 672, 416), vec2(1.2, 0)), Line(vec4(960, 325, 975, 343), vec2(1.3, 0)), Line(vec4(695, 494, 715, 504), vec2(1.2, 0)), Line(vec4(30, 246, 86, 212), vec2(1.1, 5)),
  Line(vec4(155, 318, 205, 292), vec2(1.2, 0)), Line(vec4(158, 324, 206, 299), vec2(.9, 4)), Line(vec4(213, 296, 240, 282), vec2(1.1, 0)), Line(vec4(262, 345, 306, 318), vec2(1.1, 0)),
  Line(vec4(290, 371, 338, 322), vec2(1.1, 5)), Line(vec4(294, 375, 342, 326), vec2(1., 0)), Line(vec4(440, 306, 498, 266), vec2(1.2, 0)), Line(vec4(445, 311, 500, 271), vec2(.9, 4)),
  Line(vec4(487, 330, 497, 384), vec2(1.2, 0)), Line(vec4(18, 768, 98, 700), vec2(1.1, 5)), Line(vec4(255, 680, 345, 545), vec2(1.2, 0)), Line(vec4(249, 676, 300, 600), vec2(.9, 4)),
  Line(vec4(256, 899, 298, 894), vec2(1.2, 0)), Line(vec4(325, 886, 344, 880), vec2(1.2, 0)), Line(vec4(470, 951, 502, 936), vec2(1.2, 5)), Line(vec4(190, 1006, 210, 1000), vec2(1.2, 0)),
  Line(vec4(270, 957, 312, 940), vec2(1.1, 5)), Line(vec4(0, 14, 10, 20), vec2(1.9, 0)), Line(vec4(10, 20, 21, 22.5), vec2(1.9, 0)),
  Line(vec4(21, 22.5, 34, 21.5), vec2(1.9, 0)), Line(vec4(34, 21.5, 44, 17), vec2(1.9, 0)), Line(vec4(44, 17, 47, 27), vec2(1.4, 0)));
// arcs: centre, radius, half width; middle and half length of the arc (radians, 0 to the right, turning to y), length of a dash
struct Arc { vec4 at; vec3 a; };
const int ARCS = 32;
const Arc ARC[ARCS] = Arc[](
  Arc(vec4(857, 500, 22, 2.6), vec3(3.9, 2.55, 0)), Arc(vec4(857, 500, 46, 1.2), vec3(3.7, .95, 0)), Arc(vec4(857, 500, 46, 1.2), vec3(5.7, .55, 0)), Arc(vec4(857, 500, 46, 1.2), vec3(1.7, .95, 9)),
  Arc(vec4(810, 273, 33, 1.5), vec3(0, 3.2, 16)), Arc(vec4(684, 325, 22, 1.5), vec3(2.4, 1.75, 0)), Arc(vec4(683, 624, 12.5, 2.4), vec3(0, 3.2, 0)), Arc(vec4(683, 624, 17, 1.2), vec3(0, 3.2, 5)),
  Arc(vec4(694, 792, 58, 1.4), vec3(4., 1.2, 26)), Arc(vec4(694, 792, 58, 1.4), vec3(5.5, .5, 0)), Arc(vec4(707, 534, 19, 3.6), vec3(1.2, .9, 4)), Arc(vec4(857, 923, 9, 1.8), vec3(0, 3.2, 0)),
  Arc(vec4(857, 923, 14, 1.2), vec3(0, 3.2, 11)), Arc(vec4(637, 918, 3, 2.), vec3(0, 3.2, 0)), Arc(vec4(812, 887, 1.5, 1.5), vec3(0, 3.2, 0)), Arc(vec4(844, 826, 5, 1.), vec3(1., 2., 0)),
  Arc(vec4(874, 727, 5, 1.2), vec3(0, 3.2, 4)), Arc(vec4(874, 727, 11, 1.2), vec3(0, 3.2, 5)), Arc(vec4(641, 95, 5, 1.4), vec3(0, 3.2, 0)), Arc(vec4(860, 147, 8, 1.9), vec3(0, 3.2, 0)),
  Arc(vec4(952, 100, 11, 1.5), vec3(0, 3.2, 8)), Arc(vec4(952, 100, 5, 1.3), vec3(0, 3.2, 0)), Arc(vec4(786, 155, 14, 1.3), vec3(1.9, 1.7, 9)), Arc(vec4(742, 455, 2, 1.6), vec3(0, 3.2, 0)),
  Arc(vec4(290, 162, 8, 1.8), vec3(0, 3.2, 0)), Arc(vec4(498, 482, 14, 1.6), vec3(0, 3.2, 12)), Arc(vec4(90, 953, 12, 1.8), vec3(0, 3.2, 0)), Arc(vec4(90, 953, 19, 1.1), vec3(0, 3.2, 6)),
  Arc(vec4(312, 1008, 15, 1.7), vec3(0, 3.2, 14)), Arc(vec4(333, 754, 9, 1.7), vec3(0, 3.2, 0)), Arc(vec4(262, 128, 12, 1.3), vec3(1.5, 1.9, 0)), Arc(vec4(12, 366, 16, 1.4), vec3(0, 3.2, 7)));
float dash(float l, float d) { return d > 0. ? smoothstep(.02, .14, .39 - abs(fract(l / d) - .5)) : 1.; }
float ink(float d, float w) { w *= .62; return smoothstep(w + .3, w - .3, d) + .20 * exp(-max(d - w, 0.) * .6); }
vec4 chart(vec2 uv) {
  vec2 q = uv * 1024.;
  // noise drawn out along the flow gives the ridges, in three widths; a warp breaks them up
  vec2 at = q + (vec2(pf(q, 64., 20., 3), pf(q, 64., 24., 3)) - .44) * 13.;
  vec3 sum = vec3(0.), all = vec3(0.);
  float jog = h1(vec3(q * 7.3, 5.)) - .5;
  for (int side = -1; side <= 1; side += 2) {
    vec2 p = at, along = flow(at) * float(side);
    for (int i = 0; i < 11; i++) {
      float l = (float(i) + .5) / 11.;
      vec3 w = vec3(1. - l * l, max(1. - l * 1.6, 0.), max(1. - l * 3., 0.));
      vec2 s = p + along * jog * 2.8;
      sum += w * vec3(pn(s / 8., 128., 1.), pn(s / 4., 256., 2.), pn(s / 2., 512., 3.));
      all += w;
      vec2 v = flow(p);
      along = dot(v, along) < 0. ? -v : v;
      p += along * 2.8;
    }
  }
  vec3 n = clamp((sum / all - .5) * vec3(2.6, 2.3, 1.7) + .5, 0., 1.);
  float bumps = pf(q, 128., 40., 4), patch_ = smoothstep(.36, .56, pf(q, 16., 44., 3));  // some places are combed, others lumpy
  float ridges = .62 * (1. - abs(2. * n.x - 1.)) + .30 * (1. - abs(2. * n.y - 1.)) + .14 * n.z;
  float height = mix(ridges * .8 + (bumps - .47) * .45, ridges, patch_) + .22 * (bumps - .47) - .05;
  float tone = clamp((pf(q, 8., 60., 5) - .47) * 2.4 + .5, 0., 1.);
  float hollow = smoothstep(.50, .68, pf(q + 31., 32., 80., 4) + .14 * (n.x - .5));
  // the signs, each in a dark bed
  float glow = 0., bed = 0.;
  vec2 exact = q;
  q += (vec2(pf(q, 128., 100., 2), pf(q, 128., 104., 2)) - .37) * 2.2;  // (not quite straight)
  for (int i = 0; i < LINES; i++) {
    vec2 a = near(q - LINE[i].at.xy), b = LINE[i].at.zw - LINE[i].at.xy;
    float len = length(b), l = clamp(dot(a, b) / (len * len), 0., 1.), d = length(a - b * l);
    if (d > 14.) continue;
    glow = max(glow, ink(d, LINE[i].w.x) * dash(l * len, LINE[i].w.y));
    bed = max(bed, exp(-d * d / 30.));
  }
  for (int i = 0; i < ARCS; i++) {
    vec2 a = near(q - ARC[i].at.xy);
    float r = length(a), o = mod(atan(a.y, a.x) - ARC[i].a.x + PI, 2. * PI) - PI;
    float past = max(abs(o) - ARC[i].a.y, 0.) * ARC[i].at.z, d = length(vec2(r - ARC[i].at.z, past));
    bed = max(bed, .8 * smoothstep(ARC[i].at.z + 9., ARC[i].at.z * .8, r) * step(ARC[i].at.z, 24.));
    if (d > 14.) continue;
    glow = max(glow, ink(d, ARC[i].at.w) * dash((o + PI) * ARC[i].at.z, ARC[i].a.z));
    bed = max(bed, exp(-d * d / 30.));
  }
  q = exact;
  glow *= clamp(.35 + 1.5 * (pf(q, 128., 90., 3) - .16), .15, 1.);  // (worn)
  return vec4(clamp(height, 0., 1.), tone, max(hollow * .55, bed), glow);
}
// ---- the picture
const vec3 SKEW = vec3(0.01077, 0.98846, 0.15107);
float blob(vec2 g, vec2 c, vec2 r) { g = (g - c) / r; return exp(-dot(g, g)); }
vec3 ground(vec2 g, float far, vec2 uv, vec2 dx, vec2 dy, bool first) {  // g: the place in km, ahead (y) and to the right (x)
  vec4 c = textureGrad(u_chart, uv, dx, dy);
  // the slope, over no less than what one point of the picture covers
  float e = clamp(max(length(dx), length(dy)) * .5, 1. / 4096., 1. / 256.);
  vec2 slope = vec2(textureGrad(u_chart, uv + vec2(e, 0.), dx, dy).r - textureGrad(u_chart, uv - vec2(e, 0.), dx, dy).r,
                    textureGrad(u_chart, uv + vec2(0., e), dx, dy).r - textureGrad(u_chart, uv - vec2(0., e), dx, dy).r) * (.0036 / (e + .0006));
  float flatter = smoothstep(12., 50., far);
  float lit = max(dot(slope, vec2(-.62, -.78)), 0.), other = max(dot(slope, vec2(.75, .55)), 0.);
  // the light's colours change from place to place
  vec3 key, fill, base;
  if (first) {
    float violet = (.62 + .76 * c.g) * clamp(.95 * blob(g, vec2(17.5, -11.), vec2(4.6, 9.)) + .75 * blob(g, vec2(24., 4.), vec2(8., 14.)) + 1.35 * blob(g, vec2(5.5, 6.), vec2(6., 8.5)), 0., 1.3);
    float brown = smoothstep(14., 30., g.x) * smoothstep(8., 26., g.y);
    key = mix(vec3(.11, .20, .19), vec3(.25, .20, .46), violet) + vec3(.16, .13, .09) * brown;
    fill = mix(vec3(.05, .12, .13), vec3(.12, .10, .36), violet);
    base = mix(vec3(.026, .058, .058), vec3(.075, .068, .175), violet) + vec3(.06, .05, .03) * brown;
  } else {
    float blue = blob(g, vec2(1., -10.), vec2(40., 7.5)), rust = smoothstep(4., 9., g.y) * smoothstep(29.5, 24.5, g.y), teal = smoothstep(24.5, 30., g.y);
    key = vec3(.10, .17, .13) + vec3(-.02, .01, .22) * blue + vec3(.58, .34, .25) * rust + vec3(.22, .40, .30) * teal;
    fill = vec3(.03, .11, .10) + vec3(.02, .01, .20) * blue + vec3(.04, .08, .05) * rust + vec3(.02, .26, .30) * teal;
    base = vec3(.018, .050, .046) + vec3(.010, .008, .065) * blue + vec3(.020, .018, .010) * rust + vec3(.010, .072, .080) * teal;
  }
  vec3 moss = mix(vec3(.86, 1.12, .70), vec3(1.02, .95, 1.12), c.g);
  float open = 1. - .80 * c.b, high = smoothstep(.12, .75, c.r);
  if (first) lit *= .62, other *= .62;  // (seen through more air)
  vec3 s = (key * moss * lit * 1.5 + fill * other * 1.1) * mix(1., .55, flatter) * open + base * moss * (.25 + 1.5 * high) * open;
  float w = first ? .62 : mix(.72, 1., smoothstep(2., 9., g.y));
  return s + (vec3(.86, .40, .03) * c.a + vec3(.10, .035, 0.) * smoothstep(.0, .5, c.a)) * w * mix(1., .8, flatter);
}
vec3 curtain(vec3 d) {
  float az = degrees(atan(-d.x, d.z)), el = degrees(asin(d.y));
  float u = az - (-4.88) - .024 * (el + 5.2);  // degrees from its right edge
  if (u > .3 || u < -34.) return vec3(0.);
  u += .04 * sin(el * 1.3 + u);
  float fine = fbm(vec3(u * 1.9, 3., 1.), 4) - .47;
  vec3 c = vec3(.04, .47, .43) * smoothstep(-6.4, -4.6, u) + vec3(.15, .10, .13) * exp(-pow((u + 1.6) / 1.1, 2.));
  c += vec3(.18, .36, .33) * exp(-pow((u + 6.7) / .45, 2.));
  c += vec3(.24, .33, .58) * exp(-pow((u + 9.2) / .95, 2.)) + vec3(.15, .12, .38) * exp(-pow((u + 10.4) / 1.5, 2.));
  c += vec3(.09, .13, .33) * exp(-pow((u + 14.) / 1.5, 2.)) + vec3(.08, .22, .30) * exp(-pow((u + 17.5) / 1.2, 2.)) + vec3(.13, .09, .32) * exp(-pow((u + 21.) / 1.8, 2.));
  c += vec3(.05, .05, .14) * smoothstep(-26., -12., u) * smoothstep(-5., -7., u);
  return max(c * (1. + 1.1 * fine), 0.) * smoothstep(.12, -.12, u);
}
vec3 backdrop(vec2 p, vec3 d) {
  bool first = u_progress < 0.;
  float h = GROUND + u_eye.y, curve = first ? 4.0e5 : 2.4e7;
  float dip = sqrt(2. * h / curve), under = -d.y;
  // the angle above the brightest line of the haze, in degrees (the first shot's lies a little askew)
  float up = first ? degrees(asin(clamp(dot(d, SKEW), -1., 1.))) : degrees(asin(clamp(d.y, -1., 1.)) + dip);
  // the ground: where the ray meets a surface that sinks with the square of the distance
  if (first) under = mix(dip - radians(up + 1.45), under, smoothstep(.20, .34, under));  // (its edge keeps to the haze)
  float root = under * under - dip * dip, edge = max(fwidth(under), 1e-6);
  float far = 2. * h / (max(under, dip) + sqrt(max(root, 0.)));
  vec2 g = vec2(-(u_eye.x + far * d.x), u_eye.z + far * d.z + (first ? 0. : u_progress - 2.) * TILE);
  vec2 uv = vec2(g.x, -g.y) / TILE, dx = dFdx(uv), dy = dFdy(uv);
  vec3 c = vec3(0.);
  float solid = smoothstep(-edge, edge, under - dip);
  if (solid > 0.) c = ground(g / 1000., far / 1000., uv, dx, dy, first);
  vec3 sky = vec3(.006);
  if (first && solid < 1.) {
    sky += sqrt(stars(d, .42 / min(u_size.y, 1080.))) * .42;
    const vec3 SUN = vec3(-0.27595, -0.06663, 0.95886);
    float a = degrees(acos(clamp(dot(d, SUN), -1., 1.))) / .148;  // in points of the film
    // a small white-hot disc, its red glow, and the rays a lens draws around it
    vec3 right = normalize(cross(vec3(0., 1., 0.), SUN)), top = cross(SUN, right);
    vec2 q = vec2(dot(d, right), dot(d, top)) * 57.2958 / .148;
    vec2 t = vec2(q.x + q.y, q.y - q.x) * .7071;
    float rays = exp(-abs(q.y) / (.16 + .010 * abs(q.x))) * exp(-abs(q.x) / 9.) + exp(-abs(q.x) / (.16 + .010 * abs(q.y))) * exp(-abs(q.y) / 6.5);
    rays += .45 * (exp(-abs(t.x) / .22) * exp(-abs(t.y) / 3.2) + exp(-abs(t.y) / .22) * exp(-abs(t.x) / 3.2));
    rays += .10 * pow(.5 + .5 * fbm(vec3(normalize(q + 1e-4) * 7., 2.), 3), 2.) * exp(-a / 5.);
    vec3 s = vec3(1.0, .93, .80) * smoothstep(2.9, 2.1, a) + vec3(.85, .42, .20) * exp(-max(a - 2.3, 0.) / 1.6) * step(2.1, a)
           + vec3(.42, .13, .07) * exp(-pow(a / 9.6, 2.)) + vec3(.10, .028, .014) * exp(-a / 14.) + vec3(1., .62, .38) * rays * .9;
    sky = sky * smoothstep(2., 16., a) + s;
    vec3 w = curtain(d) * smoothstep(-.3, .5, up);
    sky = sky * (1. - clamp(w.g * 2.2, 0., 1.)) + w;
  }
  c = mix(sky, c, solid);
  // the haze: a bright thread in a soft strip
  float grain = .94 + .12 * fbm(vec3(d.x * 9., d.z * 9., up * 6.), 3);
  float veil = first ? (up > 0. ? smoothstep(2.9, .3, up) : smoothstep(-2.5, -.3, up)) : exp(-pow(up / 1.0, 2.));
  float thread = exp(-pow(up / (up > 0. ? .42 : .26), 2.)) + .30 * exp(-abs(up) / .5);
  c = mix(c, vec3(.205, .235, .235) * grain, veil * (first ? .80 : .72)) + vec3(.090, .170, .165) * thread;
  if (!first) cover = 1. - smoothstep(.2, 1.8, up);  // (the second shot's stars are the engine's: they leave streaks)
  return to_light(c) * cover;
}
