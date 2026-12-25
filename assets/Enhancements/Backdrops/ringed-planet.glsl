// SPDX-License-Identifier: GPL-3.0-or-later
// A red planet of rock and fire with banded rings (radius 1 at the origin, rings in the xz plane), and its dark moon.
// u_progress: the small sun has set by .35, and the moon, passed by then, is gone after .4.
// The camera is placed in planet radii. The engine's own stars show behind it.
const vec3 P = vec3(0), MO = vec3(.757, -.473, -3.501);
const float MR = .95;
// where the small red sun stands in the sky (the light itself comes from u_sun)
const vec3 DISC = vec3(.7705, -.5365, .3443);
const vec3 RN = vec3(0., 1., 0.);
// the show's planet: rugged red rock where the sun reaches it, deep red fires in the dark, some soft under haze, some
// broken into sparks
vec3 lava(vec3 n, float lit) {
  vec3 q = vec3(n.x, n.y * 1.55, n.z);
  vec3 w = vec3(fbm(q * 2. + 3., 4), fbm(q * 2. + 13., 4), fbm(q * 2. + 23., 4)) - .47;
  float big = fbm(q * 1.9 + w * .9 + vec3(4), 5);
  float where = smoothstep(.43, .60, big);
  float mid = fbm(q * 4.4 + w * 1.3 + 31., 6), fine = fbm(q * 15. + w * 3. + 5., 4);
  float soft = smoothstep(.50, .80, mid + .10 * (fine - .47)) * where;
  float core = pow(smoothstep(.50, .92, mid + .20 * (fine - .47)), 1.2) * where;
  float cl = smoothstep(.50, .66, fbm(q * 2.7 + w * .8 + 57., 4)) + .6 * where * smoothstep(.40, .52, mid);
  float sp = smoothstep(.62, .90, n3(n * vec3(88., 104., 88.) + w * 5.)) * smoothstep(.46, .66, n3(n * 24. + 9.)) * cl;
  float haze = smoothstep(.42, .75, fbm(q * 1.6 + w * .8 + 71., 4));
  vec3 c = vec3(.72, .008, .016) * soft * .50 +
           vec3(.60, .007, .012) * pow(smoothstep(.36, .72, mid), 1.6) * (.25 + .75 * where) * .42 +
           vec3(1., .016, .022) * core * 1.05 + vec3(1., .030, .014) * sp * .70 + vec3(.20, .003, .004) * haze * .45 +
           vec3(.008, .0005, .0007);
  return c;
}
float seg(float r, float a, float b) { return smoothstep(a - .006, a + .006, r) * smoothstep(b + .006, b - .006, r); }
// the bands, read off the frame at 28 s, from the inside out
vec4 bands(float r) {
  const vec3 L = vec3(.150, .106, .142), P = vec3(.185, .092, .092), O = vec3(.270, .066, .007),
             B = vec3(.120, .036, .014);
  vec4 c = vec4(0);
  c += vec4(mix(L, vec3(.26, .19, .19), smoothstep(1.47, 1.50, r) * smoothstep(1.56, 1.52, r) * .7), 1.) *
       seg(r, 1.42, 1.574);
  c += vec4(mix(P, O, smoothstep(1.67, 1.69, r)), 1.) * seg(r, 1.63, 1.72);
  c += vec4(mix(O, B, smoothstep(.012, .0, abs(r - 1.835)) * .55), 1.) * seg(r, 1.765, 1.91);
  c += vec4(mix(P, L, .35), 1.) * seg(r, 1.91, 2.04);
  c += vec4(B * .35, 1.) * seg(r, 2.04, 2.066);
  c += vec4(mix(B * 1.25, mix(O, B, .35), .5 + .5 * sin((r - 2.066) * 52.)), 1.) * seg(r, 2.066, 2.225);
  c += vec4(P * vec3(.95, .85, .8), 1.) * seg(r, 2.31, 2.438);
  c += vec4(B * .5, 1.) * seg(r, 2.438, 2.462);
  c += vec4(mix(P, L, smoothstep(2.46, 2.52, r)), 1.) * seg(r, 2.462, 2.62);
  float f = n3(vec3(r * 60., 1., 1.)) * .5 + n3(vec3(r * 170., 4., 1.)) * .3 + n3(vec3(r * 420., 9., 1.)) * .2;
  c.rgb *= .74 + .52 * f;
  return c;
}
float band(float r) { return bands(r).a * .8; }
vec4 rings(vec3 o, vec3 d, out float t) {
  t = -dot(o, RN) / dot(d, RN);
  if (t < 0.) return vec4(0);
  vec3 p = o + d * t;
  float r = length(p);
  if (r < 1.4 || r > 2.64) return vec4(0);
  vec4 b = bands(r);
  float sh = 1.;
  float bb = dot(p, u_sun);
  if (bb < 0.) sh = mix(.30, 1., smoothstep(.93, 1.10, length(p - u_sun * bb)));
  float gr = n3(vec3(p * 160.));
  vec3 c = b.rgb * (.92 + .16 * gr) * sh * (.80 + .35 * smoothstep(-2.6, 2.6, -p.x));
  return vec4(c * b.a, b.a);
}
float mh(vec3 n) {
  float f = fbm(n * 2.3, 7);
  float c = 0.;
  for (int l = 0; l < 4; l++) {
    float g = 2.6 * pow(2.05, float(l));
    vec3 q = n * g, i = floor(q);
    float m = 9., rr = 0.;
    for (int x = -1; x < 2; x++)
      for (int y = -1; y < 2; y++)
        for (int z = -1; z < 2; z++) {
          vec3 j = i + vec3(x, y, z);
          vec3 h = h3(j + float(l) * 17.);
          float r = .18 + .33 * h.x * h.y;
          float e = length(q - j - h) / r;
          if (e < m) {
            m = e;
            rr = r;
          }
        }
    float k = m < 1. ? (m * m - 1.) * .75 + .12 : 0.;
    k += .28 * exp(-pow((m - 1.) * 4.2, 2.));
    c += k * rr / g * 1.6;
  }
  return f * .075 + c * .42 + .018 * ridge(n * 7., 5);
}
float rug(vec3 n) {
  float w = fbm(n * 4., 3);
  float r = smoothstep(.35, .75, fbm(n * 3.3 + 5., 3));
  return .0030 * ridge(n * 12. + w * 2., 4) + (.004 + .007 * r) * smoothstep(.45, .62, n3(n * 24. + w * 6.)) +
         (.002 + .005 * r) * smoothstep(.45, .60, n3(n * 49. + w * 3.)) + .004 * fbm(n * 85., 2) +
         mh(n * 1.5 + 3.) * .035;
}
vec3 backdrop(vec2 u, vec3 d) {
  vec3 o = u_eye;
  float px = 2. / (u_size.y * u_zoom);
  vec3 c = vec3(0.);
  cover = 0.;
  float ds = acos(clamp(dot(d, DISC), -1., 1.));
  c += (1. - smoothstep(.22, .35, u_progress)) * (vec3(1., .16, .07) * (2.6 * smoothstep(.062, .045, ds) + .5 * exp(-ds * 26.)) + vec3(.6, .30, .10) * smoothstep(.05, .0, ds));
  vec2 hp = sph(o, d, 1.);
  float tr;
  vec4 rg = rings(o, d, tr);
  if (rg.a > 0. && (hp.x < 0. || tr > hp.x)) {
    c = mix(c, rg.rgb, rg.a);
    cover = rg.a;
  }
  if (hp.x > 0.) {
    cover = 1.;
    vec3 n = normalize(o + d * hp.x);
    vec3 a = normalize(cross(n, vec3(0, 1, .01))), b = cross(n, a);
    float e = max(.0016, px * hp.x * .7);
    float h = rug(n);
    vec3 nn = normalize(n - (a * (rug(normalize(n + a * e)) - h) + b * (rug(normalize(n + b * e)) - h)) / e * 1.0);
    float g0 = dot(n, u_sun);
    float l = max(dot(nn, u_sun), 0.) * smoothstep(-.06, .30, g0);
    float rs = 1.;
    float den = dot(u_sun, RN), k = -dot(n, RN) / den;
    if (k > 0.) rs = 1. - .45 * band(length(n + u_sun * k));
    float fr = 1. - max(dot(n, -d), 0.);
    vec3 rock = mix(vec3(.30, .026, .012), vec3(.52, .060, .022), fbm(n * 3.1 + 2., 5)) *
                mix(vec3(1), vec3(1.7, .35, .4), smoothstep(.52, .68, fbm(n * 2.6 + 19., 4)));
    c = rock * pow(l, 1.35) * .95 * rs * (1. - .6 * fr * fr) +
        lava(n, l) * mix(1., .50, smoothstep(-.1, .6, g0)) * (1. - .55 * fr * fr * fr);
    c += vec3(.5, .006, .006) * pow(fr, 4.) * .04 * smoothstep(-.8, .4, g0);
  } else {
    float b = dot(o, d);
    float m = length(o - d * b);
    c += vec3(1., .03, .02) * (exp(-(m - 1.) * 45.) * .006);
  }
  if (rg.a > 0. && hp.x > 0. && tr < hp.x) c = mix(c, rg.rgb * 1.05, rg.a * .62);
  vec2 hm = sph(o - MO, d, MR);
  if (hm.x > 0. && u_progress < .4) {
    cover = 1.;
    vec3 n = normalize(o + d * hm.x - MO);
    vec3 a = normalize(cross(n, vec3(0, 1, .01))), b = cross(n, a);
    float e = max(.0012, px * hm.x * .6);
    float h = mh(n);
    vec3 nn = normalize(n - (a * (mh(normalize(n + a * e)) - h) + b * (mh(normalize(n + b * e)) - h)) / e * 1.35);
    float l = max(dot(nn, u_sun), 0.) * smoothstep(-.12, .10, dot(n, u_sun));
    vec3 al = mix(vec3(.085, .080, .120), vec3(.20, .185, .255), fbm(n * 3. + 5., 5) + h * 2.);
    vec3 toP = normalize(P - MO);
    float pl = max(dot(nn, toP), 0.);
    c = al * (l * vec3(.92, .90, 1.) * .55 + pl * vec3(1., .10, .06) * .10 + .022 + .07 * max(dot(nn, -d), 0.));
  }
  return c;
}
