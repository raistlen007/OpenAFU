// SPDX-License-Identifier: GPL-3.0-or-later
// By Scavanger.
// Allanor: a green world under a closed cover of cloud, as in the game's own films (ADMARRIV.FVF, CHODESC.FVF): soft banks
// drawn out in one direction, torn open into dark, ragged rifts. The look follows Backdrops/allanor.glsl; no ground shows, so there are no craters.
vec3 drawn(vec3 n, float much) { const vec3 ALONG = vec3(.28, .94, .19); return n - ALONG * dot(n, ALONG) * much; }
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 g = drawn(n, .50) + u_seed, s = drawn(n, .58) + u_seed;
  vec3 w = vec3(fbm(g * 4. + 3., 5), fbm(g * 4. + 17., 5), fbm(g * 4. + 31., 5)) - .48;
  vec3 w2 = vec3(fbm(g * 22. + w * 4., 5), fbm(g * 22. + 13. + w * 4., 5), fbm(g * 22. + 29. + w * 4., 5)) - .48;
  float broad = fbm(g * 3.2 + w * .9 + 9., 6), mid = fbm(g * 13. + w * 2.2 + 50., 8), fine = fbm(g * 70. + w2 * 4. + 70., 7);
  float wisps = fbm(s * 34. + w * 5. + w2 * 2.2 + 90., 8);
  // where the cover is torn: ragged rifts in some regions, smooth banks elsewhere
  float region = smoothstep(.40, .62, fbm(g * 3.4 + w * 1.2 + 120., 5));
  float billow = ridge(s * 10. + w * 3. + w2 * .9 + 31., 8);
  float rift = region * smoothstep(.44, .78, fbm(s * 27. + w * 5. + w2 * 2.4 + 140., 9)) * (.55 + .9 * wisps);
  float smudge = smoothstep(.54, .72, fbm(s * 26. + w * 5. + w2 * 1.5 + 180., 8));
  height = .0040 * mid + (.0014 + .0040 * region) * billow + .0022 * wisps + .0007 * fine - .0050 * rift;
  colour = mix(vec3(.150, .300, .118), vec3(.176, .322, .160), smoothstep(.36, .62, broad));
  colour = mix(colour, vec3(.160, .300, .205), .55 * smoothstep(.52, .66, fbm(g * 4.4 + w * 1.5 + 60., 6)));  // bluish veils
  colour *= .52 + .56 * mid + .26 * wisps + .22 * fine;
  colour *= 1. - .22 * smudge;
  colour = mix(colour, vec3(.050, .108, .046), .62 * rift);
}
