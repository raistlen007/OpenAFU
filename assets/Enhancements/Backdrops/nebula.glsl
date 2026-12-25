// SPDX-License-Identifier: GPL-3.0-or-later
// A dark, dusty arm of stars on the left; deep blue gas with soft, warm stars in it on the right.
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
  // the dusty arm, made of more faint stars than can be told apart
  u = vec2(1.1, .1) + (screen - vec2(1.1, .1)) / arm;
  float cx = -.83 - .28 * u.y + .05 * sin(u.y * 3.);
  float x = (u.x - cx);
  vec3 q = vec3(u * 2.2, 5.);
  float wv = .7 * (fbm(q, 5) - .47);
  float x2 = x + .30 * wv;
  float env = exp(-x2 * x2 * 20.);
  float lane = ridge(vec3((x + .40 * (fbm(vec3(u * 3.4, 9.), 6) - .47)) * 7.5 + 1.45, u.y * 2.0, 2.), 5);
  float dark = smoothstep(.42, .54, lane);
  float pat = smoothstep(.30, .66, fbm(vec3(u * 6., 4.), 6));
  vec3 hue = mix(vec3(.120, .030, .045), vec3(.030, .020, .085), smoothstep(-1., .05, u.y));
  float grain = pow(n3(vec3((screen / arm * .5 + 2.) * 380., 1.)), 3.5) * 4.2 +
                pow(n3(vec3((screen / arm * .5 + 2.) * 210., 8.)), 5.) * 3.;
  c += hue * env * (1. - .93 * dark) * (.10 + .90 * pat) * (.10 + 1.0 * grain) * .42 +
       vec3(.003, .004, .026) * exp(-x2 * x2 * 9.) * .6 * (1. - .6 * dark);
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
