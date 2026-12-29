// SPDX-License-Identifier: GPL-3.0-or-later
// The transporter's light, shared by the game's sprites (gl_view.cpp) and the models of the cinematics (model_renderer.cpp).
#pragma once

namespace afu::platform {

inline constexpr const char* kTransporterLight = R"(
// A moving curtain of straight filaments gives way to a separate exposure
// of glitter through the sprite matte. Coordinates stay local to the actor.
float grain(vec2 cell) {
  vec3 p = fract(cell.xyx*vec3(.1031,.1030,.0973));
  p += dot(p,p.yzx+33.33);
  return fract((p.x+p.y)*p.z);
}
float mist(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f*f*(3.-2.*f);
  return mix(mix(grain(i),grain(i+vec2(1,0)),f.x),
             mix(grain(i+vec2(0,1)),grain(i+1.),f.x),f.y);
}
float glints(vec2 p, float t, float size) {
  vec2 cell = floor(p);
  float n = grain(cell);
  vec2 d = fract(p)-.15-.70*vec2(grain(cell+31.),grain(cell+73.));
  float pulse = .5+.5*sin(t*(9.+18.*n)+39.*n);
  float r = dot(d,d)/(size*size);
  return (exp(-r)+.11*exp(-.24*r))*pulse*pulse*(.5+1.6*n);
}
// body: the figure here, premultiplied. texel: the place in its picture of dim texels, from the top left, and how many of them a screen
// pixel covers. transport: elapsed seconds, opacity, fade progress. shape: seed, reference height in texels (0: the picture's), residual glitter progress.
vec4 transporterLight(vec4 body, vec2 texel, vec2 dim, float texelsPerPixel, vec3 transport, vec3 shape, vec2 heart) {
  float t = transport.x, progress = transport.z, tail = shape.z;
  vec4 result = body*transport.y;
  if (tail >= 1. || t <= 0.) return result;

  vec2 uv = (texel-vec2(dim.x*.5,0))/dim.y;
  float seed = shape.x*.137;
  float pixel = texelsPerPixel/dim.y;

  // The first pass draws the filaments. Two more sets of glints chase
  // it down the same strands while the exposed lines stay in place.
  // Hold for 18 film frames, then fade the whole curtain over six.
  // The clock starts at beam onset, independent of each strand's delay.
  if (t < 1.) {
    float curtain = clamp((24.-24.*t)/6.,0.,1.);
    // Start at the sprite's top. Measure travel in crew heights so a
    // short object gets a shorter pass at the same speed and spacing.
    float height = max(dim.y,shape.y);
    float width = max(.145,.5*dim.x/height);
    float x = (texel.x-dim.x*.5)/(height*width);
    float y = texel.y/height;
    // Cover wide cargo with more strands at crew spacing instead of
    // stretching each filament and its glow across the object's width.
    int halfCount = shape.y > 0. ? int(clamp(round(7.*width/.17),7.,24.)) : 7;
    float density = float(halfCount)/7.;
    float strandWidth = width/density;
    float columnPixel = texelsPerPixel/height;
    float depth = smoothstep(-.155,-.075,uv.y)*(1.-smoothstep(.982,1.025,uv.y));
    float crown = 1.-smoothstep(.70,1.2,abs(x));
    // Briefly hold each exposure, then advance. Only the travelling
    // lights use this cadence, independent of the display refresh rate.
    float frame = 24.*(t-.055-.045*grain(vec2(seed,19.)));
    const float advance = .13;
    float front = (floor(frame)+smoothstep(.48,1.,fract(frame)))*advance-.14;
    float trail = smoothstep(-.13,.09,front-y);
    float rays = 0., tips = 0.;
    for (int i=0; i<=2*halfCount; ++i) {
      float id = float(i);
      float n = grain(vec2(id,seed));
      float strand = (float(i-halfCount)*.13+.115*(n-.5))/density;
      float dist = (x-strand)*density;
      // Offset the exposure clock itself so neighboring filaments
      // can pause and advance independently of their brightness.
      float delay = 1.4*strand*strand+2.6*(grain(vec2(id+21.,seed))-.5);
      float localFrame = frame-delay;
      float stepTime = floor(localFrame)+smoothstep(.48,1.,fract(localFrame));
      float dy = stepTime*advance-.14-y+.105*(n-.5);
      float flicker = .73+.27*sin(t*13.+id*4.+seed);
      float core = dist/max(.017+(.015*n),.45*columnPixel/strandWidth);
      float ray = .42*exp(-core*core)+.14*exp(-dist*dist*105.);
      rays += ray*(.48+.85*n)*flicker*smoothstep(-.045,.022,dy);
      // Only the nearest pass contributes at this pixel. The glints
      // return roughly every five exposures on each strand.
      float spacing = advance*(5.+.85*(n-.5));
      float pass = clamp(floor(dy/spacing+.5),0.,2.);
      float offset = dy-pass*spacing;
      float tip = dist*dist*strandWidth*strandWidth+offset*offset;
      tips += (.63*exp(-tip*11700.)+.19*exp(-tip*1720.))*(.17+n)*(1.-.12*pass);
    }
    float veil = crown*depth*smoothstep(0.,.13,t);
    float shine = veil*(.32*trail+.90*rays+.13*exp(-90.*(front-y)*(front-y)));
    float cover = min(.65,.64*shine);
    vec4 lit = result*(1.-cover)+vec4(vec3(.74,.77,1.)*shine+vec3(.94,.96,1.)*tips*veil,cover);
    result = mix(result,min(lit,vec4(1.)),curtain);
  }

  if (body.a > 0. && t > .25) {
    vec2 p = uv+vec2(seed,0.);
    float cloud = mist(p*13.+vec2(.51*t,-1.7*t));
    float fine = mist(p*47.+vec2(-.9*t,2.6*t));
    float mottling = .22+.96*cloud+.53*fine;
    float size = clamp(pixel*27.,.155,.22);
    float flecks = glints(p*74.+vec2(0.,1.83*t),t,size)
                 + .78*glints(p*106.-vec2(.46*t,2.54*t),t,size)
                 + .65*glints(p*34.+vec2(.35*t,1.1*t),t,.135);
    float frost = (.14+.24*fine+.14*cloud)*mottling;
    // The silver field follows the leading strands down the silhouette.
    float appear = smoothstep(.25,.51,t-.105*uv.y);
    float dissolve = smoothstep(.20,1.,progress+.07*(cloud-.5));
    float exposure = appear*(1.-dissolve)*body.a;
    float cover = exposure*.46;
    vec3 silver = vec3(.69,.73,1.)*frost+vec3(.87,.9,1.)*flecks*mottling;
    result = result*(1.-cover)+vec4(silver*exposure,cover);

    // Residual glitter stays at the heart (from the middle of the top edge, in picture heights).
    float hold = smoothstep(.40,.95,progress)*(1.-smoothstep(.37,1.,tail));
    vec2 q = (uv-heart)*vec2(1.13,.90);
    float d = length(q);
    float spread = mix(.091,.040,smoothstep(.05,.99,tail));
    float scatter = .62*mist(p*57.+vec2(-1.4*t,t))+.38*cloud;
    float sparkle = 1.-smoothstep(.09,1.22,d/spread+.55*(.5-scatter));
    float cores = glints(p*42.+vec2(1.8,.63*t),t,.103)
                + .66*glints(p*59.+vec2(-.27*t,-.91*t),t,.106);
    float haze = exp(-dot(q,q)*3.2/(spread*spread));
    vec3 remnant = vec3(.59,.67,1.)*(.20*haze+.14*sparkle*scatter)
                 + vec3(.86,.91,1.)*(1.18*flecks+1.82*cores)*sparkle;
    result.rgb += remnant*hold*body.a;
  }
  return result;
}
)";

}  // namespace afu::platform
