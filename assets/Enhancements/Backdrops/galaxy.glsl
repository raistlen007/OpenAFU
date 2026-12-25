// SPDX-License-Identifier: GPL-3.0-or-later
// A galaxy seen low over its disc: dust in fine rings round a blazing heart (the origin, disc in the xz plane),
// and a comet that comes in from the right as u_progress runs from 0 to 1, sinks into the heart and sets it off, its tail sweeping over the camera.
vec3 sparkle(vec3 d, float px) {
  vec3 c = vec3(0);
  for (int l = 0; l < 2; l++) {
    float g = 38. * pow(1.8, float(l));
    vec3 q = d * g;
    for (int k = 0; k < 8; k++) {
      vec3 o = vec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
      vec3 j = floor(q - .5) + o;
      if (h1(j + 9. + float(l) * 31.) > .066) continue;
      vec3 s = normalize(j + h3(j + float(l) * 71.));
      float b = .10 + 1.3 * pow(h1(j + 3.), 5.);
      vec3 e = d - s;
      float r = length(e);
      float x = abs(e.x), y = abs(e.y);
      float w = px * (.8 + .6 * sqrt(b));
      c += vec3(1., .96, .93) * b *
           (exp(-r * r / (w * w)) + .55 * exp(-(x * x + y * y * .03) / (w * w * .35)) * exp(-y / (px * 3.2)) +
            .40 * exp(-(y * y + x * x * .03) / (w * w * .35)) * exp(-x / (px * 2.4)));
    }
  }
  return c;
}
vec3 backdrop(vec2 u, vec3 d) {
  vec3 o = u_eye;
  vec3 c = vec3(0);
  vec3 st = sparkle(d, .68 / min(u_size.y, 1080.));
  float t = -o.y / d.y;
  if (t > 0.) {
    vec2 p = (o + d * t).xz;
    vec2 p0 = p;
    // fine strands laid in plain rings round the heart: nothing is twisted
    float r = length(p), a = atan(p.y, p.x) + u_progress * .06;
    vec3 w = vec3(fbm(vec3(p * 1.1, 1.), 3), fbm(vec3(p * 1.1, 7.), 3), 0.) - .44;
    float b0 = fbm(vec3(p * 2.2, 2.), 5), b1 = fbm(vec3(p * 8., 12.), 5) - .47;
    float rr = r + .09 * w.x + .022 * (fbm(vec3(p * 5., 3.), 4) - .47) + .012 * b1;
    vec3 q = vec3(cos(a), sin(a), 0.) * (.55 + .45 * min(r, 2.2));
    float f1 = fbm(vec3(q.xy * 2.6, rr * 8.), 5), f2 = ridge(vec3(q.xy * 5. + 3., rr * 15.), 5),
          f3 = ridge(vec3(q.xy * 10., rr * 31. + 5.), 4), f4 = ridge(vec3(q.xy * 17., rr * 60.), 3);
    float cl = smoothstep(.26, .70, b0 * .5 + f1 * .5);
    float lane = ridge(vec3(q.xy * 2.3 + 7., rr * 6.5 + 1.2 * w.y + .5 * b1), 5);
    float tx = .46 * f2 + .34 * f3 + .20 * f4;
    float den = (.17 + 1.75 * pow(clamp(tx * 1.45, 0., 1.3), 2.8) + 1.3 * max(b1, 0.)) * (.42 + .68 * cl) *
                (.55 + 1.05 * smoothstep(.28, .72, lane));
    float edge = smoothstep(3.9, 1.1, r + .5 * w.y + .75 * max(p0.y, 0.) + .35 * abs(p0.x) + .25 * max(p0.x, 0.));
    den *= edge;
    vec3 dust = mix(vec3(.027, .036, .074), vec3(.040, .040, .064), smoothstep(.45, .62, fbm(vec3(p * 1.3, 11.), 4)));
    float li = exp(-r * r * 2.0), mid = smoothstep(1.75, .60, r + .3 * w.x);
    dust = mix(dust, vec3(.080, .019, .018), mid * .94);
    c += dust * den * (1.05 + .7 * mid) + vec3(1., .20, .05) * li * (.06 + .16 * den) +
         vec3(.007, .008, .017) * edge * cl;
  }
  // the heart
  vec3 heart = (vec3(.09, .15, 0) - o) * u_view;
  vec2 h = u - heart.xy / heart.z * u_zoom;
  float q1 = length(h * vec2(1., 2.45)), q2 = length((h - vec2(0, .045)) * vec2(1.35, 1.7));
  c += vec3(1., .78, .24) * (2.2 * exp(-pow(q1 / .275, 3.6)) + 1.3 * exp(-pow(q2 / .17, 2.6))) +
       vec3(1., .46, .07) * (.55 * exp(-q1 * q1 * 8.) + .045 * exp(-dot(h, h) * 5.));
  vec2 up = h * vec2(1., h.y > 0. ? .80 : 1.3);
  c += vec3(.40, .085, .004) * exp(-dot(up, up) * 8.) * .17 * step(0., h.y + .3);
  // the comet falls from the upper right into the heart. Its tail is a cone of gas in space: it swings round behind
  // the head until it streams at the camera, which ends up inside it, with the wisps rushing by on every side
  float pr = u_progress;
  vec3 end = vec3(heart.xy + vec2(.05, .01), heart.z);
  float fall = pow(clamp(1. - pr / .66, 0., 1.), 1.7);
  vec2 at = end.xy / end.z * u_zoom + vec2(1.10, .46) * fall;
  vec3 H = vec3(at / u_zoom, 1.) * mix(end.z, 1.9, fall);
  float turn = smoothstep(.22, .84, pr);
  vec3 ax = normalize(mix(vec3(1., .40, -.30), vec3(.10 - H.x, .10 - H.y, -H.z), turn));
  vec3 ex = normalize(cross(ax, vec3(.1, 1., .2))), ey = cross(ax, ex), rd = normalize(vec3(u / u_zoom, 1.));
  float open_ = mix(.20, .62, smoothstep(.05, .85, pr)), k2 = 1. + open_ * open_;
  // where the ray is inside the cone
  vec3 co = -H + ax * .03;
  float da = dot(rd, ax), ca = dot(co, ax), A = 1. - k2 * da * da, B = dot(rd, co) - k2 * da * ca,
        C = dot(co, co) - k2 * ca * ca, D = B * B - A * C, t0 = 0., t1 = 0.;
  if (D > 0.) {
    float s = sqrt(D), r0 = (-B - s) / A, r1 = (-B + s) / A;
    if (A > 0.) { t0 = r0; t1 = r1; if (ca + da * .5 * (r0 + r1) < 0.) t1 = t0; }
    else if (da > 0.) { t0 = min(r0, r1) < max(r0, r1) ? max(r0, r1) : r0; t1 = 5.; }
    else { t0 = 0.; t1 = min(r0, r1); }
  }
  t0 = max(t0, .02); t1 = min(t1, 5.);
  vec3 gas = vec3(0);
  float thick = 0.;
  if (t1 > t0) {
    const int M = 26;
    float dt = (t1 - t0) / float(M);
    for (int i = 0; i < M; i++) {
      vec3 v = co + rd * (t0 + (float(i) + .5) * dt);
      float x = dot(v, ax), R = open_ * x + .004;
      vec2 q = vec2(dot(v, ex), dot(v, ey)) / R;
      float k = length(q);
      if (k > 1. || x < 0.) continue;
      // wisps drawn out along the tail, carried away from the head
      vec3 g = vec3(q * (1.3 + 2.4 * x), x * 1.7 - pr * 17.);
      float n = fbm(g + .7 * vec3(n3(g * 1.3 + 5.), n3(g * 1.3 + 9.), 0.), 5);
      float wisp = mix(.75, .12 + 2.6 * pow(smoothstep(.28, .72, n), 1.7), smoothstep(.05, .8, x));
      float den = wisp * smoothstep(1., .35, k) * exp(-x * .55) / (R + .05);
      den *= smoothstep(0., .5, t0 + (float(i) + .5) * dt);   // (nothing pops up right before the lens)
      vec3 tint = mix(vec3(.62, .22, .42), vec3(.12, .13, .75), smoothstep(.10, .75, k + .35 * (n - .45)));
      tint = mix(vec3(1., .74, .86), tint, smoothstep(0., .22, x));
      gas += tint * den * dt * (1. - thick);
      thick += den * dt * .30 * (1. - thick);
    }
  }
  float inside = smoothstep(.55, .92, pr);
  c = c * (1. - min(.75, thick * (.5 + .5 * inside))) + gas * mix(.42, .62, inside);
  vec2 v = u - at;
  float l = length(v), near = 1. - .9 * smoothstep(.48, .68, pr);  // (the heart outshines the head)
  c += (vec3(1., .86, .92) * (1.7 * exp(-l * l * 900.) + .50 * exp(-l * l * 180.)) + vec3(.9, .35, .5) * .08 * exp(-l * l * 26.)) * near;
  // it strikes: the heart swells to white and a violet veil covers everything
  float hit = smoothstep(.925, .985, pr), veil = smoothstep(.960, .995, pr);
  c += vec3(1., .72, .95) * hit * (1.6 * exp(-dot(h, h) * mix(60., 9., veil)) + .10 * exp(-dot(h, h) * 1.2));
  c = mix(c, vec3(.26, .13, .60) * (.45 + .75 * exp(-dot(h, h) * .87)) + vec3(1., .80, 1.) * 2.5 * exp(-dot(h, h) * 16.) + vec3(.7, .22, .75) * .5 * exp(-length(h) * 3.), veil * .92);
  c += st * .55 * (1. - veil) * (1. - smoothstep(.2, 1.2, c.r));
  return c;
}
