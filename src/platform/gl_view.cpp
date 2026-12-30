// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif
#include "gl_view.h"
#include "transporter_light.h"
#include "window_state.h"

#include "afu/astro/astro.h"

#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace afu::platform {

namespace {

#ifndef APIENTRY
#define APIENTRY
#endif

// The OpenGL functions used, fetched from the driver (nothing to link).
struct Gl {
#define AFU_GL(ret, name, args) using name##_t = ret(APIENTRY*) args; name##_t name = nullptr;
  AFU_GL(const GLubyte*, GetString, (GLenum))
  AFU_GL(GLenum, GetError, ())
  AFU_GL(void, Viewport, (GLint, GLint, GLsizei, GLsizei))
  AFU_GL(void, Scissor, (GLint, GLint, GLsizei, GLsizei))
  AFU_GL(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))
  AFU_GL(void, ClearDepth, (GLdouble))
  AFU_GL(void, Clear, (GLbitfield))
  AFU_GL(void, Enable, (GLenum))
  AFU_GL(void, Disable, (GLenum))
  AFU_GL(void, DepthFunc, (GLenum))
  AFU_GL(void, DepthMask, (GLboolean))
  AFU_GL(void, BlendFunc, (GLenum, GLenum))
  AFU_GL(void, GenTextures, (GLsizei, GLuint*))
  AFU_GL(void, DeleteTextures, (GLsizei, const GLuint*))
  AFU_GL(void, BindTexture, (GLenum, GLuint))
  AFU_GL(void, ActiveTexture, (GLenum))
  AFU_GL(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))
  AFU_GL(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*))
  AFU_GL(void, TexParameteri, (GLenum, GLenum, GLint))
  AFU_GL(void, PixelStorei, (GLenum, GLint))
  AFU_GL(GLuint, CreateShader, (GLenum))
  AFU_GL(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))
  AFU_GL(void, CompileShader, (GLuint))
  AFU_GL(void, GetShaderiv, (GLuint, GLenum, GLint*))
  AFU_GL(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))
  AFU_GL(GLuint, CreateProgram, ())
  AFU_GL(void, AttachShader, (GLuint, GLuint))
  AFU_GL(void, LinkProgram, (GLuint))
  AFU_GL(void, GetProgramiv, (GLuint, GLenum, GLint*))
  AFU_GL(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))
  AFU_GL(void, UseProgram, (GLuint))
  AFU_GL(GLint, GetUniformLocation, (GLuint, const GLchar*))
  AFU_GL(void, Uniform1i, (GLint, GLint))
  AFU_GL(void, GenVertexArrays, (GLsizei, GLuint*))
  AFU_GL(void, BindVertexArray, (GLuint))
  AFU_GL(void, GenBuffers, (GLsizei, GLuint*))
  AFU_GL(void, BindBuffer, (GLenum, GLuint))
  AFU_GL(void, BufferData, (GLenum, GLsizeiptr, const void*, GLenum))
  AFU_GL(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))
  AFU_GL(void, VertexAttribIPointer, (GLuint, GLint, GLenum, GLsizei, const void*))
  AFU_GL(void, EnableVertexAttribArray, (GLuint))
  AFU_GL(void, DrawArrays, (GLenum, GLint, GLsizei))
  AFU_GL(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))
  AFU_GL(void, GenFramebuffers, (GLsizei, GLuint*))
  AFU_GL(void, DeleteFramebuffers, (GLsizei, const GLuint*))
  AFU_GL(void, BindFramebuffer, (GLenum, GLuint))
  AFU_GL(void, GenRenderbuffers, (GLsizei, GLuint*))
  AFU_GL(void, DeleteRenderbuffers, (GLsizei, const GLuint*))
  AFU_GL(void, BindRenderbuffer, (GLenum, GLuint))
  AFU_GL(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))
  AFU_GL(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))
  AFU_GL(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))
  AFU_GL(GLenum, CheckFramebufferStatus, (GLenum))
  AFU_GL(void, RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))
  AFU_GL(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))
  AFU_GL(void, GenerateMipmap, (GLenum))
  AFU_GL(void, TexParameterf, (GLenum, GLenum, GLfloat))
  AFU_GL(void, GetFloatv, (GLenum, GLfloat*))
  AFU_GL(void, Uniform1f, (GLint, GLfloat))
  AFU_GL(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))
  AFU_GL(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat))
  AFU_GL(void, Uniform2f, (GLint, GLfloat, GLfloat))
  AFU_GL(void, Uniform3fv, (GLint, GLsizei, const GLfloat*))
  AFU_GL(void, DrawBuffers, (GLsizei, const GLenum*))
  AFU_GL(void, ReadBuffer, (GLenum))
  AFU_GL(void, ClearBufferfv, (GLenum, GLint, const GLfloat*))
#undef AFU_GL
};
Gl gl;

bool load_gl(std::string& missing) {
#define AFU_LOAD(name)                                                              \
  gl.name = reinterpret_cast<Gl::name##_t>(SDL_GL_GetProcAddress("gl" #name));     \
  if (!gl.name) { missing = "gl" #name; return false; }
  AFU_LOAD(GetString) AFU_LOAD(GetError) AFU_LOAD(Viewport) AFU_LOAD(Scissor) AFU_LOAD(ClearColor)
  AFU_LOAD(ClearDepth) AFU_LOAD(Clear) AFU_LOAD(Enable) AFU_LOAD(Disable) AFU_LOAD(DepthFunc) AFU_LOAD(DepthMask)
  AFU_LOAD(BlendFunc) AFU_LOAD(GenTextures) AFU_LOAD(DeleteTextures) AFU_LOAD(BindTexture) AFU_LOAD(ActiveTexture)
  AFU_LOAD(TexImage2D) AFU_LOAD(TexSubImage2D) AFU_LOAD(TexParameteri) AFU_LOAD(PixelStorei) AFU_LOAD(CreateShader)
  AFU_LOAD(ShaderSource) AFU_LOAD(CompileShader) AFU_LOAD(GetShaderiv) AFU_LOAD(GetShaderInfoLog)
  AFU_LOAD(CreateProgram) AFU_LOAD(AttachShader) AFU_LOAD(LinkProgram) AFU_LOAD(GetProgramiv)
  AFU_LOAD(GetProgramInfoLog) AFU_LOAD(UseProgram) AFU_LOAD(GetUniformLocation) AFU_LOAD(Uniform1i)
  AFU_LOAD(GenVertexArrays) AFU_LOAD(BindVertexArray) AFU_LOAD(GenBuffers) AFU_LOAD(BindBuffer) AFU_LOAD(BufferData)
  AFU_LOAD(VertexAttribPointer) AFU_LOAD(VertexAttribIPointer) AFU_LOAD(EnableVertexAttribArray) AFU_LOAD(DrawArrays)
  AFU_LOAD(ReadPixels) AFU_LOAD(GenFramebuffers) AFU_LOAD(DeleteFramebuffers) AFU_LOAD(BindFramebuffer)
  AFU_LOAD(GenRenderbuffers) AFU_LOAD(DeleteRenderbuffers) AFU_LOAD(BindRenderbuffer) AFU_LOAD(RenderbufferStorage)
  AFU_LOAD(FramebufferRenderbuffer) AFU_LOAD(FramebufferTexture2D) AFU_LOAD(CheckFramebufferStatus) AFU_LOAD(RenderbufferStorageMultisample)
  AFU_LOAD(BlitFramebuffer) AFU_LOAD(GenerateMipmap) AFU_LOAD(TexParameterf) AFU_LOAD(GetFloatv) AFU_LOAD(Uniform1f) AFU_LOAD(Uniform4f)
  AFU_LOAD(Uniform3f) AFU_LOAD(Uniform3fv) AFU_LOAD(Uniform2f) AFU_LOAD(DrawBuffers) AFU_LOAD(ReadBuffer) AFU_LOAD(ClearBufferfv)
#undef AFU_LOAD
  return true;
}

// Upscaling: `scaleN(p, d)` is the picture that `fetchN(texel)` gives, at p (in its texels), where
// neighbouring screen pixels are d texels apart. Colours are premultiplied. A picture that is shown
// reduced keeps its nearest texels.
//  - Lanczos (two lobes), held within the four nearest texels so that edges get no bright or dark rims.
//  - xBR: Hyllian's edge rules (levels 1 and 2), written anew from the published description. Each of a
//    texel's four corners is cut off along the edge running past it, at 45 degrees or a flatter slope.
const char* kScaleCommon = R"(
uniform int upscaling;
float lanczos2(float x) {
  x = abs(x);
  if (x < 1e-4) return 1.0;
  if (x >= 2.0) return 0.0;
  float a = 3.14159265 * x;
  return 2.0 * sin(a) * sin(a * 0.5) / (a * a);
}
float away_from(vec4 a, vec4 b) {
  vec4 d = a - b;
  float y = dot(d.rgb, vec3(0.299, 0.587, 0.114));
  return abs(y) + 0.3 * abs(d.b - y) + 0.4 * abs(d.r - y) + abs(d.a);
}
bool same(vec4 a, vec4 b) { return away_from(a, b) < 0.06; }
)";
const char* kScale = R"(
vec4 scaleN(vec2 p, vec2 d) {
  ivec2 at = ivec2(floor(p));
  vec4 e = fetchN(at);
  if (upscaling == 0 || d.x >= 1.0 || d.y >= 1.0) return e;
  if (upscaling == 1) {
    vec2 q = p - 0.5, base = floor(q), f = q - base;
    vec4 sum = vec4(0), lo = vec4(1), hi = vec4(0);
    float total = 0.0;
    for (int j = -1; j <= 2; ++j)
      for (int i = -1; i <= 2; ++i) {
        vec4 c = fetchN(ivec2(base) + ivec2(i, j));
        float w = lanczos2(float(i) - f.x) * lanczos2(float(j) - f.y);
        sum += c * w;
        total += w;
        if (i >= 0 && i <= 1 && j >= 0 && j <= 1) { lo = min(lo, c); hi = max(hi, c); }
      }
    return clamp(sum / total, lo, hi);
  }
  vec2 in_texel = p - vec2(at) - 0.5;
  vec4 result = e;
  ivec2 r = ivec2(1, 0), u = ivec2(0, 1);  // the corner looked at lies towards r + u
  for (int k = 0; k < 4; ++k) {
    vec4 F = fetchN(at + r), H = fetchN(at + u);
    if (!same(e, F) && !same(e, H)) {
      vec4 I = fetchN(at + r + u), B = fetchN(at - u), D = fetchN(at - r);
      vec4 C = fetchN(at + r - u), G = fetchN(at - r + u);
      vec4 F4 = fetchN(at + 2 * r), I4 = fetchN(at + 2 * r + u);
      vec4 H5 = fetchN(at + 2 * u), I5 = fetchN(at + r + 2 * u);
      float edge = away_from(e, C) + away_from(e, G) + away_from(I, H5) + away_from(I, F4) + 4.0 * away_from(H, F);
      float cross = away_from(H, D) + away_from(H, I5) + away_from(F, I4) + away_from(F, B) + 4.0 * away_from(e, I);
      bool corner = (!same(F, B) && !same(F, C)) || (!same(H, D) && !same(H, G)) || same(e, G) || same(e, C) ||
                    (same(e, I) && ((!same(F, F4) && !same(F, I4)) || (!same(H, H5) && !same(H, I5))));
      if (edge < cross && corner) {
        float x = dot(in_texel, vec2(r)) + 0.5, y = dot(in_texel, vec2(u)) + 0.5;
        float s = 0.5 * max(d.x, d.y);
        float cut = smoothstep(1.5 - s, 1.5 + s, x + y);
        float flat_ = away_from(F, G), steep = away_from(H, C);
        if (2.0 * flat_ <= steep && !same(e, G) && !same(D, G))
          cut = max(cut, smoothstep(1.0 - s, 1.0 + s, 0.5 * x + y));
        if (flat_ >= 2.0 * steep && !same(e, C) && !same(B, C))
          cut = max(cut, smoothstep(2.0 - 2.0 * s, 2.0 + 2.0 * s, 2.0 * x + y));
        result = mix(result, away_from(e, F) <= away_from(e, H) ? F : H, cut);
      }
    }
    ivec2 turned = -r;
    r = u;
    u = turned;
  }
  return result;
}
)";

// kScale for the picture `name`, whose texels `body` gives (`t`: which one).
std::string scaler(const std::string& name, const std::string& body) {
  std::string out = "vec4 fetch" + name + "(ivec2 t) { " + body + " }\n" + kScale;
  for (const char* f : {"fetchN", "scaleN"})
    for (size_t at = 0; (at = out.find(f, at)) != std::string::npos;) out.replace(at, 6, std::string(f, 5) + name);
  return out;
}

// `source` with `code` put in before its main().
std::string before_main(const char* source, const std::string& code) {
  std::string out = source;
  out.insert(out.rfind("void main()"), code);
  return out;
}

// The game's screen, stretched over the 4:3 picture.
const char* kScreenVs = R"(#version 330 core
layout(location = 0) in vec2 pos;
out vec2 v_uv;
void main() {
  v_uv = vec2(pos.x, 1.0 - pos.y);
  gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
})";
const char* kScreenFs = R"(#version 330 core
uniform sampler2D screen;
uniform bool keep_alpha;  // (combat with the generated sky: what lay under the 3D, its empty space see-through)
uniform bool clip_on;     // read only inside clip (texel centres, uv): a scene's part of the 640 x 480 picture
uniform vec4 clip;
in vec2 v_uv;
out vec4 colour;
void main() {
  if (upscaling == 0) {
    vec4 t = texture(screen, clip_on ? clamp(v_uv, clip.xy, clip.zw) : v_uv);
    colour = vec4(t.rgb, keep_alpha ? t.a : 1.0);
    return;
  }
  vec2 size = vec2(textureSize(screen, 0));
  vec4 c = scaleScreen(v_uv * size, fwidth(v_uv) * size);
  colour = vec4(c.rgb / max(c.a, 1.0 / 255.0), c.a);  // (its colours are premultiplied)
})";
// The upscaling's texels stay inside clip too: its neighbours would bring in the rest of the picture.
const char* kScreenTexel =
    "ivec2 size = textureSize(screen, 0); "
    "t = clip_on ? clamp(t, ivec2(clip.xy * vec2(size)), ivec2(clip.zw * vec2(size))) : clamp(t, ivec2(0), size - 1); "
    "vec4 c = texelFetch(screen, t, 0); return keep_alpha ? vec4(c.rgb * c.a, c.a) : vec4(c.rgb, 1.0);";

// The finished picture as a 1990s VGA monitor shows it, worked out in light (not in stored colours). The scan
// lines, dots and glow come from Star Trek 25th Anniversary Refit's CRT shader; the two strengths, dots that grow
// with the window and fade in bright parts, and the lines for small windows from Scavanger's.
const char* kCrtFs = R"(#version 330 core
uniform sampler2D screen;
uniform vec2 area;       // the 4:3 picture's lowest row and its height, in pixels
uniform float strength;  // 0: soft, 1: strong
out vec4 colour;
const float kLines = 480.0;  // the game's 640 x 480 reached the monitor one scan line to a row
vec3 to_light(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 to_stored(vec3 l) {
  l = clamp(l, 0.0, 1.0);
  return mix(l * 12.92, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l));
}
vec3 light(vec2 at, float level) { return to_light(textureLod(screen, at / vec2(textureSize(screen, 0)), level).rgb); }
// The picture with its edges softened across, as the monitor's amplifier and beam did.
vec3 softened(vec2 at, float sigma) {
  vec3 sum = vec3(0);
  float total = 0.0;
  for (int i = -2; i <= 2; ++i) {
    float w = exp(-0.5 * float(i * i));
    sum += light(at + vec2(float(i) * sigma, 0), 0.0) * w;
    total += w;
  }
  return sum / total;
}
// The glass's glow: a reduced copy, with four taps of the next finer one so that its squares do not show.
vec3 glow(vec2 at, float level) {
  float t = exp2(level - 1.0);
  return (light(at, level) * 2.0 + light(at + vec2(t, t), level - 1.0) + light(at + vec2(-t, t), level - 1.0) +
          light(at + vec2(t, -t), level - 1.0) + light(at + vec2(-t, -t), level - 1.0)) / 6.0;
}
float brightness(vec3 c) { return sqrt(clamp(max(c.r, max(c.g, c.b)), 0.0, 1.0)); }
void main() {
  vec2 at = gl_FragCoord.xy;
  float top = area.x + area.y, down = top - at.y, pitch = area.y / kLines;  // a scan line's height
  float sigma = mix(0.22, 0.24, strength) * pitch;
  vec3 plain = softened(at, sigma), c = plain;

  // The scan lines: each is a beam, wider where the picture is bright. Under three pixels to a line they
  // would beat against the screen's own rows.
  float drawn = smoothstep(2.6, 3.0, pitch);
  if (drawn > 0.0) {
    float line = down / pitch, first = floor(line), half_pixel = 0.25 / pitch;
    vec3 sum = vec3(0);
    for (int i = -1; i <= 1; ++i) {
      float k = first + float(i);
      if (k < 0.0 || k >= kLines) continue;
      vec3 l = softened(vec2(at.x, top - (k + 0.5) * pitch), sigma);
      float s = mix(mix(0.33, 0.27, strength), mix(0.44, 0.38, strength), sqrt(clamp(dot(l, vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0)));
      vec2 d = vec2(line - half_pixel, line + half_pixel) - (k + 0.5);
      vec2 w = exp(-d * d / (2.0 * s * s));
      sum += l * (w.x + w.y) * 0.5 / (s * 2.5066283);
    }
    c = mix(plain, sum, drawn);
  }
  // Too small for them: Strong shades every second line over the picture instead, which keeps its detail.
  if (drawn < 1.0 && strength > 0.0) {
    float dip = 0.62 * strength * (1.0 - drawn) * clamp(2.0 * pitch - 2.0, 0.0, 1.0) * mix(0.85, 0.4, brightness(plain));
    c *= (1.0 - dip * (0.5 + 0.5 * cos(3.14159265 * down / pitch))) / (1.0 - 0.5 * dip);
  }

  // The shadow mask: dots of red, green and blue, every second row moved by one, fainter where it is bright.
  int dot_ = max(1, int(area.y / 1440.0 + 0.5));  // pixels
  ivec2 cell = ivec2(at.x, max(down, 0.0)) / dot_;
  float mask = mix(0.20, 0.32, strength);
  float gap = dot_ == 1 ? 0.35 * mask : 0.0;  // between the rows; with larger dots it would beat against the lines
  vec3 tint = vec3(1.0 - mask);
  tint[(cell.x + (cell.y / 2) % 2) % 3] = 1.0;
  if (cell.y % 2 == 1) tint *= 1.0 - gap;
  tint /= (1.0 - mask * 2.0 / 3.0) * (1.0 - gap * 0.5);  // (takes no light away on average)
  c *= mix(tint, vec3(1), 0.5 * brightness(c));

  // Bright parts light their surroundings, near and (barely: black stays black) wide.
  float size = area.y / 1440.0, near = 0.07, wide = 0.007;
  c = c * (1.0 - near - wide) + glow(at, max(1.0, log2(31.0 * size))) * near + glow(at, max(1.0, log2(138.0 * size))) * wide;
  colour = vec4(to_stored(c), 1.0);
})";

// The main viewer's scene inside the viewer's frame: the opening's mask is in the game's pixels, its edge drawn
// smoothly at the window's.
const char* kViewerFs = R"(#version 330 core
uniform sampler2D scene, mask;
uniform vec4 part;  // the drawn rectangle in the mask (u0, v0, u1, v1; v down)
in vec2 v_uv;
out vec4 colour;
void main() {
  float m = texture(mask, mix(part.xy, part.zw, v_uv)).r;
  float a = clamp((m - 0.5) / max(fwidth(m), 1e-4) + 0.5, 0.0, 1.0);
  colour = vec4(texture(scene, vec2(v_uv.x, 1.0 - v_uv.y)).rgb, a);
})";

// 480 logical rows, projected straight onto the drawable. Only the interface
// extends beyond the room. Zero coverage and palette index zero are distinct.
const char* kLayersFs = R"(#version 330 core
uniform usampler2D background, actors, ui, sides;
uniform vec3 away;
uniform vec2 awaySlide; // how far the side panels have moved out
uniform vec2 shipOrigin, shipSize;
uniform sampler2D preview;
uniform vec2 previewAt;
uniform int interfaceOnly;
uniform int spriteOrder;
uniform vec3 transport; // elapsed seconds (-1 for normal sprites), opacity, fade progress
uniform vec3 transportShape; // seed, reference height in source texels, residual glitter progress
uniform int pixelEffects;    // the light in steps of the game's own 640 x 480 pixels
uniform vec2 spriteOrigin, spriteOffset, spriteStep, spritePitch;
uniform sampler2D palette;
uniform vec2 origin, sizePx;
// Smooth upscaling: the pictures cleaned and enlarged beforehand (undither.h), without the fade.
uniform sampler2D cleanRoom, cleanLeft, cleanRight, cleanSprite;  // cleanLeft: the whole console on the ship
uniform int cleaned;       // bit 0: the room and the side panels, bit 1: this sprite
uniform float cleanLight;  // the fade
out vec4 colour;
vec4 resolve(uint v) {
  if (v == 0u) return vec4(0);
  return vec4(texelFetch(palette, ivec2(int(v - 1u),0),0).rgb, 1);
}
// 'background' holds the full source picture during a sprite pass. Point
// sampling keeps enlarged texels sharp. When reducing, integrate the exact
// area in each texel, including transparency in the denominator.
vec4 spritePixel(ivec2 at) {
  ivec2 stepPx = ivec2(spriteStep), pitch = ivec2(spritePitch);
  ivec2 start = at*stepPx + ivec2(spriteOffset);
  ivec2 span = stepPx;
  for (int i = 0; i < 2; ++i) {
    if (pitch[i] >= stepPx[i]) {
      start[i] += stepPx[i]/2;
      span[i] = 1;
    }
  }
  ivec2 stop = start + span;
  ivec2 lo = max(start,ivec2(0))/pitch;
  ivec2 hi = min((stop+pitch-1)/pitch,textureSize(background,0));
  vec4 sum = vec4(0);
  for (int j = lo.y; j < hi.y; ++j) {
    for (int i = lo.x; i < hi.x; ++i) {
      ivec2 texel = ivec2(i,j);
      uint index = texelFetch(background,texel,0).r;
      if (index == 13u) continue;
      ivec2 edge = texel*pitch;
      vec2 weight = vec2(min(stop,edge+pitch)-max(start,edge))/vec2(span);
      sum += resolve(index+1u)*weight.x*weight.y;
    }
  }
  // Quantize colour and coverage together before the eight-bit window blend.
  return floor(sum*255.0+0.5)/255.0;
}
// The light itself is in transporter_light.h. Coordinates stay local to the actor.
vec4 transporterLight(vec4 body, vec2 texel, vec2 dim, float texelsPerPixel, vec3 transport, vec3 shape, vec2 heart);
vec4 energize(vec4 body, vec2 at) {
  vec2 dim = vec2(textureSize(background,0));
  vec2 heart = vec2(0., dim.x < dim.y ? .28 : .5);  // the chest, or the centre of wide cargo
  return transporterLight(body,((at+.5)*spriteStep+spriteOffset)/spritePitch,dim,spriteStep.y/spritePitch.y,transport,transportShape,heart);
}
// Pixel-style: one light for the whole game pixel this point is in, the average of 3 x 3 points in it
// (a single one would sparkle as the strands pass). The figure and its fade keep their own detail.
vec4 beamLight(vec4 body, ivec2 at, vec2 roomAt, vec2 roomStep) {
  if (pixelEffects == 0) return energize(body,vec2(at));
  vec4 sum = vec4(0);
  for (int j = 0; j < 3; ++j)
    for (int i = 0; i < 3; ++i) {
      vec2 tap = floor(roomAt)+(vec2(i,j)+.5)/3.;
      sum += energize(body,vec2(at)+(tap-roomAt)/roomStep);
    }
  return sum/9.;
}
void main() {
  // Exact pixel centres. A floating-point reciprocal can round a texel
  // boundary down by one row at common fractional scales such as 1080p.
  ivec2 pos = ivec2(gl_FragCoord.x - origin.x - 0.5, origin.y - gl_FragCoord.y - 0.5);
  ivec2 num = (pos * 2 + 1) * ivec2(320,240);
  ivec2 p = num / ivec2(sizePx);
  if (num.x < 0) p.x = -1 - ((-1 - num.x) / int(sizePx.x));
  ivec2 q = p + ivec2((textureSize(ui,0).x - 640) / 2, 0);
  bool room = p.x >= 0 && p.x < 640;
  vec2 roomAt = vec2(num) / sizePx, roomStep = vec2(640,480) / sizePx;  // p before rounding, texels per pixel
  vec3 base = vec3(0);
  if (shipSize.x > 0) {
    room = false;
    ivec2 at = pos - ivec2(shipOrigin);
    if (all(greaterThanEqual(at,ivec2(0))) && all(lessThan(at,ivec2(shipSize)))) {
      ivec2 uv = (at*2+1)*textureSize(sides,0)/(2*ivec2(shipSize));
      sideLow = 0;
      sideHigh = textureSize(sides,0).x-1;
      vec2 scale = vec2(textureSize(sides,0))/shipSize;
      base = cleaned != 0 ? texture(cleanLeft, (vec2(at)+.5)/shipSize).rgb*cleanLight
           : upscaling == 0 ? fetchSides(uv).rgb : scaleSides((vec2(at)+.5)*scale,scale).rgb;
      if (spriteOrder != 0) {
        roomStep = scale;
        roomAt = (vec2(at)+.5)*scale-vec2((textureSize(sides,0).x-640)/2,0);
        p = uv-ivec2((textureSize(sides,0).x-640)/2,0);
        room = p.x >= 0 && p.x < 640 && p.y < 289;
      }
      ivec2 thumb = pos - ivec2(previewAt);
      if (previewAt.y >= 0 && all(greaterThanEqual(thumb,ivec2(0))) && all(lessThan(thumb,textureSize(preview,0))))
        base = texelFetch(preview, thumb, 0).rgb;
    }
  } else if (away.z > 0) {
    int x = pos.x - int(away.x), w = int(away.y), s = int(away.z);
    room = x >= 0 && x < w;
    if (room) {
      p = ivec2((2*x+1)*320/w, (2*pos.y+1)*200/int(sizePx.y));
      roomStep = vec2(640./float(w), 400./sizePx.y);
      roomAt = (vec2(x,pos.y)+.5)*roomStep;
      roomRows = 400;
    }
    int sx = x < 0 ? x+s+int(awaySlide.x) : x-w-int(awaySlide.y);
    if (!room && sx >= 0 && sx < s) {
      ivec2 dim = textureSize(sides,0);
      int u = (2*sx+1)*dim.x/(4*s) + (x < 0 ? 0 : dim.x/2);
      int v = (2*pos.y+1)*dim.y/(2*int(sizePx.y));
      sideLow = x < 0 ? 0 : dim.x/2;
      sideHigh = sideLow+dim.x/2-1;
      if (cleaned != 0) {
        vec2 to = vec2((float(sx)+.5)/away.z, (float(pos.y)+.5)/sizePx.y);
        base = (x < 0 ? texture(cleanLeft, to) : texture(cleanRight, to)).rgb*cleanLight;
      }
      else if (upscaling == 0) base = fetchSides(ivec2(u,v)).rgb;
      else {
        vec2 scale = vec2(float(dim.x)/(2.*away.z), float(dim.y)/sizePx.y);
        base = scaleSides((vec2(sx, pos.y)+.5)*scale+vec2(sideLow,0),scale).rgb;
      }
    }
  }
  uint actor = room ? texelFetch(actors,p,0).r : 0u;
  float uiLeft = float((textureSize(ui,0).x - 640) / 2);
  vec4 overlay = (q.x >= 0 && q.x < textureSize(ui,0).x)
      ? upscaling == 0 ? fetchUi(q) : scaleUi(vec2(num)/sizePx+vec2(uiLeft,0), vec2(640,480)/sizePx) : vec4(0);
  if (spriteOrder != 0) {
    if (!room || overlay.a >= 1.) discard;
    ivec2 at = pos-ivec2(spriteOrigin);
    if (upscaling == 0) {
      if (actor > uint(spriteOrder)*256u) discard;
      colour = spritePixel(at);
      if (transport.x >= 0.) colour = beamLight(colour,at,roomAt,roomStep);
      return;
    }
    // What stands in front (the interface, nearer scenery) keeps its soft edges.
    float hidden = scaleFront(roomAt, roomStep).a;
    if (hidden >= 1.) discard;
    vec2 texels = spriteStep/spritePitch;  // per screen pixel: a reduced sprite keeps the exact average
    vec2 whole = vec2(textureSize(background,0));
    if ((cleaned & 2) != 0) {
      vec2 to = ((vec2(at)+.5)*spriteStep+spriteOffset)/spritePitch;
      colour = any(lessThan(to,vec2(0))) || any(greaterThan(to,whole)) ? vec4(0)
             : textureGrad(cleanSprite, to/whole, vec2(texels.x/whole.x,0), vec2(0,texels.y/whole.y))*vec4(vec3(cleanLight),1);
    }
    else colour = all(lessThan(texels,vec2(1))) ? scaleSprite(((vec2(at)+.5)*spriteStep+spriteOffset)/spritePitch, texels)
                                           : spritePixel(at);
    if (transport.x >= 0.) colour = beamLight(colour,at,roomAt,roomStep);
    colour *= (1.-overlay.a)*(1.-hidden);
    return;
  }
  if (interfaceOnly != 0) {  // blended over the 3D
    if (overlay.a == 0) discard;
    colour = overlay;
    return;
  }
  // Off keeps the whole-number positions, which are exact at every window size.
  vec3 world = !room ? base : cleaned != 0 ? texture(cleanRoom, roomAt/vec2(640,roomRows)).rgb*cleanLight : upscaling == 0 ? fetchRoom(p).rgb : scaleRoom(roomAt, roomStep).rgb;
  colour = vec4(world*(1.-overlay.a) + overlay.rgb, 1);
})";
// Its pictures for the upscaling: the room with its actors, the side panels (away missions keep both in one
// texture: only the columns sideLow..sideHigh belong together), the interface, and during a sprite pass the
// sprite and the shape of the scenery in front of it.
std::string layers_shader() {
  return before_main(kLayersFs, std::string(kTransporterLight) + kScaleCommon + "int roomRows = 480, sideLow = 0, sideHigh = 0;\n" +
      scaler("Room", "t = clamp(t, ivec2(0), ivec2(639, roomRows - 1)); uint a = texelFetch(actors, t, 0).r; "
                     "return resolve(a == 0u ? texelFetch(background, t, 0).r + 1u : ((a - 1u) & 255u) + 1u);") +
      scaler("Sides", "t = clamp(t, ivec2(sideLow, 0), ivec2(sideHigh, textureSize(sides, 0).y - 1)); "
                      "return resolve(texelFetch(sides, t, 0).r + 1u);") +
      scaler("Front", "t = clamp(t, ivec2(0), ivec2(639, roomRows - 1)); "
                      "return vec4(texelFetch(actors, t, 0).r > uint(spriteOrder) * 256u ? 1.0 : 0.0);") +
      scaler("Sprite", "if (any(lessThan(t, ivec2(0))) || any(greaterThanEqual(t, textureSize(background, 0)))) return vec4(0); "
                       "uint i = texelFetch(background, t, 0).r; return i == 13u ? vec4(0) : resolve(i + 1u);") +
      scaler("Ui", "t = clamp(t, ivec2(0), textureSize(ui, 0) - 1); return resolve(texelFetch(ui, t, 0).r);"));
}

// The 3D: positions in the game's screen pixels; the depth is the game's 1/z (greater is nearer).
const char* kSceneVs = R"(#version 330 core
layout(location = 0) in vec2 pos;
layout(location = 1) in float depth;
layout(location = 2) in float light;
layout(location = 3) in vec2 uv;
layout(location = 4) in vec4 rect;
layout(location = 5) in float alpha;
layout(location = 6) in ivec2 kind;
out vec2 v_uv;
out float v_light;
out vec2 v_screen;
flat out vec4 v_rect;
flat out float v_alpha;
flat out ivec2 v_kind;
void main() {
  v_uv = uv;
  v_light = light;
  v_screen = pos;
  v_rect = rect;
  v_alpha = alpha;
  v_kind = kind;
  gl_Position = vec4(pos.x / 320.0 - 1.0, 1.0 - pos.y / 240.0, depth * 2.0 - 1.0, 1.0);
})";
// Same rules as the game's span fillers: texel (or the one colour), then the shade table row for
// the light (not for unlit mode 11, where texel 0 is see-through), then the palette.
const char* kSceneFs = R"(#version 330 core
uniform usampler2D atlas;
uniform usampler2D shade;
uniform sampler2D palette;
uniform usampler2D hidden;
in vec2 v_uv;
in float v_light;
in vec2 v_screen;
flat in vec4 v_rect;
flat in float v_alpha;
flat in ivec2 v_kind;
out vec4 colour;
void main() {
  ivec2 s = clamp(ivec2(floor(v_screen)), ivec2(0), ivec2(639, 479));
  if (texelFetch(hidden, s, 0).r != 0u) discard;
  uint index;
  if (v_kind.x == 7) {
    index = uint(v_kind.y);
  } else {
    ivec2 t = clamp(ivec2(floor(v_uv)), ivec2(0), ivec2(v_rect.zw) - 1);
    index = texelFetch(atlas, ivec2(v_rect.xy) + t, 0).r;
  }
  if (v_kind.x == 11) {
    if (index == 0u) discard;
  } else {
    int row = clamp(int(floor((v_light + 2048.0) / 4096.0)), 0, 32);
    index = texelFetch(shade, ivec2(int(index), row), 0).r;
  }
  colour = vec4(texelFetch(palette, ivec2(int(index), 0), 0).rgb, v_alpha);
})";

// The native combat's 3D (afu::space::CapturedFrame): corners already in clip space; the shader makes
// each pixel as the original span fillers do (raster.cpp run_filler): the texel at the rounded texture
// position (texel 0 see-through for some kinds), the light row's and then the fog row's table look-up
// (rows rounded), then the palette; translucent polygons blended by their alpha.
const char* kScene3Vs = R"(
layout(location = 0) in vec4 pos;
layout(location = 1) in vec4 attr;
layout(location = 2) in vec4 rect;
layout(location = 3) in float alpha;
layout(location = 4) in ivec2 kind;
layout(location = 5) in float near;
layout(location = 6) in vec3 normal;
INTERP out vec4 v_attr;
INTERP out vec3 v_normal;
noperspective out float v_near;
flat out vec4 v_rect;
flat out float v_alpha;
flat out ivec2 v_kind;
void main() {
  v_attr = attr;
  v_rect = rect;
  v_alpha = alpha;
  v_kind = kind;
  v_near = near;
  v_normal = normal;
  gl_Position = pos;
})";
const char* kScene3Fs = R"(
uniform usampler2D atlas;
uniform usampler2D shade;
uniform sampler2D palette;
uniform usampler2D fog;
uniform sampler2D tex;          // true colour: the polygon's texture (alpha 0: texel 0)
uniform bool true_colour;
uniform bool smooth_light;
uniform bool coverage;          // see-through parts by anti-aliasing coverage (else cut at half)
uniform vec3 light_colour;
uniform vec3 haze_colour;
uniform int light_count;        // per-pixel light: the lights the corners' light came from
uniform float ambient;
uniform vec3 light_dir[10];
uniform bool game_glow;         // (with the glow picture) the game's bright parts glow: phasers, torpedoes, explosions
INTERP in vec4 v_attr;
INTERP in vec3 v_normal;
noperspective in float v_near;
flat in vec4 v_rect;
flat in float v_alpha;
flat in ivec2 v_kind;
layout(location = 0) out vec4 colour;
layout(location = 1) out vec4 glow_out;  // (with the new ship models) what lies in front of their glow hides it
void main() {
  gl_FragDepth = v_near;
  glow_out = vec4(0.0, 0.0, 0.0, v_alpha);
  if (true_colour) {
    // the same steps in true colour (setup.cpp's table builders): light row k gives min(colour * k / 16,
    // light colour), haze row k mixes toward the haze colour by k / 16
    vec4 c = (v_kind.x & 1) != 0 ? texture(tex, (v_attr.xy + 0.5) / v_rect.zw)
                                 : vec4(texelFetch(palette, ivec2(v_kind.y, 0), 0).rgb, 1.0);
    float cover = 1.0;
    if ((v_kind.x & 8) != 0) {
      if (coverage) cover = c.a;
      else if (c.a < 0.5) discard;
      if (cover <= 0.0) discard;
    }
    vec3 rgb = c.rgb;
    if ((v_kind.x & 2) != 0) {
      float k = clamp(smooth_light ? v_attr.z : floor(v_attr.z + 0.5), 0.0, 32.0);
      if (smooth_light && (v_kind.x & 16) != 0) {
        // as the original for each corner (emit.cpp light_level), here for each pixel: the ambient
        // light and each light the surface faces, at most 2, 16 rows to 1
        float l = 1.0;
        float len = length(v_normal);
        if (light_count > 0 && len > 0.0) {
          vec3 n = v_normal / len;
          l = ambient;
          for (int i = 0; i < light_count; ++i) l += max(dot(light_dir[i], n), 0.0);
        }
        k = clamp(l, 0.0, 2.0) * 16.0;
      }
      rgb = min(rgb * k / 16.0, light_colour);
    }
    if ((v_kind.x & 4) != 0) {
      float k = clamp(smooth_light ? v_attr.w : floor(v_attr.w + 0.5), 0.0, 16.0);
      rgb = mix(rgb, haze_colour, k / 16.0);
    }
    colour = vec4(rgb, v_alpha * cover);
    glow_out = vec4(game_glow ? rgb * smoothstep(0.75, 1.0, max(rgb.r, max(rgb.g, rgb.b))) * 1.6 : vec3(0.0), v_alpha * cover);
    return;
  }
  uint index;
  if ((v_kind.x & 1) != 0) {
    ivec2 t = clamp(ivec2(floor(v_attr.xy + 0.5)), ivec2(0), ivec2(v_rect.zw) - 1);
    index = texelFetch(atlas, ivec2(v_rect.xy) + t, 0).r;
  } else {
    index = uint(v_kind.y);
  }
  if ((v_kind.x & 8) != 0 && index == 0u) discard;
  if ((v_kind.x & 2) != 0) index = texelFetch(shade, ivec2(int(index), clamp(int(floor(v_attr.z + 0.5)), 0, 32)), 0).r;
  if ((v_kind.x & 4) != 0) index = texelFetch(fog, ivec2(int(index), clamp(int(floor(v_attr.w + 0.5)), 0, 16)), 0).r;
  colour = vec4(texelFetch(palette, ivec2(int(index), 0), 0).rgb, v_alpha);
  if (game_glow) glow_out.rgb = colour.rgb * smoothstep(0.75, 1.0, max(colour.r, max(colour.g, colour.b))) * 1.6;
  // (the depth: 1 / z, as the original's depth buffer, greater is nearer; a float depth buffer keeps it
  // finer than the original's at every distance)
})";
// New weapon effects (draw_effects): light added to the picture, sorted against the scene by its depth
// (1 / z, greater is nearer, not written), and added to the glow picture so it blooms.
bool fx_phaser_drawn = false;  // (tests: AFU_EFFECTSHOT) a phaser was drawn this frame
const bool fx_torpedo_shot = SDL_getenv("AFU_EFFECTSHOTTORPEDO") != nullptr;  // (tests) ... or a torpedo
const bool fx_shield_shot = SDL_getenv("AFU_EFFECTSHOTSHIELD") != nullptr;    // (tests) ... or a shield hit
const char* kFxVs = R"(#version 330 core
layout(location = 0) in vec4 pos;
layout(location = 1) in float near;
layout(location = 2) in vec2 uv;
layout(location = 3) in vec4 colour;
layout(location = 4) in vec4 p;
layout(location = 5) in vec4 q;
layout(location = 6) in float mode;
noperspective out float v_near;
out vec2 v_uv;
out vec4 v_q;
flat out vec4 v_colour;
flat out vec4 v_p;
flat out int v_mode;
void main() {
  v_near = near;
  v_uv = uv;
  v_q = q;
  v_colour = colour;
  v_p = p;
  v_mode = int(mode + 0.5);
  gl_Position = pos;
})";
const char* kFxFs = R"(#version 330 core
uniform float time;       // seconds
uniform bool glow;        // the glow picture is there (location 1)
noperspective in float v_near;
in vec2 v_uv;
in vec4 v_q;
flat in vec4 v_colour;
flat in vec4 v_p;
flat in int v_mode;
layout(location = 0) out vec4 out_colour;
layout(location = 1) out vec4 glow_out;
void main() {
  gl_FragDepth = v_near;
  vec3 c = v_colour.rgb;
  vec3 hot = mix(c, vec3(1.0), 0.8);
  vec3 rgb = vec3(0.0);
  float bloom = 1.0;
  if (v_mode == 0) {
    // a beam: a white-hot core in the weapon's colour, a soft halo, light running along it.
    // p: x the core's share of the width, y a seed, z the beam's length (units)
    float a = abs(v_uv.x);
    float core = exp(-a * a / (2.0 * v_p.x * v_p.x));
    float halo = exp(-a * a * 3.5) * (1.0 - a);
    float run = 0.82 + 0.18 * sin(v_uv.y * v_p.z * 0.045 - time * 55.0 + v_p.y);
    float flick = 0.9 + 0.1 * sin(time * 71.0 + v_p.y * 3.0);
    float ends = smoothstep(0.0, 0.015, v_uv.y);
    vec3 warm = mix(c, vec3(1.0), 0.45);
    rgb = (c * halo * 1.35 * run + warm * core * 1.5) * flick * ends;
  } else if (v_mode == 1) {
    // a point of light: core, halo and a four-pointed glint. p: x the glint's strength, y its turn
    float s = sin(v_p.y), k = cos(v_p.y);
    vec2 u = vec2(k * v_uv.x - s * v_uv.y, s * v_uv.x + k * v_uv.y);
    float r2 = dot(u, u);
    float cs = v_p.z > 0.0 ? v_p.z : 0.07;  // p.z: the core's size (share of the radius)
    float core = exp(-r2 / (2.0 * cs * cs));
    float halo = exp(-r2 * 5.0) * 0.7 * max(0.0, 1.0 - r2);
    float rays = (exp(-abs(u.x) * 45.0) * exp(-abs(u.y) * 3.2) + exp(-abs(u.y) * 45.0) * exp(-abs(u.x) * 3.2)) * v_p.x;
    rgb = c * (halo + rays * 0.8) + hot * core * 1.6;
  } else if (v_mode == 4) {
    // a photon torpedo: a red star. A white-hot centre in a red glow and six sharp spikes at uneven angles,
    // each swinging round and flickering on its own, one often nearly out (so five or six show).
    // p: x a seed (the torpedo's), y unused
    vec2 u = v_uv;
    float r = length(u);
    float a = atan(u.y, u.x);
    float seed = v_p.x;
    float rays = 0.0;
    int dim = int(mod(floor(time * 1.7 + seed), 6.0));
    for (int i = 0; i < 6; ++i) {
      float fi = float(i);
      float h = fract(sin(seed * 12.9898 + fi * 78.233) * 43758.5453);
      float h2 = fract(sin(seed * 4.1 + fi * 19.19) * 9183.3);
      float ang = seed + fi * 1.0472 + (h - 0.5) * 0.5 + 0.42 * sin(time * (2.3 + h * 2.5) + h * 6.28) +
                  0.2 * sin(time * (5.1 + h2 * 3.0) + h2 * 6.28);
      float len = 0.72 + 0.28 * sin(time * (7.0 + h2 * 6.0) + h * 10.0) - (i == dim ? 0.75 : 0.0);
      if (len <= 0.0) continue;
      rays += pow(max(cos(a - ang), 0.0), 260.0) * exp(-r * 3.4 / max(len, 0.05)) * len;
    }
    float core = exp(-r * r / (2.0 * 0.05 * 0.05));
    float glow = exp(-r * r * 38.0) * 0.9 + exp(-r * r * 7.0) * 0.07;
    vec3 red = c;
    bloom = 0.45;
    float centre = exp(-r * 9.0);
    rgb = mix(red, vec3(1.0, 0.92, 0.85), centre) * rays * 1.9 + red * glow + vec3(1.0, 0.95, 0.9) * core * 2.0;
    rgb *= (1.0 - smoothstep(0.85, 1.0, r));
  } else if (v_mode == 2) {
    // a torpedo's trail: fading behind it. uv.y 0 at the torpedo, 1 at the trail's end
    float a = abs(v_uv.x);
    float fade = pow(1.0 - clamp(v_uv.y, 0.0, 1.0), 2.0);
    rgb = (c * exp(-a * a * 4.0) * 0.6 + hot * exp(-a * a * 30.0) * 0.25) * fade * (1.0 - a);
  } else {
    // a shield hit: a flash where it struck, a ring of light running out across the shield and fading,
    // and the bubble's edge lit for a moment. q.xyz: here on the shield (unit sphere), p.xyz: the hit,
    // p.w: seconds since it struck; uv.x: how squarely the surface faces the camera
    float d = acos(clamp(dot(normalize(v_q.xyz), v_p.xyz), -1.0, 1.0));
    float t = v_p.w;
    float flash = exp(-d * d / 0.12) * exp(-t * 6.5) * 2.4;
    float spread = exp(-d * d / 0.9) * exp(-t * 4.5) * 0.38;
    float r = 0.15 + t * 3.0;
    float ring = exp(-pow((d - r) / 0.16, 2.0)) * exp(-t * 3.6) * 0.9 * smoothstep(0.0, 0.08, t);
    float edge = pow(1.0 - clamp(v_uv.x, 0.0, 1.0), 3.0) * exp(-t * 3.6) * exp(-d * 0.7) * 0.45;
    float shimmer = 0.92 + 0.08 * sin(time * 23.0);  // (in time only: across the surface it made stripes)
    float i = (flash + spread + ring + edge) * shimmer;
    rgb = c * i + vec3(1.0) * flash * 0.35;
    bloom = 0.8;
  }
  rgb *= v_colour.a;
  // a little noise below one step of 256, so faint gradients do not show steps (bands)
  float n = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
  rgb = max(rgb + (n - 0.5) / 255.0 * step(0.0005, max(rgb.r, max(rgb.g, rgb.b))), vec3(0.0));
  out_colour = vec4(rgb, 0.0);
  glow_out = vec4(glow ? rgb * 1.4 * bloom : vec3(0.0), 0.0);
})";

// The stars: squares on whole pixels, or round dots fading at the edge.
const char* kStarVs = R"(#version 330 core
layout(location = 0) in vec2 pos;
layout(location = 1) in vec2 local;
layout(location = 2) in vec3 rgb;
out vec2 v_local;
out vec3 v_rgb;
void main() {
  v_local = local;
  v_rgb = rgb;
  gl_Position = vec4(pos.x / 320.0 - 1.0, 1.0 - pos.y / 240.0, 0.0, 1.0);
})";
const char* kStarFs = R"(#version 330 core
uniform bool round_dot;
in vec2 v_local;
in vec3 v_rgb;
out vec4 colour;
void main() {
  float a = round_dot ? 1.0 - smoothstep(0.45, 1.0, length(v_local)) : 1.0;
  if (a <= 0.0) discard;
  colour = vec4(v_rgb, a);
})";
// The star maps: lines, dots and pictures in game pixels; anti-aliasing worked out in window pixels.
const char* kChartVs = R"(#version 330 core
layout(location = 0) in vec2 pos;
layout(location = 1) in vec4 rgb_fade;
layout(location = 2) in vec2 local;
layout(location = 3) in vec2 uv;
layout(location = 4) in vec3 mode_p;
out vec4 v_rgb_fade;
out vec2 v_local;
out vec2 v_uv;
flat out vec3 v_mode_p;
void main() {
  v_rgb_fade = rgb_fade;
  v_local = local;
  v_uv = uv;
  v_mode_p = mode_p;
  gl_Position = vec4(pos.x / 320.0 - 1.0, 1.0 - pos.y / 240.0, 0.0, 1.0);
})";
const char* kChartFs = R"(#version 330 core
uniform sampler2D tex;
uniform vec3 background;
in vec4 v_rgb_fade;
in vec2 v_local;
in vec2 v_uv;
flat in vec3 v_mode_p;
out vec4 colour;
void main() {
  int mode = int(v_mode_p.x + 0.5);
  float a = 1.0;
  vec3 c = v_rgb_fade.rgb;
  if (mode == 1) {         // a line with round ends: distance from the segment
    float along = max(0.0, max(-v_local.y, v_local.y - v_mode_p.z));
    a = clamp(v_mode_p.y + 0.5 - length(vec2(v_local.x, along)), 0.0, 1.0);
  } else if (mode == 2) {  // a round dot
    a = clamp(v_mode_p.y + 0.5 - length(v_local), 0.0, 1.0);
  } else if (mode == 3) {  // a ring
    a = clamp(v_mode_p.z * 0.5 + 0.5 - abs(length(v_local) - v_mode_p.y), 0.0, 1.0);
  } else if (mode == 4) {  // a picture
    vec4 t = texture(tex, v_uv);
    c = t.rgb;
    a = t.a;
  }
  if (a <= 0.0) discard;
  colour = vec4(mix(c, background, v_rgb_fade.a), a);
})";

// The system view's planet: the original's sphere lookup (0x5a9ea) worked out for each point.
const char* kPlanetVs = R"(#version 330 core
layout(location = 0) in vec2 pos;
out vec2 v_pos;
void main() {
  v_pos = pos;
  gl_Position = vec4(pos.x / 320.0 - 1.0, 1.0 - pos.y / 240.0, 0.0, 1.0);
})";
const char* kPlanetFs = R"(#version 330 core
uniform sampler2D tex;
uniform vec2 centre;   // the disc's middle (game pixels)
uniform float scale;   // window pixels per game pixel
uniform float turn;    // map columns turned
uniform bool snap;     // as the original: whole pixels, its rounding, no smoothing
uniform bool sunlight; // (not snap) lit from the system's star, on the chart's left: a day and a night side
uniform bool relief;   // (sunlight) the surface's light and dark parts as heights that catch the light
uniform bool air;      // (not snap) a thin glowing rim of atmosphere
in vec2 v_pos;
out vec4 colour;
float lum(vec3 c) { return dot(c, vec3(0.3, 0.59, 0.11)); }
void main() {
  vec2 p = v_pos - centre;
  float r2 = dot(p, p), a = 1.0, r = sqrt(r2);
  const vec3 L = normalize(vec3(-0.8, 0.3, 0.55));
  vec3 air_colour = vec3(0.0);
  float glow = 0.0;
  if (!snap && air) {  // the air's colour: the planet's own, lightened towards sky blue
    air_colour = min(mix(textureLod(tex, vec2(0.5), 10.0).rgb, vec3(0.55, 0.75, 1.0), 0.55) * 1.25, vec3(1.0));
    float outward = r > 0.0 ? dot(vec3(p.x, -p.y, 0.0) / r, L) : 0.0;
    float lit = sunlight ? smoothstep(-0.45, 0.25, outward) : 1.0;
    glow = 0.8 * pow(clamp(1.0 - (r - 60.0) / 4.0, 0.0, 1.0), 2.0) * lit;
  }
  if (snap) {
    if (r2 > 3600.0) discard;
  } else {
    a = clamp((60.0 - r) * scale + 0.5, 0.0, 1.0);
    if (a <= 0.0 && glow <= 0.0) discard;
    if (r >= 60.0) {  // only the air's glow out here
      colour = vec4(air_colour, glow * (1.0 - a));
      return;
    }
  }
  float x = p.x, y = p.y;
  float z = sqrt(max(0.0, 3600.0 - x * x - y * y));
  float u = (degrees(atan(x, z)) + 90.0) * (256.0 / 360.0);
  float v = (degrees(atan(y, sqrt(z * z + x * x))) + 90.0) * (168.0 / 180.0);
  if (snap) {  // the upper half's rows as worked out, the lower half's mirrored from them
    int row = y < 0.0 ? int(v) : 168 - int(168.0 - v);
    colour = vec4(texelFetch(tex, ivec2((int(u) + int(turn)) & 255, clamp(row, 0, 167)), 0).rgb, 1.0);
  } else {
    vec2 uv = vec2((u + turn) / 256.0, clamp(v, 0.5, 167.5) / 168.0);
    vec3 c = texture(tex, uv).rgb;
    vec3 n0 = vec3(x, -y, z) / 60.0, n = n0;
    if (sunlight) {
      if (relief) {  // brightness as height: its slope across the map tilts the surface
        vec2 du = vec2(1.0 / 256.0, 0.0), dv = vec2(0.0, 1.0 / 168.0);
        float gx = lum(texture(tex, uv + du).rgb) - lum(texture(tex, uv - du).rgb);
        float gy = lum(texture(tex, uv + dv).rgb) - lum(texture(tex, uv - dv).rgb);
        vec3 east = normalize(vec3(n0.z, 0.0, -n0.x) + vec3(1e-5, 0.0, 0.0));
        vec3 south = cross(east, n0);
        n = normalize(n0 - 1.6 * (gx * east + gy * south));
      }
      float d = dot(n, L), day = smoothstep(-0.12, 0.3, dot(n0, L));
      c *= 0.1 + 0.9 * day * (0.55 + 0.45 * max(d, 0.0));
    }
    if (air) {  // the air thickens towards the rim
      float lit = sunlight ? smoothstep(-0.35, 0.25, dot(n0, L)) : 1.0;
      c = mix(c, air_colour, 0.6 * pow(1.0 - clamp(n0.z, 0.0, 1.0), 3.0) * lit);
    }
    float total = a + glow * (1.0 - a);  // the disc's edge over the air's glow, both partly covering
    colour = vec4((c * a + air_colour * glow * (1.0 - a)) / max(total, 1e-4), total);
  }
})";

// Glow: the bright parts of the picture, blurred (once across, once down) at a quarter of its size.
const char* kGlowVs = R"(#version 330 core
layout(location = 0) in vec2 pos;
out vec2 v_uv;
void main() {
  v_uv = pos;
  gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
})";
const char* kBlurFs = R"(#version 330 core
uniform sampler2D src;
uniform vec2 step;
uniform bool bright;  // the first pass keeps only what is bright
in vec2 v_uv;
out vec4 colour;
vec3 pick(vec2 uv) {
  vec3 c = texture(src, uv).rgb;
  if (bright) c *= smoothstep(0.75, 1.0, max(c.r, max(c.g, c.b)));
  return c;
}
void main() {
  const float w[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
  vec3 sum = pick(v_uv) * w[0];
  for (int k = 1; k < 5; ++k) {
    vec2 d = step * float(k) * 1.5;
    sum += (pick(v_uv + d) + pick(v_uv - d)) * w[k];
  }
  colour = vec4(sum, 1.0);
})";
const char* kGlowFs = R"(#version 330 core
uniform sampler2D glow;
uniform float strength;
in vec2 v_uv;
out vec4 colour;
void main() { colour = vec4(texture(glow, v_uv).rgb * strength, 1.0); })";

// What the game drew over the 3D: its own pixels where the alpha says so.
const char* kOverFs = R"(#version 330 core
uniform sampler2D screen;
uniform bool clip_on;     // (as kScreenFs)
uniform vec4 clip;
in vec2 v_uv;
out vec4 colour;
void main() {
  if (upscaling != 0) {  // blended, with soft edges
    vec2 size = vec2(textureSize(screen, 0));
    colour = scaleOver(v_uv * size, fwidth(v_uv) * size);
    return;
  }
  vec4 c = texture(screen, clip_on ? clamp(v_uv, clip.xy, clip.zw) : v_uv);
  if (c.a < 0.5) discard;
  colour = vec4(c.rgb, 1.0);
})";
const char* kOverTexel =
    "ivec2 size = textureSize(screen, 0); "
    "return texelFetch(screen, clip_on ? clamp(t, ivec2(clip.xy * vec2(size)), ivec2(clip.zw * vec2(size))) : clamp(t, ivec2(0), size - 1), 0);";

// OpenAFU's own menus over the picture: their colours with their own see-through.
const char* kPanelFs = R"(#version 330 core
uniform sampler2D screen;
in vec2 v_uv;
out vec4 colour;
void main() { colour = texture(screen, v_uv); })";

unsigned compile(const char* vs, const char* fs, std::string& error) {
  auto stage = [&](GLenum type, const char* src) -> GLuint {
    GLuint sh = gl.CreateShader(type);
    gl.ShaderSource(sh, 1, &src, nullptr);
    gl.CompileShader(sh);
    GLint ok = 0;
    gl.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[1024] = {};
      gl.GetShaderInfoLog(sh, sizeof log, nullptr, log);
      error = std::string("shader: ") + log;
      return 0;
    }
    return sh;
  };
  const GLuint v = stage(GL_VERTEX_SHADER, vs), f = v ? stage(GL_FRAGMENT_SHADER, fs) : 0;
  if (!v || !f) return 0;
  GLuint p = gl.CreateProgram();
  gl.AttachShader(p, v);
  gl.AttachShader(p, f);
  gl.LinkProgram(p);
  GLint ok = 0;
  gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[1024] = {};
    gl.GetProgramInfoLog(p, sizeof log, nullptr, log);
    error = std::string("shader link: ") + log;
    return 0;
  }
  return p;
}

unsigned make_texture(GLint internal, int w, int h, GLenum format, GLenum type, GLint filter) {
  GLuint t = 0;
  gl.GenTextures(1, &t);
  gl.BindTexture(GL_TEXTURE_2D, t);
  gl.TexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, nullptr);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return t;
}

}  // namespace

bool GlView::init(SDL_Window* window) {
  window_ = window;
  context_ = SDL_GL_CreateContext(window);
  if (!context_) {
    error_ = std::string("no OpenGL 3.3: ") + SDL_GetError();
    return false;
  }
  SDL_GL_MakeCurrent(window, context_);
  std::string missing;
  if (!load_gl(missing)) {
    error_ = "OpenGL function missing: " + missing;
    return false;
  }
  screen_prog_ = compile(kScreenVs, before_main(kScreenFs, kScaleCommon + scaler("Screen", kScreenTexel)).c_str(), error_);
  scene_prog_ = screen_prog_ ? compile(kSceneVs, kSceneFs, error_) : 0;
  if (!scene_prog_) return false;
  layers_prog_ = compile(kScreenVs, layers_shader().c_str(), error_);
  crt_prog_ = layers_prog_ ? compile(kScreenVs, kCrtFs, error_) : 0;
  viewer_prog_ = crt_prog_ ? compile(kScreenVs, kViewerFs, error_) : 0;
  if (!viewer_prog_) return false;
  gl.UseProgram(viewer_prog_);
  gl.Uniform1i(gl.GetUniformLocation(viewer_prog_, "scene"), 6);
  gl.Uniform1i(gl.GetUniformLocation(viewer_prog_, "mask"), 7);
  gl.UseProgram(crt_prog_);
  gl.Uniform1i(gl.GetUniformLocation(crt_prog_, "screen"), 0);
  gl.UseProgram(layers_prog_);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "background"), 0);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "actors"), 1);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "ui"), 2);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "palette"), 3);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "sides"), 4);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "preview"), 5);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "cleanRoom"), 8);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "cleanLeft"), 9);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "cleanRight"), 10);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "cleanSprite"), 11);
  for (int k = 0; k < 2; ++k) {
    const std::string head = std::string("#version 330 core\n#define INTERP ") + (k ? "smooth" : "noperspective") + "\n";
    const std::string vs = head + kScene3Vs, fs = head + kScene3Fs;
    scene3_prog_[k] = compile(vs.c_str(), fs.c_str(), error_);
    if (!scene3_prog_[k]) return false;
    gl.UseProgram(scene3_prog_[k]);
    gl.Uniform1i(gl.GetUniformLocation(scene3_prog_[k], "atlas"), 0);
    gl.Uniform1i(gl.GetUniformLocation(scene3_prog_[k], "shade"), 1);
    gl.Uniform1i(gl.GetUniformLocation(scene3_prog_[k], "palette"), 2);
    gl.Uniform1i(gl.GetUniformLocation(scene3_prog_[k], "fog"), 4);
    gl.Uniform1i(gl.GetUniformLocation(scene3_prog_[k], "tex"), 5);
  }
  fx_prog_ = compile(kFxVs, kFxFs, error_);
  if (!fx_prog_) return false;
  gl.GenVertexArrays(1, &fx_vao_);
  gl.GenBuffers(1, &fx_vbo_);
  gl.BindVertexArray(fx_vao_);
  gl.BindBuffer(GL_ARRAY_BUFFER, fx_vbo_);
  {
    const GLsizei stride = GLsizei(sizeof(FxVertex));
    const int sizes[7] = {4, 1, 2, 4, 4, 4, 1};
    const std::size_t offsets[7] = {offsetof(FxVertex, clip), offsetof(FxVertex, near_z), offsetof(FxVertex, uv),
                                    offsetof(FxVertex, colour), offsetof(FxVertex, p), offsetof(FxVertex, q),
                                    offsetof(FxVertex, mode)};
    for (GLuint k = 0; k < 7; ++k) {
      gl.EnableVertexAttribArray(k);
      gl.VertexAttribPointer(k, sizes[k], GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offsets[k]));
    }
  }
  gl.BindVertexArray(0);
  gl.GetFloatv(0x84FF, &max_anisotropy_);  // GL_MAX_TEXTURE_MAX_ANISOTROPY (0 if the driver has none)
  if (gl.GetError() != GL_NO_ERROR) max_anisotropy_ = 0;
  over_prog_ = compile(kScreenVs, before_main(kOverFs, kScaleCommon + scaler("Over", kOverTexel)).c_str(), error_);
  panel_prog_ = compile(kScreenVs, kPanelFs, error_);
  star_prog_ = compile(kStarVs, kStarFs, error_);
  chart_prog_ = compile(kChartVs, kChartFs, error_);
  if (!chart_prog_) return false;
  planet_prog_ = compile(kPlanetVs, kPlanetFs, error_);
  if (!planet_prog_) return false;
  blur_prog_ = compile(kGlowVs, kBlurFs, error_);
  glow_prog_ = compile(kGlowVs, kGlowFs, error_);
  if (!blur_prog_ || !glow_prog_) return false;
  gl.UseProgram(blur_prog_);
  gl.Uniform1i(gl.GetUniformLocation(blur_prog_, "src"), 0);
  gl.UseProgram(glow_prog_);
  gl.Uniform1i(gl.GetUniformLocation(glow_prog_, "glow"), 0);
  gl.UseProgram(planet_prog_);
  gl.Uniform1i(gl.GetUniformLocation(planet_prog_, "tex"), 5);
  gl.UseProgram(chart_prog_);
  gl.Uniform1i(gl.GetUniformLocation(chart_prog_, "tex"), 5);
  if (!over_prog_ || !panel_prog_) return false;
  gl.UseProgram(panel_prog_);
  gl.Uniform1i(gl.GetUniformLocation(panel_prog_, "screen"), 0);
  gl.UseProgram(over_prog_);
  gl.Uniform1i(gl.GetUniformLocation(over_prog_, "screen"), 0);
  gl.UseProgram(scene_prog_);
  gl.Uniform1i(gl.GetUniformLocation(scene_prog_, "atlas"), 0);
  gl.Uniform1i(gl.GetUniformLocation(scene_prog_, "shade"), 1);
  gl.Uniform1i(gl.GetUniformLocation(scene_prog_, "palette"), 2);
  gl.Uniform1i(gl.GetUniformLocation(scene_prog_, "hidden"), 3);
  gl.UseProgram(screen_prog_);
  gl.Uniform1i(gl.GetUniformLocation(screen_prog_, "screen"), 0);

  gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  layers_tex_[0] = make_texture(GL_R8UI, 640, 480, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
  layers_tex_[1] = make_texture(GL_R16UI, 640, 480, GL_RED_INTEGER, GL_UNSIGNED_SHORT, GL_NEAREST);
  atlas_ = make_texture(GL_R8UI, kAtlas, kAtlas, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
  shade_tex_ = make_texture(GL_R8UI, 256, 33, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
  palette_tex_ = make_texture(GL_RGBA8, 256, 1, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);
  hidden_tex_ = make_texture(GL_R8UI, 640, 480, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
  fog_tex_ = make_texture(GL_R8UI, 256, 17, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
  under_tex_ = make_texture(GL_RGBA8, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);
  over_tex_ = make_texture(GL_RGBA8, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);

  // The screen quad.
  const float quad[12] = {0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1};
  GLuint qb = 0;
  gl.GenVertexArrays(1, &quad_vao_);
  gl.BindVertexArray(quad_vao_);
  gl.GenBuffers(1, &qb);
  gl.BindBuffer(GL_ARRAY_BUFFER, qb);
  gl.BufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
  gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, nullptr);
  gl.EnableVertexAttribArray(0);

  // The 3D's vertices.
  gl.GenVertexArrays(1, &vao_);
  gl.BindVertexArray(vao_);
  gl.GenBuffers(1, &vbo_);
  gl.BindBuffer(GL_ARRAY_BUFFER, vbo_);
  const GLsizei stride = sizeof(GlVertex);
  auto at = [](size_t offset) { return reinterpret_cast<const void*>(offset); };
  gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, at(offsetof(GlVertex, x)));
  gl.VertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride, at(offsetof(GlVertex, depth)));
  gl.VertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, stride, at(offsetof(GlVertex, light)));
  gl.VertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, stride, at(offsetof(GlVertex, u)));
  gl.VertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, at(offsetof(GlVertex, ax)));
  gl.VertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, stride, at(offsetof(GlVertex, alpha)));
  gl.VertexAttribIPointer(6, 2, GL_INT, stride, at(offsetof(GlVertex, mode)));
  for (GLuint i = 0; i <= 6; ++i) gl.EnableVertexAttribArray(i);

  // The native combat's 3D.
  gl.GenVertexArrays(1, &scene3_vao_);
  gl.BindVertexArray(scene3_vao_);
  gl.GenBuffers(1, &scene3_vbo_);
  gl.BindBuffer(GL_ARRAY_BUFFER, scene3_vbo_);
  {
    const GLsizei st = sizeof(SceneVertex);
    gl.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, st, at(offsetof(SceneVertex, px)));
    gl.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, st, at(offsetof(SceneVertex, u)));
    gl.VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, st, at(offsetof(SceneVertex, ax)));
    gl.VertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, st, at(offsetof(SceneVertex, alpha)));
    gl.VertexAttribIPointer(4, 2, GL_INT, st, at(offsetof(SceneVertex, flags)));
    gl.VertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, st, at(offsetof(SceneVertex, inv_z)));
    gl.VertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, st, at(offsetof(SceneVertex, nx)));
    for (GLuint i = 0; i <= 6; ++i) gl.EnableVertexAttribArray(i);
  }
  gl.GenVertexArrays(1, &star_vao_);
  gl.BindVertexArray(star_vao_);
  gl.GenBuffers(1, &star_vbo_);
  gl.BindBuffer(GL_ARRAY_BUFFER, star_vbo_);
  {
    const GLsizei st = sizeof(StarVertex);
    gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, at(offsetof(StarVertex, x)));
    gl.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, st, at(offsetof(StarVertex, lx)));
    gl.VertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, st, at(offsetof(StarVertex, r)));
    for (GLuint i = 0; i <= 2; ++i) gl.EnableVertexAttribArray(i);
  }
  gl.GenVertexArrays(1, &chart_vao_);
  gl.BindVertexArray(chart_vao_);
  gl.GenBuffers(1, &chart_vbo_);
  gl.BindBuffer(GL_ARRAY_BUFFER, chart_vbo_);
  {
    const GLsizei st = sizeof(ChartVertex);
    gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, at(offsetof(ChartVertex, x)));
    gl.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, st, at(offsetof(ChartVertex, r)));
    gl.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, st, at(offsetof(ChartVertex, lx)));
    gl.VertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, st, at(offsetof(ChartVertex, u)));
    gl.VertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, st, at(offsetof(ChartVertex, mode)));
    for (GLuint i = 0; i <= 4; ++i) gl.EnableVertexAttribArray(i);
  }
  gl.BindVertexArray(0);
  if (gl.GetError() != GL_NO_ERROR) {
    error_ = "OpenGL setup failed";
    return false;
  }
  return true;
}

const unsigned char* GlView::version() const { return context_ && gl.GetString ? gl.GetString(GL_VERSION) : nullptr; }

GlView::~GlView() {
  if (context_) SDL_GL_DestroyContext(context_);
}

// Finds (or makes) the texture's place in the atlas; false when it does not fit even when emptied.
bool GlView::place(uint64_t key, int width, int height, const uint8_t* pixels, int& x, int& y) {
  if (auto it = placed_.find(key); it != placed_.end()) {
    x = it->second.first;
    y = it->second.second;
    return true;
  }
  if (width > kAtlas || height > kAtlas) return false;
  if (shelf_x_ + width > kAtlas) {  // next shelf
    shelf_y_ += shelf_h_;
    shelf_x_ = 0;
    shelf_h_ = 0;
  }
  if (shelf_y_ + height > kAtlas) return false;
  x = shelf_x_;
  y = shelf_y_;
  shelf_x_ += width;
  shelf_h_ = std::max(shelf_h_, height);
  gl.BindTexture(GL_TEXTURE_2D, atlas_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, GL_RED_INTEGER, GL_UNSIGNED_BYTE, pixels);
  placed_[key] = {x, y};
  return true;
}

void GlView::draw(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame, const uint32_t palette[256],
                  int vx, int vy, int vw, int vh, int total_w, int total_h) {
  gl.Viewport(0, 0, total_w, total_h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.ClearColor(0, 0, 0, 1);
  gl.ClearDepth(0.0);
  gl.DepthMask(GL_TRUE);
  gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  gl.Viewport(vx, vy, vw, vh);

  // The game's screen.
  gl.ActiveTexture(GL_TEXTURE0);
  if (!screen_tex_ || width != screen_w_ || height != screen_h_) {
    if (screen_tex_) gl.DeleteTextures(1, &screen_tex_);
    screen_tex_ = make_texture(GL_RGBA8, width, height, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);
    screen_w_ = width;
    screen_h_ = height;
  }
  gl.BindTexture(GL_TEXTURE_2D, screen_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA, GL_UNSIGNED_BYTE, rgb);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_BLEND);
  draw_upscaled(screen_prog_);

  if (!frame || frame->triangles.empty() || frame->hidden.size() != 640 * 480) return;
  // Textures into the atlas (emptied and filled again when they no longer fit).
  std::vector<std::pair<int, int>> where(frame->textures.size(), {-1, -1});
  for (int attempt = 0; attempt < 2; ++attempt) {
    bool fits = true;
    for (size_t i = 0; i < frame->textures.size() && fits; ++i) {
      const auto& t = frame->textures[i];
      fits = place(t.key, t.width, t.height, t.pixels.data(), where[i].first, where[i].second);
    }
    if (fits) break;
    placed_.clear();
    shelf_x_ = shelf_y_ = shelf_h_ = 0;
    std::fill(where.begin(), where.end(), std::make_pair(-1, -1));
  }
  vertices_.clear();
  vertices_.reserve(frame->triangles.size() * 3);
  for (const auto& t : frame->triangles) {
    float ax = 0, ay = 0, aw = 1, ah = 1;
    if (t.mode != 7) {
      if (t.texture < 0 || size_t(t.texture) >= where.size() || where[size_t(t.texture)].first < 0) continue;
      const auto& tex = frame->textures[size_t(t.texture)];
      ax = float(where[size_t(t.texture)].first);
      ay = float(where[size_t(t.texture)].second);
      aw = float(tex.width);
      ah = float(tex.height);
    }
    for (const auto& v : t.v)
      vertices_.push_back({v.x, v.y, v.depth, v.light, v.u, v.v, ax, ay, aw, ah, t.alpha, t.mode, t.colour});
  }
  gl.ActiveTexture(GL_TEXTURE1);
  gl.BindTexture(GL_TEXTURE_2D, shade_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 33, GL_RED_INTEGER, GL_UNSIGNED_BYTE, frame->shade.data());
  gl.ActiveTexture(GL_TEXTURE2);
  gl.BindTexture(GL_TEXTURE_2D, palette_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_BGRA, GL_UNSIGNED_BYTE, palette);
  gl.ActiveTexture(GL_TEXTURE3);
  gl.BindTexture(GL_TEXTURE_2D, hidden_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_RED_INTEGER, GL_UNSIGNED_BYTE, frame->hidden.data());
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, atlas_);

  gl.UseProgram(scene_prog_);
  gl.BindVertexArray(vao_);
  gl.BindBuffer(GL_ARRAY_BUFFER, vbo_);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(vertices_.size() * sizeof(GlVertex)), vertices_.data(), GL_STREAM_DRAW);
  gl.Enable(GL_DEPTH_TEST);
  gl.DepthFunc(GL_GREATER);  // as the game: nearer (greater 1/z) wins, the first of equals stays
  gl.Enable(GL_BLEND);
  gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  gl.DrawArrays(GL_TRIANGLES, 0, GLsizei(vertices_.size()));
  gl.Disable(GL_BLEND);
  gl.Disable(GL_DEPTH_TEST);
  gl.BindVertexArray(0);
}

namespace {
// The 4:3 picture inside a w x h area (centred, black bars).
void fit(int w, int h, int& x, int& y, int& pw, int& ph) {
  if (int64_t(w) * 3 > int64_t(h) * 4) {
    ph = h;
    pw = h * 4 / 3;
  } else {
    pw = w;
    ph = w * 3 / 4;
  }
  x = (w - pw) / 2;
  y = (h - ph) / 2;
}
}  // namespace

unsigned GlView::frame_target(int w, int h) {
  if (!crt_ || w < 1 || h < 1) return 0;
  if (!frame_fb_ || w != frame_w_ || h != frame_h_) {
    if (frame_tex_) gl.DeleteTextures(1, &frame_tex_);
    if (!frame_fb_) gl.GenFramebuffers(1, &frame_fb_);
    gl.ActiveTexture(GL_TEXTURE0);
    frame_tex_ = make_texture(GL_RGBA8, w, h, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);  // (for the glow)
    gl.GenerateMipmap(GL_TEXTURE_2D);
    frame_w_ = w;
    frame_h_ = h;
    gl.BindFramebuffer(GL_FRAMEBUFFER, frame_fb_);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame_tex_, 0);
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) crt_ = 0;  // shown without it
  }
  return crt_ ? frame_fb_ : 0;
}

void GlView::finish_frame(int y, int h) {
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  if (!crt_ || h < 1) return;
  gl.Viewport(0, 0, frame_w_, frame_h_);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_BLEND);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, frame_tex_);
  gl.GenerateMipmap(GL_TEXTURE_2D);
  gl.UseProgram(crt_prog_);
  gl.Uniform2f(gl.GetUniformLocation(crt_prog_, "area"), float(y), float(h));
  gl.Uniform1f(gl.GetUniformLocation(crt_prog_, "strength"), crt_ == 1 ? 0.f : 1.f);
  gl.BindVertexArray(quad_vao_);
  gl.DrawArrays(GL_TRIANGLES, 0, 6);
  gl.BindVertexArray(0);
}

void GlView::set_filters(int upscaling, int crt) {
  const bool smooth = upscaling == 3;
  upscaling_ = smooth ? 1 : upscaling;
  crt_ = crt;
  if (smooth && !cleaner_) cleaner_ = std::make_unique<undither::Cleaner>();
  if (!smooth && cleaner_) {
    cleaner_.reset();
    for (Cleaned* c : {&clean_room_, &clean_side_[0], &clean_side_[1]}) {
      if (c->texture) gl.DeleteTextures(1, &c->texture);
      *c = {};
    }
    for (auto& [key, s] : clean_sprites_) gl.DeleteTextures(1, &s.texture);
    clean_sprites_.clear();
  }
}

// What has changed of a cleaned picture, to its texture (made in the texture unit chosen before).
void GlView::upload(Cleaned& c) {
  constexpr int S = undither::kScale;
  const auto& p = c.picture;
  if (!c.texture || c.w != p.w || c.h != p.h) {
    if (c.texture) gl.DeleteTextures(1, &c.texture);
    c.w = p.w, c.h = p.h;
    c.texture = make_texture(GL_RGBA8, p.w * S, p.h * S, GL_BGRA, GL_UNSIGNED_BYTE, GL_LINEAR);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, p.w * S, p.h * S, GL_BGRA, GL_UNSIGNED_BYTE, p.out.data());
    return;
  }
  gl.BindTexture(GL_TEXTURE_2D, c.texture);
  std::vector<uint32_t> part;
  for (const auto& r : p.changed) {
    part.clear();
    for (int y = 0; y < r.h * S; ++y) {
      const auto* row = p.out.data() + (r.y * S + y) * p.w * S + r.x * S;
      part.insert(part.end(), row, row + r.w * S);
    }
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, r.x * S, r.y * S, r.w * S, r.h * S, GL_BGRA, GL_UNSIGNED_BYTE, part.data());
  }
}

void GlView::present_layers(const sprite::Layers& layers, const uint32_t* palette, unsigned from, int tw, int th,
                            const int* panel, const ViewerDraw& viewer) {
  int w = 0, h = 0;
  drawable_size(window_, w, h);
  if (w < 2 || h < 2) return;
  const auto view = sprite::Layout::fit(w, h);
  // the main viewer's scene first, on its own (it leaves the OpenGL state its own way); vx..vh: its place, from the top left
  int vx = 0, vy = 0, vw = 0, vh = 0;
  if (viewer && layers.viewer) {
    const auto& o = layers.viewer;
    const auto& s = layers.ship;
    const int left = (s.cols - 640) / 2;
    auto px = [&](int x) { return s ? s.edge_x(left + x) : view.x + x * view.w / 640; };
    auto py = [&](int y) { return s ? s.edge_y(y) : view.y + y * view.h / 480; };
    vx = px(o.x0), vy = py(o.y0), vw = px(o.x1) - vx, vh = py(o.y1) - vy;
    if (vw > 0 && vh > 0) {
      if (viewer_w_ != vw || viewer_h_ != vh) {
        if (viewer_tex_) gl.DeleteTextures(1, &viewer_tex_);
        viewer_tex_ = make_texture(GL_RGBA8, vw, vh, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);
        viewer_w_ = vw, viewer_h_ = vh;
        if (!viewer_fb_) gl.GenFramebuffers(1, &viewer_fb_);
        gl.BindFramebuffer(GL_FRAMEBUFFER, viewer_fb_);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, viewer_tex_, 0);
      }
      viewer(viewer_fb_, vw, vh);
      gl.Disable(GL_CULL_FACE);
      gl.DepthMask(GL_TRUE);
      gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
      if (viewer_opening_ != o.opening.data() || viewer_version_ != o.version) {
        viewer_opening_ = o.opening.data();
        viewer_version_ = o.version;
        if (viewer_mask_) gl.DeleteTextures(1, &viewer_mask_);
        gl.ActiveTexture(GL_TEXTURE7);
        viewer_mask_ = make_texture(GL_R8, 640, 364, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR);
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 364, GL_RED, GL_UNSIGNED_BYTE, o.opening.data());
      }
    } else vw = 0;
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, frame_target(w, h));
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_BLEND);
  gl.ClearColor(0, 0, 0, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  gl.Viewport(0, h - view.y - view.h, w, view.h);
  gl.UseProgram(layers_prog_);
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "upscaling"), upscaling_);
  gl.Uniform2f(gl.GetUniformLocation(layers_prog_, "origin"), float(view.x), float(h - view.y));
  gl.Uniform2f(gl.GetUniformLocation(layers_prog_, "sizePx"), float(view.w), float(view.h));
  const auto& av = layers.away;
  const auto& sv = layers.ship;
  gl.Uniform2f(gl.GetUniformLocation(layers_prog_, "shipOrigin"), float(sv.left-view.x), float(sv.top));
  gl.Uniform2f(gl.GetUniformLocation(layers_prog_, "shipSize"), float(sv.width), float(sv.height));
  const int interface_only = gl.GetUniformLocation(layers_prog_, "interfaceOnly");
  gl.Uniform1i(interface_only,0);
  const int sprite_order = gl.GetUniformLocation(layers_prog_, "spriteOrder");
  gl.Uniform1i(sprite_order,0);
  const int cleaned = gl.GetUniformLocation(layers_prog_, "cleaned");
  gl.Uniform1i(cleaned, cleaner_ ? 1 : 0);
  gl.Uniform1f(gl.GetUniformLocation(layers_prog_, "cleanLight"), layers.full.empty() ? 1.f : layers.light);
  const uint32_t* unfaded = layers.full.empty() ? palette : layers.full.data();
  std::vector<std::vector<uint32_t>> sprite_colours;
  ++frame_;
  if (cleaner_) {
    // The sprites are asked for first, so that their first estimates are made beside the room's.
    for (const auto& s : layers.scaled) {
      auto& c = sprite_colours.emplace_back();
      for (const uint8_t i : s.image.pixels) c.push_back(i == 13 ? 0 : unfaded[i] | 255u << 24);
      uint64_t version = 0;
      if (!c.empty()) cleaner_->sprite(c.data(), s.image.width, s.image.height, version);
    }
    std::vector<uint32_t> c;
    if (!sv) {
      const int rows = av ? 400 : 480;
      for (std::size_t i = 0; i < std::size_t(640 * rows); ++i)
        c.push_back(unfaded[layers.actors[i] ? (layers.actors[i] - 1) & 255 : layers.background[i]]);
      cleaner_->update(clean_room_.picture, c.data(), 640, 640, rows);
      gl.ActiveTexture(GL_TEXTURE8);
      upload(clean_room_);
    }
    if (sv || av) {
      c.clear();
      for (const uint8_t i : layers.sides.pixels) c.push_back(unfaded[i]);
      const int across = layers.sides.width, each = sv ? across : across / 2;
      for (int i = 0; i < (sv ? 1 : 2); ++i) {
        cleaner_->update(clean_side_[i].picture, c.data() + i * each, across, each, layers.sides.height);
        gl.ActiveTexture(GL_TEXTURE9 + unsigned(i));
        upload(clean_side_[i]);
      }
    }
    if (!layers.scaled.empty()) cleaner_->wait_quick(std::chrono::milliseconds(25));
  }
  gl.Uniform1i(gl.GetUniformLocation(layers_prog_, "pixelEffects"),pixel_effects_);
  const auto& thumb = layers.preview;
  gl.Uniform2f(gl.GetUniformLocation(layers_prog_, "previewAt"),float(thumb.x-view.x),thumb.w ? float(thumb.y) : -1.f);
  gl.ActiveTexture(GL_TEXTURE5);
  if (thumb.w) {
    if (!preview_tex_) preview_tex_ = make_texture(GL_RGBA8,thumb.w,thumb.h,GL_BGRA,GL_UNSIGNED_BYTE,GL_NEAREST);
    gl.BindTexture(GL_TEXTURE_2D,preview_tex_);
    gl.TexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,thumb.w,thumb.h,0,GL_BGRA,GL_UNSIGNED_BYTE,thumb.pixels.data());
  } else gl.BindTexture(GL_TEXTURE_2D,palette_tex_);
  gl.Uniform3f(gl.GetUniformLocation(layers_prog_, "away"), float(av.left - view.x), float(av.width), float(av.strip));
  gl.Uniform2f(gl.GetUniformLocation(layers_prog_, "awaySlide"), float(av.slide[0]), float(av.slide[1]));
  gl.ActiveTexture(GL_TEXTURE4);
  if ((av || sv) && (side_width_ != layers.sides.width || side_height_ != layers.sides.height)) {
    if (layers_tex_[3]) gl.DeleteTextures(1, &layers_tex_[3]);
    side_width_ = layers.sides.width;
    side_height_ = layers.sides.height;
    layers_tex_[3] = make_texture(GL_R8UI, side_width_, side_height_, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
  }
  gl.BindTexture(GL_TEXTURE_2D, av || sv ? layers_tex_[3] : layers_tex_[0]);
  if (av || sv) gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, side_width_, side_height_, GL_RED_INTEGER, GL_UNSIGNED_BYTE, layers.sides.pixels.data());

  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, layers_tex_[0]);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_RED_INTEGER, GL_UNSIGNED_BYTE, layers.background.data());
  gl.ActiveTexture(GL_TEXTURE1);
  gl.BindTexture(GL_TEXTURE_2D, layers_tex_[1]);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_RED_INTEGER, GL_UNSIGNED_SHORT, layers.actors.data());
  gl.ActiveTexture(GL_TEXTURE2);
  if (ui_width_ != layers.width()) {
    if (layers_tex_[2]) gl.DeleteTextures(1, &layers_tex_[2]);
    ui_width_ = layers.width();
    layers_tex_[2] = make_texture(GL_R16UI, ui_width_, 480, GL_RED_INTEGER, GL_UNSIGNED_SHORT, GL_NEAREST);
  }
  gl.BindTexture(GL_TEXTURE_2D, layers_tex_[2]);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ui_width_, 480, GL_RED_INTEGER, GL_UNSIGNED_SHORT, layers.ui.data());
  gl.ActiveTexture(GL_TEXTURE3);
  gl.BindTexture(GL_TEXTURE_2D, palette_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_BGRA, GL_UNSIGNED_BYTE, palette);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindVertexArray(quad_vao_);
  gl.DrawArrays(GL_TRIANGLES, 0, 6);
  if (!layers.scaled.empty()) {
    if (!sprite_tex_) sprite_tex_ = make_texture(GL_R8UI,1,1,GL_RED_INTEGER,GL_UNSIGNED_BYTE,GL_NEAREST);
    gl.BindTexture(GL_TEXTURE_2D,sprite_tex_);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    const int left = sv ? sv.left : av ? av.left : view.x;
    const int top = sv ? sv.top : 0;
    const int transport = gl.GetUniformLocation(layers_prog_, "transport");
    const int shape = gl.GetUniformLocation(layers_prog_, "transportShape");
    const int origin = gl.GetUniformLocation(layers_prog_, "spriteOrigin");
    const int offset = gl.GetUniformLocation(layers_prog_, "spriteOffset");
    const int step = gl.GetUniformLocation(layers_prog_, "spriteStep");
    const int pitch = gl.GetUniformLocation(layers_prog_, "spritePitch");
    int order = 0;
    for (const auto& s : layers.scaled) {
      ++order;
      const auto [x,y] = sprite::SpriteProjection(s,view,av,sv);
      if (x.first >= x.end || y.first >= y.end) continue;
      gl.Viewport(left+x.first,h-view.y-top-y.end,x.end-x.first,y.end-y.first);
      gl.Uniform3f(transport,s.beam.seconds,s.beam.opacity,s.beam.progress);
      if (s.beam) gl.Uniform3f(shape,s.beam.seed,s.beam.reference_height*256.f/s.scale,s.beam.tail);
      gl.Uniform1i(sprite_order,order);
      gl.Uniform2f(origin,float(left-view.x+x.first),float(top+y.first));
      gl.Uniform2f(offset,float(x.offset),float(y.offset));
      gl.Uniform2f(step,float(x.step),float(y.step));
      gl.Uniform2f(pitch,float(x.pitch),float(y.pitch));
      gl.TexImage2D(GL_TEXTURE_2D,0,GL_R8UI,s.image.width,s.image.height,0,GL_RED_INTEGER,GL_UNSIGNED_BYTE,s.image.pixels.data());
      if (cleaner_) {
        uint64_t version = 0;
        const auto& c = sprite_colours[std::size_t(order-1)];
        const uint32_t* clean = c.empty() ? nullptr : cleaner_->sprite(c.data(), s.image.width, s.image.height, version);
        if (clean) {
          gl.ActiveTexture(GL_TEXTURE11);
          auto& t = clean_sprites_[version];
          if (!t.texture) {
            const int w3 = s.image.width*undither::kScale, h3 = s.image.height*undither::kScale;
            t.texture = make_texture(GL_RGBA8,w3,h3,GL_BGRA,GL_UNSIGNED_BYTE,GL_LINEAR);
            gl.TexSubImage2D(GL_TEXTURE_2D,0,0,0,w3,h3,GL_BGRA,GL_UNSIGNED_BYTE,clean);
            gl.GenerateMipmap(GL_TEXTURE_2D);
            gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
          }
          t.used = frame_;
          gl.BindTexture(GL_TEXTURE_2D,t.texture);
          gl.ActiveTexture(GL_TEXTURE0);
        }
        gl.Uniform1i(cleaned, clean ? 3 : 1);
      }
      gl.DrawArrays(GL_TRIANGLES,0,6);
    }
    gl.Disable(GL_BLEND);
    gl.BlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    std::erase_if(clean_sprites_, [&](const auto& e) {
      if (e.second.used+300 >= frame_) return false;
      gl.DeleteTextures(1,&e.second.texture);
      return true;
    });
    gl.Uniform1i(cleaned, cleaner_ ? 1 : 0);
    gl.Uniform1i(sprite_order,0);
    gl.BindTexture(GL_TEXTURE_2D,layers_tex_[0]);
    gl.Viewport(0,h-view.y-view.h,w,view.h);
  }
  if (vw > 0) {
    const auto& o = layers.viewer;
    gl.UseProgram(viewer_prog_);
    gl.ActiveTexture(GL_TEXTURE6);
    gl.BindTexture(GL_TEXTURE_2D, viewer_tex_);
    gl.ActiveTexture(GL_TEXTURE7);
    gl.BindTexture(GL_TEXTURE_2D, viewer_mask_);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.Uniform4f(gl.GetUniformLocation(viewer_prog_, "part"), float(o.x0) / 640.f, float(o.y0) / 364.f, float(o.x1) / 640.f, float(o.y1) / 364.f);
    gl.Viewport(vx, h - vy - vh, vw, vh);
    gl.Enable(GL_BLEND);
    gl.DrawArrays(GL_TRIANGLES, 0, 6);
    // and the interface over it again
    gl.UseProgram(layers_prog_);
    gl.Viewport(0, h - view.y - view.h, w, view.h);
    gl.Uniform1i(interface_only, 1);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.DrawArrays(GL_TRIANGLES, 0, 6);
    gl.Uniform1i(interface_only, 0);
    gl.Disable(GL_BLEND);
    gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  }
  if (from && sv) {
    // Reuse the enhanced scene, including MSAA, without reading it back or
    // reducing it to the indexed deck. UI and pointer stay above the scene.
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER,from);
    auto x = [&](int i) { return (i*tw+320)/640; };
    auto y = [&](int j) { return th-(j*th+240)/480; };
    if (panel)  // drawn at the panel's own size: one copy, pixel for pixel
      gl.BlitFramebuffer(0, 0, tw, th, panel[0], h - panel[1] - panel[3], panel[0] + panel[2], h - panel[1], GL_COLOR_BUFFER_BIT, GL_NEAREST);
    else
      for (const auto& p : layers.scenes)
        gl.BlitFramebuffer(x(p.sx),y(p.sy+p.sh),x(p.sx+p.sw),y(p.sy),
                           sv.edge_x(p.x),h-view.y-sv.edge_y(p.y+p.h),sv.edge_x(p.x+p.w),h-view.y-sv.edge_y(p.y),
                           GL_COLOR_BUFFER_BIT,GL_NEAREST);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER,0);
    gl.Uniform1i(interface_only,1);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    gl.DrawArrays(GL_TRIANGLES,0,6);
    gl.Disable(GL_BLEND);
    gl.BlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  }
  finish_frame(h - view.y - view.h, view.h);
  draw_overlay(view.x, h - view.y - view.h, view.w, view.h);
  SDL_GL_SwapWindow(window_);
}

unsigned GlView::begin_picture(int& w, int& h) {
  drawable_size(window_, w, h);
  const unsigned target = frame_target(w, h);
  gl.BindFramebuffer(GL_FRAMEBUFFER, target);
  gl.Viewport(0, 0, w, h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.ClearColor(0, 0, 0, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  return target;
}

void GlView::end_picture() {
  int w = 0, h = 0;
  drawable_size(window_, w, h);
  finish_frame(0, h);
  draw_overlay(0, 0, 0, 0);
  SDL_GL_SwapWindow(window_);
}

void GlView::present(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame,
                     const uint32_t palette[256]) {
  int w = 0, h = 0;
  drawable_size(window_, w, h);
  int x, y, pw, ph;
  fit(w, h, x, y, pw, ph);
  gl.BindFramebuffer(GL_FRAMEBUFFER, frame_target(w, h));
  draw(rgb, width, height, frame, palette, x, h - y - ph, pw, ph, w, h);
  finish_frame(h - y - ph, ph);
  draw_overlay(x, h - y - ph, pw, ph);
  SDL_GL_SwapWindow(window_);
}

bool GlView::capture(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame,
                     const uint32_t palette[256], int out_w, int out_h, std::vector<uint32_t>& out) {
  GLuint fb = 0, rb[2] = {};
  gl.GenFramebuffers(1, &fb);
  gl.BindFramebuffer(GL_FRAMEBUFFER, fb);
  gl.GenRenderbuffers(2, rb);
  gl.BindRenderbuffer(GL_RENDERBUFFER, rb[0]);
  gl.RenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, out_w, out_h);
  gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb[0]);
  gl.BindRenderbuffer(GL_RENDERBUFFER, rb[1]);
  gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, out_w, out_h);
  gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb[1]);
  const bool ok = gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  if (ok) {
    draw(rgb, width, height, frame, palette, 0, 0, out_w, out_h, out_w, out_h);
    out.resize(size_t(out_w) * size_t(out_h));
    std::vector<uint32_t> rows(out.size());
    gl.ReadPixels(0, 0, out_w, out_h, GL_BGRA, GL_UNSIGNED_BYTE, rows.data());
    for (int r = 0; r < out_h; ++r)  // OpenGL's rows go upwards
      std::memcpy(&out[size_t(r) * size_t(out_w)], &rows[size_t(out_h - 1 - r) * size_t(out_w)], size_t(out_w) * 4);
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  gl.DeleteRenderbuffers(2, rb);
  gl.DeleteFramebuffers(1, &fb);
  return ok;
}

// A captured texture as a true-colour texture with mipmaps: the colours of `palette`; with `cutout`,
// texel 0 see-through (alpha 0), its colour taken from the texels around it so that smoothing and
// mipmaps do not bring in dark fringes.
unsigned GlView::texture_for(const space::CapturedTexture& t, bool cutout, uint64_t palette_key,
                             const uint32_t palette[256]) {
  if (t.width <= 0 || t.height <= 0 || t.pixels.size() != size_t(t.width) * size_t(t.height)) return 0;
  if (!texture_folder_.empty())
    if (const unsigned id = replaced_texture(t, cutout, palette_key, palette)) return id;
  return picture_texture(t.hash ^ (cutout ? 0x5bd1e9955bd1e995ull : 0), t.pixels.data(), t.width, t.height,
                         cutout ? 0 : -1, palette_key, palette);
}

// The texture replacement folder (a hook for the community's sharper hull textures; nothing is shipped):
// <folder>/<the texture's number, 16 hex digits>.bmp, any size, used in place of the game's texture
// (its see-through parts from the picture's alpha, else from the game's texture); its brightness follows
// the game's colour fades. With <folder>/originals present, each game texture seen is saved there.
unsigned GlView::replaced_texture(const space::CapturedTexture& t, bool cutout, uint64_t palette_key,
                                  const uint32_t palette[256]) {
  char name[32];
  std::snprintf(name, sizeof name, "%016llx", static_cast<unsigned long long>(t.hash));
  // the game's texture's brightness now (its solid texels), against the first time it was seen
  double sum = 0;
  long n = 0;
  for (uint8_t v : t.pixels) {
    if (cutout && v == 0) continue;
    const uint32_t c = palette[v];
    sum += 0.3 * double((c >> 16) & 255) + 0.59 * double((c >> 8) & 255) + 0.11 * double(c & 255);
    ++n;
  }
  const double brightness = n ? sum / double(n) : 0.0;
  auto [ref, first] = replacement_brightness_.try_emplace(t.hash, brightness);
  (void)first;
  static bool checked_originals = false;
  static bool save_originals = false;
  if (!checked_originals) {
    checked_originals = true;
    SDL_PathInfo info;
    save_originals = SDL_GetPathInfo((texture_folder_ + "/originals").c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY;
  }
  if (save_originals && saved_originals_.insert(t.hash).second) {
    std::vector<uint32_t> px(t.pixels.size());
    for (size_t i = 0; i < px.size(); ++i) px[i] = (palette[t.pixels[i]] & 0xffffffu) | (cutout && t.pixels[i] == 0 ? 0u : 0xff000000u);
    if (SDL_Surface* sf = SDL_CreateSurfaceFrom(t.width, t.height, SDL_PIXELFORMAT_ARGB8888, px.data(), t.width * 4)) {
      SDL_SaveBMP(sf, (texture_folder_ + "/originals/" + name + ".bmp").c_str());
      SDL_DestroySurface(sf);
    }
  }
  auto found = replacements_.find(t.hash);
  if (found == replacements_.end()) {
    Replacement r;
    if (SDL_Surface* loaded = SDL_LoadBMP((texture_folder_ + "/" + name + ".bmp").c_str())) {
      r.alpha = SDL_ISPIXELFORMAT_ALPHA(loaded->format);
      if (SDL_Surface* argb = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ARGB8888)) {
        r.width = argb->w;
        r.height = argb->h;
        r.pixels.resize(size_t(r.width) * size_t(r.height));
        for (int y = 0; y < r.height; ++y)
          std::memcpy(&r.pixels[size_t(y) * size_t(r.width)], static_cast<const uint8_t*>(argb->pixels) + size_t(y) * size_t(argb->pitch),
                      size_t(r.width) * 4);
        SDL_DestroySurface(argb);
      }
      SDL_DestroySurface(loaded);
    }
    found = replacements_.emplace(t.hash, std::move(r)).first;
  }
  const Replacement& r = found->second;
  if (r.pixels.empty()) return 0;
  const uint64_t key = t.hash ^ 0x2545f4914f6cdd1dull ^ (palette_key * 0x9E3779B97F4A7C15ull) ^ (cutout ? 0x5bd1e9955bd1e995ull : 0);
  if (auto it = textures_.find(key); it != textures_.end()) {
    it->second.used = frame_no_;
    return it->second.id;
  }
  const double fade = ref->second > 0 ? std::clamp(brightness / ref->second, 0.0, 1.0) : 1.0;
  std::vector<uint32_t> px(r.pixels.size());
  for (int y = 0; y < r.height; ++y)
    for (int x = 0; x < r.width; ++x) {
      const size_t i = size_t(y) * size_t(r.width) + size_t(x);
      const uint32_t c = r.pixels[i];
      uint32_t a = (c >> 24) & 255;
      if (!r.alpha) {  // see-through where the game's texture is
        const int ox = x * t.width / r.width, oy = y * t.height / r.height;
        a = cutout && t.pixels[size_t(oy) * size_t(t.width) + size_t(ox)] == 0 ? 0u : 255u;
      } else if (!cutout) {
        a = 255;
      }
      const uint32_t cr = uint32_t(double((c >> 16) & 255) * fade), cg = uint32_t(double((c >> 8) & 255) * fade), cb = uint32_t(double(c & 255) * fade);
      px[i] = a << 24 | cr << 16 | cg << 8 | cb;
    }
  GLuint id = 0;
  gl.GenTextures(1, &id);
  gl.ActiveTexture(GL_TEXTURE5);
  gl.BindTexture(GL_TEXTURE_2D, id);
  gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, r.width, r.height, 0, GL_BGRA, GL_UNSIGNED_BYTE, px.data());
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gl.GenerateMipmap(GL_TEXTURE_2D);
  gl.ActiveTexture(GL_TEXTURE0);
  textures_[key] = {id, r.width, r.height, frame_no_};
  return id;
}

unsigned GlView::picture_texture(uint64_t picture_key, const uint8_t* pixels, int w, int h, int transparent,
                                 uint64_t palette_key, const uint32_t palette[256]) {
  const uint64_t key = picture_key ^ (palette_key * 0x9E3779B97F4A7C15ull);
  if (auto it = textures_.find(key); it != textures_.end()) {
    it->second.used = frame_no_;
    return it->second.id;
  }
  if (w <= 0 || h <= 0) return 0;
  const bool cutout = transparent >= 0;
  std::vector<uint32_t> px(size_t(w) * size_t(h));
  for (size_t i = 0; i < px.size(); ++i)
    px[i] = (palette[pixels[i]] & 0xffffffu) | (cutout && pixels[i] == transparent ? 0u : 0xff000000u);
  if (cutout) {  // see-through texels take the average colour of the solid ones around them (a few rounds)
    std::vector<uint8_t> known(px.size());
    for (size_t i = 0; i < px.size(); ++i) known[i] = pixels[i] != transparent;
    for (int round = 0; round < 4; ++round) {
      std::vector<uint8_t> now = known;
      bool any = false;
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
          const size_t i = size_t(y) * size_t(w) + size_t(x);
          if (known[i]) continue;
          uint32_t r = 0, g = 0, b = 0, n = 0;
          for (int j = -1; j <= 1; ++j)
            for (int k = -1; k <= 1; ++k) {
              const int xx = x + k, yy = y + j;
              if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
              const size_t q = size_t(yy) * size_t(w) + size_t(xx);
              if (!known[q]) continue;
              r += (px[q] >> 16) & 255, g += (px[q] >> 8) & 255, b += px[q] & 255, ++n;
            }
          if (n) {
            px[i] = ((r / n) << 16) | ((g / n) << 8) | (b / n);  // (alpha stays 0: still see-through)
            now[i] = 1;
            any = true;
          }
        }
      known.swap(now);
      if (!any) break;
    }
  }
  GLuint id = 0;
  gl.GenTextures(1, &id);
  gl.ActiveTexture(GL_TEXTURE5);
  gl.BindTexture(GL_TEXTURE_2D, id);
  gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, px.data());
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gl.GenerateMipmap(GL_TEXTURE_2D);
  gl.ActiveTexture(GL_TEXTURE0);
  textures_[key] = {id, w, h, frame_no_};
  // textures not used for a while go (after a fade, every texture is made again in the new colours)
  if (textures_.size() > 256) {
    for (auto it = textures_.begin(); it != textures_.end();)
      if (it->second.used < frame_no_ - 30) {
        gl.DeleteTextures(1, &it->second.id);
        it = textures_.erase(it);
      } else {
        ++it;
      }
  }
  return id;
}

bool GlView::target(int w, int h, int samples, bool glow) {
  if (target_fb_ && w == target_w_ && h == target_h_ && samples == target_samples_ && glow == target_glow_) return true;
  if (target_fb_) {
    gl.DeleteFramebuffers(1, &target_fb_);
    gl.DeleteRenderbuffers(2, target_rb_);
    target_fb_ = 0;
  }
  if (glow_rb_) {
    gl.DeleteRenderbuffers(1, &glow_rb_);
    gl.DeleteFramebuffers(1, &glow_src_fb_);
    gl.DeleteTextures(1, &glow_src_tex_);
    glow_rb_ = glow_src_fb_ = glow_src_tex_ = 0;
  }
  target_glow_ = false;
  if (resolve_fb_) {
    gl.DeleteFramebuffers(1, &resolve_fb_);
    gl.DeleteRenderbuffers(1, &resolve_rb_);
    resolve_fb_ = 0;
  }
  gl.GenFramebuffers(1, &target_fb_);
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
  gl.GenRenderbuffers(2, target_rb_);
  gl.BindRenderbuffer(GL_RENDERBUFFER, target_rb_[0]);
  if (samples > 1) gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
  else gl.RenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
  gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, target_rb_[0]);
  gl.BindRenderbuffer(GL_RENDERBUFFER, target_rb_[1]);
  if (samples > 1) gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT32F, w, h);
  else gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, w, h);
  gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, target_rb_[1]);
  if (glow) {  // (drawn into only while the 3D is drawn: glDrawBuffers picks it then)
    gl.GenRenderbuffers(1, &glow_rb_);
    gl.BindRenderbuffer(GL_RENDERBUFFER, glow_rb_);
    if (samples > 1) gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_R11F_G11F_B10F, w, h);
    else gl.RenderbufferStorage(GL_RENDERBUFFER, GL_R11F_G11F_B10F, w, h);
    gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_RENDERBUFFER, glow_rb_);
  }
  bool ok = gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  if (ok && glow) {
    gl.GenFramebuffers(1, &glow_src_fb_);
    gl.BindFramebuffer(GL_FRAMEBUFFER, glow_src_fb_);
    glow_src_tex_ = make_texture(GL_R11F_G11F_B10F, w, h, GL_RGB, GL_FLOAT, GL_LINEAR);
    gl.BindTexture(GL_TEXTURE_2D, glow_src_tex_);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, glow_src_tex_, 0);
    ok = gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    target_glow_ = ok;
  }
  if (ok && samples > 1) {  // the anti-aliased picture is resolved into this one
    gl.GenFramebuffers(1, &resolve_fb_);
    gl.BindFramebuffer(GL_FRAMEBUFFER, resolve_fb_);
    gl.GenRenderbuffers(1, &resolve_rb_);
    gl.BindRenderbuffer(GL_RENDERBUFFER, resolve_rb_);
    gl.RenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, resolve_rb_);
    ok = gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  target_w_ = w;
  target_h_ = h;
  target_samples_ = samples;
  if (!ok) {
    gl.DeleteFramebuffers(1, &target_fb_);
    gl.DeleteRenderbuffers(2, target_rb_);
    target_fb_ = 0;
    if (glow_rb_) {
      gl.DeleteRenderbuffers(1, &glow_rb_);
      if (glow_src_fb_) gl.DeleteFramebuffers(1, &glow_src_fb_);
      if (glow_src_tex_) gl.DeleteTextures(1, &glow_src_tex_);
      glow_rb_ = glow_src_fb_ = glow_src_tex_ = 0;
      target_glow_ = false;
    }
    if (resolve_fb_) {
      gl.DeleteFramebuffers(1, &resolve_fb_);
      gl.DeleteRenderbuffers(1, &resolve_rb_);
      resolve_fb_ = 0;
    }
  }
  return ok;
}

namespace {
// Where the graphics card's pixels (sampled at their centres) best match the original's spans: the
// polygon moved just under half a pixel right and down, measured against classic battle pictures
// (0.49: the original's whole-pixel corners then fall just before the centres, so ties go its way).
// AFU_GLOFF="dx,dy" tries others.
void scene_offset(float& dx, float& dy) {
  static float ox = 0.49f, oy = 0.49f;
  static bool read = false;
  if (!read) {
    read = true;
    if (const char* e = SDL_getenv("AFU_GLOFF")) std::sscanf(e, "%f,%f", &ox, &oy);
  }
  dx = ox;
  dy = oy;
}
}  // namespace

void GlView::scene_view_box(const space::CapturedView& v, int w, int h, int box[4]) const {
  const SceneMap& M = scene_map_;
  const double x0 = v.ox + v.x0, x1 = v.ox + v.x1 + 1, y0 = v.oy + v.y0, y1 = v.oy + v.y1 + 1;
  if (M.panel) {  // a view inside the scene covers the panel; others are not shown
    const bool inside = x1 > M.src[0] && x0 < M.src[2] && y1 > M.src[1] && y0 < M.src[3];
    box[0] = box[1] = 0;
    box[2] = inside ? w : 0;
    box[3] = inside ? h : 0;
    return;
  }
  const int sx0 = int(std::lround(M.ox + x0 * M.sx)), sx1 = int(std::lround(M.ox + x1 * M.sx));
  const int sy0 = int(std::lround(M.oy + y0 * M.sy)), sy1 = int(std::lround(M.oy + y1 * M.sy));
  box[0] = sx0, box[1] = h - sy1, box[2] = std::max(0, sx1 - sx0), box[3] = std::max(0, sy1 - sy0);
}

void GlView::scene_layer_viewport(int h) const {  // the 640 x 480 layers (under, stars, over) where the picture lies
  const SceneMap& M = scene_map_;
  gl.Viewport(int(std::lround(M.ox)), int(std::lround(h - (M.oy + 480 * M.sy))), int(std::lround(640 * M.sx)), int(std::lround(480 * M.sy)));
  if (M.panel) {  // (and only the scene's part of them: the rest of the 640 x 480 screen is the game's panels)
    gl.Enable(GL_SCISSOR_TEST);
    const int x0 = int(std::lround(M.ox + M.layer[0] * M.sx)), x1 = int(std::lround(M.ox + M.layer[2] * M.sx));
    const int y0 = int(std::lround(M.oy + M.layer[1] * M.sy)), y1 = int(std::lround(M.oy + M.layer[3] * M.sy));
    gl.Scissor(x0, h - y1, std::max(0, x1 - x0), std::max(0, y1 - y0));
  }
}

// The layers read only the scene's own part of the 640 x 480 picture. The scissor alone is not enough: the
// viewport and the scissor are rounded to whole pixels apart, so the scissor's edge row or column could
// show the neighbouring game pixel (the header's blue line above the view, drawn as a thin line across
// the wide Tactical panel).
void GlView::scene_layer_clip(unsigned program, bool on) const {
  const SceneMap& M = scene_map_;
  gl.Uniform1i(gl.GetUniformLocation(program, "clip_on"), on && M.panel ? 1 : 0);
  if (on && M.panel)
    gl.Uniform4f(gl.GetUniformLocation(program, "clip"), float((M.layer[0] + 0.5) / 640.0), float((M.layer[1] + 0.5) / 480.0),
                 float((M.layer[2] - 0.5) / 640.0), float((M.layer[3] - 0.5) / 480.0));
}

void GlView::draw_scene(const uint32_t* rgb, const space::CapturedFrame& f, const uint32_t palette[256],
                        const SceneOptions& o_in, int w, int h) {
  if (!scene_map_.panel) {  // the whole target shows the 640 x 480 picture
    scene_map_ = SceneMap{};
    scene_map_.sx = double(w) / 640.0, scene_map_.sy = double(h) / 480.0;
  }
  if (scene_map_.panel) {  // the 2D layers only inside the scene's views (not the header's edge above them)
    int l[4] = {640, 480, 0, 0};
    for (const space::CapturedView& v : f.views) {
      const int x0 = std::max(v.ox + v.x0, scene_map_.src[0]), x1 = std::min(v.ox + v.x1 + 1, scene_map_.src[2]);
      const int y0 = std::max(v.oy + v.y0, scene_map_.src[1]), y1 = std::min(v.oy + v.y1 + 1, scene_map_.src[3]);
      if (x1 <= x0 || y1 <= y0) continue;
      l[0] = std::min(l[0], x0), l[1] = std::min(l[1], y0), l[2] = std::max(l[2], x1), l[3] = std::max(l[3], y1);
    }
    if (l[2] <= l[0]) std::copy(scene_map_.src, scene_map_.src + 4, l);
    std::copy(l, l + 4, scene_map_.layer);
  }
  const SceneMap& M = scene_map_;
  SceneOptions o = o_in;
  o.model_options.frame[0] = M.ax, o.model_options.frame[1] = M.ay, o.model_options.frame[2] = M.bx, o.model_options.frame[3] = M.by;
  constexpr std::size_t kPixels = 640 * 480;
  texture_folder_ = o.true_colour ? o.texture_folder : std::string();
  gl.Viewport(0, 0, w, h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_BLEND);
  gl.Disable(GL_DEPTH_TEST);
  gl.ClearColor(0, 0, 0, 1);
  gl.ClearDepth(0.0);
  gl.DepthMask(GL_TRUE);
  gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  // External ship models: which objects they replace (their polygons are left out below; the models are
  // drawn at the start of each view, before the game's other polygons, sharing the depth buffer).
  std::vector<char> replaced;
  if (o.models) o.models->prepare(f, o.model_options, replaced);
  if (static const char* fxlog = SDL_getenv("AFU_EFFECTLOG"); fxlog) {  // (tests) the effects' objects per frame
    static int frame_no = 0;
    ++frame_no;
    for (std::size_t i = 0; i < f.objects.size(); ++i) {
      const space::CapturedObject& ob = f.objects[i];
      if (ob.model.find("shield") == std::string::npos && ob.model != "phaser.3dv" && ob.model != "photon.3dv") continue;
      std::fprintf(stderr, "FX %d view %d %s origin %.1f %.1f %.1f ext %.1f..%.1f %.1f..%.1f %.1f..%.1f polys %d rot %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f\n",
                   frame_no, ob.view, ob.model.c_str(), ob.origin[0], ob.origin[1], ob.origin[2], ob.extent_min[0],
                   ob.extent_max[0], ob.extent_min[1], ob.extent_max[1], ob.extent_min[2], ob.extent_max[2], ob.polygons,
                   ob.rotation[0], ob.rotation[1], ob.rotation[2], ob.rotation[3], ob.rotation[4], ob.rotation[5],
                   ob.rotation[6], ob.rotation[7], ob.rotation[8]);
      for (const space::CapturedPolygon& p : f.polygons) {
        if (p.object != int(i)) continue;
        if (p.texture >= 0 && ob.model.rfind("shield", 0) == 0) {  // the shield's picture as the game shows it
          static std::unordered_set<uint64_t> saved;
          const space::CapturedTexture& t = f.textures[std::size_t(p.texture)];
          if (saved.size() < 40 && saved.insert(t.hash ^ palette[t.pixels.empty() ? 0 : t.pixels[t.pixels.size() / 2]]).second) {
            std::vector<uint32_t> px(t.pixels.size());
            for (std::size_t k = 0; k < px.size(); ++k) px[k] = t.pixels[k] ? (palette[t.pixels[k]] | 0xff000000u) : 0xff000000u;
            if (SDL_Surface* sf = SDL_CreateSurfaceFrom(t.width, t.height, SDL_PIXELFORMAT_XRGB8888, px.data(), t.width * 4)) {
              SDL_SaveBMP(sf, (std::string(fxlog) + "_" + ob.model + "_" + std::to_string(saved.size()) + ".bmp").c_str());
              SDL_DestroySurface(sf);
            }
          }
        }
        std::fprintf(stderr, "   poly n%d tex%d %dx%d col%d kind%d transl%d/%d zs%d shade%d:", p.count, p.texture,
                     p.texture >= 0 ? f.textures[std::size_t(p.texture)].width : 0,
                     p.texture >= 0 ? f.textures[std::size_t(p.texture)].height : 0, p.colour, p.kind, p.translucent,
                     p.translucency, p.zero_skip, p.shade);
        for (int k = 0; k < p.count; ++k) {
          const auto& c = f.corners[std::size_t(p.first + k)];
          std::fprintf(stderr, " (%.0f %.0f %.0f uv %d %d)", c.x, c.y, c.z, c.u >> 16, c.v >> 16);
        }
        std::fprintf(stderr, "\n");
      }
    }
    for (std::size_t i = 0; i < f.objects.size(); ++i)
      if (replaced.size() > i && replaced[i])
        std::fprintf(stderr, "SHIP %d view %d %s origin %.1f %.1f %.1f\n", frame_no, f.objects[i].view, f.objects[i].model.c_str(),
                     f.objects[i].origin[0], f.objects[i].origin[1], f.objects[i].origin[2]);
  }
  float offx = 0, offy = 0;  // (the measured sub-pixel offset of the original's spans)
  scene_offset(offx, offy);
  bool any_replaced = false;
  for (char r : replaced) any_replaced |= r != 0;
  // New weapon effects: built now, drawn after the views' polygons; the original's effect polygons left out.
  std::vector<char> fx_hidden;
  build_effects(f, palette, o, replaced, fx_hidden, w, offx, offy);
  // The generated sky behind the 3D (in place of the game's stars), and the new models' glow picture.
  const bool sky = o.models && o.models->sky(o.model_options);
  // (with the glow picture, one glow for all: the models' light and, with glow on, the game's bright parts)
  const bool model_glow = target_glow_ && (any_replaced || o.glow || !fx_vertices_.empty());
  if (target_glow_) {
    const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    const float zero[4] = {0, 0, 0, 0};
    gl.DrawBuffers(2, both);
    gl.ClearBufferfv(GL_COLOR, 1, zero);
    gl.DrawBuffers(1, both);
  }

  // What lay under the 3D (with sharp stars: without them, the card draws them next).
  under_rgb_.resize(kPixels);
  for (std::size_t i = 0; i < kPixels; ++i) under_rgb_[i] = palette[f.under[i]] | 0xff000000u;
  star_vertices_.clear();
  if (sky) {
    // the game's stars taken away (a star pixel still as its last star left it: what was there first),
    // then inside the views the empty space made see-through, so the sky drawn first shows
    std::unordered_map<uint32_t, std::pair<uint8_t, uint8_t>> at;
    for (const space::CapturedStarPixel& s : f.stars) {
      if (s.x < 0 || s.y < 0 || s.x >= 640 || s.y >= 480) continue;
      const uint32_t i = uint32_t(s.y) * 640u + uint32_t(s.x);
      auto [it, made] = at.try_emplace(i, s.before, s.colour);
      if (!made) it->second.second = s.colour;
    }
    for (const auto& [i, bc] : at)
      if (f.under[i] == bc.second) under_rgb_[i] = palette[bc.first] | 0xff000000u;
    for (const space::CapturedView& v : f.views) {
      const int x0 = std::clamp(v.ox + v.x0, 0, 640), x1 = std::clamp(v.ox + v.x1 + 1, 0, 640);
      const int y0 = std::clamp(v.oy + v.y0, 0, 480), y1 = std::clamp(v.oy + v.y1 + 1, 0, 480);
      for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
          uint32_t& p = under_rgb_[std::size_t(y) * 640 + std::size_t(x)];
          if ((p & 0xffffffu) == 0) p = 0;
        }
    }
  } else if (o.sharp_stars && !f.stars.empty()) {
    // a star pixel still under the 3D as its last star left it: the first colour before it shows instead
    std::unordered_map<uint32_t, std::pair<uint8_t, uint8_t>> at;  // pixel: (first before, last colour)
    for (const space::CapturedStarPixel& s : f.stars) {
      if (s.x < 0 || s.y < 0 || s.x >= 640 || s.y >= 480) continue;
      const uint32_t i = uint32_t(s.y) * 640u + uint32_t(s.x);
      auto [it, made] = at.try_emplace(i, s.before, s.colour);
      if (!made) it->second.second = s.colour;
    }
    std::vector<uint8_t> shown(kPixels, 0);
    for (const auto& [i, bc] : at)
      if (f.under[i] == bc.second) {
        under_rgb_[i] = palette[bc.first] | 0xff000000u;
        shown[i] = 1;
      }
    const bool dots = !o.snap;
    const float half = dots ? 0.75f : 0.5f;  // (dots: a little wider than a pixel, fading out)
    for (const space::CapturedStarPixel& s : f.stars) {
      if (s.x < 0 || s.y < 0 || s.x >= 640 || s.y >= 480 || !shown[uint32_t(s.y) * 640u + uint32_t(s.x)]) continue;
      const float cx = float(s.x) + 0.5f + (dots ? s.dx : 0.0f), cy = float(s.y) + 0.5f + (dots ? s.dy : 0.0f);
      const uint32_t c = palette[s.colour];
      const float r = float((c >> 16) & 255) / 255.0f, g = float((c >> 8) & 255) / 255.0f, b = float(c & 255) / 255.0f;
      const StarVertex q[4] = {{cx - half, cy - half, -1, -1, r, g, b}, {cx + half, cy - half, 1, -1, r, g, b},
                               {cx + half, cy + half, 1, 1, r, g, b},   {cx - half, cy + half, -1, 1, r, g, b}};
      for (int k : {0, 1, 2, 0, 2, 3}) star_vertices_.push_back(q[k]);
    }
  }
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, under_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, under_rgb_.data());
  if (sky) {  // each view's sky, then what lay under the 3D over it
    gl.Enable(GL_SCISSOR_TEST);
    for (std::size_t vi = 0; vi < f.views.size(); ++vi) {
      int box[4];
      scene_view_box(f.views[vi], w, h, box);
      if (box[2] <= 0 || box[3] <= 0) continue;
      gl.Scissor(box[0], box[1], box[2], box[3]);
      o.models->draw_sky(f, int(vi), w, h, offx, offy, o.model_options);
    }
    gl.Disable(GL_SCISSOR_TEST);
    gl.Viewport(0, 0, w, h);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_2D, under_tex_);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  }
  gl.UseProgram(screen_prog_);
  gl.Uniform1i(gl.GetUniformLocation(screen_prog_, "keep_alpha"), sky ? 1 : 0);
  scene_layer_clip(screen_prog_, true);
  scene_layer_viewport(h);
  draw_upscaled(screen_prog_);
  gl.Uniform1i(gl.GetUniformLocation(screen_prog_, "keep_alpha"), 0);
  scene_layer_clip(screen_prog_, false);
  gl.Disable(GL_BLEND);
  if (!star_vertices_.empty()) {
    gl.UseProgram(star_prog_);
    gl.Uniform1i(gl.GetUniformLocation(star_prog_, "round_dot"), o.snap ? 0 : 1);
    gl.BindVertexArray(star_vao_);
    gl.BindBuffer(GL_ARRAY_BUFFER, star_vbo_);
    gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(star_vertices_.size() * sizeof(StarVertex)), star_vertices_.data(),
                  GL_STREAM_DRAW);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl.DrawArrays(GL_TRIANGLES, 0, GLsizei(star_vertices_.size()));
    gl.Disable(GL_BLEND);
  }
  gl.Viewport(0, 0, w, h);
  gl.Disable(GL_SCISSOR_TEST);

  // The textures into the atlas (emptied and filled again when they no longer fit).
  std::vector<std::pair<int, int>> where(f.textures.size(), {-1, -1});
  for (int attempt = 0; attempt < 2; ++attempt) {
    bool fits = true;
    for (std::size_t i = 0; i < f.textures.size() && fits; ++i) {
      const auto& t = f.textures[i];
      fits = place(t.hash, t.width, t.height, t.pixels.data(), where[i].first, where[i].second);
    }
    if (fits) break;
    placed_.clear();
    shelf_x_ = shelf_y_ = shelf_h_ = 0;
    std::fill(where.begin(), where.end(), std::make_pair(-1, -1));
  }

  // True colour: the textures as the card's own (made again when the colours change).
  const bool tc = o.true_colour;
  ++frame_no_;
  uint64_t palette_key = 0xcbf29ce484222325ull;
  if (tc)
    for (int k = 0; k < 256; ++k) palette_key = (palette_key ^ (palette[k] & 0xffffffu)) * 0x100000001b3ull;
  std::vector<unsigned> tc_texture[2];  // [cutout]
  if (tc) {
    tc_texture[0].assign(f.textures.size(), 0);
    tc_texture[1].assign(f.textures.size(), 0);
  }

  // The polygons, as triangle fans, in the order the game drew them.
  scene_vertices_.clear();
  runs_.clear();
  std::vector<SceneVertex> corners;
  for (const space::CapturedPolygon& p : f.polygons) {
    if (!p.chosen || p.count < 3 || p.view < 0 || std::size_t(p.view) >= f.views.size()) continue;
    if (p.object >= 0 && std::size_t(p.object) < replaced.size() && replaced[std::size_t(p.object)]) continue;
    if (p.object >= 0 && std::size_t(p.object) < fx_hidden.size() && fx_hidden[std::size_t(p.object)]) continue;
    float ax = 0, ay = 0, aw = 1, ah = 1;
    unsigned texture = 0;
    if (p.tex && tc) {
      if (p.texture < 0 || std::size_t(p.texture) >= f.textures.size()) continue;
      const space::CapturedTexture& t = f.textures[std::size_t(p.texture)];
      unsigned& id = tc_texture[p.zero_skip ? 1 : 0][std::size_t(p.texture)];
      if (!id) id = texture_for(t, p.zero_skip, palette_key, palette);
      if (!id) continue;
      texture = id;
      aw = float(t.width);
      ah = float(t.height);
    } else if (p.tex) {
      if (p.texture < 0 || std::size_t(p.texture) >= where.size() || where[std::size_t(p.texture)].first < 0) continue;
      ax = float(where[std::size_t(p.texture)].first);
      ay = float(where[std::size_t(p.texture)].second);
      aw = float(f.textures[std::size_t(p.texture)].width);
      ah = float(f.textures[std::size_t(p.texture)].height);
    }
    const space::CapturedView& v = f.views[std::size_t(p.view)];
    // per-pixel light: full colour, smooth lighting, and every corner's light from a known normal
    bool per_pixel = tc && o.smooth_lighting && p.shade && p.lights >= 0 && std::size_t(p.lights) < f.lights.size();
    for (int32_t k = 0; k < p.count && per_pixel; ++k) per_pixel = f.corners[std::size_t(p.first + k)].has_normal;
    const int32_t flags =
        (p.tex ? 1 : 0) | (p.shade ? 2 : 0) | (p.fog ? 4 : 0) | (p.zero_skip ? 8 : 0) | (per_pixel ? 16 : 0);
    const int lights = per_pixel ? p.lights : -1;
    const bool blend = p.translucent && p.translucency >= 0x100;
    const float alpha = blend ? float(std::clamp(64 - (p.translucency >> 8), 0, 64)) / 64.0f : 1.0f;
    bool snap = o.snap;
    for (int32_t k = 0; k < p.count && snap; ++k) snap = f.corners[std::size_t(p.first + k)].z >= 1.0f;
    corners.clear();
    for (int32_t k = 0; k < p.count; ++k) {
      const space::CapturedCorner& c = f.corners[std::size_t(p.first + k)];
      SceneVertex sv{};
      const double z = c.z;
      if (snap) {
        // the original's projection: trunc(x * kx / z + 0.5 + cx)
        double sx = double(c.x) * v.kx / z + v.cx, sy = double(c.y) * v.ky / z + v.cy;
        sx = p.from_view ? std::trunc(sx + 0.5) : std::round(sx);
        sy = p.from_view ? std::trunc(sy + 0.5) : std::round(sy);
        const double gx = sx + v.ox + offx, gy = sy + v.oy + offy;
        // (with perspective, the same place given with its depth, so the card can correct for it)
        const double w = o.perspective ? z : 1.0;
        sv.px = float((gx / 320.0 - 1.0) * w);
        sv.py = float((1.0 - gy / 240.0) * w);
        sv.pz = float((1.0 - 2.0 / z) * w);
        sv.pw = float(w);
      } else {
        sv.px = float((double(c.x) * v.kx + (v.cx + v.ox + offx) * z) / 320.0 - z);
        sv.py = float(z - (double(c.y) * v.ky + (v.cy + v.oy + offy) * z) / 240.0);
        sv.pz = float(z - 2.0);
        sv.pw = float(z);
      }
      // (into the target: the picture's place in it)
      sv.px = M.ax * sv.px + M.bx * sv.pw;
      sv.py = M.ay * sv.py + M.by * sv.pw;
      // the depth: 1 / z; snapped, as the original keeps it (a whole number of 1048575 / z)
      sv.inv_z = snap ? float(std::min(std::trunc(v.depth_scale / z), 1048575.0) / 1048576.0) : float(1.0 / z);
      // texel, light row and haze row: rounded at the corners as the original, or as they are
      const bool exact_uv = tc && o.smooth_textures, exact_rows = tc && o.smooth_lighting;
      sv.u = exact_uv ? float(c.u / 65536.0) : float((c.u + 0x8000) >> 16);
      sv.v = exact_uv ? float(c.v / 65536.0) : float((c.v + 0x8000) >> 16);
      sv.light = exact_rows ? float(c.light / 4096.0) : float((c.light + 0x800) >> 12);
      sv.fog = exact_rows ? float(c.fog / 4096.0) : float((c.fog + 0x800) >> 12);
      sv.ax = ax, sv.ay = ay, sv.aw = aw, sv.ah = ah;
      sv.alpha = alpha;
      sv.flags = flags;
      sv.colour = p.colour;
      sv.nx = c.nx, sv.ny = c.ny, sv.nz = c.nz;
      corners.push_back(sv);
    }
    const int first = int(scene_vertices_.size());
    for (std::size_t k = 1; k + 1 < corners.size(); ++k) {
      scene_vertices_.push_back(corners[0]);
      scene_vertices_.push_back(corners[k]);
      scene_vertices_.push_back(corners[k + 1]);
    }
    const int count = int(scene_vertices_.size()) - first;
    const bool cutout = p.zero_skip && p.tex;
    if (!runs_.empty() && runs_.back().view == p.view && runs_.back().depth == p.depth && runs_.back().blend == blend &&
        runs_.back().texture == texture && runs_.back().cutout == cutout && runs_.back().first + runs_.back().count == first &&
        (lights < 0 || runs_.back().lights < 0 || runs_.back().lights == lights)) {
      runs_.back().count += count;
      if (lights >= 0) runs_.back().lights = lights;
    } else {
      runs_.push_back({first, count, p.view, p.depth, blend, lights, texture, cutout});
    }
  }

  // A view's clip window and its own depth buffer (cleared), and the external models of that view.
  std::vector<char> view_started(f.views.size(), 0);
  auto begin_view = [&](int vi) {
    int box[4];
    scene_view_box(f.views[std::size_t(vi)], w, h, box);
    gl.Enable(GL_SCISSOR_TEST);
    gl.Scissor(box[0], box[1], box[2], box[3]);
    gl.DepthMask(GL_TRUE);
    gl.Clear(GL_DEPTH_BUFFER_BIT);
    if (target_glow_) {  // the 3D into both pictures (the game's polygons hide the models' glow)
      const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
      gl.DrawBuffers(2, both);
    }
    view_started[std::size_t(vi)] = 1;
  };
  auto draw_models = [&](int vi) {
    if (!o.models) return false;
    bool any = false;
    for (std::size_t i = 0; i < replaced.size(); ++i) any |= replaced[i] && f.objects[i].view == vi;
    if (!any) return false;
    o.models->draw_view(f, vi, replaced, w, h, offx, offy, o.model_options);
    return true;
  };
  if (!runs_.empty()) {
    gl.ActiveTexture(GL_TEXTURE1);
    gl.BindTexture(GL_TEXTURE_2D, shade_tex_);
    if (f.shade.size() == 33 * 256)
      gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 33, GL_RED_INTEGER, GL_UNSIGNED_BYTE, f.shade.data());
    gl.ActiveTexture(GL_TEXTURE4);
    gl.BindTexture(GL_TEXTURE_2D, fog_tex_);
    if (f.fog.size() == 17 * 256)
      gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 17, GL_RED_INTEGER, GL_UNSIGNED_BYTE, f.fog.data());
    gl.ActiveTexture(GL_TEXTURE2);
    gl.BindTexture(GL_TEXTURE_2D, palette_tex_);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_BGRA, GL_UNSIGNED_BYTE, palette);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_2D, atlas_);
    const unsigned prog = scene3_prog_[o.perspective ? 1 : 0];
    gl.UseProgram(prog);
    gl.Uniform1i(gl.GetUniformLocation(prog, "true_colour"), tc ? 1 : 0);
    gl.Uniform1i(gl.GetUniformLocation(prog, "smooth_light"), tc && o.smooth_lighting ? 1 : 0);
    gl.Uniform1i(gl.GetUniformLocation(prog, "game_glow"), target_glow_ && o.glow ? 1 : 0);
    gl.Uniform3f(gl.GetUniformLocation(prog, "light_colour"), float(std::clamp(f.light_colour[0], 0, 255)) / 255.0f,
                 float(std::clamp(f.light_colour[1], 0, 255)) / 255.0f, float(std::clamp(f.light_colour[2], 0, 255)) / 255.0f);
    const uint32_t haze = palette[f.haze];
    gl.Uniform3f(gl.GetUniformLocation(prog, "haze_colour"), float((haze >> 16) & 255) / 255.0f,
                 float((haze >> 8) & 255) / 255.0f, float(haze & 255) / 255.0f);
    const GLint coverage_at = gl.GetUniformLocation(prog, "coverage");
    const GLint light_count_at = gl.GetUniformLocation(prog, "light_count"), ambient_at = gl.GetUniformLocation(prog, "ambient");
    const GLint light_dir_at = gl.GetUniformLocation(prog, "light_dir");
    int lights_set = -2;
    const bool multisampled = target_samples_ > 1;
    gl.BindVertexArray(scene3_vao_);
    gl.BindBuffer(GL_ARRAY_BUFFER, scene3_vbo_);
    gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(scene_vertices_.size() * sizeof(SceneVertex)), scene_vertices_.data(),
                  GL_STREAM_DRAW);
    gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl.DepthFunc(GL_GREATER);  // as the original: only a nearer pixel replaces one drawn
    int view = -1;
    for (const SceneRun& r : runs_) {
      if (r.view != view) {  // each view has its own depth buffer and clip window
        view = r.view;
        begin_view(view);
        if (draw_models(view)) {  // the models changed the card's state: the scene's back
          gl.UseProgram(prog);
          gl.BindVertexArray(scene3_vao_);
          gl.BindBuffer(GL_ARRAY_BUFFER, scene3_vbo_);
          gl.ActiveTexture(GL_TEXTURE1);
          gl.BindTexture(GL_TEXTURE_2D, shade_tex_);
          gl.ActiveTexture(GL_TEXTURE4);
          gl.BindTexture(GL_TEXTURE_2D, fog_tex_);
          gl.ActiveTexture(GL_TEXTURE2);
          gl.BindTexture(GL_TEXTURE_2D, palette_tex_);
          gl.ActiveTexture(GL_TEXTURE0);
          gl.BindTexture(GL_TEXTURE_2D, atlas_);
          gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          gl.DepthFunc(GL_GREATER);
          gl.DepthMask(GL_TRUE);
          gl.Disable(GL_CULL_FACE);
          lights_set = -2;
        }
      }
      if (r.depth) gl.Enable(GL_DEPTH_TEST);
      else gl.Disable(GL_DEPTH_TEST);
      if (r.blend) gl.Enable(GL_BLEND);
      else gl.Disable(GL_BLEND);
      if (tc) {
        gl.ActiveTexture(GL_TEXTURE5);
        gl.BindTexture(GL_TEXTURE_2D, r.texture);
        if (r.texture) {  // the filtering chosen
          gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, o.smooth_textures ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
          gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, o.smooth_textures ? GL_LINEAR : GL_NEAREST);
          if (max_anisotropy_ > 1)
            gl.TexParameterf(GL_TEXTURE_2D, 0x84FE, o.anisotropic && o.smooth_textures ? std::min(16.0f, max_anisotropy_) : 1.0f);
        }
        gl.ActiveTexture(GL_TEXTURE0);
        // see-through texture parts: soft edges by anti-aliasing coverage (not where blended)
        const bool coverage = r.cutout && o.clean_cutouts && multisampled && !r.blend;
        gl.Uniform1i(coverage_at, coverage ? 1 : 0);
        if (r.lights >= 0 && r.lights != lights_set) {  // the lights of these polygons' corners
          lights_set = r.lights;
          const space::CapturedLights& l = f.lights[std::size_t(r.lights)];
          gl.Uniform1i(light_count_at, l.count);
          gl.Uniform1f(ambient_at, l.ambient);
          if (l.count > 0) gl.Uniform3fv(light_dir_at, l.count, &l.direction[0][0]);
        }
        if (coverage) gl.Enable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        else gl.Disable(GL_SAMPLE_ALPHA_TO_COVERAGE);
      }
      gl.DrawArrays(GL_TRIANGLES, r.first, r.count);
    }
    gl.Disable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    gl.Disable(GL_SCISSOR_TEST);
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_BLEND);
  }
  // views whose every polygon was a replaced ship: the models alone
  for (std::size_t vi = 0; o.models && vi < f.views.size(); ++vi) {
    if (view_started[vi]) continue;
    bool any = false;
    for (std::size_t i = 0; i < replaced.size(); ++i) any |= replaced[i] && f.objects[i].view == int(vi);
    if (!any) continue;
    begin_view(int(vi));
    draw_models(int(vi));
    gl.Disable(GL_SCISSOR_TEST);
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_BLEND);
    gl.Disable(GL_CULL_FACE);
  }
  draw_effects(f, w, h);
  if (target_glow_) {
    const GLenum first = GL_COLOR_ATTACHMENT0;
    gl.DrawBuffers(1, &first);
  }
  // The new models' glow: their bright light (engines, windows, lights, glints), blurred and added in the views.
  if (model_glow) {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, target_fb_);
    gl.ReadBuffer(GL_COLOR_ATTACHMENT1);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, glow_src_fb_);
    gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, target_fb_);
    gl.ReadBuffer(GL_COLOR_ATTACHMENT0);
    std::vector<std::array<int, 4>> rects;
    for (const space::CapturedView& v : f.views) {
      int box[4];
      scene_view_box(v, w, h, box);
      if (box[2] > 0 && box[3] > 0) rects.push_back({box[0], box[1], box[2], box[3]});
    }
    o.models->add_glow(glow_src_tex_, w, h, target_fb_, rects, o.model_options);
    gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
    gl.Viewport(0, 0, w, h);
    gl.BindVertexArray(0);
  }

  if (o.glow && !target_glow_) glow(f, w, h);

  // What the game drew over the 3D (its panels, text, the pointer).
  over_rgb_.resize(kPixels);
  for (std::size_t i = 0; i < kPixels; ++i) over_rgb_[i] = f.over[i] ? (rgb[i] | 0xff000000u) : 0u;
  gl.UseProgram(over_prog_);
  scene_layer_clip(over_prog_, true);
  scene_layer_viewport(h);
  draw_over();
  scene_layer_clip(over_prog_, false);
  gl.Viewport(0, 0, w, h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.BindVertexArray(0);
  // (tests) AFU_EFFECTSHOT=prefix: the picture of every 3rd frame with a phaser, at most 24
  if (static const char* fx_shot = SDL_getenv("AFU_EFFECTSHOT"); fx_shot && fx_phaser_drawn) {
    static int seen = 0, saved = 0;
    if (++seen % 3 == 1 && saved < 24) {
      std::vector<uint32_t> px;
      if (read_target(w, h, px)) {
        if (SDL_Surface* sf = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XRGB8888, px.data(), w * 4)) {
          SDL_SaveBMP(sf, (std::string(fx_shot) + "_" + std::to_string(saved++) + ".bmp").c_str());
          SDL_DestroySurface(sf);
        }
      }
      gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
    }
  }
}

void GlView::draw_upscaled(unsigned program) {
  gl.UseProgram(program);
  gl.Uniform1i(gl.GetUniformLocation(program, "upscaling"), upscaling_);
  gl.BindVertexArray(quad_vao_);
  gl.DrawArrays(GL_TRIANGLES, 0, 6);
}

void GlView::draw_over() {
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, over_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, over_rgb_.data());
  if (upscaling_) {
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  }
  draw_upscaled(over_prog_);
  if (upscaling_) {
    gl.Disable(GL_BLEND);
    gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  }
}

// Phasers, torpedoes, engines and explosions glowing softly: the picture so far (what lay under the 3D
// and the 3D) made a quarter of its size, its bright parts blurred, and added back inside the views.
// Drawn before the game's panels, which therefore do not glow.
void GlView::glow(const space::CapturedFrame& f, int w, int h) {
  const int bw = std::max(1, w / 4), bh = std::max(1, h / 4);
  if (!glow_fb_[0] || bw != glow_w_ || bh != glow_h_) {
    if (glow_fb_[0]) {
      gl.DeleteFramebuffers(2, glow_fb_);
      gl.DeleteTextures(2, glow_tex_);
    }
    gl.GenFramebuffers(2, glow_fb_);
    for (int k = 0; k < 2; ++k) {
      glow_tex_[k] = make_texture(GL_RGBA8, bw, bh, GL_BGRA, GL_UNSIGNED_BYTE, GL_LINEAR);
      gl.BindTexture(GL_TEXTURE_2D, glow_tex_[k]);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      gl.BindFramebuffer(GL_FRAMEBUFFER, glow_fb_[k]);
      gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, glow_tex_[k], 0);
    }
    glow_w_ = bw;
    glow_h_ = bh;
  }
  unsigned from = target_fb_;
  if (resolve_fb_) {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, target_fb_);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve_fb_);
    gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    from = resolve_fb_;
  }
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, from);
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, glow_fb_[0]);
  gl.BlitFramebuffer(0, 0, w, h, 0, 0, bw, bh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_BLEND);
  gl.Disable(GL_DEPTH_TEST);
  gl.Viewport(0, 0, bw, bh);
  gl.UseProgram(blur_prog_);
  gl.BindVertexArray(quad_vao_);
  gl.ActiveTexture(GL_TEXTURE0);
  const int step_at = gl.GetUniformLocation(blur_prog_, "step"), bright_at = gl.GetUniformLocation(blur_prog_, "bright");
  for (int pass = 0; pass < 2; ++pass) {  // across into [1], then down back into [0]
    gl.BindFramebuffer(GL_FRAMEBUFFER, glow_fb_[1 - pass]);
    gl.BindTexture(GL_TEXTURE_2D, glow_tex_[pass]);
    gl.Uniform2f(step_at, pass == 0 ? 1.0f / float(bw) : 0.0f, pass == 0 ? 0.0f : 1.0f / float(bh));
    gl.Uniform1i(bright_at, pass == 0 ? 1 : 0);
    gl.DrawArrays(GL_TRIANGLES, 0, 6);
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
  gl.Viewport(0, 0, w, h);
  gl.UseProgram(glow_prog_);
  gl.Uniform1f(gl.GetUniformLocation(glow_prog_, "strength"), 0.75f);
  gl.BindTexture(GL_TEXTURE_2D, glow_tex_[0]);
  gl.Enable(GL_BLEND);
  gl.BlendFunc(GL_ONE, GL_ONE);
  gl.Enable(GL_SCISSOR_TEST);
  for (const space::CapturedView& v : f.views) {
    int box[4];
    scene_view_box(v, w, h, box);
    if (box[2] <= 0 || box[3] <= 0) continue;
    gl.Scissor(box[0], box[1], box[2], box[3]);
    gl.DrawArrays(GL_TRIANGLES, 0, 6);
  }
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_BLEND);
  gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void GlView::present_scene(const uint32_t* rgb, const space::CapturedFrame& scene, const uint32_t palette[256],
                           const SceneOptions& o, const sprite::Layers* station) {
  int w = 0, h = 0;
  drawable_size(window_, w, h);
  int x, y, pw, ph;
  fit(w, h, x, y, pw, ph);
  int tw = o.full_resolution ? pw : 640, th = o.full_resolution ? ph : 480;
  // A station whose panel wants the battle over all of it (the wide Tactical station): drawn straight into
  // a target of the panel's own size, at the window's resolution, with no scaling afterwards.
  int panel[4] = {};
  SceneMap map;
  if (station && o.full_resolution && station->ship && !station->scenes.empty() && station->scenes[0].aw > 0) {
    const auto view = sprite::Layout::fit(w, h);
    const auto& sv = station->ship;
    const auto& p = station->scenes[0];
    const int X0 = sv.edge_x(p.x), X1 = sv.edge_x(p.x + p.w), Y0 = view.y + sv.edge_y(p.y), Y1 = view.y + sv.edge_y(p.y + p.h);
    const int AX0 = sv.edge_x(p.ax), AX1 = sv.edge_x(p.ax + p.aw), AY0 = view.y + sv.edge_y(p.ay), AY1 = view.y + sv.edge_y(p.ay + p.ah);
    const int aw = AX1 - AX0, ah = AY1 - AY0;
    if (aw > 8 && ah > 8 && X1 > X0 && Y1 > Y0 && p.sw > 0 && p.sh > 0) {
      map.panel = true;
      map.sx = double(X1 - X0) / p.sw, map.sy = double(Y1 - Y0) / p.sh;
      map.ox = (X0 - AX0) - p.sx * map.sx, map.oy = (Y0 - AY0) - p.sy * map.sy;
      map.src[0] = p.sx, map.src[1] = p.sy, map.src[2] = p.sx + p.sw, map.src[3] = p.sy + p.sh;
      map.ax = float(640 * map.sx / aw), map.bx = float(2 * (map.ox + 320 * map.sx) / aw - 1);
      map.ay = float(480 * map.sy / ah), map.by = float(1 - 2 * (map.oy + 240 * map.sy) / ah);
      panel[0] = AX0, panel[1] = AY0, panel[2] = aw, panel[3] = ah;
      tw = aw, th = ah;
    }
  }
  bool ok = pw > 0 && ph > 0;
  if (ok) {  // (fewer samples if the driver cannot make as many)
    int samples = std::max(1, o.samples);
    while (!(ok = target(tw, th, samples, o.models && o.models->glow_wanted(o.model_options))) && samples > 1) samples /= 2;
  }
  if (!ok) {
    if (station) return present_layers(*station,palette);
    present(rgb, 640, 480, nullptr, palette);
    return;
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
  scene_map_ = map;
  draw_scene(rgb, scene, palette, o, tw, th);
  scene_map_.panel = false;
  unsigned from = target_fb_;
  if (resolve_fb_) {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, target_fb_);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve_fb_);
    gl.BlitFramebuffer(0, 0, tw, th, 0, 0, tw, th, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    from = resolve_fb_;
  }
  const unsigned frame = frame_target(w, h);
  gl.BindFramebuffer(GL_FRAMEBUFFER, frame);
  gl.Viewport(0, 0, w, h);
  gl.ClearColor(0, 0, 0, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, from);
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, frame);
  if (station) return present_layers(*station, palette, from, tw, th, panel[2] > 0 ? panel : nullptr);
  gl.BlitFramebuffer(0, 0, tw, th, x, h - y - ph, x + pw, h - y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  finish_frame(h - y - ph, ph);
  draw_overlay(x, h - y - ph, pw, ph);
  SDL_GL_SwapWindow(window_);
}

bool GlView::capture_scene(const uint32_t* rgb, const space::CapturedFrame& scene, const uint32_t palette[256],
                           const SceneOptions& o, int out_w, int out_h, std::vector<uint32_t>& out) {
  if (!target(out_w, out_h, std::max(1, o.samples), o.models && o.models->glow_wanted(o.model_options))) return false;
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
  draw_scene(rgb, scene, palette, o, out_w, out_h);
  unsigned from = target_fb_;
  if (resolve_fb_) {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, target_fb_);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve_fb_);
    gl.BlitFramebuffer(0, 0, out_w, out_h, 0, 0, out_w, out_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    from = resolve_fb_;
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, from);
  out.resize(size_t(out_w) * size_t(out_h));
  std::vector<uint32_t> rows(out.size());
  gl.ReadPixels(0, 0, out_w, out_h, GL_BGRA, GL_UNSIGNED_BYTE, rows.data());
  for (int r = 0; r < out_h; ++r)  // OpenGL's rows go upwards
    std::memcpy(&out[size_t(r) * size_t(out_w)], &rows[size_t(out_h - 1 - r) * size_t(out_w)], size_t(out_w) * 4);
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  return true;
}

// The galaxy or sector chart drawn again by the card over the game's picture, in the order the game
// drew its parts: lines, dots and pictures where they really are (or, with snap, as the original
// placed them), the texts' pixels as they are, then the pixels left over and what was drawn over it.
void GlView::draw_chart(const uint32_t* rgb, const astro::ChartScene& ch, const std::vector<uint32_t>& over,
                        const uint32_t palette[256], const ChartOptions& o, int w, int h) {
  ++frame_no_;
  gl.Viewport(0, 0, w, h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_BLEND);
  gl.Disable(GL_DEPTH_TEST);
  gl.ClearColor(0, 0, 0, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  // the game's picture
  gl.ActiveTexture(GL_TEXTURE0);
  if (!screen_tex_ || screen_w_ != 640 || screen_h_ != 480) {
    if (screen_tex_) gl.DeleteTextures(1, &screen_tex_);
    screen_tex_ = make_texture(GL_RGBA8, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);
    screen_w_ = 640;
    screen_h_ = 480;
  }
  gl.BindTexture(GL_TEXTURE_2D, screen_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, rgb);
  draw_upscaled(screen_prog_);

  // the chart's window, cleared to its background
  const float s = float(w) / 640.0f;  // window pixels per game pixel
  auto wx = [&](int x) { return int(std::lround(double(x) * w / 640.0)); };
  auto wy = [&](int y) { return int(std::lround(double(y) * h / 480.0)); };
  gl.Enable(GL_SCISSOR_TEST);
  gl.Scissor(wx(ch.x0), h - wy(ch.y1 + 1), wx(ch.x1 + 1) - wx(ch.x0), wy(ch.y1 + 1) - wy(ch.y0));
  const uint32_t bg = palette[0x80];
  const float bgr = float((bg >> 16) & 255) / 255.0f, bgg = float((bg >> 8) & 255) / 255.0f, bgb = float(bg & 255) / 255.0f;
  gl.ClearColor(bgr, bgg, bgb, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);

  if (upscaling_) over_rgb_.assign(640 * 480, 0);
  chart_vertices_.clear();
  chart_runs_.clear();
  unsigned run_texture = 0;
  bool run_filtered = false;
  auto mark = [&](unsigned texture, bool filtered) {  // a new run when the texture changes
    if (chart_runs_.empty() || texture != run_texture || filtered != run_filtered) {
      chart_runs_.push_back({int(chart_vertices_.size()), 0, texture, filtered});
      run_texture = texture;
      run_filtered = filtered;
    }
  };
  auto rgb_of = [](uint32_t c, float out[3]) {
    out[0] = float((c >> 16) & 255) / 255.0f;
    out[1] = float((c >> 8) & 255) / 255.0f;
    out[2] = float(c & 255) / 255.0f;
  };
  // smooth: lines and dots where they really are, anti-aliased; pictures: where they really are, smoothed
  const bool smooth = !o.snap && o.smooth_lines, smooth_pictures = !o.snap && o.filtered;
  const float range = std::max(1.0f, ch.depth_range);
  auto fade_at = [&](float d) {
    return !o.snap && o.depth_fade ? 0.6f * std::clamp((d + range) / (2 * range), 0.0f, 1.0f) : 0.0f;
  };
  // a four-cornered shape: corners in game pixels, their local places, texture places
  auto quad = [&](const float (&x)[4][2], const float (&l)[4][2], const float (&uv)[4][2], const float c[3],
                  const float (&f)[4], float mode, float p0, float p1) {
    static constexpr int kOrder[6] = {0, 1, 2, 0, 2, 3};
    for (int k : kOrder)
      chart_vertices_.push_back({x[k][0], x[k][1], c[0], c[1], c[2], f[k], l[k][0], l[k][1], uv[k][0], uv[k][1], mode, p0, p1});
  };
  static constexpr float kNoUv[4][2] = {};
  auto square = [&](float x0, float y0, float x1, float y1, const float c[3]) {  // solid, game pixels
    const float x[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    const float f[4] = {};
    quad(x, kNoUv, kNoUv, c, f, 0, 0, 0);
  };
  auto dot = [&](float cx, float cy, float radius, float width, bool ring, const float c[3], float fade) {
    const float e = (radius + width * 0.5f + 1.0f) / s;  // half the square, game pixels
    const float x[4][2] = {{cx - e, cy - e}, {cx + e, cy - e}, {cx + e, cy + e}, {cx - e, cy + e}};
    const float le = e * s;
    const float l[4][2] = {{-le, -le}, {le, -le}, {le, le}, {-le, le}};
    const float f[4] = {fade, fade, fade, fade};
    quad(x, l, kNoUv, c, f, ring ? 3.0f : 2.0f, radius, width);
  };
  for (const astro::ChartItem& it : ch.items) {
    float c[3];
    switch (it.kind) {
      case astro::ChartItem::Line: {
        mark(0, false);
        rgb_of(palette[it.colour], c);
        if (!smooth) {  // one pixel across the line's minor direction, half a pixel past the end pixels
          const float x0 = float(it.ix0) + 0.5f, y0 = float(it.iy0) + 0.5f, x1 = float(it.ix1) + 0.5f, y1 = float(it.iy1) + 0.5f;
          const float dx = x1 - x0, dy = y1 - y0;
          const bool major_x = std::abs(dx) >= std::abs(dy);
          const float len = std::max(std::abs(dx), std::abs(dy));
          const float ux = len > 0 ? dx / len : 1.0f, uy = len > 0 ? dy / len : 0.0f;  // one step along the major axis
          const float ox = major_x ? 0.0f : 0.5f, oy = major_x ? 0.5f : 0.0f;
          const float ax = x0 - ux * 0.5f, ay = y0 - uy * 0.5f, bx = x1 + ux * 0.5f, by = y1 + uy * 0.5f;
          const float x[4][2] = {{ax - ox, ay - oy}, {bx - ox, by - oy}, {bx + ox, by + oy}, {ax + ox, ay + oy}};
          const float f[4] = {};
          quad(x, kNoUv, kNoUv, c, f, 0, 0, 0);
          break;
        }
        const float half = std::max(0.6f, 0.4f * s);  // window pixels: 0.8 of a game pixel thick
        float dx = it.x1 - it.x0, dy = it.y1 - it.y0;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len > 1e-4f) dx /= len, dy /= len;
        else dx = 1, dy = 0;
        const float nx = -dy, ny = dx, e = (half + 1.0f) / s;
        const float ax = it.x0 - dx * e, ay = it.y0 - dy * e, bx = it.x1 + dx * e, by = it.y1 + dy * e;
        const float x[4][2] = {{ax - nx * e, ay - ny * e}, {bx - nx * e, by - ny * e}, {bx + nx * e, by + ny * e}, {ax + nx * e, ay + ny * e}};
        const float le = e * s, L = len * s;
        const float l[4][2] = {{-le, -le}, {-le, L + le}, {le, L + le}, {le, -le}};
        const float fa = fade_at(it.d0), fb = fade_at(it.d1);
        const float f[4] = {fa, fb, fb, fa};
        quad(x, l, kNoUv, c, f, 1, half, L);
        break;
      }
      case astro::ChartItem::Dot: {
        mark(0, false);
        rgb_of(palette[it.colour], c);
        if (!smooth) {
          auto px = [&](int dx, int dy) {
            square(float(it.ix0 + dx), float(it.iy0 + dy), float(it.ix0 + dx + 1), float(it.iy0 + dy + 1), c);
          };
          if (it.shape == 0) px(0, 0);
          else if (it.shape == 1) { px(0, -1); px(-1, 0); px(0, 0); px(1, 0); px(0, 1); }
          else for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) if (dx || dy) px(dx, dy);
          break;
        }
        const float fade = fade_at(it.d0);
        if (it.shape == 0) dot(it.x0, it.y0, std::max(0.6f, 0.5f * s), 0, false, c, fade);
        else if (it.shape == 1) dot(it.x0, it.y0, 1.3f * s, 0, false, c, fade);
        else dot(it.x0, it.y0, 1.0f * s, std::max(1.0f, 0.9f * s), true, c, fade);
        break;
      }
      case astro::ChartItem::Picture: {
        if (!ch.pics || it.pic < 0 || size_t(it.pic) >= ch.pics->size()) break;
        const IndexedBitmap& b = (*ch.pics)[size_t(it.pic)];
        if (b.width == 0 || b.height == 0 || b.pixels.size() < size_t(b.width) * b.height) break;
        const unsigned id = picture_texture(0x6a09e667f3bcc909ull ^ (uint64_t(it.pic) * 0x100000001b3ull) ^
                                                (uint64_t(b.width) << 40) ^ (uint64_t(b.height) << 52),
                                            b.pixels.data(), int(b.width), int(b.height), kBitmapTransparent, palette_key_,
                                            palette);
        if (!id) break;
        mark(id, smooth_pictures);
        const float x0 = smooth_pictures ? it.x0 : float(it.ix0), y0 = smooth_pictures ? it.y0 : float(it.iy0);
        const float x1 = x0 + (smooth_pictures ? it.x1 : float(it.ix1)), y1 = y0 + (smooth_pictures ? it.y1 : float(it.iy1));
        const float x[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
        const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        const float fade = fade_at(it.d0);
        const float f[4] = {fade, fade, fade, fade};
        const float none[3] = {};
        quad(x, kNoUv, uv, none, f, 4, 0, 0);
        break;
      }
      case astro::ChartItem::Pixels:
        if (upscaling_) {  // lettering: filtered as one picture, over the rest of the chart
          for (int k = 0; k < it.ix1; ++k) {
            const auto& [i, v] = ch.pixels[size_t(it.ix0 + k)];
            if (i < 640u * 480u) over_rgb_[i] = palette[v] | 0xff000000u;
          }
          break;
        }
        mark(0, false);
        for (int k = 0; k < it.ix1; ++k) {
          const auto& [i, v] = ch.pixels[size_t(it.ix0 + k)];
          rgb_of(palette[v], c);
          square(float(i % 640), float(i / 640), float(i % 640 + 1), float(i / 640 + 1), c);
        }
        break;
    }
  }
  mark(0, false);
  float c[3];
  for (const std::vector<uint32_t>* list : {&ch.leftover, &over})
    for (uint32_t i : *list) {
      if (i >= 640u * 480u) continue;
      if (upscaling_) {
        over_rgb_[i] = rgb[i] | 0xff000000u;
        continue;
      }
      rgb_of(rgb[i], c);
      square(float(i % 640), float(i / 640), float(i % 640 + 1), float(i / 640 + 1), c);
    }
  for (size_t k = 0; k < chart_runs_.size(); ++k)
    chart_runs_[k].count = (k + 1 < chart_runs_.size() ? chart_runs_[k + 1].first : int(chart_vertices_.size())) - chart_runs_[k].first;

  gl.UseProgram(chart_prog_);
  gl.Uniform3f(gl.GetUniformLocation(chart_prog_, "background"), bgr, bgg, bgb);
  gl.BindVertexArray(chart_vao_);
  gl.BindBuffer(GL_ARRAY_BUFFER, chart_vbo_);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(chart_vertices_.size() * sizeof(ChartVertex)), chart_vertices_.data(), GL_STREAM_DRAW);
  gl.Enable(GL_BLEND);
  gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  gl.ActiveTexture(GL_TEXTURE5);
  for (const ChartRun& r : chart_runs_) {
    if (r.count <= 0) continue;
    if (r.texture) {
      gl.BindTexture(GL_TEXTURE_2D, r.texture);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, r.filtered ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, r.filtered ? GL_LINEAR : GL_NEAREST);
    }
    gl.DrawArrays(GL_TRIANGLES, r.first, r.count);
  }
  gl.ActiveTexture(GL_TEXTURE0);
  gl.Disable(GL_BLEND);
  if (upscaling_) draw_over();
  gl.Disable(GL_SCISSOR_TEST);
  gl.BindVertexArray(0);
}

void GlView::show_target(int tw, int th, const sprite::Layers* station, const uint32_t* palette) {
  int w = 0, h = 0;
  drawable_size(window_, w, h);
  int x, y, pw, ph;
  fit(w, h, x, y, pw, ph);
  unsigned from = target_fb_;
  if (resolve_fb_) {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, target_fb_);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve_fb_);
    gl.BlitFramebuffer(0, 0, tw, th, 0, 0, tw, th, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    from = resolve_fb_;
  }
  const unsigned frame = frame_target(w, h);
  gl.BindFramebuffer(GL_FRAMEBUFFER, frame);
  gl.Viewport(0, 0, w, h);
  gl.ClearColor(0, 0, 0, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, from);
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, frame);
  if (station) return present_layers(*station,palette,from,tw,th);
  gl.BlitFramebuffer(0, 0, tw, th, x, h - y - ph, x + pw, h - y, GL_COLOR_BUFFER_BIT, tw == pw ? GL_NEAREST : GL_LINEAR);
  finish_frame(h - y - ph, ph);
  draw_overlay(x, h - y - ph, pw, ph);
  SDL_GL_SwapWindow(window_);
}

bool GlView::read_target(int out_w, int out_h, std::vector<uint32_t>& out) {
  unsigned from = target_fb_;
  if (resolve_fb_) {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, target_fb_);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve_fb_);
    gl.BlitFramebuffer(0, 0, out_w, out_h, 0, 0, out_w, out_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    from = resolve_fb_;
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, from);
  out.resize(size_t(out_w) * size_t(out_h));
  std::vector<uint32_t> rows(out.size());
  gl.ReadPixels(0, 0, out_w, out_h, GL_BGRA, GL_UNSIGNED_BYTE, rows.data());
  for (int r = 0; r < out_h; ++r)  // OpenGL's rows go upwards
    std::memcpy(&out[size_t(r) * size_t(out_w)], &rows[size_t(out_h - 1 - r) * size_t(out_w)], size_t(out_w) * 4);
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  return true;
}

namespace {
uint64_t palette_hash(const uint32_t palette[256]) {
  uint64_t k = 0xcbf29ce484222325ull;
  for (int i = 0; i < 256; ++i) k = (k ^ (palette[i] & 0xffffffu)) * 0x100000001b3ull;
  return k;
}
}  // namespace

void GlView::present_chart(const uint32_t* rgb, const astro::ChartScene& chart, const std::vector<uint32_t>& over,
                           const uint32_t palette[256], const ChartOptions& o, const sprite::Layers* station) {
  int w = 0, h = 0;
  drawable_size(window_, w, h);
  int x, y, pw, ph;
  fit(w, h, x, y, pw, ph);
  const int tw = o.full_resolution ? pw : 640, th = o.full_resolution ? ph : 480;
  bool ok = pw > 0 && ph > 0;
  if (ok) {
    int samples = std::max(1, o.samples);
    while (!(ok = target(tw, th, samples)) && samples > 1) samples /= 2;
  }
  if (!ok) {
    if (station) return present_layers(*station,palette);
    present(rgb, 640, 480, nullptr, palette);
    return;
  }
  palette_key_ = palette_hash(palette);
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
  if (station && !station->scenes.empty() && station->scenes[0].sw > chart.x1-chart.x0+1) {
    // Reposition sector symbols, preserving their sizes and text. The same
    // transform is inverted by the station's input map.
    astro::ChartScene wide;
    wide.x1=chart.x0+station->scenes[0].sw-1;
    wide.depth_range=chart.depth_range;
    wide.pics=chart.pics;
    wide.items=chart.items;
    wide.pixels=chart.pixels;
    const float scale=float(station->scenes[0].sw)/float(chart.x1-chart.x0+1);
    auto project=[&](float x){return chart.x0+(x-chart.x0)*scale;};
    using Item=astro::ChartItem;
    for(auto& item:wide.items) {
      if(item.kind==Item::Pixels) {
        if(!item.ix1) continue;
        int x=int(wide.pixels[item.ix0].first%640);
        int dx=int(std::round(project(float(x))))-x;
        for(int k=0;k<item.ix1;++k) {
          auto& idx=wide.pixels[item.ix0+k].first;
          int dest=int(idx%640)+dx;
          idx=idx/640*640+std::clamp(dest,0,639);
        }
        continue;
      }
      float half=item.kind==Item::Picture?item.x1*.5f:0;
      item.x0=project(item.x0+half)-half;
      item.ix0=int(std::round(project(float(item.ix0)+half)-half));
      if(item.kind==Item::Line) {
        item.x1=project(item.x1);
        item.ix1=int(std::round(project(float(item.ix1))));
      }
    }
    draw_chart(rgb,wide,{},palette,o,tw,th);
  } else draw_chart(rgb, chart, over, palette, o, tw, th);
  show_target(tw, th,station,palette);
}

bool GlView::capture_chart(const uint32_t* rgb, const astro::ChartScene& chart, const std::vector<uint32_t>& over,
                           const uint32_t palette[256], const ChartOptions& o, int out_w, int out_h,
                           std::vector<uint32_t>& out) {
  if (!target(out_w, out_h, std::max(1, o.samples))) return false;
  palette_key_ = palette_hash(palette);
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
  draw_chart(rgb, chart, over, palette, o, out_w, out_h);
  return read_target(out_w, out_h, out);
}

void GlView::set_overlay(const uint32_t* argb, int width, int height) {
  if (!argb || width <= 0 || height <= 0) {
    overlay_.clear();
    overlay_w_ = overlay_h_ = 0;
    return;
  }
  overlay_.assign(argb, argb + std::size_t(width) * std::size_t(height));
  overlay_w_ = width;
  overlay_h_ = height;
  overlay_new_ = true;
}

bool GlView::kept(std::vector<uint32_t>& out, int& width, int& height) {
  if (kept_.empty()) return false;
  out.swap(kept_);
  kept_.clear();
  width = kept_w_;
  height = kept_h_;
  return true;
}

void GlView::draw_overlay(int x, int y, int w, int h) {
  struct Keep {  // (tests) the window's picture as it will be shown
    GlView& v;
    ~Keep() {
      if (!v.keep_next_) return;
      v.keep_next_ = false;
      int ww = 0, wh = 0;
      drawable_size(v.window_, ww, wh);
      std::vector<uint32_t> rows(std::size_t(ww) * std::size_t(wh));
      gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
      gl.ReadPixels(0, 0, ww, wh, GL_BGRA, GL_UNSIGNED_BYTE, rows.data());
      v.kept_.resize(rows.size());
      for (int r = 0; r < wh; ++r)
        std::memcpy(&v.kept_[std::size_t(r) * std::size_t(ww)], &rows[std::size_t(wh - 1 - r) * std::size_t(ww)], std::size_t(ww) * 4);
      v.kept_w_ = ww;
      v.kept_h_ = wh;
    }
  } keep{*this};
  if (overlay_.empty() || w <= 0 || h <= 0) return;
  gl.ActiveTexture(GL_TEXTURE0);
  if (!overlay_tex_ || overlay_tex_w_ != overlay_w_ || overlay_tex_h_ != overlay_h_) {
    if (overlay_tex_) gl.DeleteTextures(1, &overlay_tex_);
    overlay_tex_ = make_texture(GL_RGBA8, overlay_w_, overlay_h_, GL_BGRA, GL_UNSIGNED_BYTE, GL_LINEAR);
    overlay_tex_w_ = overlay_w_;
    overlay_tex_h_ = overlay_h_;
    overlay_new_ = true;
  }
  gl.BindTexture(GL_TEXTURE_2D, overlay_tex_);
  if (overlay_new_) {
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, overlay_w_, overlay_h_, GL_BGRA, GL_UNSIGNED_BYTE, overlay_.data());
    overlay_new_ = false;
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  gl.Viewport(x, y, w, h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_DEPTH_TEST);
  gl.Enable(GL_BLEND);
  gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  gl.UseProgram(panel_prog_);
  gl.BindVertexArray(quad_vao_);
  gl.DrawArrays(GL_TRIANGLES, 0, 6);
  gl.Disable(GL_BLEND);
  gl.BindVertexArray(0);
}

void GlView::draw_screen(const uint32_t* rgb, int w, int h) {
  gl.Viewport(0, 0, w, h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_BLEND);
  gl.Disable(GL_DEPTH_TEST);
  gl.ClearColor(0, 0, 0, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  gl.ActiveTexture(GL_TEXTURE0);
  if (!screen_tex_ || screen_w_ != 640 || screen_h_ != 480) {
    if (screen_tex_) gl.DeleteTextures(1, &screen_tex_);
    screen_tex_ = make_texture(GL_RGBA8, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);
    screen_w_ = 640;
    screen_h_ = 480;
  }
  gl.BindTexture(GL_TEXTURE_2D, screen_tex_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, rgb);
  draw_upscaled(screen_prog_);
}

void GlView::draw_pixels(const uint32_t* rgb, const std::vector<uint32_t>& pixels) {
  if (upscaling_) {
    if (pixels.empty()) return;
    over_rgb_.assign(640 * 480, 0);
    for (uint32_t i : pixels)
      if (i < 640u * 480u) over_rgb_[i] = rgb[i] | 0xff000000u;
    draw_over();
    return;
  }
  chart_vertices_.clear();
  for (uint32_t i : pixels) {
    if (i >= 640u * 480u) continue;
    const float r = float((rgb[i] >> 16) & 255) / 255.0f, g = float((rgb[i] >> 8) & 255) / 255.0f, b = float(rgb[i] & 255) / 255.0f;
    const float x0 = float(i % 640), y0 = float(i / 640), x1 = x0 + 1, y1 = y0 + 1;
    const float c[6][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y0}, {x1, y1}, {x0, y1}};
    for (const auto& v : c) chart_vertices_.push_back({v[0], v[1], r, g, b, 0, 0, 0, 0, 0, 0, 0, 0});
  }
  if (chart_vertices_.empty()) return;
  gl.UseProgram(chart_prog_);
  gl.BindVertexArray(chart_vao_);
  gl.BindBuffer(GL_ARRAY_BUFFER, chart_vbo_);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(chart_vertices_.size() * sizeof(ChartVertex)), chart_vertices_.data(), GL_STREAM_DRAW);
  gl.DrawArrays(GL_TRIANGLES, 0, GLsizei(chart_vertices_.size()));
  gl.BindVertexArray(0);
}

// The planet as a sphere over the game's picture: its 120 x 120 window cleared to colour 0x80 (what
// the original leaves round the disc), the sphere, then what was drawn over it (the pointer).
void GlView::draw_planet(const uint32_t* rgb, const astro::PlanetScene& ps, const std::vector<uint32_t>& over,
                         const uint32_t palette[256], const ChartOptions& o, int w, int h) {
  ++frame_no_;
  draw_screen(rgb, w, h);
  const float s = float(w) / 640.0f;
  auto wx = [&](int x) { return int(std::lround(double(x) * w / 640.0)); };
  auto wy = [&](int y) { return int(std::lround(double(y) * h / 480.0)); };
  gl.Enable(GL_SCISSOR_TEST);
  gl.Scissor(wx(ps.x0), h - wy(ps.y0 + 120), wx(ps.x0 + 120) - wx(ps.x0), wy(ps.y0 + 120) - wy(ps.y0));
  const uint32_t bg = palette[0x80];
  gl.ClearColor(float((bg >> 16) & 255) / 255.0f, float((bg >> 8) & 255) / 255.0f, float(bg & 255) / 255.0f, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  const bool air = !o.snap && o.planet_air && ps.air;
  const int m = air ? 5 : 0;  // the air's glow reaches past the picture's square
  gl.Scissor(wx(ps.x0 - m), h - wy(ps.y0 + 120 + m), wx(ps.x0 + 120 + m) - wx(ps.x0 - m), wy(ps.y0 + 120 + m) - wy(ps.y0 - m));
  if (ps.picture && ps.picture->map.size() >= 256 * 168) {
    const unsigned id = picture_texture(0x3c6ef372fe94f82bull ^ (uint64_t(uint32_t(ps.picture->type)) << 32) ^ uint64_t(uint32_t(ps.picture->seed)),
                                        ps.picture->map.data(), 256, 168, -1, palette_key_, palette);
    if (id) {
      const bool smooth = !o.snap && o.filtered;
      gl.ActiveTexture(GL_TEXTURE5);
      gl.BindTexture(GL_TEXTURE_2D, id);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
      if (max_anisotropy_ > 0) gl.TexParameterf(GL_TEXTURE_2D, 0x84FE, smooth ? std::min(16.0f, max_anisotropy_) : 1.0f);
      gl.ActiveTexture(GL_TEXTURE0);
      gl.UseProgram(planet_prog_);
      gl.Uniform2f(gl.GetUniformLocation(planet_prog_, "centre"), float(ps.x0 + 60), float(ps.y0 + 60));
      gl.Uniform1f(gl.GetUniformLocation(planet_prog_, "scale"), s);
      gl.Uniform1f(gl.GetUniformLocation(planet_prog_, "turn"), o.snap ? float(ps.turn & 255) : float(ps.turn_exact));
      gl.Uniform1i(gl.GetUniformLocation(planet_prog_, "snap"), o.snap ? 1 : 0);
      gl.Uniform1i(gl.GetUniformLocation(planet_prog_, "sunlight"), !o.snap && o.planet_light ? 1 : 0);
      gl.Uniform1i(gl.GetUniformLocation(planet_prog_, "relief"), !o.snap && o.planet_light && o.planet_relief ? 1 : 0);
      gl.Uniform1i(gl.GetUniformLocation(planet_prog_, "air"), air ? 1 : 0);
      chart_vertices_.clear();
      const float x0 = float(ps.x0 - m), y0 = float(ps.y0 - m), x1 = float(ps.x0 + 120 + m), y1 = float(ps.y0 + 120 + m);
      const float c[6][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y0}, {x1, y1}, {x0, y1}};
      for (const auto& v : c) chart_vertices_.push_back({v[0], v[1], 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
      gl.BindVertexArray(chart_vao_);
      gl.BindBuffer(GL_ARRAY_BUFFER, chart_vbo_);
      gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(chart_vertices_.size() * sizeof(ChartVertex)), chart_vertices_.data(), GL_STREAM_DRAW);
      gl.Enable(GL_BLEND);
      gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      gl.DrawArrays(GL_TRIANGLES, 0, 6);
      gl.Disable(GL_BLEND);
    }
  }
  draw_pixels(rgb, over);
  gl.Disable(GL_SCISSOR_TEST);
  gl.BindVertexArray(0);
}

void GlView::present_planet(const uint32_t* rgb, const astro::PlanetScene& planet, const std::vector<uint32_t>& over,
                            const uint32_t palette[256], const ChartOptions& o, const sprite::Layers* station) {
  int w = 0, h = 0;
  drawable_size(window_, w, h);
  int x, y, pw, ph;
  fit(w, h, x, y, pw, ph);
  const int tw = o.full_resolution ? pw : 640, th = o.full_resolution ? ph : 480;
  bool ok = pw > 0 && ph > 0;
  if (ok) {
    int samples = std::max(1, o.samples);
    while (!(ok = target(tw, th, samples)) && samples > 1) samples /= 2;
  }
  if (!ok) {
    if (station) return present_layers(*station,palette);
    present(rgb, 640, 480, nullptr, palette);
    return;
  }
  palette_key_ = palette_hash(palette);
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
  draw_planet(rgb, planet, over, palette, o, tw, th);
  show_target(tw, th,station,palette);
}

bool GlView::capture_planet(const uint32_t* rgb, const astro::PlanetScene& planet, const std::vector<uint32_t>& over,
                            const uint32_t palette[256], const ChartOptions& o, int out_w, int out_h,
                            std::vector<uint32_t>& out) {
  if (!target(out_w, out_h, std::max(1, o.samples))) return false;
  palette_key_ = palette_hash(palette);
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fb_);
  draw_planet(rgb, planet, over, palette, o, out_w, out_h);
  return read_target(out_w, out_h, out);
}

void GlView::to_game(float wx, float wy, float& gx, float& gy) const {
  int w = 0, h = 0;
  SDL_GetWindowSize(window_, &w, &h);
  int pw = 0, ph = 0;
  SDL_GetWindowSizeInPixels(window_, &pw, &ph);
  const auto view = sprite::Layout::fit(visible_width(window_, pw), ph);
  gx = w > 0 ? view.game_x(wx * float(pw) / float(w)) : 0;
  gy = h > 0 ? view.game_y(wy * float(ph) / float(h)) : 0;
}


// ---- New weapon effects --------------------------------------------------------------------------------

GlView::FxKind GlView::fx_kind(const std::string& model) {
  if (model == "phaser.3dv") return kFxPhaser;
  if (model == "photon.3dv") return kFxTorpedo;
  if (model.rfind("shield", 0) == 0) return kFxShield;  // shield.3dv, shield_1.3dv .. shield_9.3dv
  return kFxNone;
}

// The colour a weapon's picture shows: its bright pixels averaged, brightest channel 1.
std::array<float, 3> GlView::fx_colour(const space::CapturedTexture& t, const uint32_t palette[256]) {
  const uint64_t key = t.hash ^ (uint64_t(palette[1]) << 32) ^ palette[255];
  if (const auto it = fx_colours_.find(key); it != fx_colours_.end()) return it->second;
  double sum[3] = {0, 0, 0}, weight = 0;
  for (const uint8_t i : t.pixels) {
    if (!i) continue;
    const uint32_t c = palette[i];
    const double r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    const double l = (r + g + b) / 765.0, k = l * l * l;
    sum[0] += r * k, sum[1] += g * k, sum[2] += b * k, weight += k;
  }
  std::array<float, 3> out = {1.0f, 0.55f, 0.2f};
  if (weight > 0) {
    const double m = std::max({sum[0], sum[1], sum[2], 1e-6});
    out = {float(sum[0] / m), float(sum[1] / m), float(sum[2] / m)};
  }
  if (fx_colours_.size() > 512) fx_colours_.clear();
  fx_colours_[key] = out;
  return out;
}

namespace {
using V3 = std::array<float, 3>;
V3 sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 add(const V3& a, const V3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 mul(const V3& a, float k) { return {a[0] * k, a[1] * k, a[2] * k}; }
float dot3(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float len3(const V3& a) { return std::sqrt(dot3(a, a)); }
V3 cross3(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
V3 norm3(const V3& a) {
  const float l = len3(a);
  return l > 1e-6f ? mul(a, 1.0f / l) : V3{0, 0, 1};
}
// row vectors, as the original: view = p · R + origin
V3 to_view(const space::CapturedObject& ob, const V3& p) {
  V3 v;
  for (int i = 0; i < 3; ++i) v[i] = p[0] * ob.rotation[i] + p[1] * ob.rotation[3 + i] + p[2] * ob.rotation[6 + i] + ob.origin[i];
  return v;
}
V3 to_model(const space::CapturedObject& ob, const V3& v) {  // (R is a turn: its inverse is its transpose)
  const V3 d = sub(v, {ob.origin[0], ob.origin[1], ob.origin[2]});
  return {dot3(d, {ob.rotation[0], ob.rotation[1], ob.rotation[2]}), dot3(d, {ob.rotation[3], ob.rotation[4], ob.rotation[5]}),
          dot3(d, {ob.rotation[6], ob.rotation[7], ob.rotation[8]})};
}
V3 turn_to_view(const space::CapturedObject& ob, const V3& d) {
  V3 v;
  for (int i = 0; i < 3; ++i) v[i] = d[0] * ob.rotation[i] + d[1] * ob.rotation[3 + i] + d[2] * ob.rotation[6 + i];
  return v;
}
float extent_radius(const space::CapturedObject& ob) {
  float r = 0;
  for (int i = 0; i < 3; ++i) r = std::max({r, std::fabs(ob.extent_min[i]), std::fabs(ob.extent_max[i])});
  return r;
}
}  // namespace

void GlView::build_effects(const space::CapturedFrame& f, const uint32_t palette[256], const SceneOptions& o,
                           const std::vector<char>& replaced, std::vector<char>& hidden, int w, float offx, float offy) {
  fx_vertices_.clear();
  fx_phaser_drawn = false;
  fx_ranges_.assign(f.views.size(), {0, 0});
  hidden.assign(f.objects.size(), 0);
  if (!o.weapon_effects) {  // (tests: the original's effects, for comparison)
    if (fx_torpedo_shot || fx_shield_shot)
      for (const auto& ob : f.objects)
        if ((fx_torpedo_shot && fx_kind(ob.model) == kFxTorpedo) || (fx_shield_shot && fx_kind(ob.model) == kFxShield)) fx_phaser_drawn = true;
    return;
  }
  const double now = double(SDL_GetTicks());
  const float seconds = float(std::fmod(now / 1000.0, 1000.0));
  const SceneMap& M = scene_map_;
  std::vector<FxKind> kind(f.objects.size(), kFxNone);
  for (std::size_t i = 0; i < f.objects.size(); ++i) {
    kind[i] = fx_kind(f.objects[i].model);
    hidden[i] = kind[i] != kFxNone;
    if ((fx_torpedo_shot && kind[i] == kFxTorpedo) || (fx_shield_shot && kind[i] == kFxShield)) fx_phaser_drawn = true;
  }
  // each object's first polygon (the beam's tip, the pictures' colours)
  std::vector<int> first_polygon(f.objects.size(), -1);
  for (std::size_t k = 0; k < f.polygons.size(); ++k) {
    const int ob = f.polygons[k].object;
    if (ob >= 0 && std::size_t(ob) < first_polygon.size() && first_polygon[std::size_t(ob)] < 0 && f.polygons[k].count >= 3)
      first_polygon[std::size_t(ob)] = int(k);
  }
  auto colour_of = [&](std::size_t ob, V3 fallback) {
    const int k = first_polygon[ob];
    if (k < 0) return fallback;
    const space::CapturedPolygon& p = f.polygons[std::size_t(k)];
    if (p.texture >= 0 && std::size_t(p.texture) < f.textures.size()) return fx_colour(f.textures[std::size_t(p.texture)], palette);
    const uint32_t c = palette[p.colour];
    const V3 rgb{float((c >> 16) & 255) / 255.0f, float((c >> 8) & 255) / 255.0f, float(c & 255) / 255.0f};
    const float m = std::max({rgb[0], rgb[1], rgb[2], 1e-3f});
    return mul(rgb, 1.0f / m);
  };

  for (int vi = 0; vi < int(f.views.size()); ++vi) {
    const space::CapturedView& v = f.views[std::size_t(vi)];
    const int first = int(fx_vertices_.size());
    // view space -> the target's clip space, as the scene's polygons (not snapped)
    const float cxo = float(v.cx + v.ox) + offx, cyo = float(v.cy + v.oy) + offy;
    auto vertex = [&](const V3& p, float u, float t, const V3& c, float strength, const float* pp, const float* qq,
                      float mode) {
      FxVertex fv{};
      const float z = p[2];
      float px = (p[0] * float(v.kx) + cxo * z) / 320.0f - z;
      float py = z - (p[1] * float(v.ky) + cyo * z) / 240.0f;
      fv.clip[0] = M.ax * px + M.bx * z;
      fv.clip[1] = M.ay * py + M.by * z;
      fv.clip[2] = z - 2.0f;
      fv.clip[3] = z;
      fv.near_z = 1.0f / z;
      fv.uv[0] = u, fv.uv[1] = t;
      fv.colour[0] = c[0], fv.colour[1] = c[1], fv.colour[2] = c[2], fv.colour[3] = strength;
      for (int k = 0; k < 4; ++k) fv.p[k] = pp ? pp[k] : 0, fv.q[k] = qq ? qq[k] : 0;
      fv.mode = mode;
      return fv;
    };
    // units across one pixel of the target at depth z
    const float px_scale = float(v.kx) * M.ax * float(w) / 640.0f;
    auto pixel_units = [&](float z) { return z / std::max(px_scale, 1e-3f); };
    auto quad = [&](const FxVertex& a, const FxVertex& b, const FxVertex& c, const FxVertex& d) {
      fx_vertices_.insert(fx_vertices_.end(), {a, b, c, a, c, d});
    };
    constexpr float kNear = 8.0f;  // (nothing nearer than this is drawn: it would be behind the camera)
    // a beam or trail segment from a to b, half widths wa, wb
    auto strip = [&](V3 a, V3 b, float wa, float wb, float ta, float tb, const V3& c, float strength,
                     const float* pp, float mode) {
      if (a[2] < kNear && b[2] < kNear) return;
      if (a[2] < kNear || b[2] < kNear) {  // the part in front of the camera
        const float k = (kNear - a[2]) / (b[2] - a[2]);
        const V3 cut = add(a, mul(sub(b, a), k));
        const float wc = std::min(wa + (wb - wa) * k, pixel_units(kNear) * 4.5f), tc = ta + (tb - ta) * k;  // (thin there)
        if (a[2] < kNear) a = cut, wa = wc, ta = tc;
        else b = cut, wb = wc, tb = tc;
      }
      const V3 d = sub(b, a);
      const V3 side = norm3(cross3(d, add(a, mul(d, 0.5f))));
      if (len3(d) < 1e-3f) return;
      quad(vertex(sub(a, mul(side, wa)), -1, ta, c, strength, pp, nullptr, mode),
           vertex(add(a, mul(side, wa)), 1, ta, c, strength, pp, nullptr, mode),
           vertex(add(b, mul(side, wb)), 1, tb, c, strength, pp, nullptr, mode),
           vertex(sub(b, mul(side, wb)), -1, tb, c, strength, pp, nullptr, mode));
    };
    auto point = [&](const V3& at, float radius, const V3& c, float strength, float rays, float turn, float core = 0.07f,
                     float mode = 1) {
      if (at[2] < kNear + radius) return;
      const float pp[4] = {rays, turn, core, 0};
      quad(vertex(add(at, {-radius, -radius, 0}), -1, -1, c, strength, pp, nullptr, mode),
           vertex(add(at, {radius, -radius, 0}), 1, -1, c, strength, pp, nullptr, mode),
           vertex(add(at, {radius, radius, 0}), 1, 1, c, strength, pp, nullptr, mode),
           vertex(add(at, {-radius, radius, 0}), -1, 1, c, strength, pp, nullptr, mode));
    };

    struct Torp { V3 at, c; float seed, radius; };
    std::vector<Torp> torps;
    for (std::size_t i = 0; i < f.objects.size(); ++i) {
      const space::CapturedObject& ob = f.objects[i];
      if (ob.view != vi || kind[i] == kFxNone) continue;
      const V3 at{ob.origin[0], ob.origin[1], ob.origin[2]};
      if (kind[i] == kFxPhaser) {
        // The original: three crossed triangles from the emitter (the object's place) to the tip (the hit
        // point, or the target's middle); the same span, from the new model's nearest phaser array if the
        // firing ship has one.
        const int k = first_polygon[i];
        if (k < 0 || f.polygons[std::size_t(k)].count < 3) continue;
        const space::CapturedCorner& tip = f.corners[std::size_t(f.polygons[std::size_t(k)].first + 1)];
        const V3 to{tip.x, tip.y, tip.z};
        V3 from = at;
        if (o.models) {
          float best = 1e30f;
          int ship = -1;
          for (std::size_t s2 = 0; s2 < f.objects.size(); ++s2) {
            if (!replaced.size() || s2 >= replaced.size() || !replaced[s2] || f.objects[s2].view != vi) continue;
            const float d = len3(sub(at, {f.objects[s2].origin[0], f.objects[s2].origin[1], f.objects[s2].origin[2]}));
            if (d < 0.8f * extent_radius(f.objects[s2]) && d < best) best = d, ship = int(s2);
          }
          if (ship >= 0) {
            best = 1e30f;
            for (const auto& ap : o.models->attachment_points(f.objects[std::size_t(ship)], "Phaser")) {
              const V3 a{ap[0], ap[1], ap[2]};
              const float d = len3(sub(a, to));
              if (d < best) best = d, from = a;
            }
          }
        }
        fx_phaser_drawn = true;
        FxBeam& b = fx_beams_[ob.address];
        if (now - b.last_ms > 600) b.first_ms = now;  // a new shot
        b.last_ms = now;
        const float rise = 0.45f + 0.55f * float(std::clamp((now - b.first_ms) / 70.0, 0.0, 1.0));
        const V3 c = colour_of(i, {1.0f, 0.45f, 0.1f});
        const float length = len3(sub(to, from));
        const float wa = std::max(13.0f, pixel_units(std::max(from[2], 8.0f)) * 4.5f), wb = std::max(13.0f, pixel_units(std::max(to[2], 8.0f)) * 4.5f);
        const float pp[4] = {0.22f, float(ob.address % 97), length, 0};
        strip(from, to, wa, wb, 0, 1, c, rise, pp, 0);
        point(from, std::max(20.0f, pixel_units(from[2]) * 7.0f), c, 0.8f * rise, 0.5f, seconds * 2.0f);
        point(to, std::clamp(22.0f, pixel_units(to[2]) * 8.0f, pixel_units(to[2]) * 28.0f), c, 0.75f * rise, 0.8f, -seconds * 3.0f);
      } else if (kind[i] == kFxTorpedo) {
        // The original: a picture facing the camera. New: a red star (see kFxFs, mode 4), its colour the
        // torpedo picture's, deepened.
        V3 c = colour_of(i, {1.0f, 0.2f, 0.1f});
        const float lo = std::min({c[0], c[1], c[2]});
        for (float& ch : c) ch = std::clamp((ch - lo * 0.7f) / (1.0f - lo * 0.7f + 1e-3f), 0.0f, 1.0f);
        // (torpedoes share one object: each one's seed is its place in the frame's list, steady as it flies)
        int slot = 0;
        for (std::size_t k = 0; k < i; ++k) slot += f.objects[k].view == vi && kind[k] == kFxTorpedo;
        const float seed = float(slot % 11) * 1.37f + 0.5f;
        // (on the screen 60 to 180 pixels across, so one near the camera does not fill the view; drawn
        // below, after torpedoes on top of each other are put together)
        torps.push_back({at, c, seed, std::clamp(150.0f, pixel_units(at[2]) * 30.0f, pixel_units(at[2]) * 90.0f)});
      } else if (kind[i] == kFxShield) {
        // The original: a dome patch on the ship's shield, toward the attacker, lit by SHIELD.LBM while the
        // hit lasts. Its axis (model z) points out of the ship; the ship lies behind it along that axis.
        const V3 axis = norm3({ob.rotation[6], ob.rotation[7], ob.rotation[8]});
        int ship = -1;
        float best = 1e30f;
        for (std::size_t s2 = 0; s2 < f.objects.size(); ++s2) {
          const space::CapturedObject& so = f.objects[s2];
          if (so.view != vi || kind[s2] != kFxNone) continue;
          const V3 u = sub(at, {so.origin[0], so.origin[1], so.origin[2]});
          const float t = dot3(u, axis);
          if (t <= 0) continue;
          const float off = len3(sub(u, mul(axis, t)));
          if (off < 0.25f * t + 60.0f && off < best) best = off, ship = int(s2);
        }
        if (ship < 0) continue;
        const space::CapturedObject& so = f.objects[std::size_t(ship)];
        V3 centre, radius;
        for (int a = 0; a < 3; ++a) centre[std::size_t(a)] = 0.5f * (so.extent_min[a] + so.extent_max[a]);
        const float big = std::max({so.extent_max[0] - so.extent_min[0], so.extent_max[1] - so.extent_min[1],
                                    so.extent_max[2] - so.extent_min[2]}) * 0.5f;
        for (int a = 0; a < 3; ++a)
          radius[std::size_t(a)] = std::max(0.5f * (so.extent_max[a] - so.extent_min[a]) * 1.18f, big * 0.42f);
        const V3 m = sub(to_model(so, at), centre);
        FxShieldHit& h = fx_shields_[ob.address];
        if (now - h.last_ms > 300 || h.ship != so.address) h.start_ms = now, h.saturation = -1;  // a new hit
        h.last_ms = now;
        h.ship = so.address;
        const V3 dir = norm3({m[0] / radius[0], m[1] / radius[1], m[2] / radius[2]});
        std::copy(dir.begin(), dir.end(), h.dir);
        // The shield picture animates (a white flash, then sparkles fading): one colour for the whole hit,
        // the most saturated its frames show (blue-cyan on the Enterprise, green on the Romulan Warbird).
        const V3 c = colour_of(i, {0.45f, 0.7f, 1.0f});
        const float hi = std::max({c[0], c[1], c[2]}), lo = std::min({c[0], c[1], c[2]});
        const float sat = hi > 0 ? (hi - lo) / hi : 0;
        if (sat > h.saturation) {
          h.saturation = sat;
          std::copy(c.begin(), c.end(), h.colour);
        }
      }
    }
    // Torpedoes: the game fires them in a close stream, so just after launch several lie on top of each
    // other; those whose centres are closer on the screen than a third of a star's size show as one star
    // (a little brighter), not a pile of stars with a dozen spikes.
    std::vector<char> merged(torps.size(), 0);
    for (std::size_t k = 0; k < torps.size(); ++k) {
      if (merged[k]) continue;
      int together = 1;
      for (std::size_t m = k + 1; m < torps.size(); ++m) {
        if (merged[m]) continue;
        const float zk = torps[k].at[2], zm = torps[m].at[2];
        if (zk < kNear || zm < kNear) continue;
        const float dx = torps[k].at[0] / zk - torps[m].at[0] / zm, dy = torps[k].at[1] / zk - torps[m].at[1] / zm;
        const float apart = std::sqrt(dx * dx + dy * dy) * zk;  // (units at the first one's depth)
        if (apart < torps[k].radius / 3.0f) merged[m] = 1, ++together;
      }
      const Torp& t = torps[k];
      point(t.at, t.radius, t.c, std::min(1.0f + 0.12f * float(together - 1), 1.35f), t.seed, 0, 0, 4);
    }
    // Shield hits: the bubble around each ship hit, drawn as long as its light lasts (a little past the
    // original's picture, which ends at once), following the ship.
    for (auto& [address, h] : fx_shields_) {
      const float age = float((now - h.start_ms) / 1000.0);
      if (age > 0.9f) continue;
      const space::CapturedObject* so = nullptr;
      for (const auto& ob2 : f.objects)
        if (ob2.address == h.ship && ob2.view == vi && fx_kind(ob2.model) == kFxNone) so = &ob2;
      if (!so) continue;
      V3 centre, radius;
      const float big = std::max({so->extent_max[0] - so->extent_min[0], so->extent_max[1] - so->extent_min[1],
                                  so->extent_max[2] - so->extent_min[2]}) * 0.5f;
      for (int a = 0; a < 3; ++a) {
        centre[std::size_t(a)] = 0.5f * (so->extent_min[a] + so->extent_max[a]);
        radius[std::size_t(a)] = std::max(0.5f * (so->extent_max[a] - so->extent_min[a]) * 1.18f, big * 0.42f);
      }
      const float pp[4] = {h.dir[0], h.dir[1], h.dir[2], age};
      const V3 c{h.colour[0], h.colour[1], h.colour[2]};
      constexpr int kLon = 40, kLat = 24;
      std::vector<FxVertex> ring;
      auto shell = [&](int a, int b) {  // a corner of the bubble: longitude a, latitude b
        const float lon = 6.2831853f * float(a) / kLon, lat = 3.14159265f * float(b) / kLat;
        const V3 l{std::sin(lat) * std::cos(lon), std::cos(lat), std::sin(lat) * std::sin(lon)};
        const V3 pm{centre[0] + l[0] * radius[0], centre[1] + l[1] * radius[1], centre[2] + l[2] * radius[2]};
        const V3 pv = to_view(*so, pm);
        const V3 n = norm3(turn_to_view(*so, {l[0] / radius[0], l[1] / radius[1], l[2] / radius[2]}));
        const float facing = std::fabs(dot3(n, norm3(mul(pv, -1.0f))));
        const float qq[4] = {l[0], l[1], l[2], 0};
        FxVertex fv = vertex(pv, facing, 0, c, 1.0f, pp, qq, 3);
        return std::make_pair(fv, pv[2]);
      };
      for (int b = 0; b < kLat; ++b)
        for (int a = 0; a < kLon; ++a) {
          const auto p00 = shell(a, b), p10 = shell(a + 1, b), p11 = shell(a + 1, b + 1), p01 = shell(a, b + 1);
          if (p00.second < kNear || p10.second < kNear || p11.second < kNear || p01.second < kNear) continue;
          quad(p00.first, p10.first, p11.first, p01.first);
        }
    }
    fx_ranges_[std::size_t(vi)] = {first, int(fx_vertices_.size()) - first};
  }
  // forget what has ended
  for (auto it = fx_beams_.begin(); it != fx_beams_.end();) it = now - it->second.last_ms > 2000 ? fx_beams_.erase(it) : std::next(it);
  for (auto it = fx_shields_.begin(); it != fx_shields_.end();) it = now - it->second.start_ms > 3000 && now - it->second.last_ms > 1000 ? fx_shields_.erase(it) : std::next(it);
}

void GlView::draw_effects(const space::CapturedFrame& f, int w, int h) {
  if (fx_vertices_.empty() || !fx_prog_) return;
  gl.UseProgram(fx_prog_);
  gl.Uniform1f(gl.GetUniformLocation(fx_prog_, "time"), float(std::fmod(double(SDL_GetTicks()) / 1000.0, 1000.0)));
  gl.Uniform1i(gl.GetUniformLocation(fx_prog_, "glow"), target_glow_ ? 1 : 0);
  gl.BindVertexArray(fx_vao_);
  gl.BindBuffer(GL_ARRAY_BUFFER, fx_vbo_);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(fx_vertices_.size() * sizeof(FxVertex)), fx_vertices_.data(), GL_STREAM_DRAW);
  if (target_glow_) {
    const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    gl.DrawBuffers(2, both);
  }
  gl.Enable(GL_BLEND);
  gl.BlendFunc(GL_ONE, GL_ONE);  // light added
  gl.Enable(GL_DEPTH_TEST);
  gl.DepthFunc(GL_GREATER);
  gl.DepthMask(GL_FALSE);
  gl.Disable(GL_CULL_FACE);
  gl.Enable(GL_SCISSOR_TEST);
  for (std::size_t vi = 0; vi < f.views.size() && vi < fx_ranges_.size(); ++vi) {
    if (fx_ranges_[vi].second <= 0) continue;
    int box[4];
    scene_view_box(f.views[vi], w, h, box);
    if (box[2] <= 0 || box[3] <= 0) continue;
    gl.Scissor(box[0], box[1], box[2], box[3]);
    gl.DrawArrays(GL_TRIANGLES, fx_ranges_[vi].first, fx_ranges_[vi].second);
  }
  gl.DepthMask(GL_TRUE);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_BLEND);
  gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  gl.BindVertexArray(0);
}

}  // namespace afu::platform
