// SPDX-License-Identifier: GPL-3.0-or-later
// By Scavanger (https://github.com/Scavanger).
// A sun that rises over a dark, cloudy planet, as in the first half of one of the game's own films (ZOOARRIV.FVF): a bright band of air
// along the planet's edge, and daylight that creeps from there over the clouds.
// "progress" runs evenly from 0 to 1 over the whole film. The camera stands at the origin and must not turn. The stars are the engine's.
#pragma lattice
const vec3 MID = vec3(.27967, -.72864, .62519);  // the way to the planet's middle; the band is brightest EDGE degrees from it
const vec3 RIGHT = vec3(-.91283, 0., .40834), UP = vec3(.29753, .68489, .66513);
const float EDGE = 58.667, FAR = 1.17387;  // FAR: the planet's middle, in its radii
const vec3 TURN = vec3(-.07051, .07086, -.03787);  // of the planet, in radians in 100 pictures
vec3 to_light(vec3 c) {  // the tone curve backwards: colours below are what the screen shows
  c = clamp(c, 0., .985);
  c = mix(c / 12.92, pow((c + .055) / 1.055, vec3(2.4)), step(.04045, c));
  vec3 a = 2.43 * c - 2.51, b = .59 * c - .03;
  return (-b - sqrt(b * b - 4. * a * .14 * c)) / (2. * a);
}
float picture() { return u_progress * 487. - .5; }  // the film's picture
vec3 turned(vec3 v, vec3 w) {  // v turned about w (a small angle)
  float a = length(w);
  vec3 n = w / a;
  return v * cos(a) + cross(n, v) * sin(a) + n * dot(n, v) * (1. - cos(a));
}
vec3 clouds(vec3 n) {  // by daylight; brown ground shows through torn grey clouds
  vec3 s = n * 7. + (vec3(n3(n * 9. + 3.), n3(n * 9. + 17.), n3(n * 9. + 31.)) - .5) * 1.5;
  vec3 w = vec3(fbm(s + 5., 4), fbm(s + 25., 4), fbm(s + 45., 4)) - .47;
  float broad = fbm(n * 6. + w * .8 + 60., 5), torn = fbm(n * vec3(18., 34., 26.) + w * 3.2 + 80., 6), fine = fbm(n * vec3(90., 150., 120.) + w * 6. + 90., 4);
  float thick = smoothstep(.30, .58, broad * .55 + torn * .45 + (fine - .47) * .18);
  vec3 c = mix(vec3(.105, .098, .068), vec3(.128, .158, .160), thick);
  c = mix(c, vec3(.118, .138, .165), .5 * smoothstep(.42, .62, n3(n * 8. + 120.)));
  return c * (.80 + .42 * torn);
}
vec3 backdrop(vec2 p, vec3 d) {
  float k = picture(), out_ = degrees(acos(clamp(dot(d, MID), -1., 1.))) - EDGE;  // degrees outside the band's middle
  float way = degrees(atan(dot(d, RIGHT), dot(d, UP))), bright = exp(-pow((way - 31.) / 47., 2.));
  vec3 c = vec3(0.);
  float solid = smoothstep(.05, -.25, out_);
  if (solid > 0.) {
    vec3 o = -MID * FAR;
    float b = dot(o, d), t = -b - sqrt(max(b * b - FAR * FAR + 1., 0.));
    vec3 n = normalize(o + d * t), own = turned(n, -TURN * (k - 205.) / 100.);
    // the lamp stands behind the planet and rises towards the camera
    float low = radians(-22.6 + .0475 * (k - 60.)), at = radians(31.);
    vec3 lamp = cos(low) * (RIGHT * sin(at) + UP * cos(at)) - sin(-low) * MID * -1.;
    vec3 g = clouds(own);
    float day = smoothstep(-.055, .050, dot(n, lamp) + .22 * (dot(g, vec3(1.)) - .42));
    vec3 night = vec3(.026, .034, .046) * (.45 + 1.1 * fbm(own * vec3(7., 12., 9.) + 200., 5));
    c = mix(night, g, day) * solid;
  }
  // the band of air: thinner outside than inside
  float w = mix(.98, 1.38, smoothstep(.74, .95, bright));
  float air = out_ > 0. ? 1. - pow(min(out_ / w, 1.), 1.12) : exp(-pow(-out_ / mix(.40, .53, smoothstep(.74, .95, bright)), 1.35));
  air *= bright;
  vec3 band = mix(vec3(.340, .405, .425), vec3(.386, .506, .522), air);
  c = c * (1. - air * .9) + band * air;
  cover = max(solid, clamp(air * 1.6, 0., 1.));
  // the sun, in points of the film
  vec2 at_sun = vec2(178.2 + .101 * (k - 170.), 32.53 - .2733 * (k - 170.));  // (the scene turns its stars along with it)
  vec2 q = vec2(160. - 386.6 * d.x / d.z, 100. - 386.6 * d.y / d.z) - at_sun;
  // it shines out into rays only once it stands clear of the planet's edge; before that it only reddens the air there
  float above = degrees(acos(clamp(dot(normalize(vec3((160. - at_sun.x) / 386.6, (100. - at_sun.y) / 386.6, 1.)), MID), -1., 1.))) - EDGE;
  float shine = smoothstep(.45, 1.9, above);
  float r = length(q);
  if (r < 90. && d.z > 0.) {
    float a = atan(-q.y, q.x), rays = 0.;
    const float RAY[8] = float[](.02, .85, 1.42, 2.08, 3.0, 3.72, 4.53, 5.53);
    const float LONG[8] = float[](.8, 1.1, .6, 1.1, 1.1, .9, 1.3, 1.);
    for (int i = 0; i < 8; i++) {
      float o = mod(a - RAY[i] + PI, 2. * PI) - PI;
      if (abs(o) < 1.2) rays += shine * LONG[i] * exp(-pow(r * sin(o) / (.75 + .05 * r), 2.)) * exp(-r / 7.5);
    }
    float glow = .93 * exp(-pow(r / 13.5, 1.08)) * smoothstep(90., 45., r) * mix(.55 * air, 1., shine), core = exp(-pow(r / 3.3, 2.));
    vec3 s = vec3(1., .585, .004) * glow + mix(vec3(1., .66, .004), vec3(.35, 1.0, 0.), shine) * core + vec3(.30, .42, 0.) * rays * (1. - core);
    float seen = mix(smoothstep(-.05, .75, out_), smoothstep(-.42, .12, out_), core);
    s = min(s, vec3(1., 1., .01)) * mix(vec3(1., .70, 1.), vec3(1.), seen) * seen;  // (redder through the air)
    float over = clamp(max(s.r, s.g) * 1.15, 0., 1.);
    c = c * (1. - over) + s;
    cover = max(cover, over * over);
  }
  return to_light(c) ;
}
