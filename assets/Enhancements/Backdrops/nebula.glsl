// SPDX-License-Identifier: GPL-3.0-or-later
// A cluster of stars in blue gas, and an arm of star clouds behind it on the left. Everything stands in space: the gas
// is marched through, so near wisps slide over far ones and hide them, and the stars light it from inside.
// u_progress 0 to 1 flies at the cluster's brightest star, through the gas around it, until it fills the picture.
// Places are from that star: x right, y up, z away; a picture's half height is half the distance.
const int N = 9;
const vec4 S[N] = vec4[](vec4(0., 0., 0., 1.0), vec4(-.113, -.018, .0, .5), vec4(-.052, -.050, -.25, .6),   // place, light
                         vec4(-.037, -.082, .05, .3), vec4(.066, -.035, -.23, 1.6), vec4(.057, -.095, .0, .3),
                         vec4(.015, -.131, -.02, .35), vec4(-.013, -.148, -.39, 1.1), vec4(.152, -.126, -.45, .9));
const int M = 9;
const vec3 GC[M] = vec3[](vec3(-.03, -.06, .02), vec3(.09, -.01, -.13), vec3(.22, .01, -.02), vec3(-.10, -.09, -.20),  // heaps of gas
                          vec3(.17, -.17, -.40), vec3(.02, -.20, -.36), vec3(-.33, .06, .10), vec3(.0, -.10, .25), vec3(.33, -.12, -.30));
const vec3 GR[M] = vec3[](vec3(.17, .10, .15), vec3(.11, .08, .10), vec3(.13, .06, .12), vec3(.12, .06, .10),
                          vec3(.17, .055, .11), vec3(.15, .05, .10), vec3(.05, .05, .07), vec3(.55, .34, .20), vec3(.14, .06, .12));
const float GW[M] = float[](1., .85, .72, .8, 1.05, .8, .55, .78, .8);
float heaps(vec3 p) {
  float e = 0.;
  for (int i = 0; i < M; i++) { vec3 v = (p - GC[i]) / GR[i]; e += GW[i] * exp(-dot(v, v) * 1.1); }
  return e;
}
float gas(vec3 p, float e, int o) {
  vec3 q = p * 9.;
  vec3 w = vec3(n3(q * .8 + 3.), n3(q * .8 + 17.), n3(q * .8 + 29.)) - .5;
  float n = fbm(q * vec3(1., 1.35, 1.) + w * 1.6, o) + .22 * (ridge(q * 1.3 + w * 2., 3) - .42);
  float d = smoothstep(.0, 1.0, min(e, 1.1) * .62 + (n - .47) * 3.1 - .24);
  return d * d * smoothstep(.10, .55, e);
}
// star dust: small round stars, one in a cell of 1 / g, never smaller than the picture can show
float dust(vec2 u, float g, float px, float seed) {
  vec2 q = u * g, i = floor(q), f = q - i;
  vec3 h = h3(vec3(i, seed));
  float r = max(.16, px * g * .85), b = pow(h.z, 15.) * min(1., .16 / (px * g * .85) + .25);
  vec2 v = f - mix(vec2(min(r * 1.6, .5)), vec2(1. - min(r * 1.6, .5)), h.xy);
  return b * exp(-dot(v, v) / (r * r) * 1.6);
}
// the arm: along it, across it and through it
const vec3 A0 = vec3(-1.98, .38, 1.81), AD = vec3(.274, -.962, 0.);
vec3 along(vec3 p) { p -= A0; return vec3(dot(p, AD), dot(p, vec3(-AD.y, AD.x, 0.)), p.z); }
vec3 backdrop(vec2 screen, vec3 dir) {
  float p = u_progress, D = 1.9 - 1.68 * pow(p, 1.5);
  vec2 goal = mix(mix(vec2(.80, .62), vec2(.40, .70), p), mix(vec2(.40, .70), vec2(.02, .06), p), p);  // the star flown at
  vec3 ro = vec3(0., 0., -D), rd = vec3((screen - goal) * .5, 1.);
  float px = 1. / u_size.y;
  vec3 c = stars(normalize(vec3((screen - goal) * (.9 + .1 * D) + vec2(.4, .2), 3.)), .62 / min(u_size.y, 1080.)) * 2.0;

  // the arm, front to back
  vec3 col = vec3(0);
  float T = 1.;
  vec3 mid = along(ro + rd * (D + A0.z));
  if (abs(mid.y) < 1.25) {
    const int K = 22;
    float dt = 1.10 / float(K);
    for (int i = 0; i < K && T > .04; i++) {
      float z = A0.z - .55 + (float(i) + .5) * dt;
      vec3 at = ro + rd * (D + z), a = along(at);
      vec3 q = vec3(a.x * 1.9, a.y * 3.4, a.z * 3.0);
      vec3 w = vec3(n3(q + 5.), n3(q + 14.), n3(q + 23.)) - .5;
      float y = a.y + .26 * w.x + .10 * (n3(q * 3.1) - .5);
      float body = exp(-(y * y * 9.5 + a.z * a.z * 7.));
      if (body < .02) continue;
      vec3 r = q * vec3(1.7, 2.1, 1.9) + w * 1.6;
      float n = fbm(r, 6), n2 = fbm(r + vec3(-.12, .30, -.38), 4);  // (n2: towards the light, up, right and before it)
      float den = smoothstep(.30, .66, n + .16 * (body - .5));
      // dark dust: a ragged curtain through the middle and torn scraps on both sides of it
      float m = a.y + .34 * (n3(q * vec3(1.3, .5, 1.1) + 40.) - .5) + .16 * (n3(q * 3.2 + 50.) - .5) + .10 * (n3(q * 8. + 60.) - .5);
      float black = smoothstep(.085, .02, abs(m)) + 1.1 * smoothstep(.52, .70, ridge(q * vec3(1.3, 1.5, 1.3) + w * 2. + 70., 4)) * smoothstep(.55, .10, abs(m));
      float lit = clamp(.50 + 5.2 * (n - n2), .05, 2.1);
      vec3 hue = mix(vec3(.034, .032, .115), vec3(.105, .044, .062), smoothstep(.45, 2.1, a.x + .5 * w.y));
      float an = float(i) * 2.4, sc = px * (D + z);
      vec2 du = mat2(cos(an), sin(an), -sin(an), cos(an)) * at.xy;
      float grain = dust(du, 34., sc, float(i)) + dust(du + 7.3, 21., sc, float(i) + 40.) * 1.2;
      float d = den * body;
      float keep = exp(-(d * 1.5 + black * body * 34.) * dt);
      col += T * (hue * (d * lit * 5.0 + .10 * body) + mix(hue, vec3(.14, .13, .16), .5) * grain * body * 52. * (1. - min(black, 1.))) * dt;
      T *= keep;
    }
  }
  c = c * mix(1., T, .85) + col;

  // the blue gas, front to back
  col = vec3(0); T = 1.;
  const int K = 44;
  float t0 = .03, t1 = D + .52, dt = (t1 - max(t0, D - .62)) / float(K);
  t0 = max(t0, D - .62);
  for (int i = 0; i < K && T > .03; i++) {
    float t = t0 + (float(i) + .5) * dt;
    vec3 at = ro + rd * t;
    float e = heaps(at);
    if (e < .10) continue;
    float d = gas(at, e, 5) * smoothstep(.02, .22, t);
    if (d < .004) continue;
    // light from the stars inside, and from one side: a heap is dark where more gas stands before the light
    vec3 li = vec3(.007, .015, .15), near = vec3(0);
    float s = 0.;
    for (int k = 0; k < N; k++) {
      vec3 v = S[k].xyz - at;
      float g = S[k].w * .0012 / (dot(v, v) + .0022);
      near += v * g; s += g;
    }
    vec3 to = normalize(near + vec3(.010, .030, -.020));
    float shade = exp(-5.5 * max(gas(at + to * .042, e, 4) - .15 * d, 0.));
    li = li * (.10 + 2.1 * shade) + (vec3(.022, .036, .26) * min(s, 1.6) + vec3(.34, .27, .42) * s * s * .20) * (.18 + 1.15 * shade);
    float a = 1. - exp(-d * dt * 17.);
    col += T * li * a * .95;
    T *= 1. - a * .80;
  }
  c = c * T + col;

  // the stars of the cluster: soft and warm, growing more slowly than the way to them shrinks
  for (int i = 0; i < N; i++) {
    float t = S[i].z + D;
    if (t < .04) continue;
    vec2 v = screen - goal - S[i].xy * 2. / t;
    float grow = .62 * pow(t, -.75), a = float(i) * 1.3;
    v = mat2(cos(a), sin(a), -sin(a), cos(a)) * v * vec2(1., 1.2) / grow;
    float l = dot(v, v), w = .5 + .6 * S[i].w;
    c += (.35 + .45 * S[i].w) * smoothstep(.04, .16, t) *
         (vec3(1., .84, .80) * 1.7 * exp(-l * 7600. / w) + vec3(.72, .55, .70) * .30 * exp(-l * 1000. / w) +
          vec3(.30, .28, .72) * .07 * exp(-l * 110. / w));
  }
  float l = dot(screen - goal, screen - goal);
  c += vec3(.34, .46, 1.) * 3. * pow(p, 16.) * (exp(-l * 7.) + .05);
  return c;
}
