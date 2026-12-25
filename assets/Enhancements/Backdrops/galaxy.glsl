// SPDX-License-Identifier: GPL-3.0-or-later
// A galaxy seen low over its disc: dust in fine rings round a blazing heart (the origin, disc in the xz plane),
// and a comet that comes in from the right as u_progress runs from 0 to 1, sinks into the heart and sets it off.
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
  vec3 st = sparkle(d, .95 / min(u_size.y, 1080.));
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
  // the comet: a small white head that sinks into the heart, a wide soft fan of rose and blue that spreads and fades
  float pr = u_progress;
  vec2 at = vec2(.20, .34) + vec2(1.12, .50) * pow(1. - pr, 2.2);
  vec2 v = u - at;
  vec2 ax = normalize(vec2(1., .42 + .25 * pr));
  float x = dot(v, ax), y = dot(v, vec2(-ax.y, ax.x));
  float gone = smoothstep(.52, .97, pr);
  float wd = .022 + (.24 + .26 * pr + .6 * gone) * max(x, 0.);
  float k = y / wd;
  float fan = smoothstep(1.15, .25 - .25 * gone, abs(k)) * smoothstep(-.03, .10 + .25 * gone, x);
  float fib = .92 + .16 * (fbm(vec3(k * 3., x * .8, 4.), 4) - .45);
  vec3 tc = mix(mix(vec3(.03, .10, .42), vec3(.13, .12, .55), smoothstep(-.4, .4, k)), vec3(.46, .20, .38),
                smoothstep(1.0, .05, abs(k + .05)));
  tc = mix(mix(vec3(1., .72, .85), tc, .6 * gone), tc, smoothstep(0., .28, x));
  float al = fan * fib * exp(-max(x, 0.) * (.65 + .5 * gone)) * (1. - gone * gone);
  c = c * (1. - .40 * al) + tc * al * .40;
  float l = length(v), near = 1. - .9 * smoothstep(.45, .68, pr);  // (the heart outshines the head)
  c += (vec3(1., .86, .92) * (1.7 * exp(-l * l * 900.) + .50 * exp(-l * l * 180.)) + vec3(.9, .35, .5) * .08 * exp(-l * l * 26.)) * near;
  // it strikes: the heart swells to white and a violet veil covers everything
  float hit = smoothstep(.925, .985, pr), veil = smoothstep(.960, .995, pr);
  c += vec3(1., .72, .95) * hit * (1.6 * exp(-dot(h, h) * mix(60., 9., veil)) + .10 * exp(-dot(h, h) * 1.2));
  c = mix(c, vec3(.26, .13, .60) * (.45 + .75 * exp(-dot(h, h) * .87)) + vec3(1., .80, 1.) * 2.5 * exp(-dot(h, h) * 16.) + vec3(.7, .22, .75) * .5 * exp(-length(h) * 3.), veil * .92);
  c += st * .62 * (1. - veil) * (1. - smoothstep(.2, 1.2, c.r));
  return c;
}
