// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include "model_renderer.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <functional>

namespace afu::platform {

using enhance::Mat4;
using enhance::Quat;
using enhance::Vec3;

namespace {

#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef GL_TIME_ELAPSED
#define GL_TIME_ELAPSED 0x88BF
#endif
#ifndef GL_TEXTURE_CUBE_MAP
#define GL_TEXTURE_CUBE_MAP 0x8513
#define GL_TEXTURE_CUBE_MAP_POSITIVE_X 0x8515
#endif
#ifndef GL_TEXTURE_CUBE_MAP_SEAMLESS
#define GL_TEXTURE_CUBE_MAP_SEAMLESS 0x884F
#endif
#ifndef GL_TEXTURE_WRAP_R
#define GL_TEXTURE_WRAP_R 0x8072
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY
#define GL_TEXTURE_MAX_ANISOTROPY 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY 0x84FF
#endif

// The OpenGL functions this renderer uses (its own table: GlView's is private to gl_view.cpp).
struct Gl {
#define AFU_GL(ret, name, args) using name##_t = ret(APIENTRY*) args; name##_t name = nullptr;
  AFU_GL(GLenum, GetError, ())
  AFU_GL(void, Viewport, (GLint, GLint, GLsizei, GLsizei))
  AFU_GL(void, Scissor, (GLint, GLint, GLsizei, GLsizei))
  AFU_GL(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))
  AFU_GL(void, ClearDepth, (GLdouble))
  AFU_GL(void, Clear, (GLbitfield))
  AFU_GL(void, Enable, (GLenum))
  AFU_GL(void, Disable, (GLenum))
  AFU_GL(GLboolean, IsEnabled, (GLenum))
  AFU_GL(void, DepthFunc, (GLenum))
  AFU_GL(void, DepthMask, (GLboolean))
  AFU_GL(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))
  AFU_GL(void, BlendFunc, (GLenum, GLenum))
  AFU_GL(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum))
  AFU_GL(void, CullFace, (GLenum))
  AFU_GL(void, FrontFace, (GLenum))
  AFU_GL(void, PolygonMode, (GLenum, GLenum))
  AFU_GL(void, PolygonOffset, (GLfloat, GLfloat))
  AFU_GL(void, GetIntegerv, (GLenum, GLint*))
  AFU_GL(void, GetBooleanv, (GLenum, GLboolean*))
  AFU_GL(void, GetFloatv, (GLenum, GLfloat*))
  AFU_GL(void, GenTextures, (GLsizei, GLuint*))
  AFU_GL(void, DeleteTextures, (GLsizei, const GLuint*))
  AFU_GL(void, BindTexture, (GLenum, GLuint))
  AFU_GL(void, ActiveTexture, (GLenum))
  AFU_GL(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))
  AFU_GL(void, TexParameteri, (GLenum, GLenum, GLint))
  AFU_GL(void, TexParameterf, (GLenum, GLenum, GLfloat))
  AFU_GL(void, TexParameterfv, (GLenum, GLenum, const GLfloat*))
  AFU_GL(void, PixelStorei, (GLenum, GLint))
  AFU_GL(void, GenerateMipmap, (GLenum))
  AFU_GL(GLuint, CreateShader, (GLenum))
  AFU_GL(void, DeleteShader, (GLuint))
  AFU_GL(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))
  AFU_GL(void, CompileShader, (GLuint))
  AFU_GL(void, GetShaderiv, (GLuint, GLenum, GLint*))
  AFU_GL(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))
  AFU_GL(GLuint, CreateProgram, ())
  AFU_GL(void, DeleteProgram, (GLuint))
  AFU_GL(void, AttachShader, (GLuint, GLuint))
  AFU_GL(void, BindAttribLocation, (GLuint, GLuint, const GLchar*))
  AFU_GL(void, LinkProgram, (GLuint))
  AFU_GL(void, GetProgramiv, (GLuint, GLenum, GLint*))
  AFU_GL(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))
  AFU_GL(void, UseProgram, (GLuint))
  AFU_GL(GLint, GetUniformLocation, (GLuint, const GLchar*))
  AFU_GL(void, Uniform1i, (GLint, GLint))
  AFU_GL(void, Uniform1f, (GLint, GLfloat))
  AFU_GL(void, Uniform2f, (GLint, GLfloat, GLfloat))
  AFU_GL(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat))
  AFU_GL(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))
  AFU_GL(void, Uniform4i, (GLint, GLint, GLint, GLint, GLint))
  AFU_GL(void, Uniform3fv, (GLint, GLsizei, const GLfloat*))
  AFU_GL(void, Uniform1fv, (GLint, GLsizei, const GLfloat*))
  AFU_GL(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat*))
  AFU_GL(void, UniformMatrix3fv, (GLint, GLsizei, GLboolean, const GLfloat*))
  AFU_GL(void, GenVertexArrays, (GLsizei, GLuint*))
  AFU_GL(void, DeleteVertexArrays, (GLsizei, const GLuint*))
  AFU_GL(void, BindVertexArray, (GLuint))
  AFU_GL(void, GenBuffers, (GLsizei, GLuint*))
  AFU_GL(void, DeleteBuffers, (GLsizei, const GLuint*))
  AFU_GL(void, BindBuffer, (GLenum, GLuint))
  AFU_GL(void, BufferData, (GLenum, GLsizeiptr, const void*, GLenum))
  AFU_GL(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void*))
  AFU_GL(void, VertexAttrib4f, (GLuint, GLfloat, GLfloat, GLfloat, GLfloat))
  AFU_GL(void, EnableVertexAttribArray, (GLuint))
  AFU_GL(void, DisableVertexAttribArray, (GLuint))
  AFU_GL(void, DrawArrays, (GLenum, GLint, GLsizei))
  AFU_GL(void, DrawElements, (GLenum, GLsizei, GLenum, const void*))
  AFU_GL(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))
  AFU_GL(void, GenFramebuffers, (GLsizei, GLuint*))
  AFU_GL(void, DeleteFramebuffers, (GLsizei, const GLuint*))
  AFU_GL(void, BindFramebuffer, (GLenum, GLuint))
  AFU_GL(void, GenRenderbuffers, (GLsizei, GLuint*))
  AFU_GL(void, DeleteRenderbuffers, (GLsizei, const GLuint*))
  AFU_GL(void, BindRenderbuffer, (GLenum, GLuint))
  AFU_GL(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))
  AFU_GL(void, RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))
  AFU_GL(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))
  AFU_GL(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))
  AFU_GL(GLenum, CheckFramebufferStatus, (GLenum))
  AFU_GL(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))
  AFU_GL(void, DrawBuffer, (GLenum))
  AFU_GL(void, ReadBuffer, (GLenum))
  // optional (timer queries)
  AFU_GL(void, GenQueries, (GLsizei, GLuint*))
  AFU_GL(void, DeleteQueries, (GLsizei, const GLuint*))
  AFU_GL(void, BeginQuery, (GLenum, GLuint))
  AFU_GL(void, EndQuery, (GLenum))
  AFU_GL(void, GetQueryObjectiv, (GLuint, GLenum, GLint*))
  AFU_GL(void, GetQueryObjectui64v, (GLuint, GLenum, std::uint64_t*))
#undef AFU_GL
};
Gl gl;

template <typename T>
bool load_one(T& fn, const char* name, bool required, std::string& missing) {
  fn = reinterpret_cast<T>(SDL_GL_GetProcAddress(name));
  if (!fn && required) { missing = name; return false; }
  return true;
}

bool load_gl(std::string& missing) {
#define R(name) if (!load_one(gl.name, "gl" #name, true, missing)) return false;
#define O(name) load_one(gl.name, "gl" #name, false, missing);
  R(GetError) R(Viewport) R(Scissor) R(ClearColor) R(ClearDepth) R(Clear) R(Enable) R(Disable) R(IsEnabled) R(DepthFunc)
  R(DepthMask) R(ColorMask) R(BlendFunc) R(BlendFuncSeparate) R(CullFace) R(FrontFace) R(PolygonMode) R(PolygonOffset)
  R(GetIntegerv) R(GetBooleanv) R(GetFloatv) R(GenTextures) R(DeleteTextures) R(BindTexture) R(ActiveTexture) R(TexImage2D) R(TexParameteri)
  R(TexParameterf) R(TexParameterfv) R(PixelStorei) R(GenerateMipmap) R(CreateShader) R(DeleteShader) R(ShaderSource)
  R(CompileShader) R(GetShaderiv) R(GetShaderInfoLog) R(CreateProgram) R(DeleteProgram) R(AttachShader) R(BindAttribLocation)
  R(LinkProgram) R(GetProgramiv) R(GetProgramInfoLog) R(UseProgram) R(GetUniformLocation) R(Uniform1i) R(Uniform1f) R(Uniform2f)
  R(Uniform3f) R(Uniform4f) R(Uniform4i) R(Uniform3fv) R(Uniform1fv) R(UniformMatrix4fv) R(UniformMatrix3fv) R(GenVertexArrays)
  R(DeleteVertexArrays) R(BindVertexArray) R(GenBuffers) R(DeleteBuffers) R(BindBuffer) R(BufferData) R(VertexAttribPointer)
  R(VertexAttrib4f) R(EnableVertexAttribArray) R(DisableVertexAttribArray) R(DrawArrays) R(DrawElements) R(ReadPixels)
  R(GenFramebuffers) R(DeleteFramebuffers) R(BindFramebuffer) R(GenRenderbuffers) R(DeleteRenderbuffers) R(BindRenderbuffer)
  R(RenderbufferStorage) R(RenderbufferStorageMultisample) R(FramebufferRenderbuffer) R(FramebufferTexture2D)
  R(CheckFramebufferStatus) R(BlitFramebuffer) R(DrawBuffer) R(ReadBuffer)
  O(GenQueries) O(DeleteQueries) O(BeginQuery) O(EndQuery) O(GetQueryObjectiv) O(GetQueryObjectui64v)
#undef R
#undef O
  return true;
}

// ---------------------------------------------------------------------------------------------
// Shaders
// ---------------------------------------------------------------------------------------------

const char* kCommon = R"(
vec3 to_srgb(vec3 c) {
  c = clamp(c, 0.0, 1.0);
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}
vec3 tone_aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
vec3 tone_neutral(vec3 c) {  // Khronos PBR Neutral
  float x = min(c.r, min(c.g, c.b));
  float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
  c -= offset;
  float peak = max(c.r, max(c.g, c.b));
  const float start = 0.76, desat = 0.15;
  if (peak < start) return c;
  float d = 1.0 - start;
  float np = 1.0 - d * d / (peak + d - start);
  c *= np / peak;
  float g = 1.0 - 1.0 / (desat * (peak - np) + 1.0);
  return mix(c, vec3(np), g);
}
vec3 tone(vec3 c, int mode) {
  if (mode == 0) return tone_aces(c);
  if (mode == 1) return c / (1.0 + c);
  if (mode == 2) return tone_neutral(c);
  return clamp(c, 0.0, 1.0);
}
)";

const char* kModelVs = R"(
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_nrm;
layout(location = 2) in vec4 a_tan;
layout(location = 3) in vec2 a_uv0;
layout(location = 4) in vec2 a_uv1;
layout(location = 5) in vec4 a_col;
uniform mat4 u_model, u_view, u_proj, u_light_vp;
uniform mat3 u_nmat;
uniform float u_tan_sign;
out vec3 v_wpos;
out vec3 v_nrm;
out vec4 v_tan;
out vec2 v_uv0;
out vec2 v_uv1;
out vec4 v_col;
out vec4 v_shadow;
out float v_ahead;
void main() {
  vec4 w = u_model * vec4(a_pos, 1.0);
  v_wpos = w.xyz;
  v_nrm = u_nmat * a_nrm;
  v_tan = vec4(u_nmat * a_tan.xyz, a_tan.w * u_tan_sign);
  v_uv0 = a_uv0;
  v_uv1 = a_uv1;
  v_col = a_col;
  v_shadow = u_light_vp * w;
  vec4 vp = u_view * w;
  v_ahead = -vp.z;
  gl_Position = u_proj * vp;
})";

const char* kModelFs = R"(
uniform sampler2D t_base, t_mr, t_nrm, t_occ, t_emis;
uniform sampler2DShadow t_shadow;
uniform vec4 m_base;
uniform float m_metal, m_rough, m_nscale, m_occ, m_cutoff;
uniform vec3 m_emis;            // emissive colour x strength x group level (linear, may exceed 1)
uniform int m_has;              // 1 base, 2 metal-rough, 4 normal, 8 occlusion, 16 emission
uniform ivec4 m_uv;             // texture coordinate set of base, metal-rough, normal, occlusion
uniform int m_uv_emis;
uniform int m_alpha;            // 0 opaque, 1 mask, 2 blend
uniform bool m_unlit;
uniform vec3 u_eye;
uniform int u_ndir;             // directional lights (the first casts the shadows)
uniform vec3 u_dir[4];          // towards each light
uniform vec3 u_dcol[4];
uniform bool u_shadow;
uniform float u_shadow_texel;
uniform float u_shadow_soft;     // width of the shadow's edge (1: three texels)
uniform int u_npoint;
uniform vec3 u_ppos[8];
uniform vec3 u_pcol[8];
uniform float u_prange[8];
uniform vec3 u_sky, u_ground;
uniform bool u_envlight;
// the surroundings as a picture (the generated sky): ambient light from its spherical harmonics (made
// to average 1, times u_amb) and reflections from its blurred levels; u_env_rot turns the scene's
// directions into the sky's
uniform bool u_has_env;
uniform samplerCube t_env;
uniform mat3 u_env_rot;
uniform vec3 u_sh[9];
uniform vec3 u_amb;
uniform float u_env_gain;
uniform float u_env_lod;
uniform int u_out;              // 0 HDR (linear), 1 tone mapped here (tactical)
uniform int u_tonemap;
uniform float u_exposure;
uniform float u_glint;          // (tactical glow) reflected light above this glows too
uniform bool u_game_depth;
uniform float u_depth_scale;
uniform int u_debug;
uniform vec3 u_lodcol;
in vec3 v_wpos;
in vec3 v_nrm;
in vec4 v_tan;
in vec2 v_uv0;
in vec2 v_uv1;
in vec4 v_col;
in vec4 v_shadow;
in float v_ahead;
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_glow;   // (tactical) the light before tone mapping, for the glow
const float PI = 3.14159265;

vec2 uvset(int s) { return s == 1 ? v_uv1 : v_uv0; }

float shadow_at(vec3 n, vec3 l) {
  if (!u_shadow) return 1.0;
  vec3 p = v_shadow.xyz / v_shadow.w * 0.5 + 0.5;
  if (p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0 || p.z > 1.0) return 1.0;
  float bias = u_shadow_texel * (1.5 + 3.0 * (1.0 - clamp(dot(n, l), 0.0, 1.0)));
  float s = 0.0;
  if (u_shadow_soft > 1.0) {
    // a wide, smooth edge: light that grazes the hull stretches the map's steps into long teeth
    float sum = 0.0;
    for (int y = -3; y <= 3; ++y)
      for (int x = -3; x <= 3; ++x) {
        float w = (4.0 - abs(float(x))) * (4.0 - abs(float(y)));
        s += w * texture(t_shadow, vec3(p.xy + vec2(x, y) * u_shadow_texel * u_shadow_soft, p.z - bias));
        sum += w;
      }
    return s / sum;
  }
  for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x) s += texture(t_shadow, vec3(p.xy + vec2(x, y) * u_shadow_texel, p.z - bias));
  return s / 9.0;
}

float d_ggx(float nh, float a) {
  float a2 = a * a;
  float d = nh * nh * (a2 - 1.0) + 1.0;
  return a2 / (PI * d * d);
}
float v_smith(float nv, float nl, float a) {
  float a2 = a * a;
  float gv = nl * sqrt(nv * nv * (1.0 - a2) + a2);
  float gl = nv * sqrt(nl * nl * (1.0 - a2) + a2);
  return 0.5 / max(gv + gl, 1e-5);
}
// (vh can round to just above 1 where the light comes from right behind the camera: pow of a negative number is
// not a number, and the bloom would spread that one pixel into a white spot)
vec3 f_schlick(vec3 f0, float vh) { return f0 + (1.0 - f0) * pow(clamp(1.0 - vh, 0.0, 1.0), 5.0); }

vec3 light(vec3 n, vec3 v, vec3 l, vec3 radiance, vec3 base, float metal, float rough) {
  float nl = max(dot(n, l), 0.0);
  if (nl <= 0.0) return vec3(0.0);
  vec3 h = normalize(l + v);
  float nv = max(dot(n, v), 1e-4), nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);
  float a = max(rough * rough, 0.002);
  vec3 f0 = mix(vec3(0.04), base, metal);
  vec3 F = f_schlick(f0, vh);
  vec3 spec = F * d_ggx(nh, a) * v_smith(nv, nl, a);
  vec3 diff = (1.0 - F) * (1.0 - metal) * base / PI;
  return (diff + spec) * radiance * nl;
}

// the surroundings for reflections: a dim sky above, darker below (space: mostly black)
vec3 env(vec3 r, float rough) {
  vec3 c = mix(u_ground, u_sky, smoothstep(-0.3, 0.6, r.y));
  return mix(c, 0.5 * (u_sky + u_ground), rough);
}
vec3 sh_irradiance(vec3 n) {  // Ramamoorthi & Hanrahan, the cosine lobe folded in
  const float c1 = 0.429043, c2 = 0.511664, c3 = 0.743125, c4 = 0.886227, c5 = 0.247708;
  return c1 * u_sh[8] * (n.x * n.x - n.y * n.y) + c3 * u_sh[6] * n.z * n.z + c4 * u_sh[0] - c5 * u_sh[6] +
         2.0 * c1 * (u_sh[4] * n.x * n.y + u_sh[7] * n.x * n.z + u_sh[5] * n.y * n.z) +
         2.0 * c2 * (u_sh[3] * n.x + u_sh[1] * n.y + u_sh[2] * n.z);
}
vec2 env_brdf(float nv, float rough) {  // Karis' analytic fit
  vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022), c1 = vec4(1.0, 0.0425, 1.04, -0.04);
  vec4 r = rough * c0 + c1;
  float a004 = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
  return vec2(-1.04, 1.04) * a004 + r.zw;
}

void main() {
  vec4 base = m_base * v_col;
  if ((m_has & 1) != 0) base *= texture(t_base, uvset(m_uv.x));
  if (m_alpha == 1 && base.a < m_cutoff) discard;
  float metal = m_metal, rough = m_rough;
  if ((m_has & 2) != 0) { vec4 mr = texture(t_mr, uvset(m_uv.y)); rough *= mr.g; metal *= mr.b; }
  rough = clamp(rough, 0.03, 1.0);
  metal = clamp(metal, 0.0, 1.0);
  vec3 n = normalize(v_nrm);
  if (!gl_FrontFacing) n = -n;
  if ((m_has & 4) != 0 && dot(v_tan.xyz, v_tan.xyz) > 1e-8) {
    vec3 t = normalize(v_tan.xyz - n * dot(n, v_tan.xyz));
    vec3 b = cross(n, t) * (v_tan.w < 0.0 ? -1.0 : 1.0);
    vec3 tn = texture(t_nrm, uvset(m_uv.z)).xyz * 2.0 - 1.0;
    tn.xy *= m_nscale;
    n = normalize(mat3(t, b, n) * tn);
  }
  // specular anti-aliasing (Kaplanyan & Hoffman): where the normal changes within a pixel, the surface is
  // treated as rougher, so fine panel detail and curved edges do not glitter
  {
    vec3 dx = dFdx(n), dy = dFdy(n);
    float variance = 0.25 * (dot(dx, dx) + dot(dy, dy));
    float a2 = rough * rough * rough * rough + min(2.0 * variance, 0.18);
    rough = clamp(sqrt(sqrt(a2)), 0.03, 1.0);
  }
  float ao = 1.0;
  if ((m_has & 8) != 0) ao = 1.0 + m_occ * (texture(t_occ, uvset(m_uv.w)).r - 1.0);
  vec3 emis = m_emis;
  if ((m_has & 16) != 0) emis *= texture(t_emis, uvset(m_uv_emis)).rgb;

  vec3 v = normalize(u_eye - v_wpos);
  vec3 c = vec3(0.0);
  if (m_unlit) c = base.rgb;
  else {
    for (int i = 0; i < u_ndir; ++i) {
      vec3 l = light(n, v, u_dir[i], u_dcol[i], base.rgb, metal, rough);
      c += i == 0 ? l * shadow_at(n, u_dir[i]) : l;
    }
    for (int i = 0; i < u_npoint; ++i) {
      vec3 d = u_ppos[i] - v_wpos;
      float dist2 = max(dot(d, d), 1e-4);
      float att = 1.0 / dist2;
      if (u_prange[i] > 0.0) { float k = clamp(1.0 - pow(sqrt(dist2) / u_prange[i], 4.0), 0.0, 1.0); att *= k * k; }
      c += light(n, v, d * inversesqrt(dist2), u_pcol[i] * att, base.rgb, metal, rough);
    }
    if (u_envlight) {
      float nv = max(dot(n, v), 1e-4);
      vec3 f0 = mix(vec3(0.04), base.rgb, metal);
      vec2 ab = env_brdf(nv, rough);
      vec3 irr, refl;
      if (u_has_env) {
        irr = u_amb * max(sh_irradiance(u_env_rot * n), vec3(0.0));
        refl = textureLod(t_env, u_env_rot * reflect(-v, n), rough * u_env_lod).rgb * u_env_gain;
      } else {
        irr = mix(u_ground, u_sky, n.y * 0.5 + 0.5);
        refl = env(reflect(-v, n), rough);
      }
      c += (irr * base.rgb * (1.0 - metal) + refl * (f0 * ab.x + ab.y)) * ao;
    }
  }
  c += emis;

  if (u_debug == 1) c = base.rgb;
  else if (u_debug == 2) c = n * 0.5 + 0.5;
  else if (u_debug == 3) c = vec3(rough);
  else if (u_debug == 4) c = vec3(metal);
  else if (u_debug == 5) c = vec3(ao);
  else if (u_debug == 6) c = emis;
  else if (u_debug == 7) c = u_lodcol * (0.35 + 0.65 * max(dot(n, normalize(vec3(0.3, 0.8, 0.5))), 0.0));
  bool raw = u_debug >= 1 && u_debug <= 5;

  float alpha = m_alpha == 2 ? base.a : 1.0;
  // the glow: what the surface gives off, and only the brightest glints of reflected light
  o_glow = vec4(raw ? vec3(0.0) : (max(emis, 0.0) + max(c - emis - vec3(u_glint), 0.0)) * u_exposure, alpha);
  if (u_out == 1) {
    vec3 o = raw ? c : tone(c * u_exposure, u_tonemap);
    o_col = vec4(to_srgb(o), alpha);
  } else {
    // HDR target: debug views of plain values are shown as they are (inverse of the exposure)
    o_col = vec4(raw ? c / max(u_exposure, 1e-4) : c, alpha);
  }
  if (u_game_depth) gl_FragDepth = clamp(u_depth_scale / max(v_ahead, 1e-3), 0.0, 1.0);
  else gl_FragDepth = gl_FragCoord.z;
})";

const char* kShadowVs = R"(
layout(location = 0) in vec3 a_pos;
uniform mat4 u_mvp;
void main() { gl_Position = u_mvp * vec4(a_pos, 1.0); })";
const char* kShadowFs = R"(
void main() {})";

const char* kFullVs = R"(
out vec2 v_uv;
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  v_uv = p;
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
})";

const char* kPrefilterFs = R"(
uniform sampler2D u_src;
uniform vec2 u_texel;
uniform float u_threshold;
in vec2 v_uv;
out vec4 o_col;
void main() {
  vec3 c = 0.25 * (texture(u_src, v_uv + u_texel * vec2(-1, -1)).rgb + texture(u_src, v_uv + u_texel * vec2(1, -1)).rgb +
                   texture(u_src, v_uv + u_texel * vec2(-1, 1)).rgb + texture(u_src, v_uv + u_texel * vec2(1, 1)).rgb);
  c = min(c, vec3(64.0));  // one hot pixel must not flood the picture
  float b = max(c.r, max(c.g, c.b));
  float knee = u_threshold * 0.5;
  float soft = clamp(b - u_threshold + knee, 0.0, 2.0 * knee);
  soft = soft * soft / (4.0 * knee + 1e-4);
  float w = max(soft, b - u_threshold) / max(b, 1e-4);
  o_col = vec4(c * w, 1.0);
})";

const char* kDownFs = R"(
uniform sampler2D u_src;
uniform vec2 u_texel;
in vec2 v_uv;
out vec4 o_col;
vec3 s(vec2 o) { return texture(u_src, v_uv + o * u_texel).rgb; }
void main() {  // 13 taps (Jimenez 2014)
  vec3 a = s(vec2(-2, -2)), b = s(vec2(0, -2)), c = s(vec2(2, -2));
  vec3 d = s(vec2(-1, -1)), e = s(vec2(1, -1));
  vec3 f = s(vec2(-2, 0)), g = s(vec2(0, 0)), h = s(vec2(2, 0));
  vec3 i = s(vec2(-1, 1)), j = s(vec2(1, 1));
  vec3 k = s(vec2(-2, 2)), l = s(vec2(0, 2)), m = s(vec2(2, 2));
  vec3 o = (d + e + i + j) * 0.125 + (a + b + g + f) * 0.03125 + (b + c + h + g) * 0.03125 + (f + g + l + k) * 0.03125 + (g + h + m + l) * 0.03125;
  o_col = vec4(o, 1.0);
})";

const char* kUpFs = R"(
uniform sampler2D u_src;
uniform vec2 u_texel;
in vec2 v_uv;
out vec4 o_col;
vec3 s(vec2 o) { return texture(u_src, v_uv + o * u_texel).rgb; }
void main() {  // 3x3 tent, added to the larger level
  vec3 o = s(vec2(-1, -1)) + 2.0 * s(vec2(0, -1)) + s(vec2(1, -1)) + 2.0 * s(vec2(-1, 0)) + 4.0 * s(vec2(0, 0)) + 2.0 * s(vec2(1, 0)) +
           s(vec2(-1, 1)) + 2.0 * s(vec2(0, 1)) + s(vec2(1, 1));
  o_col = vec4(o / 16.0, 1.0);
})";

const char* kCompositeFs = R"(
uniform sampler2D u_scene, u_bloom_tex;
uniform bool u_has_bloom;
uniform float u_bloom;
uniform float u_exposure;
uniform int u_tonemap;
uniform float u_fade, u_flash;
in vec2 v_uv;
out vec4 o_col;
void main() {
  vec3 c = texture(u_scene, v_uv).rgb;
  if (u_has_bloom) c += texture(u_bloom_tex, v_uv).rgb * u_bloom;
  c = tone(max(c, 0.0) * u_exposure, u_tonemap);
  c = mix(c, vec3(0.0), clamp(u_fade, 0.0, 1.0));
  c = mix(c, vec3(1.0), clamp(u_flash, 0.0, 1.0));
  // (half a step of noise, so that dark, slow gradients do not show as bands; pure black and white stay pure)
  float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
  c = to_srgb(c);
  o_col = vec4(c + n / 255.0 * step(0.5 / 255.0, max(c.r, max(c.g, c.b))), 1.0);
})";

const char* kStarVs = R"(
layout(location = 0) in vec3 a_dir;
layout(location = 1) in vec4 a_col;   // colour x brightness, w: 0 head / 1 tail of a streak
uniform mat4 u_view, u_proj;
uniform float u_warp;
uniform float u_size;
uniform float u_bright;
out vec3 v_col;
flat out float v_point;
void main() {
  vec3 d = mat3(u_view) * a_dir;
  if (a_col.w > 0.5) d = normalize(mix(d, vec3(0.0, 0.0, -1.0), clamp(u_warp, 0.0, 1.0) * 0.45));
  vec4 p = u_proj * vec4(d, 1.0);
  p.z = p.w * 0.99999;
  gl_Position = p;
  float b = max(a_col.r, max(a_col.g, a_col.b));
  gl_PointSize = clamp(u_size * (0.8 + 1.6 * sqrt(b)), 1.0, 8.0);
  v_col = a_col.w > 0.5 ? vec3(0.0) : a_col.rgb * u_bright;  // streaks fade towards their tails
  v_point = u_warp > 0.0 ? 0.0 : 1.0;
})";
const char* kStarFs = R"(
in vec3 v_col;
flat in float v_point;
out vec4 o_col;
uniform bool u_lines;
uniform bool u_ldr;             // into a tone-mapped picture (combat): tone mapped here
uniform float u_exposure;
void main() {
  float k = 1.0;
  if (!u_lines) {
    vec2 q = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(q, q);
    if (r2 > 1.0) discard;
    k = exp(-r2 * 3.0);
  }
  o_col = u_ldr ? vec4(to_srgb(tone_aces(v_col * k * u_exposure)), 1.0) : vec4(v_col * k, 1.0);
})";
// Drifting stars: each is six corners of a capsule from its place now to its place when the shutter opened.
const char* kDriftVs = R"(
layout(location = 0) in vec3 a_at;      // place in the box, 0..1
layout(location = 1) in vec4 a_col;     // colour x brightness, w: which corner
uniform mat4 u_view, u_open_view, u_proj;
uniform vec3 u_place;                   // (eye + travel) / depth, wrapped
uniform vec3 u_back;                    // how far both moved while the shutter was open, metres
uniform float u_depth, u_bright;
uniform vec2 u_px;                      // the picture's size in pixels
flat out vec3 v_col;
flat out float v_len, v_r;
out vec2 v_at;                          // pixels along and across the streak
void main() {
  vec3 q = fract(a_at - u_place) - 0.5;
  float far = length(q) * 2.0;
  vec3 now = mat3(u_view) * (q * u_depth), then = mat3(u_open_view) * (q * u_depth + u_back);
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  v_col = vec3(0.0); v_len = 0.0; v_r = 1.0; v_at = vec2(0.0);
  float fade = smoothstep(1.0, 0.75, far) * smoothstep(0.015, 0.06, far);
  if (now.z > -1.0 || then.z > -1.0 || fade <= 0.0) return;
  vec4 c0 = u_proj * vec4(now, 1.0), c1 = u_proj * vec4(then, 1.0);
  vec2 p0 = c0.xy / c0.w * 0.5 * u_px, p1 = c1.xy / c1.w * 0.5 * u_px;
  vec2 d = p1 - p0;
  float len = length(d);
  vec2 along = len > 1e-3 ? d / len : vec2(1.0, 0.0);
  float b = max(a_col.r, max(a_col.g, a_col.b));
  float r = u_px.y / 1080.0 * (1.1 + 1.1 * sqrt(b)) * (1.35 - 0.6 * far);
  float dim = min(1.0, r / 1.0);        // thinner than a pixel: dimmer instead
  r = max(r, 1.0);
  int k = int(a_col.w + 0.5);
  float e = (k == 1 || k == 2 || k == 4) ? 1.0 : 0.0, side = (k == 2 || k == 4 || k == 5) ? 1.0 : -1.0;
  float pad = r * 1.6;
  v_at = vec2(e * len + (e * 2.0 - 1.0) * pad, side * pad);
  vec2 p = p0 + along * v_at.x + vec2(-along.y, along.x) * v_at.y;
  gl_Position = vec4(p / (0.5 * u_px), 0.99999, 1.0);
  v_len = len; v_r = r;
  // a streak spreads the star's light along its length (not fully: it should still be seen)
  v_col = a_col.rgb * u_bright * fade * dim * (1.6 - far) * pow(r / (r + 0.5 * len), 0.6);
})";
const char* kDriftFs = R"(
flat in vec3 v_col;
flat in float v_len, v_r;
in vec2 v_at;
out vec4 o_col;
void main() {
  vec2 d = vec2(v_at.x - clamp(v_at.x, 0.0, v_len), v_at.y) / v_r;
  o_col = vec4(v_col * exp(-dot(d, d) * 2.2), 1.0);
})";

// A burst of light: a hot core, a soft halo and tapering spikes.
const char* kFlareVs = R"(
uniform vec4 u_centre;                  // clip space
uniform vec2 u_reach;                   // half the quad, parts of the picture's height
uniform float u_aspect;
out vec2 v_p;
void main() {
  vec2 c = vec2((gl_VertexID & 1) * 2 - 1, (gl_VertexID >> 1) * 2 - 1);
  v_p = c * u_reach;
  vec3 at = u_centre.xyz / u_centre.w;
  gl_Position = vec4(at.xy + v_p * 2.0 * vec2(1.0 / u_aspect, 1.0), at.z, 1.0);
})";
const char* kFlareFs = R"(
in vec2 v_p;
out vec4 o_col;
uniform vec3 u_colour;
uniform float u_size, u_vertical, u_horizontal;
uniform bool u_beam;
float spike(float along, float across, float reach, float width) {
  float t = 1.0 - clamp(abs(along) / max(reach, 1e-4), 0.0, 1.0);
  float w = width * (0.12 + 0.88 * t * t);
  return t * t * exp(-across * across / (w * w));
}
// the burst of the television titles: a white shaft, wide at the middle, in a coloured haze with a fan of faint rays
const vec4 kRays[8] = vec4[](vec4(3.30, 0.045, 0.30, 1.0), vec4(3.46, 0.060, 0.36, 1.2), vec4(3.66, 0.050, 0.30, 0.9),  // angle, width,
                             vec4(3.92, 0.070, 0.20, 0.6), vec4(2.04, 0.035, 0.34, 0.9), vec4(2.27, 0.045, 0.22, 0.5),  // length, strength
                             vec4(6.05, 0.060, 0.24, 0.7), vec4(1.02, 0.050, 0.20, 0.5));
vec3 beam() {
  float t = clamp(abs(v_p.y) / max(u_vertical, 1e-4), 0.0, 1.0), r = length(v_p), fade = (1.0 - t) * (1.0 - t);
  float w = u_size * (0.30 + 1.05 * exp(-t * 4.0));
  float core = 3.2 * exp(-v_p.x * v_p.x / (w * w)) * (1.0 - t) * (0.25 + 0.75 * exp(-t * 2.2)) + 1.6 * exp(-r * r / (u_size * u_size * 2.6));
  core += 1.1 * exp(-v_p.y * v_p.y / (u_size * u_size * 0.22)) * exp(-abs(v_p.x) / max(u_horizontal * 0.20, 1e-4));
  float haze = 0.62 * exp(-v_p.x * v_p.x / (w * w * 7.0)) * fade + 0.34 * exp(-r / (u_size * 3.6));
  float a = atan(v_p.y, v_p.x);
  if (a < 0.0) a += 6.2831853;
  for (int i = 0; i < 8; ++i) {
    float d = (a - kRays[i].x) / (kRays[i].y * 1.7);
    haze += 0.13 * kRays[i].w * exp(-d * d) * exp(-r / (kRays[i].z * u_vertical)) * smoothstep(0.0, u_size * 2.0, r);
  }
  vec2 edge = smoothstep(vec2(1.0), vec2(0.7), abs(v_p) / vec2(max(max(u_horizontal, u_size * 10.0), u_vertical), max(u_vertical, u_size * 10.0)));
  float most = max(u_colour.r, max(u_colour.g, u_colour.b));
  return (u_colour * haze + mix(u_colour, vec3(most), 0.75) * core) * edge.x * edge.y;
}
void main() {
  if (u_beam) { o_col = vec4(beam(), 1.0); return; }
  float r2 = dot(v_p, v_p) / (u_size * u_size);
  float k = 3.0 * exp(-r2) + 0.30 / (1.0 + r2) * exp(-r2 * 0.05);
  k += 1.6 * spike(v_p.y, v_p.x, u_vertical, u_size * 0.42);
  k += 1.0 * spike(v_p.x, v_p.y, u_horizontal, u_size * 0.30);
  vec2 q = vec2(v_p.x + v_p.y, v_p.y - v_p.x) * 0.70711;
  float ray = min(u_vertical, u_horizontal) * 0.7;
  k += 0.12 * (spike(q.x, q.y, ray, u_size * 0.16) + spike(q.y, q.x, ray, u_size * 0.16));
  o_col = vec4(u_colour * k, 1.0);
})";


// The generated sky behind the stars (a cube map): each pixel's direction from the inverse of the
// projection and the view's turn; into a tone-mapped picture.
const char* kSkyFs = R"(
uniform samplerCube u_cube;
uniform mat4 u_inv;             // inverse(projection x view turn)
uniform vec2 u_vp_size;
uniform vec2 u_vp_origin;
uniform float u_gain;
uniform float u_exposure;
out vec4 o_col;
void main() {
  vec2 ndc = (gl_FragCoord.xy - u_vp_origin) / u_vp_size * 2.0 - 1.0;
  vec4 p = u_inv * vec4(ndc, -1.0, 1.0);
  vec3 d = normalize(p.xyz / p.w);
  vec3 c = texture(u_cube, d).rgb * u_gain;
  o_col = vec4(to_srgb(tone_aces(c * u_exposure)), 1.0);
})";

// Glow added onto a tone-mapped picture: the blurred bright light, tone mapped.
const char* kGlowAddFs = R"(
uniform sampler2D u_src;
uniform float u_strength;
in vec2 v_uv;
out vec4 o_col;
void main() {
  vec3 c = texture(u_src, v_uv).rgb * u_strength;
  o_col = vec4(to_srgb(tone_aces(c)), 1.0);
})";

const char* kPlanetVs = R"(
layout(location = 0) in vec3 a_pos;
layout(location = 3) in vec2 a_uv;
uniform mat4 u_model, u_view, u_proj;
out vec3 v_wpos;
out vec3 v_nrm;
out vec2 v_uv;
void main() {
  vec4 w = u_model * vec4(a_pos, 1.0);
  v_wpos = w.xyz;
  v_nrm = normalize(mat3(u_model) * a_pos);
  v_uv = a_uv;
  gl_Position = u_proj * u_view * w;
})";
const char* kPlanetFs = R"(
uniform sampler2D u_tex;
uniform bool u_has_tex;
uniform vec3 u_colour, u_atmo, u_eye, u_sun_dir, u_sun_col;
uniform float u_night;
uniform bool u_air;            // the atmosphere shell
uniform bool u_ldr;
uniform int u_tonemap;
uniform float u_exposure;
in vec3 v_wpos;
in vec3 v_nrm;
in vec2 v_uv;
out vec4 o_col;
void main() {
  vec3 n = normalize(v_nrm);
  vec3 v = normalize(u_eye - v_wpos);
  float day = dot(n, u_sun_dir);
  vec3 c;
  float a = 1.0;
  if (u_air) {
    float rim = pow(1.0 - clamp(abs(dot(n, v)), 0.0, 1.0), 2.5);
    float lit = smoothstep(-0.3, 0.35, day);
    c = u_atmo * u_sun_col * rim * lit * 0.6;
    a = 0.0;  // added
  } else {
    vec3 albedo = u_has_tex ? texture(u_tex, v_uv).rgb : u_colour;
    float l = max(day, 0.0);
    c = albedo / 3.14159265 * (u_sun_col * l + vec3(u_night));  // Lambert, as the models
    float limb = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 3.0);
    c += u_atmo * u_sun_col * limb * smoothstep(-0.2, 0.4, day) * 0.25;
  }
  if (u_ldr) c = to_srgb(tone(c * u_exposure, u_tonemap));
  o_col = vec4(c, a);
})";

const char* kLineVs = R"(
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec4 a_col;
uniform mat4 u_vp;
out vec4 v_col;
void main() { v_col = a_col; gl_Position = u_vp * vec4(a_pos, 1.0); })";
const char* kLineFs = R"(
in vec4 v_col;
out vec4 o_col;
void main() { o_col = v_col; })";

const char* k2dVs = R"(
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_col;
uniform vec2 u_size;
out vec2 v_uv;
out vec4 v_col;
void main() {
  v_uv = a_uv;
  v_col = a_col;
  gl_Position = vec4(a_pos.x / u_size.x * 2.0 - 1.0, 1.0 - a_pos.y / u_size.y * 2.0, 0.0, 1.0);
})";
const char* k2dFs = R"(
uniform sampler2D u_tex;
uniform bool u_rgba;
uniform bool u_plain;
in vec2 v_uv;
in vec4 v_col;
out vec4 o_col;
void main() {
  if (u_plain) { o_col = v_col; return; }
  vec4 t = texture(u_tex, v_uv);
  o_col = u_rgba ? t * v_col : vec4(v_col.rgb, v_col.a * t.r);
})";

// Backdrops (Enhancements/Backdrops/*.glsl) are written against this: noise, a star field and a ray-sphere test.
// Each defines vec3 backdrop(vec2 p, vec3 dir): the linear colour at p (halves of the picture's height from the
// middle, y up), seen along dir.
const char* kBackdropHead = R"(
uniform vec2 u_size;            // the picture in pixels
uniform float u_progress;       // the scene's "progress"
uniform vec3 u_eye;             // the camera
uniform mat3 u_view;            // its right, up and forward
uniform float u_zoom;           // 1 / tan(half the vertical field of view)
uniform vec3 u_sun;             // the way to the sun
uniform float u_opacity;
out vec4 o_col;
float cover = 1.0;              // a shader may lower it where the stars behind should show
#define PI 3.14159265
float h1(vec3 p) {
  p = fract(p * .1031);
  p += dot(p, p.zyx + 31.32);
  return fract((p.x + p.y) * p.z);
}
vec3 h3(vec3 p) {
  p = fract(p * vec3(.1031, .1030, .0973));
  p += dot(p, p.yxz + 33.33);
  return fract((p.xxy + p.yxx) * p.zyx);
}
float n3(vec3 x) {
  vec3 i = floor(x), f = fract(x);
  f = f * f * f * (f * (f * 6. - 15.) + 10.);
  return mix(mix(mix(h1(i), h1(i + vec3(1, 0, 0)), f.x), mix(h1(i + vec3(0, 1, 0)), h1(i + vec3(1, 1, 0)), f.x), f.y),
             mix(mix(h1(i + vec3(0, 0, 1)), h1(i + vec3(1, 0, 1)), f.x),
                 mix(h1(i + vec3(0, 1, 1)), h1(i + vec3(1, 1, 1)), f.x), f.y),
             f.z);
}
const mat3 Q = mat3(0., .8, .6, -.8, .36, -.48, -.6, -.48, .64);
float fbm(vec3 p, int o) {
  float a = .5, s = 0.;
  for (int i = 0; i < o; i++) {
    s += a * n3(p);
    p = Q * p * 2.03;
    a *= .5;
  }
  return s;
}
float ridge(vec3 p, int o) {
  float a = .5, s = 0.;
  for (int i = 0; i < o; i++) {
    float n = 1. - abs(2. * n3(p) - 1.);
    s += a * n * n;
    p = Q * p * 2.07;
    a *= .5;
  }
  return s;
}
// round star field on the sky sphere: one star at most per cell
vec3 stars(vec3 d, float px) {
  vec3 c = vec3(0);
  for (int l = 0; l < 3; l++) {
    float g = 40. * pow(1.9, float(l));
    vec3 q = d * g, i = floor(q);
    for (int k = 0; k < 8; k++) {
      vec3 o = vec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
      vec3 j = floor(q - .5) + o;
      vec3 r = h3(j + float(l) * 71.);
      if (h1(j + 9.) > .055) continue;
      vec3 s = normalize(j + r);
      float b = .04 + 1.3 * pow(h1(j + 3.), 14.);
      float w = px * (.62 + .75 * sqrt(b));
      float e = length(d - s);
      vec3 t = mix(vec3(1., .78, .58), vec3(.66, .8, 1.), h1(j + 5.));
      c += t * b * exp(-e * e / (w * w));
    }
  }
  return c;
}
vec2 sph(vec3 o, vec3 d, float r) {
  float b = dot(o, d), c = dot(o, o) - r * r, h = b * b - c;
  if (h < 0.) return vec2(-1);
  h = sqrt(h);
  return vec2(-b - h, -b + h);
}
)";
const char* kBackdropMain = R"(
void main() {
  vec2 p = (gl_FragCoord.xy * 2.0 - u_size) / u_size.y;
  vec3 c = max(backdrop(p, normalize(u_view * vec3(p, u_zoom))), 0.0);
  o_col = vec4(c * u_opacity, cover * u_opacity);  // (colour already weighed by cover)
})";

GLuint compile(GLenum type, const char* body, std::string& error) {
  const std::string src = std::string("#version 330 core\n") + kCommon + body;
  const char* s = src.c_str();
  const GLuint sh = gl.CreateShader(type);
  gl.ShaderSource(sh, 1, &s, nullptr);
  gl.CompileShader(sh);
  GLint ok = 0;
  gl.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048] = {};
    gl.GetShaderInfoLog(sh, sizeof log, nullptr, log);
    error = std::string("shader: ") + log;
    gl.DeleteShader(sh);
    return 0;
  }
  return sh;
}

GLuint program(const char* vs, const char* fs, std::string& error) {
  const GLuint v = compile(GL_VERTEX_SHADER, vs, error);
  if (!v) return 0;
  const GLuint f = compile(GL_FRAGMENT_SHADER, fs, error);
  if (!f) { gl.DeleteShader(v); return 0; }
  const GLuint p = gl.CreateProgram();
  gl.AttachShader(p, v);
  gl.AttachShader(p, f);
  gl.LinkProgram(p);
  gl.DeleteShader(v);
  gl.DeleteShader(f);
  GLint ok = 0;
  gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048] = {};
    gl.GetProgramInfoLog(p, sizeof log, nullptr, log);
    error = std::string("program: ") + log;
    gl.DeleteProgram(p);
    return 0;
  }
  return p;
}

// Uniform locations by name, looked up once per program.
struct Prog {
  GLuint id = 0;
  std::unordered_map<std::string, GLint> loc;
  GLint operator[](const char* name) {
    const auto it = loc.find(name);
    if (it != loc.end()) return it->second;
    const GLint l = gl.GetUniformLocation(id, name);
    loc[name] = l;
    return l;
  }
};

void set_mat4(GLint l, const Mat4& m) { gl.UniformMatrix4fv(l, 1, GL_FALSE, m.m); }
void set_mat3(GLint l, const Mat4& m) {
  float n[9];
  for (int c = 0; c < 3; ++c)
    for (int r = 0; r < 3; ++r) n[c * 3 + r] = m.at(r, c);
  gl.UniformMatrix3fv(l, 1, GL_FALSE, n);
}
void set3(GLint l, const Vec3& v) { gl.Uniform3f(l, v.x, v.y, v.z); }

float srgb_to_linear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

constexpr int kFloats = 18;  // pos 3, normal 3, tangent 4, uv0 2, uv1 2, colour 4

struct GpuPrimitive {
  GLuint vao = 0, vbo = 0, ibo = 0;
  GLsizei count = 0;
  int material = -1;
  Vec3 min, max;
};

struct GpuModel {
  std::string key;
  std::unique_ptr<enhance::ModelAsset> asset;
  std::vector<std::vector<GpuPrimitive>> meshes;  // per mesh
  std::vector<GLuint> textures;                   // per image (0: none)
  std::vector<int> lod_number;                    // per asset LOD: the nodes' lod value (-1: everything)
  std::size_t bytes = 0;
  float radius = 1;                               // LOD0's bounding sphere
  Vec3 centre;
};

struct DrawItem {
  const GpuPrimitive* prim = nullptr;
  const GpuModel* model = nullptr;
  Mat4 world;
  Vec3 emission;
  float depth = 0;
  bool flip = false;
  int lod = 0;
  bool shadows = true;
};

void frustum_planes(const Mat4& vp, float planes[6][4]) {
  for (int i = 0; i < 4; ++i) {
    planes[0][i] = vp.at(3, i) + vp.at(0, i);
    planes[1][i] = vp.at(3, i) - vp.at(0, i);
    planes[2][i] = vp.at(3, i) + vp.at(1, i);
    planes[3][i] = vp.at(3, i) - vp.at(1, i);
    planes[4][i] = vp.at(3, i) + vp.at(2, i);
    planes[5][i] = vp.at(3, i) - vp.at(2, i);
  }
  for (int k = 0; k < 6; ++k) {
    float* p = planes[k];
    const float l = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (l > 0)
      for (int i = 0; i < 4; ++i) p[i] /= l;
  }
}
bool sphere_visible(const float planes[6][4], const Vec3& c, float r) {
  for (int i = 0; i < 6; ++i)
    if (planes[i][0] * c.x + planes[i][1] * c.y + planes[i][2] * c.z + planes[i][3] < -r) return false;
  return true;
}

// ---- the generated sky (CPU): a faint galaxy band with dust lanes, a few coloured clouds and point stars

std::uint32_t hash_u(std::int32_t x, std::int32_t y, std::int32_t z, std::uint32_t seed) {
  std::uint32_t h = std::uint32_t(x) * 0x8da6b343u ^ std::uint32_t(y) * 0xd8163841u ^ std::uint32_t(z) * 0xcb1ab31fu ^ seed * 0x9e3779b9u;
  h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
  return h;
}
float value_noise(float x, float y, float z, std::uint32_t seed) {
  const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
  const std::int32_t ix = std::int32_t(fx), iy = std::int32_t(fy), iz = std::int32_t(fz);
  float tx = x - fx, ty = y - fy, tz = z - fz;
  tx = tx * tx * (3 - 2 * tx), ty = ty * ty * (3 - 2 * ty), tz = tz * tz * (3 - 2 * tz);
  float c[8];
  for (int k = 0; k < 8; ++k) c[k] = float(hash_u(ix + (k & 1), iy + ((k >> 1) & 1), iz + (k >> 2), seed) >> 8) / float(1u << 24);
  const float a = c[0] + (c[1] - c[0]) * tx, b = c[2] + (c[3] - c[2]) * tx, d = c[4] + (c[5] - c[4]) * tx, e = c[6] + (c[7] - c[6]) * tx;
  const float f = a + (b - a) * ty, g = d + (e - d) * ty;
  return f + (g - f) * tz;
}
float fbm(const Vec3& p, int octaves, std::uint32_t seed) {
  float sum = 0, amp = 0.5f, norm = 0, fr = 1;
  for (int o = 0; o < octaves; ++o, amp *= 0.5f, fr *= 2.03f) {
    sum += amp * value_noise(p.x * fr + 17.1f * float(o), p.y * fr - 5.3f * float(o), p.z * fr + 9.7f * float(o), seed + std::uint32_t(o));
    norm += amp;
  }
  return sum / norm;
}
float smooth01(float a, float b, float x) {
  const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

struct SkyModel {  // the sky's shape from its seed
  Vec3 plane, centre;   // the galaxy band's pole and the direction of its bright core
  Vec3 cloud[3];        // where the coloured clouds sit
  std::uint32_t seed;
  float nebula, band;
  explicit SkyModel(const ModelRenderer::SkySettings& k) : seed(k.seed * 7919u + 13u), nebula(k.nebula), band(k.band) {
    std::uint32_t s = seed;
    auto rnd = [&] { s = s * 1664525u + 1013904223u; return float(s >> 8) / float(1u << 24); };
    auto dir = [&] { const float z = rnd() * 2 - 1, a = rnd() * 6.2831853f, r = std::sqrt(std::max(0.0f, 1 - z * z)); return Vec3{r * std::cos(a), z, r * std::sin(a)}; };
    plane = dir();
    Vec3 t = dir();
    centre = enhance::normalized(t - plane * enhance::dot(t, plane));
    for (Vec3& c : cloud) c = dir();
  }
  Vec3 radiance(const Vec3& d) const {
    const float lat = enhance::dot(d, plane);
    const float n1 = fbm(d * 3.0f, 5, seed);
    float milky = std::exp(-(lat * lat) / (0.17f * 0.17f)) * (0.45f + 0.55f * n1);
    const float bulge = std::exp(-enhance::length(d - centre) * enhance::length(d - centre) / 0.35f) * std::exp(-(lat * lat) / 0.06f);
    milky += bulge * 1.6f;
    const float dust = smooth01(0.42f, 0.7f, fbm(d * 7.0f + Vec3{3.1f, 1.7f, 8.2f}, 5, seed + 101)) * std::exp(-(lat * lat) / (0.08f * 0.08f));
    milky *= 1.0f - 0.8f * dust;
    Vec3 c = Vec3{1.0f, 0.88f, 0.74f} * (0.022f * milky * band);
    // coloured clouds: a few, soft, each with its own colour
    static const Vec3 kCol[3] = {{0.55f, 0.22f, 0.85f}, {0.12f, 0.5f, 0.85f}, {0.9f, 0.35f, 0.3f}};
    for (int k = 0; k < 3; ++k) {
      const float close = std::exp(-enhance::length(d - cloud[k]) * enhance::length(d - cloud[k]) / (0.18f + 0.08f * float(k)));
      if (close < 1e-3f) continue;
      const float shape = smooth01(0.38f, 0.8f, fbm(d * (2.4f + float(k)) + cloud[k] * 5.0f, 6, seed + 200 + std::uint32_t(k)));
      c += kCol[k] * (0.03f * close * shape * nebula);
    }
    // the unresolved stars: a faint grain, stronger in the band
    const float grain = std::pow(value_noise(d.x * 220, d.y * 220, d.z * 220, seed + 7), 12.0f);
    c += Vec3{1, 1, 1} * (grain * 0.02f * (0.3f + milky));
    return c;
  }
};

// The direction of a cube map's texel (OpenGL's face layout: s across, t down each face).
Vec3 cube_direction(int face, float sc, float tc) {
  switch (face) {
    case 0: return enhance::normalized(Vec3{1, -tc, -sc});
    case 1: return enhance::normalized(Vec3{-1, -tc, sc});
    case 2: return enhance::normalized(Vec3{sc, 1, tc});
    case 3: return enhance::normalized(Vec3{sc, -1, -tc});
    case 4: return enhance::normalized(Vec3{sc, -tc, 1});
    default: return enhance::normalized(Vec3{-sc, -tc, -1});
  }
}

}  // namespace

// ---------------------------------------------------------------------------------------------

struct ModelRenderer::Impl {
  Prog model, shadow, prefilter, down, up, composite, star, drift, flare, planet, line, ui, sky, glow_add;
  std::vector<std::unique_ptr<GpuModel>> models;
  GLuint white_srgb = 0, white = 0, flat_normal = 0, black = 0;
  GLuint empty_vao = 0;
  float max_aniso = 0;
  // frame
  RenderCamera cam;
  RenderEnvironment env;
  std::vector<RenderLight> lights;
  std::vector<ModelRenderer::Instance> instances;
  std::vector<RenderPlanet> planets;
  std::vector<RenderFlare> flares;
  std::vector<RenderBackdrop> backdrops;
  std::vector<Prog> backdrop_progs;  // by handle (id 0: deleted)
  // HDR targets
  int hdr_w = 0, hdr_h = 0, hdr_samples = 0;
  GLuint msaa_fb = 0, msaa_colour = 0, msaa_depth = 0, resolve_fb = 0, resolve_tex = 0;
  static constexpr int kLevels = 6;
  static constexpr int kLevelsGlow = 6;
  GLuint bloom_fb[kLevels] = {}, bloom_tex[kLevels] = {};
  int bloom_w[kLevels] = {}, bloom_h[kLevels] = {};
  int bloom_levels = 0;
  // shadows
  GLuint shadow_fb = 0, shadow_tex = 0;
  int shadow_size = 0;
  Mat4 light_vp;
  bool shadow_ready = false;
  // stars
  GLuint star_vao = 0, star_vbo = 0;
  int star_count = -1;
  unsigned star_seed = 0;
  GLuint drift_vao = 0, drift_vbo = 0;
  int drift_count = -1;
  unsigned drift_seed = 0;
  // the generated sky (combat): cube map, its light as spherical harmonics, its stars
  GLuint sky_cube = 0, black_cube = 0;
  int sky_levels = 1;
  Vec3 sky_sh[9];
  float sky_average = 1;            // the sky's mean luminance (the harmonics are divided by it)
  GLuint sky_star_vao = 0, sky_star_vbo = 0;
  int sky_star_count = 0;
  bool sky_made = false;
  ModelRenderer::SkySettings sky_settings;
  // what render_inline lights with (set_environment)
  bool env_on = false;
  Mat4 env_rot;
  Vec3 env_ambient;
  float env_gain = 0;
  // glow onto another picture (add_glow)
  GLuint glow_fb[kLevelsGlow] = {}, glow_tex[kLevelsGlow] = {};
  int glow_w[kLevelsGlow] = {}, glow_h[kLevelsGlow] = {};
  int glow_levels = 0, glow_src_w = 0, glow_src_h = 0;
  // planet sphere
  GLuint sphere_vao = 0, sphere_vbo = 0, sphere_ibo = 0;
  GLsizei sphere_count = 0;
  // lines
  GLuint line_vao = 0, line_vbo = 0;
  std::vector<float> line_data;  // x y z r g b a
  // 2D
  GLuint ui_vao = 0, ui_vbo = 0;
  // timing
  GLuint queries[2] = {};
  int query_frame = 0;
  bool query_live[2] = {};

  GLuint make_tex(int w, int h, GLenum internal, GLenum format, GLenum type, const void* data, bool mip, bool repeat) {
    GLuint t = 0;
    gl.GenTextures(1, &t);
    gl.BindTexture(GL_TEXTURE_2D, t);
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GLint(internal), w, h, 0, format, type, data);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    if (mip) {
      gl.GenerateMipmap(GL_TEXTURE_2D);
      if (max_aniso > 1) gl.TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, std::min(16.0f, max_aniso));
    }
    return t;
  }

  void make_sphere() {
    const int seg = 96, rings = 48;
    std::vector<float> v;
    std::vector<std::uint32_t> idx;
    for (int y = 0; y <= rings; ++y)
      for (int x = 0; x <= seg; ++x) {
        const float th = 3.14159265f * float(y) / rings, ph = 6.2831853f * float(x) / seg;
        const float px = std::sin(th) * std::cos(ph), py = std::cos(th), pz = -std::sin(th) * std::sin(ph);
        const float row[kFloats] = {px, py, pz, px, py, pz, 1, 0, 0, 1, float(x) / seg, float(y) / rings, 0, 0, 1, 1, 1, 1};
        v.insert(v.end(), row, row + kFloats);
      }
    for (int y = 0; y < rings; ++y)
      for (int x = 0; x < seg; ++x) {
        const std::uint32_t a = std::uint32_t(y * (seg + 1) + x), b = a + 1, c = a + seg + 1, d = c + 1;
        idx.insert(idx.end(), {a, c, b, b, c, d});
      }
    upload_mesh(v, idx, sphere_vao, sphere_vbo, sphere_ibo);
    sphere_count = GLsizei(idx.size());
  }

  void upload_mesh(const std::vector<float>& v, const std::vector<std::uint32_t>& idx, GLuint& vao, GLuint& vbo, GLuint& ibo) {
    gl.GenVertexArrays(1, &vao);
    gl.BindVertexArray(vao);
    gl.GenBuffers(1, &vbo);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
    gl.GenBuffers(1, &ibo);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
    const GLsizei st = kFloats * sizeof(float);
    const int sizes[6] = {3, 3, 4, 2, 2, 4};
    std::size_t off = 0;
    for (int a = 0; a < 6; ++a) {
      gl.EnableVertexAttribArray(GLuint(a));
      gl.VertexAttribPointer(GLuint(a), sizes[a], GL_FLOAT, GL_FALSE, st, reinterpret_cast<const void*>(off * sizeof(float)));
      off += std::size_t(sizes[a]);
    }
    gl.BindVertexArray(0);
  }

  void make_stars(int count, unsigned seed) {
    if (count == star_count && seed == star_seed) return;
    star_count = count;
    star_seed = seed;
    std::vector<float> v;
    v.reserve(std::size_t(count) * 14);
    std::uint32_t s = seed * 2654435761u + 12345u;
    auto rnd = [&] { s = s * 1664525u + 1013904223u; return float(s >> 8) / float(1u << 24); };
    for (int i = 0; i < count; ++i) {
      const float z = rnd() * 2 - 1, a = rnd() * 6.2831853f, r = std::sqrt(std::max(0.0f, 1 - z * z));
      const Vec3 d{r * std::cos(a), z, r * std::sin(a)};
      const float b = 0.02f + 2.5f * std::pow(rnd(), 9.0f);  // a few bright, many faint
      const float t = rnd();
      Vec3 c = t < 0.15f ? Vec3{0.7f, 0.8f, 1.0f} : t < 0.7f ? Vec3{1, 1, 1} : t < 0.9f ? Vec3{1.0f, 0.9f, 0.75f} : Vec3{1.0f, 0.72f, 0.55f};
      c = c * b;
      const float head[7] = {d.x, d.y, d.z, c.x, c.y, c.z, 0};
      const float tail[7] = {d.x, d.y, d.z, c.x, c.y, c.z, 1};
      v.insert(v.end(), head, head + 7);
      v.insert(v.end(), tail, tail + 7);
    }
    if (!star_vao) { gl.GenVertexArrays(1, &star_vao); gl.GenBuffers(1, &star_vbo); }
    gl.BindVertexArray(star_vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, star_vbo);
    gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * 4), v.data(), GL_STATIC_DRAW);
    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 28, nullptr);
    gl.EnableVertexAttribArray(1);
    gl.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 28, reinterpret_cast<const void*>(12));
    gl.BindVertexArray(0);
  }

  void make_drift(int count, unsigned seed) {
    if (count == drift_count && seed == drift_seed) return;
    drift_count = count;
    drift_seed = seed;
    std::vector<float> v;
    v.reserve(std::size_t(count) * 42);
    std::uint32_t s = seed * 2654435761u + 777u;
    auto rnd = [&] { s = s * 1664525u + 1013904223u; return float(s >> 8) / float(1u << 24); };
    for (int i = 0; i < count; ++i) {
      const float x = rnd(), y = rnd(), z = rnd(), b = 0.10f + 1.6f * std::pow(rnd(), 5.0f), t = rnd();
      const Vec3 c = (t < 0.2f ? Vec3{0.75f, 0.85f, 1.0f} : t < 0.85f ? Vec3{1, 1, 1} : Vec3{1.0f, 0.88f, 0.72f}) * b;
      for (int k = 0; k < 6; ++k) v.insert(v.end(), {x, y, z, c.x, c.y, c.z, float(k)});
    }
    if (!drift_vao) { gl.GenVertexArrays(1, &drift_vao); gl.GenBuffers(1, &drift_vbo); }
    gl.BindVertexArray(drift_vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, drift_vbo);
    gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * 4), v.data(), GL_STATIC_DRAW);
    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 28, nullptr);
    gl.EnableVertexAttribArray(1);
    gl.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 28, reinterpret_cast<const void*>(12));
    gl.BindVertexArray(0);
  }

  bool hdr_targets(int w, int h, int samples) {
    if (w == hdr_w && h == hdr_h && samples == hdr_samples && msaa_fb) return true;
    if (msaa_fb) {
      gl.DeleteFramebuffers(1, &msaa_fb); gl.DeleteRenderbuffers(1, &msaa_colour); gl.DeleteRenderbuffers(1, &msaa_depth);
      gl.DeleteFramebuffers(1, &resolve_fb); gl.DeleteTextures(1, &resolve_tex);
      for (int i = 0; i < kLevels; ++i)
        if (bloom_fb[i]) { gl.DeleteFramebuffers(1, &bloom_fb[i]); gl.DeleteTextures(1, &bloom_tex[i]); bloom_fb[i] = bloom_tex[i] = 0; }
    }
    hdr_w = w, hdr_h = h, hdr_samples = samples;
    gl.GenFramebuffers(1, &msaa_fb);
    gl.BindFramebuffer(GL_FRAMEBUFFER, msaa_fb);
    gl.GenRenderbuffers(1, &msaa_colour);
    gl.BindRenderbuffer(GL_RENDERBUFFER, msaa_colour);
    if (samples > 1) gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA16F, w, h);
    else gl.RenderbufferStorage(GL_RENDERBUFFER, GL_RGBA16F, w, h);
    gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msaa_colour);
    gl.GenRenderbuffers(1, &msaa_depth);
    gl.BindRenderbuffer(GL_RENDERBUFFER, msaa_depth);
    if (samples > 1) gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT32F, w, h);
    else gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, w, h);
    gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msaa_depth);
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    gl.GenFramebuffers(1, &resolve_fb);
    gl.BindFramebuffer(GL_FRAMEBUFFER, resolve_fb);
    resolve_tex = make_tex(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, resolve_tex, 0);
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    bloom_levels = 0;
    int bw = w / 2, bh = h / 2;
    for (int i = 0; i < kLevels && bw >= 4 && bh >= 4; ++i, bw /= 2, bh /= 2) {
      bloom_w[i] = bw, bloom_h[i] = bh;
      gl.GenFramebuffers(1, &bloom_fb[i]);
      gl.BindFramebuffer(GL_FRAMEBUFFER, bloom_fb[i]);
      bloom_tex[i] = make_tex(bw, bh, GL_R11F_G11F_B10F, GL_RGB, GL_FLOAT, nullptr, false, false);
      gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloom_tex[i], 0);
      bloom_levels = i + 1;
    }
    return true;
  }

  bool shadow_target(int size) {
    if (size == shadow_size && shadow_fb) return true;
    if (shadow_fb) { gl.DeleteFramebuffers(1, &shadow_fb); gl.DeleteTextures(1, &shadow_tex); }
    shadow_size = size;
    gl.GenTextures(1, &shadow_tex);
    gl.BindTexture(GL_TEXTURE_2D, shadow_tex);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1, 1, 1, 1};
    gl.TexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    gl.GenFramebuffers(1, &shadow_fb);
    gl.BindFramebuffer(GL_FRAMEBUFFER, shadow_fb);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadow_tex, 0);
    gl.DrawBuffer(GL_NONE);
    gl.ReadBuffer(GL_NONE);
    return gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  }
};

// ---------------------------------------------------------------------------------------------

ModelRenderer::ModelRenderer() : p_(std::make_unique<Impl>()) {}

ModelRenderer::~ModelRenderer() {
  if (ready_) unload_all();
}

bool ModelRenderer::init(std::string& error) {
  std::string missing;
  if (!load_gl(missing)) { error = "the graphics driver lacks " + missing; return false; }
  Impl& P = *p_;
  // made inside someone else's drawing (GlView's combat target): leave their framebuffer bound
  GLint draw_fb = 0, read_fb = 0, vao = 0;
  gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fb);
  gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fb);
  gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
  struct Source { Prog* p; const char* vs; const char* fs; };
  const Source progs[] = {
      {&P.model, kModelVs, kModelFs}, {&P.shadow, kShadowVs, kShadowFs}, {&P.prefilter, kFullVs, kPrefilterFs}, {&P.down, kFullVs, kDownFs},
      {&P.up, kFullVs, kUpFs}, {&P.composite, kFullVs, kCompositeFs}, {&P.star, kStarVs, kStarFs}, {&P.drift, kDriftVs, kDriftFs}, {&P.flare, kFlareVs, kFlareFs},
      {&P.planet, kPlanetVs, kPlanetFs},
      {&P.line, kLineVs, kLineFs}, {&P.ui, k2dVs, k2dFs}, {&P.sky, kFullVs, kSkyFs},
      {&P.glow_add, kFullVs, kGlowAddFs}};
  for (const Source& src : progs) {
    src.p->id = program(src.vs, src.fs, error);
    if (!src.p->id) return false;
  }
  gl.GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &P.max_aniso);
  gl.GetError();  // the anisotropy query is an extension: clear an error if the driver lacks it
  const std::uint8_t w[4] = {255, 255, 255, 255}, n[4] = {128, 128, 255, 255}, b[4] = {0, 0, 0, 255};
  P.white_srgb = P.make_tex(1, 1, GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, w, false, true);
  P.white = P.make_tex(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w, false, true);
  P.flat_normal = P.make_tex(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, n, false, true);
  P.black = P.make_tex(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, b, false, true);
  gl.GenTextures(1, &P.black_cube);  // (a samplerCube needs a cube map bound, used or not)
  gl.BindTexture(GL_TEXTURE_CUBE_MAP, P.black_cube);
  for (int f = 0; f < 6; ++f) gl.TexImage2D(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f), 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, b);
  gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl.BindTexture(GL_TEXTURE_CUBE_MAP, 0);
  gl.GenVertexArrays(1, &P.empty_vao);
  P.make_sphere();
  gl.GenVertexArrays(1, &P.line_vao);
  gl.GenBuffers(1, &P.line_vbo);
  gl.BindVertexArray(P.line_vao);
  gl.BindBuffer(GL_ARRAY_BUFFER, P.line_vbo);
  gl.EnableVertexAttribArray(0);
  gl.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 28, nullptr);
  gl.EnableVertexAttribArray(1);
  gl.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 28, reinterpret_cast<const void*>(12));
  gl.GenVertexArrays(1, &P.ui_vao);
  gl.GenBuffers(1, &P.ui_vbo);
  gl.BindVertexArray(P.ui_vao);
  gl.BindBuffer(GL_ARRAY_BUFFER, P.ui_vbo);
  gl.EnableVertexAttribArray(0);
  gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 32, nullptr);
  gl.EnableVertexAttribArray(1);
  gl.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<const void*>(8));
  gl.EnableVertexAttribArray(2);
  gl.VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<const void*>(16));
  gl.BindVertexArray(0);
  if (gl.GenQueries) gl.GenQueries(2, P.queries);
  P.shadow_target(16);
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw_fb));
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read_fb));
  gl.BindVertexArray(GLuint(vao));
  ready_ = true;
  return true;
}

unsigned ModelRenderer::texture_rgba(const std::uint8_t* rgba, int w, int h, bool srgb, bool mipmaps, bool repeat) {
  return p_->make_tex(w, h, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, rgba, mipmaps, repeat);
}
unsigned ModelRenderer::texture_r8(const std::uint8_t* data, int w, int h, bool mipmaps) {
  return p_->make_tex(w, h, GL_R8, GL_RED, GL_UNSIGNED_BYTE, data, mipmaps, false);
}
int ModelRenderer::load_backdrop(const std::string& source, std::string& error) {
  const std::string fs = std::string(kBackdropHead) + "#line 1\n" + source + kBackdropMain;
  Prog prog;
  prog.id = program(kFullVs, fs.c_str(), error);
  if (!prog.id) return -1;
  p_->backdrop_progs.push_back(std::move(prog));
  return int(p_->backdrop_progs.size()) - 1;
}
void ModelRenderer::delete_backdrop(int handle) {
  if (handle < 0 || std::size_t(handle) >= p_->backdrop_progs.size()) return;
  Prog& prog = p_->backdrop_progs[std::size_t(handle)];
  if (prog.id) gl.DeleteProgram(prog.id);
  prog = Prog{};
  while (!p_->backdrop_progs.empty() && !p_->backdrop_progs.back().id) p_->backdrop_progs.pop_back();
}
void ModelRenderer::delete_texture(unsigned t) {
  if (t) gl.DeleteTextures(1, &t);
}

int ModelRenderer::load(const std::string& path, const enhance::LoadOptions& options, std::string& error) {
  const std::string key = path + "|" + std::to_string(options.max_texture_size);
  for (std::size_t i = 0; i < p_->models.size(); ++i)
    if (p_->models[i] && p_->models[i]->key == key) return int(i);
  auto a = std::make_unique<enhance::ModelAsset>();
  if (!enhance::load_model(path, *a, options, error)) return -1;
  return upload(std::move(a), key);
}

int ModelRenderer::upload(std::unique_ptr<enhance::ModelAsset> asset, const std::string& key) {
  auto g = std::make_unique<GpuModel>();
  g->key = key;
  enhance::ModelAsset& a = *asset;
  g->textures.resize(a.images.size(), 0);
  for (std::size_t i = 0; i < a.images.size(); ++i) {
    const enhance::Image& im = a.images[i];
    if (im.rgba.empty()) continue;
    // images are stored top row first; glTF texture coordinates also start at the top: no flip needed
    g->textures[i] = p_->make_tex(im.width, im.height, im.srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, im.rgba.data(), true, true);
    g->bytes += im.gpu_bytes();
  }
  g->meshes.resize(a.meshes.size());
  for (std::size_t m = 0; m < a.meshes.size(); ++m)
    for (const enhance::Primitive& pr : a.meshes[m].primitives) {
      const std::size_t n = pr.vertex_count();
      std::vector<float> v(n * kFloats);
      for (std::size_t i = 0; i < n; ++i) {
        float* o = &v[i * kFloats];
        std::memcpy(o, &pr.positions[i * 3], 12);
        if (!pr.normals.empty()) std::memcpy(o + 3, &pr.normals[i * 3], 12); else o[4] = 1;
        if (!pr.tangents.empty()) std::memcpy(o + 6, &pr.tangents[i * 4], 16); else { o[6] = 1; o[9] = 1; }
        if (!pr.uv0.empty()) std::memcpy(o + 10, &pr.uv0[i * 2], 8);
        if (!pr.uv1.empty()) std::memcpy(o + 12, &pr.uv1[i * 2], 8);
        if (!pr.colours.empty()) std::memcpy(o + 14, &pr.colours[i * 4], 16); else o[14] = o[15] = o[16] = o[17] = 1;
      }
      GpuPrimitive gp;
      p_->upload_mesh(v, pr.indices, gp.vao, gp.vbo, gp.ibo);
      gp.count = GLsizei(pr.indices.size());
      gp.material = pr.material;
      gp.min = pr.min;
      gp.max = pr.max;
      g->bytes += v.size() * 4 + pr.indices.size() * 4;
      g->meshes[m].push_back(gp);
    }
  for (const enhance::Lod& l : a.lods) {
    int num = -1;
    if (l.root >= 0) num = a.nodes[std::size_t(l.root)].lod;
    g->lod_number.push_back(num);
  }
  g->centre = (a.min + a.max) * 0.5f;
  g->radius = std::max(1.0f, enhance::length(a.max - a.min) * 0.5f);
  a.release_pixels();
  g->asset = std::move(asset);
  for (std::size_t i = 0; i < p_->models.size(); ++i)
    if (!p_->models[i]) { p_->models[i] = std::move(g); return int(i); }
  p_->models.push_back(std::move(g));
  return int(p_->models.size()) - 1;
}

const enhance::ModelAsset* ModelRenderer::asset(int handle) const {
  if (handle < 0 || handle >= int(p_->models.size()) || !p_->models[std::size_t(handle)]) return nullptr;
  return p_->models[std::size_t(handle)]->asset.get();
}

void ModelRenderer::unload(int handle) {
  if (handle < 0 || handle >= int(p_->models.size()) || !p_->models[std::size_t(handle)]) return;
  GpuModel& g = *p_->models[std::size_t(handle)];
  for (GLuint t : g.textures)
    if (t) gl.DeleteTextures(1, &t);
  for (auto& mesh : g.meshes)
    for (GpuPrimitive& pr : mesh) {
      gl.DeleteBuffers(1, &pr.vbo);
      gl.DeleteBuffers(1, &pr.ibo);
      gl.DeleteVertexArrays(1, &pr.vao);
    }
  p_->models[std::size_t(handle)].reset();
}

void ModelRenderer::unload_all() {
  for (std::size_t i = 0; i < p_->models.size(); ++i) unload(int(i));
  p_->models.clear();
}

std::size_t ModelRenderer::gpu_bytes() const {
  std::size_t b = 0;
  for (const auto& m : p_->models)
    if (m) b += m->bytes;
  if (p_->hdr_w) b += std::size_t(p_->hdr_w) * p_->hdr_h * (8 + 4) * std::size_t(std::max(1, p_->hdr_samples)) + std::size_t(p_->hdr_w) * p_->hdr_h * 8;
  if (p_->shadow_size) b += std::size_t(p_->shadow_size) * p_->shadow_size * 4;
  return b;
}

void ModelRenderer::begin(const RenderCamera& camera, const RenderEnvironment& env, const std::vector<RenderLight>& lights) {
  p_->cam = camera;
  p_->env = env;
  p_->lights = lights;
  p_->instances.clear();
  p_->planets.clear();
  p_->flares.clear();
  p_->backdrops.clear();
  p_->line_data.clear();
}

void ModelRenderer::add(const Instance& instance) {
  if (asset(instance.model)) p_->instances.push_back(instance);
}
void ModelRenderer::add(const RenderPlanet& planet) { p_->planets.push_back(planet); }
void ModelRenderer::add(const RenderFlare& flare) { p_->flares.push_back(flare); }
void ModelRenderer::add(const RenderBackdrop& backdrop) { p_->backdrops.push_back(backdrop); }

namespace {

// Everything of one frame to draw, worked out once for the shadow and the colour pass.
struct FrameItems {
  std::vector<DrawItem> opaque, blend;
  Vec3 shadow_centre;
  float shadow_radius = 0;
  bool any_shadow = false;
};

int choose_lod(const GpuModel& g, const ModelRenderer::Instance& in, const RenderCamera& cam, float bias) {
  const int count = int(g.lod_number.size());
  if (count <= 1) return 0;
  if (in.lod >= 0) return std::min(in.lod, count - 1);
  const Vec3 c = in.world.point(g.centre);
  const float scale = std::max({enhance::length(in.world.direction({1, 0, 0})), enhance::length(in.world.direction({0, 1, 0})),
                                enhance::length(in.world.direction({0, 0, 1}))});
  const float r = g.radius * scale;
  const float d = std::max(1e-3f, enhance::length(c - cam.eye));
  const float screen = std::min(4.0f, r / (d * std::tan(cam.fov_y * 0.5f))) * bias;  // the part of the view's height covered
  if (in.lod_rules && !in.lod_rules->empty()) {
    for (const enhance::LodRule& rule : *in.lod_rules) {
      const bool near_ok = rule.max_distance <= 0 || d * (1.0f / bias) <= rule.max_distance;
      const bool size_ok = rule.min_screen <= 0 || screen >= rule.min_screen;
      if (near_ok && size_ok) return std::min(rule.lod, count - 1);
    }
    return count - 1;
  }
  static const float kDefault[] = {0.25f, 0.07f, 0.02f, 0.006f};
  for (int k = 0; k < count - 1 && k < 4; ++k)
    if (screen >= kDefault[k]) return k;
  return count - 1;
}

}  // namespace

static void gather(ModelRenderer::Impl& P, const RenderQuality& q, FrameItems& items, ModelRenderer::Stats& stats, const ModelRenderer::Debug& dbg) {
  const Mat4 vp = P.cam.projection * P.cam.view;
  float planes[6][4];
  frustum_planes(vp, planes);
  Vec3 smin{1e30f, 1e30f, 1e30f}, smax{-1e30f, -1e30f, -1e30f};
  std::vector<Mat4> pose;
  for (const ModelRenderer::Instance& in : P.instances) {
    const GpuModel& g = *P.models[std::size_t(in.model)];
    const enhance::ModelAsset& a = *g.asset;
    const int lod = choose_lod(g, in, P.cam, q.lod_bias);
    const int lod_num = g.lod_number[std::size_t(lod)];
    stats.lod_used = lod;
    stats.instances++;
    a.pose(pose, in.animation, in.animation_time);
    const float det = in.world.at(0, 0) * (in.world.at(1, 1) * in.world.at(2, 2) - in.world.at(1, 2) * in.world.at(2, 1)) -
                      in.world.at(0, 1) * (in.world.at(1, 0) * in.world.at(2, 2) - in.world.at(1, 2) * in.world.at(2, 0)) +
                      in.world.at(0, 2) * (in.world.at(1, 0) * in.world.at(2, 1) - in.world.at(1, 1) * in.world.at(2, 0));
    for (std::size_t ni = 0; ni < a.nodes.size(); ++ni) {
      const enhance::Node& node = a.nodes[ni];
      if (node.mesh < 0 || node.attachment) continue;
      if (lod_num >= 0 && node.lod >= 0 && node.lod != lod_num) continue;
      const Mat4 world = in.world * pose[ni];
      for (const GpuPrimitive& pr : g.meshes[std::size_t(node.mesh)]) {
        const Vec3 c = world.point((pr.min + pr.max) * 0.5f);
        const Vec3 h = (pr.max - pr.min) * 0.5f;
        const float r = enhance::length(Vec3{enhance::length(world.direction({h.x, 0, 0})), enhance::length(world.direction({0, h.y, 0})),
                                             enhance::length(world.direction({0, 0, h.z}))});
        const enhance::Material* mat = pr.material >= 0 ? &a.materials[std::size_t(pr.material)] : nullptr;
        if (in.shadows && (!mat || mat->alpha != enhance::AlphaMode::Blend)) {
          smin = enhance::vmin(smin, c - Vec3{r, r, r});
          smax = enhance::vmax(smax, c + Vec3{r, r, r});
          items.any_shadow = true;
        }
        if (!sphere_visible(planes, c, r)) { stats.culled++; continue; }
        DrawItem it;
        it.prim = &pr;
        it.model = &g;
        it.world = world;
        it.flip = det < 0;
        it.lod = lod;
        it.shadows = in.shadows;
        const Vec3 vpos = P.cam.view.point(c);
        it.depth = -vpos.z;
        // emission: the material's colour x strength x the group's level
        if (mat) {
          const std::string& group = !node.emission_group.empty() ? node.emission_group : mat->emission_group;
          float level = 1, col[3] = {1, 1, 1};
          if (!group.empty()) {
            if (in.config) level = in.config->emission_level(group, in.time, col);
            for (const auto& [pat, v] : in.emission)
              if (enhance::name_matches(pat, group)) level *= v;
          }
          level *= in.emission_scale * q.emission_scale * (q.emission ? 1.0f : 0.0f);
          it.emission = Vec3{mat->emissive[0] * col[0], mat->emissive[1] * col[1], mat->emissive[2] * col[2]} * (mat->emissive_strength * level);
        }
        (mat && mat->alpha == enhance::AlphaMode::Blend ? items.blend : items.opaque).push_back(it);
      }
    }
    // attachment gizmos and bounds (developer views)
    if (dbg.attachments)
      for (const enhance::Attachment& at : a.attachments) {
        const Mat4 w = in.world * pose[std::size_t(at.node)];
        const Vec3 o = w.point({0, 0, 0});
        const float len = std::max(4.0f, g.radius * 0.06f);
        const Vec3 d = enhance::normalized(w.direction({0, 1, 0})) * len, u = enhance::normalized(w.direction({0, 0, -1})) * (len * 0.4f);
        float col[3] = {1, 1, 0.2f};
        if (at.kind == "Phaser") col[0] = 1, col[1] = 0.5f, col[2] = 0.1f;
        else if (at.kind == "Torpedo") col[0] = 1, col[1] = 0.15f, col[2] = 0.1f;
        else if (at.kind == "Engine") col[0] = 0.3f, col[1] = 0.6f, col[2] = 1;
        else if (at.kind == "Tractor") col[0] = 0.5f, col[1] = 1, col[2] = 0.6f;
        else if (at.kind == "Shield") col[0] = 0.4f, col[1] = 0.8f, col[2] = 1;
        else if (at.kind == "Shuttle") col[0] = 1, col[1] = 1, col[2] = 1;
        auto seg = [&](Vec3 a0, Vec3 b0, float k) {
          const float l[14] = {a0.x, a0.y, a0.z, col[0] * k, col[1] * k, col[2] * k, 1, b0.x, b0.y, b0.z, col[0] * k, col[1] * k, col[2] * k, 1};
          P.line_data.insert(P.line_data.end(), l, l + 14);
        };
        seg(o, o + d, 4);
        seg(o, o + u, 1.5f);
        const float s = len * 0.15f;
        seg(o - Vec3{s, 0, 0}, o + Vec3{s, 0, 0}, 4);
        seg(o - Vec3{0, s, 0}, o + Vec3{0, s, 0}, 4);
        seg(o - Vec3{0, 0, s}, o + Vec3{0, 0, s}, 4);
      }
    if (dbg.bounds) {
      const Vec3 lo = a.min, hi = a.max;
      for (int e = 0; e < 12; ++e) {
        static const int E[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        auto corner = [&](int k) { return in.world.point({k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z}); };
        const Vec3 a0 = corner(E[e][0]), b0 = corner(E[e][1]);
        const float l[14] = {a0.x, a0.y, a0.z, 0.2f, 1.2f, 0.4f, 1, b0.x, b0.y, b0.z, 0.2f, 1.2f, 0.4f, 1};
        P.line_data.insert(P.line_data.end(), l, l + 14);
      }
    }
  }
  if (items.any_shadow) {
    items.shadow_centre = (smin + smax) * 0.5f;
    items.shadow_radius = enhance::length(smax - smin) * 0.5f;
  }
  std::sort(items.blend.begin(), items.blend.end(), [](const DrawItem& x, const DrawItem& y) { return x.depth > y.depth; });
}

static void bind_texture(int unit, GLuint t) {
  gl.ActiveTexture(GLenum(GL_TEXTURE0 + unit));
  gl.BindTexture(GL_TEXTURE_2D, t);
}

static void draw_items(ModelRenderer::Impl& P, const std::vector<DrawItem>& items, bool blend, ModelRenderer::Stats& stats, const ModelRenderer::Debug& dbg) {
  Prog& pr = P.model;
  for (const DrawItem& it : items) {
    const enhance::ModelAsset& a = *it.model->asset;
    const enhance::Material def;
    const enhance::Material& m = it.prim->material >= 0 ? a.materials[std::size_t(it.prim->material)] : def;
    set_mat4(pr["u_model"], it.world);
    set_mat3(pr["u_nmat"], enhance::transpose(enhance::inverse(it.world)));
    gl.Uniform1f(pr["u_tan_sign"], it.flip ? -1.0f : 1.0f);
    gl.FrontFace(it.flip ? GL_CW : GL_CCW);
    if (m.double_sided || dbg.wireframe) gl.Disable(GL_CULL_FACE); else gl.Enable(GL_CULL_FACE);
    int has = 0;
    auto tex = [&](const enhance::TextureRef& t, int unit, int bit, GLuint fallback) {
      GLuint id = fallback;
      if (t.valid() && std::size_t(t.image) < it.model->textures.size() && it.model->textures[std::size_t(t.image)]) {
        id = it.model->textures[std::size_t(t.image)];
        has |= bit;
        gl.ActiveTexture(GLenum(GL_TEXTURE0 + unit));
        gl.BindTexture(GL_TEXTURE_2D, id);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, t.wrap_s);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, t.wrap_t);
        return;
      }
      bind_texture(unit, id);
    };
    tex(m.base, 0, 1, P.white_srgb);
    tex(m.metal_rough, 1, 2, P.white);
    tex(m.normal, 2, 4, P.flat_normal);
    tex(m.occlusion, 3, 8, P.white);
    tex(m.emission, 4, 16, P.white_srgb);
    gl.Uniform1i(pr["m_has"], has);
    gl.Uniform4i(pr["m_uv"], m.base.uv, m.metal_rough.uv, m.normal.uv, m.occlusion.uv);
    gl.Uniform1i(pr["m_uv_emis"], m.emission.uv);
    // glTF factors are linear already (baseColorFactor too)
    gl.Uniform4f(pr["m_base"], m.base_colour[0], m.base_colour[1], m.base_colour[2], m.base_colour[3]);
    gl.Uniform1f(pr["m_metal"], m.metallic);
    gl.Uniform1f(pr["m_rough"], m.roughness);
    gl.Uniform1f(pr["m_nscale"], m.normal.valid() ? m.normal.scale : 1.0f);
    gl.Uniform1f(pr["m_occ"], m.occlusion.valid() ? m.occlusion.scale : 1.0f);
    gl.Uniform1f(pr["m_cutoff"], m.alpha_cutoff);
    gl.Uniform1i(pr["m_alpha"], m.alpha == enhance::AlphaMode::Mask ? 1 : m.alpha == enhance::AlphaMode::Blend ? 2 : 0);
    gl.Uniform1i(pr["m_unlit"], m.unlit ? 1 : 0);
    set3(pr["m_emis"], it.emission);
    static const float lodcol[4][3] = {{0.3f, 1, 0.4f}, {1, 0.9f, 0.2f}, {1, 0.45f, 0.15f}, {1, 0.2f, 0.6f}};
    gl.Uniform3f(pr["u_lodcol"], lodcol[std::min(it.lod, 3)][0], lodcol[std::min(it.lod, 3)][1], lodcol[std::min(it.lod, 3)][2]);
    (void)blend;
    gl.BindVertexArray(it.prim->vao);
    gl.DrawElements(GL_TRIANGLES, it.prim->count, GL_UNSIGNED_INT, nullptr);
    stats.draw_calls++;
    stats.triangles += std::size_t(it.prim->count / 3);
  }
  gl.FrontFace(GL_CCW);
}

static void render_shadow(ModelRenderer::Impl& P, const FrameItems& items, const RenderLight& sun, int size, const std::vector<DrawItem>& casters) {
  if (!P.shadow_target(size)) { P.shadow_ready = false; return; }
  const Vec3 L = enhance::normalized(sun.direction);
  const float r = std::max(items.shadow_radius, 1.0f);
  const Vec3 up = std::fabs(L.y) < 0.95f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
  Mat4 view = Mat4::look_at(items.shadow_centre - L * (r * 2), items.shadow_centre, up);
  // keep the map's texels in place while the scene moves (less shimmer)
  const float texel = 2 * r / float(size);
  const Vec3 o = view.point(items.shadow_centre);
  const float sx = std::fmod(o.x, texel), sy = std::fmod(o.y, texel);
  view = Mat4::translation({-sx, -sy, 0}) * view;
  P.light_vp = Mat4::ortho(-r, r, -r, r, 0.01f, r * 4) * view;
  gl.BindFramebuffer(GL_FRAMEBUFFER, P.shadow_fb);
  gl.Viewport(0, 0, size, size);
  gl.ClearDepth(1);
  gl.Clear(GL_DEPTH_BUFFER_BIT);
  gl.Enable(GL_DEPTH_TEST);
  gl.DepthFunc(GL_LESS);
  gl.DepthMask(GL_TRUE);
  gl.Disable(GL_CULL_FACE);  // thin hull parts cast from both sides
  gl.Enable(GL_POLYGON_OFFSET_FILL);
  gl.PolygonOffset(1.5f, 2.0f);
  gl.UseProgram(P.shadow.id);
  for (const DrawItem& it : casters) {
    if (!it.shadows) continue;
    set_mat4(P.shadow["u_mvp"], P.light_vp * it.world);
    gl.BindVertexArray(it.prim->vao);
    gl.DrawElements(GL_TRIANGLES, it.prim->count, GL_UNSIGNED_INT, nullptr);
  }
  gl.Disable(GL_POLYGON_OFFSET_FILL);
  P.shadow_ready = true;
}

// Model drawing uniforms common to both outputs.
static void model_uniforms(ModelRenderer::Impl& P, const RenderQuality& q, int out, int tonemap, float exposure, bool shadow, bool game_depth,
                           float depth_scale, const ModelRenderer::Debug& dbg) {
  Prog& pr = P.model;
  gl.UseProgram(pr.id);
  gl.Uniform1i(pr["t_base"], 0);
  gl.Uniform1i(pr["t_mr"], 1);
  gl.Uniform1i(pr["t_nrm"], 2);
  gl.Uniform1i(pr["t_occ"], 3);
  gl.Uniform1i(pr["t_emis"], 4);
  gl.Uniform1i(pr["t_shadow"], 5);
  set_mat4(pr["u_view"], P.cam.view);
  set_mat4(pr["u_proj"], P.cam.projection);
  set_mat4(pr["u_light_vp"], P.light_vp);
  set3(pr["u_eye"], P.cam.eye);
  std::vector<const RenderLight*> dirs, points;
  Vec3 amb{0, 0, 0};
  for (const RenderLight& l : P.lights) {
    if (l.type == RenderLight::Type::Directional && dirs.size() < 4) dirs.push_back(&l);
    else if (l.type == RenderLight::Type::Point && int(points.size()) < std::min(8, q.max_point_lights)) points.push_back(&l);
    else if (l.type == RenderLight::Type::Ambient) amb += Vec3{l.colour[0], l.colour[1], l.colour[2]};
  }
  gl.Uniform1i(pr["u_ndir"], int(dirs.size()));
  for (std::size_t i = 0; i < dirs.size(); ++i) {
    const std::string k = "[" + std::to_string(i) + "]";
    set3(pr[("u_dir" + k).c_str()], -enhance::normalized(dirs[i]->direction));
    gl.Uniform3f(pr[("u_dcol" + k).c_str()], dirs[i]->colour[0], dirs[i]->colour[1], dirs[i]->colour[2]);
  }
  const bool env = P.env_on && P.sky_made;
  gl.Uniform1i(pr["u_has_env"], env ? 1 : 0);
  gl.Uniform1i(pr["t_env"], 6);
  gl.ActiveTexture(GL_TEXTURE6);
  gl.BindTexture(GL_TEXTURE_CUBE_MAP, env ? P.sky_cube : P.black_cube);
  gl.ActiveTexture(GL_TEXTURE0);
  if (env) {
    set_mat3(pr["u_env_rot"], P.env_rot);
    float sh[27];
    for (int i = 0; i < 9; ++i) sh[i * 3] = P.sky_sh[i].x, sh[i * 3 + 1] = P.sky_sh[i].y, sh[i * 3 + 2] = P.sky_sh[i].z;
    gl.Uniform3fv(pr["u_sh[0]"], 9, sh);
    set3(pr["u_amb"], P.env_ambient);
    const float lum = 0.2126f * P.env_ambient.x + 0.7152f * P.env_ambient.y + 0.0722f * P.env_ambient.z;
    gl.Uniform1f(pr["u_env_gain"], P.env_gain * lum / std::max(P.sky_average, 1e-6f));
    gl.Uniform1f(pr["u_env_lod"], float(std::max(1, P.sky_levels - 2)));
  }
  gl.Uniform1i(pr["u_shadow"], shadow && P.shadow_ready ? 1 : 0);
  gl.Uniform1f(pr["u_shadow_texel"], P.shadow_size ? 1.0f / float(P.shadow_size) : 0.001f);
  gl.Uniform1f(pr["u_shadow_soft"], q.shadow_softness);
  bind_texture(5, P.shadow_tex);  // (made at init: a sampler2DShadow needs a depth texture bound)
  gl.Uniform1i(pr["u_npoint"], int(points.size()));
  for (std::size_t i = 0; i < points.size(); ++i) {
    const std::string k = "[" + std::to_string(i) + "]";
    set3(pr[("u_ppos" + k).c_str()], points[i]->position);
    gl.Uniform3f(pr[("u_pcol" + k).c_str()], points[i]->colour[0], points[i]->colour[1], points[i]->colour[2]);
    gl.Uniform1f(pr[("u_prange" + k).c_str()], points[i]->range);
  }
  gl.Uniform3f(pr["u_sky"], P.env.sky[0] + amb.x, P.env.sky[1] + amb.y, P.env.sky[2] + amb.z);
  gl.Uniform3f(pr["u_ground"], P.env.ground[0] + amb.x * 0.5f, P.env.ground[1] + amb.y * 0.5f, P.env.ground[2] + amb.z * 0.5f);
  gl.Uniform1i(pr["u_envlight"], q.environment_light ? 1 : 0);
  gl.Uniform1i(pr["u_out"], out);
  gl.Uniform1i(pr["u_tonemap"], tonemap);
  gl.Uniform1f(pr["u_exposure"], exposure);
  gl.Uniform1f(pr["u_glint"], 2.5f);
  gl.Uniform1i(pr["u_game_depth"], game_depth ? 1 : 0);
  gl.Uniform1f(pr["u_depth_scale"], depth_scale);
  gl.Uniform1i(pr["u_debug"], dbg.view);
}

static void draw_lines(ModelRenderer::Impl& P, bool ldr) {
  if (P.line_data.empty()) return;
  if (ldr)  // drawn into a tone-mapped picture: keep the colours in range
    for (std::size_t i = 0; i < P.line_data.size(); i += 7)
      for (int k = 3; k < 6; ++k) P.line_data[i + std::size_t(k)] = std::min(1.0f, P.line_data[i + std::size_t(k)] * 0.25f);
  gl.UseProgram(P.line.id);
  set_mat4(P.line["u_vp"], P.cam.projection * P.cam.view);
  gl.BindVertexArray(P.line_vao);
  gl.BindBuffer(GL_ARRAY_BUFFER, P.line_vbo);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(P.line_data.size() * 4), P.line_data.data(), GL_STREAM_DRAW);
  gl.Disable(GL_CULL_FACE);
  gl.DepthFunc(GL_ALWAYS);
  gl.DrawArrays(GL_LINES, 0, GLsizei(P.line_data.size() / 7));
  gl.DepthFunc(GL_LEQUAL);
}

void ModelRenderer::render_hdr(unsigned target_fbo, int x, int y, int w, int h, const RenderQuality& q) {
  Impl& P = *p_;
  stats_ = Stats{.gpu_ms = stats_.gpu_ms};
  if (w <= 0 || h <= 0 || !ready_) return;
  // timing: read the query from two frames ago, start this one
  if (P.queries[0] && gl.GetQueryObjectui64v) {
    const int slot = P.query_frame & 1;
    if (P.query_live[slot]) {
      GLint avail = 0;
      gl.GetQueryObjectiv(P.queries[slot], GL_QUERY_RESULT_AVAILABLE, &avail);
      if (avail) {
        std::uint64_t ns = 0;
        gl.GetQueryObjectui64v(P.queries[slot], GL_QUERY_RESULT, &ns);
        stats_.gpu_ms = double(ns) / 1e6;
      }
    }
    gl.BeginQuery(GL_TIME_ELAPSED, P.queries[slot]);
  }
  const int samples = std::max(1, q.samples);
  if (!P.hdr_targets(w, h, samples)) return;
  FrameItems items;
  gather(P, q, items, stats_, debug);
  const RenderLight* sun = nullptr;
  for (const RenderLight& l : P.lights)
    if (l.type == RenderLight::Type::Directional) { sun = &l; break; }
  const bool shadows = q.shadows && sun && sun->shadows && items.any_shadow && debug.view == 0;
  if (shadows) {
    // casters: the visible opaque parts (parts outside the view do not cast into it; enough for ships)
    render_shadow(P, items, *sun, std::max(256, q.shadow_size), items.opaque);
  } else P.shadow_ready = false;

  // the scene into the HDR target
  gl.BindFramebuffer(GL_FRAMEBUFFER, P.msaa_fb);
  gl.Viewport(0, 0, w, h);
  gl.Disable(GL_SCISSOR_TEST);
  gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  gl.DepthMask(GL_TRUE);
  gl.ClearColor(P.env.background[0], P.env.background[1], P.env.background[2], 1);
  gl.ClearDepth(1);
  gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  if (samples > 1) gl.Enable(GL_MULTISAMPLE);
  // stars (behind everything, added)
  if (P.env.star_count > 0 && P.env.star_brightness > 0 && debug.view == 0) {
    P.make_stars(P.env.star_count, P.env.star_seed);
    gl.UseProgram(P.star.id);
    Mat4 rot = P.cam.view;
    rot.at(0, 3) = rot.at(1, 3) = rot.at(2, 3) = 0;
    set_mat4(P.star["u_view"], rot);
    set_mat4(P.star["u_proj"], P.cam.projection);
    gl.Uniform1f(P.star["u_warp"], P.env.warp);
    gl.Uniform1f(P.star["u_size"], std::max(1.0f, float(h) / 900.0f) * 1.6f);
    gl.Uniform1f(P.star["u_bright"], P.env.star_brightness * (1.0f + P.env.warp * 2.0f));
    gl.Uniform1i(P.star["u_ldr"], 0);
    gl.Disable(GL_DEPTH_TEST);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    gl.Enable(GL_PROGRAM_POINT_SIZE);
    gl.BindVertexArray(P.star_vao);
    if (P.env.warp > 0.001f) {
      gl.Uniform1i(P.star["u_lines"], 1);
      gl.DrawArrays(GL_LINES, 0, P.star_count * 2);
    } else {
      gl.Uniform1i(P.star["u_lines"], 0);
      gl.DrawArrays(GL_POINTS, 0, P.star_count * 2);  // tails coincide with heads when not warping (and are black)
    }
    gl.Disable(GL_BLEND);
  }
  if (P.env.drift_count > 0 && P.env.star_brightness > 0 && debug.view == 0) {
    P.make_drift(P.env.drift_count, P.env.star_seed);
    const float depth = std::max(1.0f, P.env.drift_depth);
    auto wrap = [&](float v) { v /= depth; return v - std::floor(v); };
    const Vec3 at = P.cam.eye + P.env.star_travel, open = P.env.open_eye + P.env.open_travel;
    gl.UseProgram(P.drift.id);
    set_mat4(P.drift["u_view"], P.cam.view);
    set_mat4(P.drift["u_open_view"], P.env.open_view);
    set_mat4(P.drift["u_proj"], P.cam.projection);
    set3(P.drift["u_place"], {wrap(at.x), wrap(at.y), wrap(at.z)});
    set3(P.drift["u_back"], at - open);
    gl.Uniform1f(P.drift["u_depth"], depth);
    gl.Uniform1f(P.drift["u_bright"], P.env.star_brightness);
    gl.Uniform2f(P.drift["u_px"], float(w), float(h));
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    gl.BindVertexArray(P.drift_vao);
    gl.DrawArrays(GL_TRIANGLES, 0, P.drift_count * 6);
    gl.Disable(GL_BLEND);
  }
  // painted skies, over the stars
  for (const RenderBackdrop& b : P.backdrops) {
    if (b.shader < 0 || std::size_t(b.shader) >= P.backdrop_progs.size() || b.opacity <= 0) continue;
    Prog& prog = P.backdrop_progs[std::size_t(b.shader)];
    if (!prog.id) continue;
    gl.UseProgram(prog.id);
    gl.Uniform2f(prog["u_size"], float(w), float(h));
    gl.Uniform1f(prog["u_progress"], b.progress);
    set3(prog["u_eye"], P.cam.eye);
    const Mat4& v = P.cam.view;
    const float axes[9] = {v.at(0, 0), v.at(0, 1), v.at(0, 2), v.at(1, 0), v.at(1, 1), v.at(1, 2), -v.at(2, 0), -v.at(2, 1), -v.at(2, 2)};
    gl.UniformMatrix3fv(prog["u_view"], 1, GL_FALSE, axes);
    gl.Uniform1f(prog["u_zoom"], P.cam.projection.at(1, 1));
    set3(prog["u_sun"], enhance::normalized(b.sun));
    gl.Uniform1f(prog["u_opacity"], std::min(1.0f, b.opacity));
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_CULL_FACE);
    gl.DepthMask(GL_FALSE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.BindVertexArray(P.empty_vao);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  }
  gl.Enable(GL_DEPTH_TEST);
  gl.DepthFunc(GL_LEQUAL);
  // planets (opaque sphere, then the air shell added)
  for (const RenderPlanet& pl : P.planets) {
    gl.UseProgram(P.planet.id);
    const Mat4 model = Mat4::translation(pl.position) * Mat4::rotation(Quat::axis_angle({0, 1, 0}, pl.spin)) * Mat4::scale({pl.radius, pl.radius, pl.radius});
    set_mat4(P.planet["u_model"], model);
    set_mat4(P.planet["u_view"], P.cam.view);
    set_mat4(P.planet["u_proj"], P.cam.projection);
    set3(P.planet["u_eye"], P.cam.eye);
    Vec3 sd{0, 1, 0}, sc{1, 1, 1};
    if (sun) { sd = -enhance::normalized(sun->direction); sc = {sun->colour[0], sun->colour[1], sun->colour[2]}; }
    set3(P.planet["u_sun_dir"], sd);
    set3(P.planet["u_sun_col"], sc);
    gl.Uniform3f(P.planet["u_colour"], pl.colour[0], pl.colour[1], pl.colour[2]);
    gl.Uniform3f(P.planet["u_atmo"], pl.atmosphere[0], pl.atmosphere[1], pl.atmosphere[2]);
    gl.Uniform1f(P.planet["u_night"], pl.night);
    gl.Uniform1i(P.planet["u_has_tex"], pl.texture ? 1 : 0);
    gl.Uniform1i(P.planet["u_tex"], 0);
    gl.Uniform1i(P.planet["u_ldr"], 0);
    bind_texture(0, pl.texture ? pl.texture : P.white_srgb);
    gl.Uniform1i(P.planet["u_air"], 0);
    gl.Disable(GL_CULL_FACE);
    gl.BindVertexArray(P.sphere_vao);
    gl.DrawElements(GL_TRIANGLES, P.sphere_count, GL_UNSIGNED_INT, nullptr);
    if (pl.atmosphere_thickness > 0) {
      const float s = pl.radius * (1 + pl.atmosphere_thickness);
      set_mat4(P.planet["u_model"], Mat4::translation(pl.position) * Mat4::scale({s, s, s}));
      gl.Uniform1i(P.planet["u_air"], 1);
      gl.Enable(GL_BLEND);
      gl.BlendFunc(GL_ONE, GL_ONE);
      gl.DepthMask(GL_FALSE);
      gl.DrawElements(GL_TRIANGLES, P.sphere_count, GL_UNSIGNED_INT, nullptr);
      gl.DepthMask(GL_TRUE);
      gl.Disable(GL_BLEND);
    }
  }
  // models
  model_uniforms(P, q, 0, int(q.tone_map), q.exposure * P.env.exposure, shadows, false, 1, debug);
  if (debug.wireframe) gl.PolygonMode(GL_FRONT_AND_BACK, GL_LINE);
  draw_items(P, items.opaque, false, stats_, debug);
  if (!items.blend.empty()) {
    gl.Enable(GL_BLEND);
    gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.DepthMask(GL_FALSE);
    draw_items(P, items.blend, true, stats_, debug);
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  }
  if (debug.wireframe) gl.PolygonMode(GL_FRONT_AND_BACK, GL_FILL);
  // bursts of light (added; hidden by what stands in front of them)
  for (const RenderFlare& f : P.flares) {
    const Mat4 m = P.cam.projection * P.cam.view;
    float c[4];
    for (int k = 0; k < 4; ++k) c[k] = m.at(k, 0) * f.position.x + m.at(k, 1) * f.position.y + m.at(k, 2) * f.position.z + m.at(k, 3);
    if (c[3] <= 0 || f.size <= 0 || f.colour[0] + f.colour[1] + f.colour[2] <= 0) continue;
    gl.UseProgram(P.flare.id);
    gl.Uniform4f(P.flare["u_centre"], c[0], c[1], c[2], c[3]);
    gl.Uniform2f(P.flare["u_reach"], std::max({f.horizontal, f.size * 10, f.beam ? f.vertical : 0.0f}), std::max(f.vertical, f.size * 10));
    gl.Uniform1f(P.flare["u_aspect"], float(w) / float(h));
    gl.Uniform3f(P.flare["u_colour"], f.colour[0], f.colour[1], f.colour[2]);
    gl.Uniform1f(P.flare["u_size"], f.size);
    gl.Uniform1f(P.flare["u_vertical"], f.vertical);
    gl.Uniform1f(P.flare["u_horizontal"], f.horizontal);
    gl.Uniform1i(P.flare["u_beam"], f.beam);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    gl.DepthMask(GL_FALSE);
    gl.BindVertexArray(P.empty_vao);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  }
  draw_lines(P, false);

  // resolve, bloom, composite
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, P.msaa_fb);
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, P.resolve_fb);
  gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_CULL_FACE);
  gl.BindVertexArray(P.empty_vao);
  const bool bloom = q.bloom && P.bloom_levels > 1 && q.bloom_strength * P.env.bloom > 0 && debug.view == 0;
  if (bloom) {
    gl.BindFramebuffer(GL_FRAMEBUFFER, P.bloom_fb[0]);
    gl.Viewport(0, 0, P.bloom_w[0], P.bloom_h[0]);
    gl.UseProgram(P.prefilter.id);
    gl.Uniform1i(P.prefilter["u_src"], 0);
    gl.Uniform2f(P.prefilter["u_texel"], 1.0f / float(w), 1.0f / float(h));
    gl.Uniform1f(P.prefilter["u_threshold"], q.bloom_threshold);
    bind_texture(0, P.resolve_tex);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.UseProgram(P.down.id);
    gl.Uniform1i(P.down["u_src"], 0);
    for (int i = 1; i < P.bloom_levels; ++i) {
      gl.BindFramebuffer(GL_FRAMEBUFFER, P.bloom_fb[i]);
      gl.Viewport(0, 0, P.bloom_w[i], P.bloom_h[i]);
      gl.Uniform2f(P.down["u_texel"], 1.0f / float(P.bloom_w[i - 1]), 1.0f / float(P.bloom_h[i - 1]));
      bind_texture(0, P.bloom_tex[i - 1]);
      gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
    gl.UseProgram(P.up.id);
    gl.Uniform1i(P.up["u_src"], 0);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    for (int i = P.bloom_levels - 1; i > 0; --i) {
      gl.BindFramebuffer(GL_FRAMEBUFFER, P.bloom_fb[i - 1]);
      gl.Viewport(0, 0, P.bloom_w[i - 1], P.bloom_h[i - 1]);
      gl.Uniform2f(P.up["u_texel"], 1.0f / float(P.bloom_w[i]), 1.0f / float(P.bloom_h[i]));
      bind_texture(0, P.bloom_tex[i]);
      gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
    gl.Disable(GL_BLEND);
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fbo);
  gl.Viewport(x, y, w, h);
  gl.UseProgram(P.composite.id);
  gl.Uniform1i(P.composite["u_scene"], 0);
  gl.Uniform1i(P.composite["u_bloom_tex"], 1);
  gl.Uniform1i(P.composite["u_has_bloom"], bloom ? 1 : 0);
  gl.Uniform1f(P.composite["u_bloom"], q.bloom_strength * P.env.bloom / float(std::max(1, P.bloom_levels - 1)) * 2.0f);
  gl.Uniform1f(P.composite["u_exposure"], q.exposure * P.env.exposure);
  gl.Uniform1i(P.composite["u_tonemap"], debug.view >= 1 && debug.view <= 5 ? 3 : int(q.tone_map));
  gl.Uniform1f(P.composite["u_fade"], P.env.fade);
  gl.Uniform1f(P.composite["u_flash"], P.env.flash);
  bind_texture(0, P.resolve_tex);
  bind_texture(1, bloom ? P.bloom_tex[0] : P.black);
  gl.DrawArrays(GL_TRIANGLES, 0, 3);
  gl.BindVertexArray(0);
  gl.ActiveTexture(GL_TEXTURE0);
  if (P.queries[0] && gl.EndQuery) {
    gl.EndQuery(GL_TIME_ELAPSED);
    P.query_live[P.query_frame & 1] = true;
    P.query_frame++;
  }
}

void ModelRenderer::render_inline(const InlineOptions& o, const RenderQuality& q) {
  Impl& P = *p_;
  stats_ = Stats{};
  if (!ready_) return;
  GLint fbo = 0, vp[4] = {};
  gl.GetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
  gl.GetIntegerv(GL_VIEWPORT, vp);
  FrameItems items;
  gather(P, q, items, stats_, debug);
  const RenderLight* sun = nullptr;
  for (const RenderLight& l : P.lights)
    if (l.type == RenderLight::Type::Directional) { sun = &l; break; }
  const bool shadows = o.shadows && sun && sun->shadows && items.any_shadow;
  if (shadows) {
    // (the caller's scissor box would clip the shadow map too)
    const bool scissor = gl.IsEnabled(GL_SCISSOR_TEST);
    gl.Disable(GL_SCISSOR_TEST);
    render_shadow(P, items, *sun, o.shadow_size, items.opaque);
    gl.BindFramebuffer(GL_FRAMEBUFFER, GLuint(fbo));
    gl.Viewport(vp[0], vp[1], vp[2], vp[3]);
    if (scissor) gl.Enable(GL_SCISSOR_TEST);
  } else P.shadow_ready = false;
  gl.Enable(GL_DEPTH_TEST);
  gl.DepthMask(GL_TRUE);
  gl.DepthFunc(o.game_depth ? GL_GREATER : GL_LEQUAL);
  model_uniforms(P, q, 1, int(o.tone_map), o.exposure, shadows, o.game_depth, o.depth_scale, debug);
  draw_items(P, items.opaque, false, stats_, debug);
  if (!items.blend.empty()) {
    gl.Enable(GL_BLEND);
    gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.DepthMask(GL_FALSE);
    draw_items(P, items.blend, true, stats_, debug);
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  }
  draw_lines(P, true);
  gl.Disable(GL_CULL_FACE);
  gl.BindVertexArray(0);
  gl.ActiveTexture(GL_TEXTURE0);
}

void ModelRenderer::draw_2d_at(unsigned target_fbo, int x, int y, int w, int h, const std::vector<Vertex2D>& tris, unsigned texture, bool rgba) {
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fbo);
  gl.Viewport(x, y, w, h);
  draw_2d(tris, texture, rgba, w, h);
}

void ModelRenderer::draw_2d(const std::vector<Vertex2D>& tris, unsigned texture, bool rgba, int vw, int vh) {
  if (tris.empty()) return;
  Impl& P = *p_;
  gl.UseProgram(P.ui.id);
  gl.Uniform2f(P.ui["u_size"], float(vw), float(vh));
  gl.Uniform1i(P.ui["u_tex"], 0);
  gl.Uniform1i(P.ui["u_rgba"], rgba ? 1 : 0);
  gl.Uniform1i(P.ui["u_plain"], texture ? 0 : 1);
  bind_texture(0, texture ? texture : P.white);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_CULL_FACE);
  gl.Enable(GL_BLEND);
  gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  gl.BindVertexArray(P.ui_vao);
  gl.BindBuffer(GL_ARRAY_BUFFER, P.ui_vbo);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(tris.size() * sizeof(Vertex2D)), tris.data(), GL_STREAM_DRAW);
  gl.DrawArrays(GL_TRIANGLES, 0, GLsizei(tris.size()));
  gl.Disable(GL_BLEND);
  gl.BindVertexArray(0);
}

// ---- the generated sky ----

bool ModelRenderer::sky_made() const { return p_->sky_made; }

void ModelRenderer::make_sky(const SkySettings& k) {
  Impl& P = *p_;
  if (!ready_ || (P.sky_made && P.sky_settings == k)) return;
  P.sky_settings = k;
  const SkyModel sky(k);
  const int n = std::clamp(k.size, 16, 1024);
  std::vector<float> face(std::size_t(n) * n * 3);
  double sh[9][3] = {};
  double total = 0, lum_sum = 0;
  if (!P.sky_cube) gl.GenTextures(1, &P.sky_cube);
  gl.BindTexture(GL_TEXTURE_CUBE_MAP, P.sky_cube);
  gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  for (int f = 0; f < 6; ++f) {
    for (int y = 0; y < n; ++y)
      for (int x = 0; x < n; ++x) {
        const float sc = (float(x) + 0.5f) / float(n) * 2 - 1, tc = (float(y) + 0.5f) / float(n) * 2 - 1;
        const Vec3 d = cube_direction(f, sc, tc);
        const Vec3 c = sky.radiance(d);
        float* px = &face[(std::size_t(y) * n + x) * 3];
        px[0] = c.x, px[1] = c.y, px[2] = c.z;
        // its share of the sphere, for the spherical harmonics of the light
        const float t = 1 + sc * sc + tc * tc;
        const double dw = (4.0 / (double(n) * n)) / (double(t) * std::sqrt(double(t)));
        const double Y[9] = {0.282095, 0.488603 * d.y, 0.488603 * d.z, 0.488603 * d.x, 1.092548 * d.x * d.y, 1.092548 * d.y * d.z,
                             0.315392 * (3.0 * d.z * d.z - 1.0), 1.092548 * d.x * d.z, 0.546274 * (d.x * d.x - d.y * d.y)};
        for (int i = 0; i < 9; ++i) {
          sh[i][0] += Y[i] * c.x * dw;
          sh[i][1] += Y[i] * c.y * dw;
          sh[i][2] += Y[i] * c.z * dw;
        }
        total += dw;
        lum_sum += (0.2126 * c.x + 0.7152 * c.y + 0.0722 * c.z) * dw;
      }
    gl.TexImage2D(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f), 0, GL_RGB16F, n, n, 0, GL_RGB, GL_FLOAT, face.data());
  }
  gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
  gl.GenerateMipmap(GL_TEXTURE_CUBE_MAP);
  gl.BindTexture(GL_TEXTURE_CUBE_MAP, 0);
  gl.Enable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
  P.sky_levels = 1;
  for (int s = n; s > 1; s /= 2) ++P.sky_levels;
  P.sky_average = float(lum_sum / std::max(total, 1e-9));
  // the light from the sky, made to average 1 (its brightness comes from the game's ambient light), the
  // directional part a little softened
  const double e0 = 0.886227 * (0.2126 * sh[0][0] + 0.7152 * sh[0][1] + 0.0722 * sh[0][2]);
  for (int i = 0; i < 9; ++i) {
    const double k2 = (i == 0 ? 1.0 : 0.75) / std::max(e0, 1e-9);
    P.sky_sh[i] = Vec3{float(sh[i][0] * k2), float(sh[i][1] * k2), float(sh[i][2] * k2)};
  }
  // the point stars: two thirds anywhere, a third along the galaxy's band
  std::vector<float> v;
  v.reserve(std::size_t(std::max(0, k.stars)) * 14);
  std::uint32_t s = k.seed * 2246822519u + 3266489917u;
  auto rnd = [&] { s = s * 1664525u + 1013904223u; return float(s >> 8) / float(1u << 24); };
  const Vec3 e1 = enhance::normalized(enhance::cross(sky.plane, std::fabs(sky.plane.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
  const Vec3 e2 = enhance::cross(sky.plane, e1);
  for (int i = 0; i < k.stars; ++i) {
    Vec3 d;
    if (rnd() < 0.34f) {
      const float a = rnd() * 6.2831853f;
      const float lat = (rnd() + rnd() + rnd() - 1.5f) * 0.16f;
      d = enhance::normalized(e1 * std::cos(a) + e2 * std::sin(a) + sky.plane * lat);
    } else {
      const float z = rnd() * 2 - 1, a = rnd() * 6.2831853f, r = std::sqrt(std::max(0.0f, 1 - z * z));
      d = {r * std::cos(a), z, r * std::sin(a)};
    }
    const float b = 0.05f + 3.0f * std::pow(rnd(), 10.0f);  // many faint, a few bright
    const float t = rnd();
    Vec3 c = t < 0.15f ? Vec3{0.68f, 0.78f, 1.0f} : t < 0.7f ? Vec3{1, 1, 1} : t < 0.9f ? Vec3{1.0f, 0.9f, 0.74f} : Vec3{1.0f, 0.7f, 0.52f};
    c = c * b;
    const float head[7] = {d.x, d.y, d.z, c.x, c.y, c.z, 0};
    const float tail[7] = {d.x, d.y, d.z, c.x, c.y, c.z, 1};
    v.insert(v.end(), head, head + 7);
    v.insert(v.end(), tail, tail + 7);
  }
  if (!P.sky_star_vao) { gl.GenVertexArrays(1, &P.sky_star_vao); gl.GenBuffers(1, &P.sky_star_vbo); }
  GLint vao = 0;
  gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
  gl.BindVertexArray(P.sky_star_vao);
  gl.BindBuffer(GL_ARRAY_BUFFER, P.sky_star_vbo);
  gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * 4), v.data(), GL_STATIC_DRAW);
  gl.EnableVertexAttribArray(0);
  gl.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 28, nullptr);
  gl.EnableVertexAttribArray(1);
  gl.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 28, reinterpret_cast<const void*>(12));
  gl.BindVertexArray(GLuint(vao));
  P.sky_star_count = k.stars;
  P.sky_made = true;
}

void ModelRenderer::draw_sky(const Mat4& turn, const Mat4& projection, int height_px, float exposure, float brightness) {
  Impl& P = *p_;
  if (!ready_ || !P.sky_made) return;
  GLint vp[4] = {};
  gl.GetIntegerv(GL_VIEWPORT, vp);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_CULL_FACE);
  gl.Disable(GL_BLEND);
  gl.DepthMask(GL_FALSE);
  gl.UseProgram(P.sky.id);
  set_mat4(P.sky["u_inv"], enhance::inverse(projection * turn));
  gl.Uniform2f(P.sky["u_vp_size"], float(vp[2]), float(vp[3]));
  gl.Uniform2f(P.sky["u_vp_origin"], float(vp[0]), float(vp[1]));
  gl.Uniform1f(P.sky["u_gain"], brightness);
  gl.Uniform1f(P.sky["u_exposure"], exposure);
  gl.Uniform1i(P.sky["u_cube"], 0);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_CUBE_MAP, P.sky_cube);
  gl.BindVertexArray(P.empty_vao);
  gl.DrawArrays(GL_TRIANGLES, 0, 3);
  gl.BindTexture(GL_TEXTURE_CUBE_MAP, 0);
  if (P.sky_star_count > 0) {
    gl.UseProgram(P.star.id);
    set_mat4(P.star["u_view"], turn);
    set_mat4(P.star["u_proj"], projection);
    gl.Uniform1f(P.star["u_warp"], 0);
    gl.Uniform1f(P.star["u_size"], std::max(1.0f, float(height_px) / 900.0f) * 1.3f);
    gl.Uniform1f(P.star["u_bright"], brightness);
    gl.Uniform1i(P.star["u_lines"], 0);
    gl.Uniform1i(P.star["u_ldr"], 1);
    gl.Uniform1f(P.star["u_exposure"], exposure);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    gl.Enable(GL_PROGRAM_POINT_SIZE);
    gl.BindVertexArray(P.sky_star_vao);
    gl.DrawArrays(GL_POINTS, 0, P.sky_star_count * 2);
    gl.Disable(GL_PROGRAM_POINT_SIZE);
    gl.Disable(GL_BLEND);
  }
  gl.DepthMask(GL_TRUE);
  gl.BindVertexArray(0);
}

void ModelRenderer::set_environment(bool on, const Mat4& rot, const Vec3& ambient, float reflections) {
  p_->env_on = on;
  p_->env_rot = rot;
  p_->env_ambient = ambient;
  p_->env_gain = reflections;
}

void ModelRenderer::add_glow(unsigned src, int w, int h, unsigned target_fbo, const std::vector<std::array<int, 4>>& rects, float strength,
                             float threshold) {
  Impl& P = *p_;
  if (!ready_ || w < 8 || h < 8 || rects.empty() || strength <= 0) return;
  if (w != P.glow_src_w || h != P.glow_src_h || !P.glow_levels) {
    for (int i = 0; i < Impl::kLevelsGlow; ++i)
      if (P.glow_fb[i]) { gl.DeleteFramebuffers(1, &P.glow_fb[i]); gl.DeleteTextures(1, &P.glow_tex[i]); P.glow_fb[i] = P.glow_tex[i] = 0; }
    P.glow_levels = 0;
    int bw = w / 2, bh = h / 2;
    for (int i = 0; i < Impl::kLevelsGlow && bw >= 4 && bh >= 4; ++i, bw /= 2, bh /= 2) {
      P.glow_w[i] = bw, P.glow_h[i] = bh;
      gl.GenFramebuffers(1, &P.glow_fb[i]);
      gl.BindFramebuffer(GL_FRAMEBUFFER, P.glow_fb[i]);
      P.glow_tex[i] = P.make_tex(bw, bh, GL_R11F_G11F_B10F, GL_RGB, GL_FLOAT, nullptr, false, false);
      gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, P.glow_tex[i], 0);
      P.glow_levels = i + 1;
    }
    P.glow_src_w = w, P.glow_src_h = h;
  }
  if (P.glow_levels < 2) return;
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_CULL_FACE);
  gl.Disable(GL_BLEND);
  gl.BindVertexArray(P.empty_vao);
  gl.BindFramebuffer(GL_FRAMEBUFFER, P.glow_fb[0]);
  gl.Viewport(0, 0, P.glow_w[0], P.glow_h[0]);
  gl.UseProgram(P.prefilter.id);
  gl.Uniform1i(P.prefilter["u_src"], 0);
  gl.Uniform2f(P.prefilter["u_texel"], 1.0f / float(w), 1.0f / float(h));
  gl.Uniform1f(P.prefilter["u_threshold"], threshold);
  bind_texture(0, src);
  gl.DrawArrays(GL_TRIANGLES, 0, 3);
  gl.UseProgram(P.down.id);
  gl.Uniform1i(P.down["u_src"], 0);
  for (int i = 1; i < P.glow_levels; ++i) {
    gl.BindFramebuffer(GL_FRAMEBUFFER, P.glow_fb[i]);
    gl.Viewport(0, 0, P.glow_w[i], P.glow_h[i]);
    gl.Uniform2f(P.down["u_texel"], 1.0f / float(P.glow_w[i - 1]), 1.0f / float(P.glow_h[i - 1]));
    bind_texture(0, P.glow_tex[i - 1]);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
  }
  gl.UseProgram(P.up.id);
  gl.Uniform1i(P.up["u_src"], 0);
  gl.Enable(GL_BLEND);
  gl.BlendFunc(GL_ONE, GL_ONE);
  for (int i = P.glow_levels - 1; i > 0; --i) {
    gl.BindFramebuffer(GL_FRAMEBUFFER, P.glow_fb[i - 1]);
    gl.Viewport(0, 0, P.glow_w[i - 1], P.glow_h[i - 1]);
    gl.Uniform2f(P.up["u_texel"], 1.0f / float(P.glow_w[i]), 1.0f / float(P.glow_h[i]));
    bind_texture(0, P.glow_tex[i]);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fbo);
  gl.Viewport(0, 0, w, h);
  gl.UseProgram(P.glow_add.id);
  gl.Uniform1i(P.glow_add["u_src"], 0);
  gl.Uniform1f(P.glow_add["u_strength"], strength * 2.0f / float(std::max(1, P.glow_levels - 1)));
  bind_texture(0, P.glow_tex[0]);
  gl.Enable(GL_SCISSOR_TEST);
  for (const auto& r : rects) {
    gl.Scissor(r[0], r[1], std::max(0, r[2]), std::max(0, r[3]));
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
  }
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_BLEND);
  gl.BindVertexArray(0);
}

bool ModelRenderer::read_pixels(unsigned fbo, int x, int y, int w, int h, std::vector<std::uint8_t>& rgba) {
  if (w <= 0 || h <= 0) return false;
  std::vector<std::uint8_t> up(std::size_t(w) * h * 4);
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
  gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
  gl.ReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, up.data());
  rgba.resize(up.size());
  for (int row = 0; row < h; ++row)
    std::memcpy(&rgba[std::size_t(row) * w * 4], &up[std::size_t(h - 1 - row) * w * 4], std::size_t(w) * 4);
  for (std::size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255;
  return true;
}

}  // namespace afu::platform
