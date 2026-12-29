// SPDX-License-Identifier: GPL-3.0-or-later
// By Scavanger (https://github.com/Scavanger).
// A flight out of a pink nebula, as in one of the game's own films (UDARRIV1.FVF): the clouds grow about a fixed point, thin out
// and give way to a dark planet that hides its sun, with a narrow ring and a sky of stars.
// "progress" runs evenly from 0 to 1 over the film. The camera must not turn. Places are in halves of the film picture's height
// from its middle (x right, y up). Colours are what the screen shows; to_light() turns them into the light that gives them.
#pragma lattice
const float ZOOM = 3.866;   // of the film's camera (29 degrees)
const vec2 AHEAD = vec2(.03, .23);  // the point the flight goes to
float picture() { return u_progress * 219. - .5; }  // the film's picture
// how much the clouds have grown since picture 45, as a logarithm (measured from the film)
float grown() { float k = picture() / 100.; return ((((-0.1810) * k + 0.6662) * k - 0.3826) * k + 1.4582) * k - 0.6343; }
vec3 to_light(vec3 c) {  // the tone curve backwards
  c = pow(clamp(c, 0., .985), vec3(2.2));
  vec3 a = 2.43 * c - 2.51, b = .59 * c - .03;
  return (-b - sqrt(b * b - 4. * a * .14 * c)) / (2. * a);
}
vec2 place(vec3 d) { return vec2(-d.x, d.y) / max(d.z, .05) * ZOOM; }
float blot(vec2 q, vec2 a, vec2 r) { q = (q - a) / r; return exp(-dot(q, q)); }
// the clouds: colour, and how much they hide
vec4 wide(vec2 p, vec3 d) {
  float g = grown(), k = picture();
  if (k > 186.) return vec4(0.);
  vec2 m = (place(d) - AHEAD) * exp(-g);
  float deep = g * .30;  // the flight goes through them, so they change on the way
  vec2 w = vec2(fbm(vec3(m * 2.6 + 3., deep), 5), fbm(vec3(m * 2.6 + 23., deep), 5)) - .47;
  vec2 w2 = vec2(fbm(vec3(m * 9. + 40., deep * 2.), 5), fbm(vec3(m * 9. + 60., deep * 2.), 5)) - .47;
  vec2 q = m + w * .24 + w2 * .16;
  float n = fbm(vec3(m * vec2(2.4, 2.0) + w * .9 + 7., deep), 8) - .47;
  float fine = fbm(vec3(m * 7. + w * 1.2 + 90., deep * 2.), 7) - .47;
  // the bright hearts, the orange veils between them and the darker gaps
  float white = 1.00 * blot(q, vec2(-.37, .62), vec2(.20, .30)) + 1.15 * blot(q, vec2(.21, -.36), vec2(.24, .21)) + 1.0 * blot(q, vec2(.68, -.42), vec2(.31, .23)) +
                .85 * blot(q, vec2(1.40, -.52), vec2(.24, .22)) + .85 * blot(q, vec2(.88, .40), vec2(.15, .27)) + 1.0 * blot(q, vec2(1.62, .85), vec2(.26, .24)) +
                .35 * blot(q, vec2(-.85, -.02), vec2(.28, .24)) + .30 * blot(q, vec2(-1.9, .1), vec2(.8, .7));
  float orange = .9 * blot(q, vec2(-.25, .22), vec2(.13, .10)) + .85 * blot(q, vec2(.48, .20), vec2(.15, .36)) + .7 * blot(q, vec2(.25, .78), vec2(.35, .25)) +
                 .5 * blot(q, vec2(-.37, .50), vec2(.24, .30)) + .4 * blot(q, vec2(-1.6, .5), vec2(.6, .35)) + .25 * blot(q, vec2(.35, -.30), vec2(.35, .14));
  float dark = .8 * blot(q, vec2(1.45, .22), vec2(.42, .36)) + .55 * blot(q, vec2(-.75, .22), vec2(.42, .22)) + .5 * blot(q, vec2(.0, .06), vec2(.32, .20)) + .55 * blot(q, vec2(.7, -1.05), vec2(1.1, .30)) +
               .5 * blot(q, vec2(-.62, -.42), vec2(.55, .20));
  float l = .40 + .95 * n + .80 * fine * (.6 + .8 * white) + .52 * white + .32 * orange - .20 * dark + .22 * smoothstep(42., 16., k) - .10 * smoothstep(50., 80., k);
  vec3 c = mix(vec3(.375, .295, .425), vec3(.60, .435, .585), clamp((l - .02) / .45, 0., 1.));
  c = mix(c, vec3(.86, .58, .72), smoothstep(.45, .85, l));
  c = mix(c, vec3(1., .90, .96), smoothstep(.80, 1.38, l));
  c = mix(c, c * vec3(1.12, .98, .78) + vec3(.02, 0., 0.), clamp(orange * 1.1, 0., 1.));
  c = mix(c, c * vec3(.93, 1., 1.10), clamp(1.5 * n + .8 * blot(q, vec2(1.6, .3), vec2(.7, 1.)) + .4 * blot(q, vec2(-.8, -.3), vec2(.4, .4)), 0., 1.));
  c *= 1. + .55 * fine * smoothstep(.45, .0, l);  // (the gaps are not flat)
  // they thin out from about picture 94 on, the darkest first and the two hearts last
  float heart = blot(m + w2 * .10, vec2(-.225, .150), vec2(.095, .075)) + 1.1 * blot(m + w2 * .10, vec2(.17, -.24), vec2(.14, .065));
  float a = pow(clamp(1. - (k - 94.) / (58. + 40. * heart), 0., 1.), 1.7 * exp(-2.6 * n - 1.6 * fine - 1.2 * heart));
  c = mix(c, vec3(.80, .49, .40) * (1. + 1.2 * fine), .8 * clamp(blot(m + w2 * .10, vec2(-.225, .150), vec2(.10, .08)) * smoothstep(60., 110., k), 0., 1.));
  // wisps close by, which pass faster
  vec2 v = (place(d) - AHEAD) * exp(-1.55 * g);
  float wisp = smoothstep(.50, .74, fbm(vec3(v * 2.2 + 5., 3. + g * .8), 7)) * smoothstep(0., .3, a);
  c = mix(c, vec3(.74, .54, .67), wisp * .30);
  return vec4(c, a);
}
// the sky behind the clouds
const int BIG = 21;
const vec3 S[BIG] = vec3[](vec3(1.44, -.20, 1.), vec3(.61, -.58, .92), vec3(-.86, -.53, .85), vec3(-.16, .87, .78), vec3(-1.42, -.03, .55), vec3(-1.57, .81, .5),
                           vec3(-.05, -.71, .5), vec3(-1.44, -.76, .48), vec3(-.65, .05, .45), vec3(.08, -.65, .32), vec3(.15, -.82, .32), vec3(-.45, -.05, .33),
                           vec3(-1.20, -.74, .33), vec3(.65, .21, .32), vec3(-.77, -.64, .3), vec3(-.76, -.04, .3), vec3(.55, -.45, .28), vec3(-.89, .59, .28),
                           vec3(-.57, .45, .30), vec3(.89, .74, .26), vec3(.40, .05, .24));
// two narrow bands with a gap: how much of a point that is w wide lies in r0..r1
float part(float r, float w, float r0, float r1) { return clamp((r1 - r) / w + .5, 0., 1.) - clamp((r0 - r) / w + .5, 0., 1.); }
vec3 sky(vec2 q, vec3 d) {
  float dk = picture() - 155., px = 2. / u_size.y * ZOOM / u_zoom;
  float R = .2181 + .00026 * dk;
  vec2 u = (q - vec2(-.2816 - .000366 * dk, .1376 - .00011 * dk)) / R;  // in radii of the planet
  float r = length(u), w = px / R;
  // the light of the hidden sun, spread by thin gas
  float n = fbm(vec3(q * 1.7, 5.), 3) - .44, h = max(r - 1., 0.);
  vec3 c = (vec3(.195, .186, .184) * exp(-h * .8) + vec3(.130, .123, .120) * exp(-h * .17)) * (1. + .35 * n * min(h, 1.)) + vec3(.040, .041, .039) + vec3(.05, .03, .03) * n;
  c += vec3(.022, .015, .015) * exp(-h * 9.);
  float disc = smoothstep(.5, -.5, (r - 1.) / w);
  // stars
  vec3 s = sqrt(stars(normalize(vec3(q, ZOOM)), .52 / min(u_size.y, 1080.))) * .40;
  for (int i = 0; i < BIG; i++) {
    vec2 v = q - S[i].xy;
    float e = max(.0042, px * .8) * (.8 + .5 * S[i].z), f = dot(v, v) / (e * e);
    if (f > 60.) continue;
    s += S[i].z * mix(vec3(1., .94, .88), vec3(.90, .96, 1.), fract(float(i) * .37)) * (exp(-f) + .10 * exp(-f * .10));
  }
  c += s * (1. - disc);
  // a small orange sun beside the planet
  vec2 o = u - vec2(-1.165, -1.155);
  float f = dot(o, o);
  c += vec3(.62, .36, .12) * exp(-f / max(.0011, w * w)) + vec3(.13, .055, .012) * exp(-f * 26.);
  // the planet's night side: hardly to be seen, a little lighter towards its edge
  if (r < 1. + w) {
    vec3 b = vec3(u, sqrt(max(1. - r * r, 0.)));
    float land = fbm(b * vec3(2.2, 3.4, 2.2) + 11., 6) - .47;
    vec3 night = vec3(.200, .190, .194) * (1. + .22 * land) + vec3(.045, .042, .040) * pow(min(r, 1.), 9.);
    c = mix(c, night, disc);
  }
  // the ring, seen almost from its edge. Its near side is on the left, and black where the planet's shadow falls on it
  const vec2 ALONG = vec2(.1719, .9851) * vec2(-1., 1.), ACROSS = vec2(.9851, .1719);
  vec2 e = vec2(dot(u, ALONG), dot(u, ACROSS));
  vec2 k = vec2(e.x, e.y / .147);
  float l = length(k), wide = w * length(vec2(k.x, k.y / .147)) / max(l, 1e-3);
  if (l > 3.5 && l < 4.5) {
    float lit = e.y < 0. ? smoothstep(1.05, 1.9, abs(e.x)) : 1. - disc;
    lit *= .30 + .70 * smoothstep(1.8, 4., abs(e.x));
    if (e.y < 0.) lit = max(lit, .22);  // faint, but it does pass in front of the planet
    float grain = .86 + .28 * n3(vec3(atan(k.y, k.x) * 40., l * 30., 2.));
    vec3 v = vec3(.62, .60, .70) * part(l, wide, 3.885, 3.965) + vec3(.46, .66, .67) * part(l, wide, 3.985, 4.075) + vec3(.20, .33, .33) * part(l, wide, 4.09, 4.13);
    float a = part(l, wide, 3.885, 4.075) * lit;
    c = c * (1. - .55 * a) + v * lit * grain;
  }
  return c;
}
vec3 backdrop(vec2 p, vec3 d) {
  vec4 s = wide_at(p);
  vec3 c = s.a > .995 ? vec3(0.) : sky(place(d), d);
  return to_light(mix(c, s.rgb, s.a));
}
