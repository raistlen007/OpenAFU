// SPDX-License-Identifier: GPL-3.0-or-later
// An arm of star clouds parted by dark lanes on the left; deep blue gas with soft, warm stars in it on the right.
// u_progress 0 to 1 flies into the gas, faster and faster, until its brightest star fills the picture.
const int N = 9;
const vec4 S[N] = vec4[](vec4(-.09, .685, .45, 1.), vec4(.0, .525, .42, .7), vec4(.217, .726, .5, .35),
                         vec4(.49, .597, 1.5, 1.6), vec4(.264, .355, .35, 1.1), vec4(.12, .52, .2, .6),
                         vec4(.148, -.135, 1.05, 1.1), vec4(1.19, -.08, 1.0, 1.2), vec4(.384, .465, .2, .8));
float gas(vec2 p, out float g) {
  vec3 q = vec3(p * 1.35, u_progress * .05);
  vec3 w = vec3(fbm(q + 3., 5), fbm(q + 17., 5), fbm(q + 29., 5)) - .47;
  float a = fbm(q * 1.15 + w * 1.5, 7);
  g = ridge(q * 2.1 + w * 1.7, 6);
  return a + .16 * (g - .4);
}
// smooth noise without the squares of plain value noise, -1 to 1
float gn(vec3 p) {
  vec3 i = floor(p), f = p - i, w = f * f * f * (f * (f * 6. - 15.) + 10.);
  float v[8];
  for (int k = 0; k < 8; k++) {
    vec3 o = vec3(k & 1, (k >> 1) & 1, k >> 2);
    v[k] = dot(normalize(h3(i + o + 19.) - .5), f - o);
  }
  return 1.5 * mix(mix(mix(v[0], v[1], w.x), mix(v[2], v[3], w.x), w.y), mix(mix(v[4], v[5], w.x), mix(v[6], v[7], w.x), w.y), w.z);
}
float cloud(vec3 p, int o) {
  float a = .5, s = 0.;
  for (int i = 0; i < o; i++) { s += a * gn(p); p = Q * p * 2.03; a *= .52; }
  return s;
}
// star dust: small round stars, one in a cell of 1 / g, never smaller than the picture can show
float dust(vec2 u, float g, float px, float seed) {
  vec2 q = u * g, i = floor(q), f = q - i;
  vec3 h = h3(vec3(i, seed));
  float r = max(.16, px * g * .85), b = pow(h.z, 16.) * min(1., .16 / (px * g * .85) + .25);
  vec2 v = f - mix(vec2(min(r * 1.6, .5)), vec2(1. - min(r * 1.6, .5)), h.xy);
  return b * exp(-dot(v, v) / (r * r) * 1.6);
}
vec3 backdrop(vec2 screen, vec3 dir) {
  // three depths: the gas comes closest, the arm slides past on the left, the far stars hardly move
  float p = u_progress;
  float near = exp(-.97 + 1.11 * p + 1.66 * p * p), arm = pow(near, .42), far = pow(near, .16);
  vec2 goal = mix(mix(vec2(.80, .62), vec2(.40, .70), p), mix(vec2(.40, .70), vec2(.02, .06), p), p);  // the star flown at
  vec2 u = S[3].xy + (screen - goal) / near;
  vec3 d = normalize(vec3(screen / far + vec2(.4, .2), 3.));
  vec3 c = stars(d, .62 / far / min(u_size.y, 1080.)) * 2.0;
  // blue gas
  float g;
  float f = gas(u * 1.0 + vec2(.35, .1), g);
  vec2 e1 = (u - vec2(.22, .52)) * vec2(1.0, 1.7), e2 = (u - vec2(.70, -.10)) * vec2(.75, 1.8),
       e3 = (u - vec2(1.05, .62)) * vec2(1.5, 2.0), e4 = (u - vec2(.5, -.65)) * vec2(1.1, 1.5);
  float en = max(max(exp(-dot(e1, e1) * 1.6), .95 * exp(-dot(e2, e2) * 1.7)),
                 max(.75 * exp(-dot(e3, e3) * 2.), .50 * exp(-dot(e4, e4) * 1.8)));
  float den = pow(smoothstep(.62, 1.42, f + .66 * en), 1.35);
  float hole = smoothstep(.50, .66, fbm(vec3(u * 2.6 + 9., 3.), 5));
  den *= 1. - .75 * hole;
  vec3 b = mix(vec3(.004, .007, .085), vec3(.016, .030, .36), den) * den * (.75 + .75 * g);
  vec3 li = vec3(0);
  for (int i = 0; i < N; i++) {
    vec2 v = u - S[i].xy;
    li += S[i].z * mix(vec3(.06, .09, .55), vec3(.45, .36, .62), exp(-dot(v, v) * 60.)) * .0055 / (dot(v, v) + .016);
  }
  c = c * (1. - .35 * den) + b * 1.45 + li * den * .62;
  // (stars grow more slowly than the gas around them)
  float grow = pow(near, .9);
  // the arm: banks of glowing cloud, thick with stars, parted by dark, ragged lanes
  u = vec2(1.1, .1) + (screen - vec2(1.1, .1)) / arm;
  float x = u.x + .70 + .26 * u.y, px = 2. / u_size.y / arm;
  // (everything is drawn out along the arm)
  vec2 al = vec2(x, u.y);
  vec2 wv = vec2(cloud(vec3(al * vec2(2.4, 1.5), 5.), 5), cloud(vec3(al * vec2(2.4, 1.5), 14.), 5));
  float x2 = x + .22 * wv.x;
  float body = exp(-x2 * x2 * 17.), veil = exp(-x2 * x2 * 6.);
  // billows: big soft heaps with finer and finer ones on them, lit from the upper right
  vec3 q = vec3(al * vec2(6.0, 3.6) + wv * 1.5, 4.);
  float h0 = cloud(q, 8), h2 = cloud(q + vec3(.20, .16, 0.), 6);
  float heap = smoothstep(-.55, .36, h0), lit = clamp(.62 + 1.9 * (h0 - h2), .10, 1.6);
  // the lanes: thin where they start, wider further down, with side arms and frayed, soft edges
  float fray = cloud(vec3(al * vec2(15., 8.) + wv * 2.5, 2.), 6);
  float m = x + .20 * cloud(vec3(al * vec2(3.2, 2.2), 9.), 5) + .045 * fray;
  float lane = smoothstep(.080, .0, abs(m)) + .75 * smoothstep(.055, .0, abs(m + .13 + .12 * wv.y)) +
               .65 * smoothstep(.050, .0, abs(m - .12 + .16 * wv.y)) +
               .9 * smoothstep(.16, .0, abs(cloud(vec3(al * vec2(5., 2.4) + wv * 1.6, 2.), 6))) * smoothstep(.34, .04, abs(m));
  float open_ = 1. - .88 * smoothstep(.18, 1.1, lane);
  vec3 hue = mix(vec3(.125, .052, .070), vec3(.046, .036, .118), smoothstep(-1.05, -.05, u.y + .3 * wv.y));
  float grain = dust(u, 34., px, 1.) * 1.3 + dust(u + 3.3, 58., px, 2.);
  c += hue * body * open_ * (.10 + heap * lit) * 1.45 + mix(hue, vec3(.12), .45) * grain * body * open_ * (.2 + heap) * 3.2 +
       vec3(.004, .005, .040) * veil * (.15 + .95 * heap * lit) * (.40 + .60 * open_) * smoothstep(-1.4, .2, u.y + .5);
  // soft warm stars
  for (int i = 0; i < N; i++) {
    vec2 v = (screen - goal - (S[i].xy - S[3].xy) * near) / grow;
    float a = float(i) * 1.3;
    v = mat2(cos(a), sin(a), -sin(a), cos(a)) * v * vec2(1., 1.25);
    float l = dot(v, v);
    float w = S[i].w;
    c += .85 * S[i].z *
         (vec3(1., .80, .76) * 1.0 * exp(-l * 6200. / w) + vec3(.72, .55, .70) * .26 * exp(-l * 750. / w) +
          vec3(.28, .27, .75) * .05 * exp(-l * 90. / w));
  }
  float l = dot(screen - goal, screen - goal);
  c += vec3(.34, .46, 1.) * 3. * pow(p, 16.) * (exp(-l * 7.) + .05);
  return c;
}
