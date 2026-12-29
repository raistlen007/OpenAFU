// SPDX-License-Identifier: GPL-3.0-or-later
// By Scavanger (https://github.com/Scavanger).
// A cold planet by day, as in the second half of one of the game's own films (ZOOARRIV.FVF): fields of ice with torn edges, blue-grey sea,
// green and brown land, and white haze towards the edge.
// "progress" runs evenly from 0 to 1 over the whole film. The camera stays at the origin and may turn. The stars are the engine's.
// The ground is a map (chart) seen from above the point nearest to the camera: x to the right and y up, as tangents of the angle at the planet's middle.
#pragma lattice
const vec3 MID = vec3(-.80697, -.27282, .52380);  // the way to the planet's middle
const vec3 RIGHT = vec3(-.54446, 0., -.83879), UP = vec3(-.22884, .96207, .14854);
const float EDGE = 56.109, FAR = 1.2047;  // half its width in degrees; its middle, in its radii
const vec3 TURN = vec3(-.00405, -.05035, -.00358);  // of the planet, in radians in 100 pictures
const vec2 CORNER = vec2(-.72, -.35);
const float SIDE = .82;  // of the map
vec3 to_light(vec3 c) {  // the tone curve backwards: colours below are what the screen shows
  c = clamp(c, 0., .985);
  c = mix(c / 12.92, pow((c + .055) / 1.055, vec3(2.4)), step(.04045, c));
  vec3 a = 2.43 * c - 2.51, b = .59 * c - .03;
  return (-b - sqrt(b * b - 4. * a * .14 * c)) / (2. * a);
}
float blot(vec2 q, vec2 a, vec2 r, float turn) {
  q -= a;
  q = vec2(cos(turn) * q.x + sin(turn) * q.y, cos(turn) * q.y - sin(turn) * q.x) / r;
  return exp(-dot(q, q));
}
float line(vec2 q, vec2 a, vec2 b) { q -= a; b -= a; return length(q - b * clamp(dot(q, b) / dot(b, b), 0., 1.)); }
float n2(vec2 q, float z, int o) { return fbm(vec3(q, z), o) - .47; }
const vec2 ALONG = vec2(.857, .515), ACROSS = vec2(-.515, .857);  // the great ice edge
// how thick the ice lies: over 0 it hides the ground
float ice(vec2 q) {
  vec2 e = vec2(dot(q - vec2(-.225, .035), ALONG), dot(q - vec2(-.225, .035), ACROSS));  // along the edge, and away from the ice
  float bend = .012 * sin(e.x * 21. + .6) + .030 * n2(e * vec2(16., 8.), 3., 4);
  float streak = n2(e * vec2(30., 190.), 9., 6), broad = n2(e * vec2(13., 70.), 15., 5);
  float field = -(e.y + bend) / .016 + 1.6 * streak + 3.6 * broad;
  field = min(field, 1.6);
  field -= 4.5 * smoothstep(.10, .26, n2(e * vec2(30., 95.), 25., 5)) * smoothstep(-.004, -.012, e.y) * smoothstep(-.050, -.020, e.y);  // clefts behind the edge
  // torn ridges further up
  float far = 1.9 * blot(q, vec2(-.262, .131), vec2(.026, .012), 0.) + 1.8 * blot(q, vec2(-.283, .157), vec2(.030, .006), .75) + 1.5 * blot(q, vec2(-.330, .134), vec2(.022, .009), 0.) +
              1.2 * blot(q, vec2(-.292, .186), vec2(.022, .005), -.5) + 1.2 * blot(q, vec2(-.43, -.024), vec2(.030, .006), 0.) + .9 * blot(q, vec2(-.10, .175), vec2(.040, .010), .2);
  float torn = far - 1.0 + 5.0 * n2(q * vec2(95., 190.), 35., 4);
  return max(field, mix(-3., torn, smoothstep(.10, .6, far)));
}
vec4 chart(vec2 uv) {
  vec2 q0 = CORNER + uv * SIDE;
  vec2 w = vec2(n2(q0 * 14., 50., 5), n2(q0 * 14., 60., 5)), w2 = vec2(n2(q0 * 60., 70., 4), n2(q0 * 60., 80., 4));
  vec2 q = q0 + w * .020 + w2 * .005;
  float mid = n2(q0 * vec2(30., 42.) + w * 3., 90., 6);
  vec3 c = vec3(.318, .420, .447) * (1. + .10 * mid);  // sea
  // pale land and high cloud to the upper left
  float pale = smoothstep(.085, .125, q.y + .10 * (q.x + .40) + .02 * mid) * smoothstep(-.285, -.345, q.x + .10 * (q.y - .15));
  c = mix(c, vec3(.590, .588, .588) * (1. + .12 * mid), pale);
  c = mix(c, vec3(.55, .56, .56), .75 * blot(q, vec2(-.345, .112), vec2(.045, .022), .1));
  // green land to the right
  float green = smoothstep(-.315, -.265, q.x + .5 * (q.y - .11)) * smoothstep(.030, .070, q.y - .25 * (q.x + .22));
  c = mix(c, mix(vec3(.345, .470, .440), vec3(.300, .365, .300), smoothstep(-.20, .16, mid + .8 * n2(q0 * 9., 100., 3))), green);
  c = mix(c, vec3(.40, .49, .49), .8 * blot(q, vec2(-.17, .082), vec2(.050, .014), .55) * green);
  // the dark brown hook, in an olive field
  c = mix(c, vec3(.300, .325, .235) * (1. + .5 * mid), .85 * smoothstep(.25, .75, blot(q, vec2(-.175, .117), vec2(.080, .017), .08) + .9 * blot(q, vec2(-.05, .140), vec2(.085, .018), .25) + .5 * mid));
  float hook = min(min(line(q, vec2(-.02, .150), vec2(-.13, .112)), line(q, vec2(-.13, .112), vec2(-.238, .099))), min(line(q, vec2(-.216, .098), vec2(-.221, .072)), line(q, vec2(-.221, .072), vec2(-.243, .052))));
  c = mix(c, vec3(.190, .215, .120) * (1. + .5 * mid), .92 * smoothstep(.0150, .0015, hook + .020 * mid + .006 * w.x));
  c = mix(c, vec3(.300, .455, .445), .7 * smoothstep(.2, .8, blot(q, vec2(-.262, .045), vec2(.034, .010), .12) + .8 * blot(q, vec2(-.335, .087), vec2(.040, .010), .1) + .6 * mid));  // shallows
  // reddish tongues
  float red = blot(q, vec2(-.155, .141), vec2(.045, .010), -.08) + .9 * blot(q, vec2(-.255, .168), vec2(.050, .010), .15) + .8 * blot(q, vec2(-.312, .140), vec2(.012, .030), .2) + .7 * blot(q, vec2(-.05, .172), vec2(.05, .012), .2);
  c = mix(c, vec3(.455, .400, .370) * (1. + .3 * mid), .85 * smoothstep(.15, .85, red + .9 * mid));
  // the grey island in the sea
  float isle = smoothstep(.95, .70, length((q0 + w * .034 + w2 * .010 - vec2(-.275, .079)) / vec2(.040, .024)) + 1.1 * mid);
  c = mix(c, vec3(.530, .540, .538) * (1. + .10 * mid), isle * .95);
  // dark green lakes
  float lakes = blot(q, vec2(-.412, .106), vec2(.045, .013), -.10) + .9 * blot(q, vec2(-.372, .140), vec2(.046, .009), -.12) + .75 * blot(q, vec2(-.385, .162), vec2(.018, .009), .2) +
                1.1 * blot(q, vec2(-.287, .107), vec2(.026, .011), .0) + .9 * blot(q, vec2(-.318, .190), vec2(.030, .018), -.7) + .6 * blot(q, vec2(-.245, .195), vec2(.050, .012), -.4);
  c = mix(c, vec3(.285, .385, .365) * (1. + .3 * mid), .9 * smoothstep(.28, .68, lakes + 1.1 * mid));
  c = mix(c, vec3(.33, .37, .36), .6 * blot(q, vec2(-.37, -.035), vec2(.080, .018), .05));
  c += .035 * n2(q0 * vec2(160., 220.) + w2 * 6., 110., 5) + .05 * mid * (1. - green * .3);
  // the ice, lit from the upper left, with its shadow on the ground
  vec2 e = vec2(-.0009, .0012), e2 = vec2(dot(q0, ALONG), dot(q0, ACROSS));
  float h = ice(q0), toward = ice(q0 + e), shade = clamp(toward, -.5, 1.4) - clamp(h, -.5, 1.4);
  float on = smoothstep(-.10, .22, h), shadow = smoothstep(.0, .9, ice(q0 + e * 2.6)) * (1. - on);
  c *= 1. - .38 * shadow;
  vec3 snow = vec3(.552, .580, .578) * (1. + .16 * n2(e2 * vec2(18., 50.), 120., 5) + .05 * n2(e2 * vec2(90., 260.), 130., 4)) - vec3(.16, .15, .14) * clamp(shade * 1.4, -.8, 1.3);
  // thin places further in, where the ground shows through
  float thin = smoothstep(.075, .150, n2(e2 * vec2(17., 44.) + 3., 140., 6)) * smoothstep(.02, -.02, dot(q0 - vec2(-.225, .035), ACROSS));
  snow = mix(snow, vec3(.405, .480, .485) * (1. + .5 * mid), .75 * thin);
  c = mix(c, snow, on);
  return vec4(c, on);
}
vec3 backdrop(vec2 p, vec3 d) {
  float k = u_progress * 487. - .5, out_ = degrees(acos(clamp(dot(d, MID), -1., 1.))) - EDGE;  // degrees outside the edge
  vec3 o = -MID * FAR;
  float b = dot(o, d), t = -b - sqrt(max(b * b - FAR * FAR + 1., 0.));
  vec3 n = normalize(o + d * t), w = -TURN * (k - 345.) / 100.;
  n += cross(w, n) + .5 * cross(w, cross(w, n));  // back to where the map was made
  vec2 q = vec2(dot(n, RIGHT), dot(n, UP)) / max(-dot(n, MID), .3), uv = (q - CORNER) / SIDE, dx = dFdx(uv), dy = dFdy(uv);
  float px = degrees(2. / (u_size.y * u_zoom)), solid = smoothstep(.10 + px, -.10 - px, out_);
  vec3 c = vec3(0.);
  if (solid > 0.) {
    vec4 g = textureGrad(u_chart, uv, dx, dy);
    float sharp = smoothstep(.0016, .0003, max(length(dx), length(dy)) * SIDE);  // finer grain than the map holds
    c = g.rgb * (1. + sharp * (.07 * (fbm(vec3(q * 1500., 7.), 4) - .47)));
    float deep = -out_, haze = exp(-pow(max(deep - .25, 0.) / 1.12, 1.25));
    c = mix(c, mix(vec3(.60, .650, .648), vec3(.690, .740, .745), smoothstep(1.5, .4, deep)), haze);
  }
  float halo = out_ > -.3 ? .285 * pow(clamp(1. - out_ / 1.15, 0., 1.), 1.15) : 0.;
  c = mix(vec3(.96, 1.01, 1.03) * halo, c, solid);
  cover = max(solid, clamp(halo * 2.5, 0., 1.));
  return to_light(c);
}
