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
  float x = u.x + .70 + .26 * u.y;
  vec3 q = vec3(u * 1.7, 5.);
  vec2 wv = vec2(fbm(q, 6), fbm(q + 9., 6)) - .47;
  float x2 = x + .42 * wv.x;
  float body = exp(-x2 * x2 * 17.), veil = exp(-x2 * x2 * 5.5);
  float billow = fbm(vec3(u * 4.2 + wv * 2.2, 4.), 7), puff = fbm(vec3(u * 11. + wv * 5., 7.), 5);
  float cloud = smoothstep(.22, .78, billow * .72 + puff * .28 + .10);
  // the lanes: thin where they start, wider further down, with side arms
  float m = x + .30 * (fbm(vec3(u * vec2(3.2, 2.2), 9.), 7) - .47) + .20 * (fbm(vec3(u * 11., 2.), 6) - .47);
  float lane = smoothstep(.070, .012, abs(m)) + .75 * smoothstep(.040, .004, abs(m + .13 + .16 * wv.y)) +
               .65 * smoothstep(.034, .004, abs(m - .12 + .22 * wv.y)) +
               .75 * smoothstep(.60, .74, ridge(vec3(u * vec2(5.5, 3.6) + wv * 3., 2.), 5)) * smoothstep(.30, .05, abs(m));
  float open_ = 1. - .90 * clamp(lane, 0., 1.);
  vec3 hue = mix(vec3(.105, .040, .058), vec3(.046, .034, .092), smoothstep(-1.05, -.15, u.y));
  float grain = pow(n3(vec3((screen / arm * .5 + 2.) * 300., 1.)), 4.5) * 3.6;
  c += hue * body * open_ * cloud * (.20 + .40 * puff + 1.0 * grain) * .62 +
       vec3(.004, .005, .036) * veil * (.35 + .65 * cloud) * (.45 + .55 * open_) * smoothstep(-1.4, .2, u.y + .5);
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
