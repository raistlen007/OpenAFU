// SPDX-License-Identifier: GPL-3.0-or-later
// The soft stars, the glow of engines flaring up, the solid letters, the lattice noise and the painted skies' charts are by Scavanger.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include "model_renderer.h"

#include "gl_log.h"
#include "transporter_light.h"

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
  AFU_GL(void, BlendColor, (GLfloat, GLfloat, GLfloat, GLfloat))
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
  AFU_GL(void, TexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))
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
  AFU_GL(void, Uniform2fv, (GLint, GLsizei, const GLfloat*))
  AFU_GL(void, Uniform4fv, (GLint, GLsizei, const GLfloat*))
  AFU_GL(void, CopyTexImage2D, (GLenum, GLint, GLenum, GLint, GLint, GLsizei, GLsizei, GLint))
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
  AFU_GL(void, Flush, ())
  AFU_GL(void, DrawBuffer, (GLenum))
  AFU_GL(void, DrawBuffers, (GLsizei, const GLenum*))
  AFU_GL(void, ReadBuffer, (GLenum))
  // optional (timer queries)
  AFU_GL(void, GenQueries, (GLsizei, GLuint*))
  AFU_GL(void, DeleteQueries, (GLsizei, const GLuint*))
  AFU_GL(void, BeginQuery, (GLenum, GLuint))
  AFU_GL(void, EndQuery, (GLenum))
  AFU_GL(void, GetQueryObjectiv, (GLuint, GLenum, GLint*))
  AFU_GL(void, GetQueryObjectui64v, (GLuint, GLenum, std::uint64_t*))
  AFU_GL(void, QueryCounter, (GLuint, GLenum))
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
  R(DepthMask) R(ColorMask) R(BlendFunc) R(BlendFuncSeparate) R(BlendColor) R(CullFace) R(FrontFace) R(PolygonMode) R(PolygonOffset)
  R(GetIntegerv) R(GetBooleanv) R(GetFloatv) R(GenTextures) R(DeleteTextures) R(BindTexture) R(ActiveTexture) R(TexImage2D) R(TexImage3D) R(TexParameteri)
  R(TexParameterf) R(TexParameterfv) R(PixelStorei) R(GenerateMipmap) R(CreateShader) R(DeleteShader) R(ShaderSource)
  R(CompileShader) R(GetShaderiv) R(GetShaderInfoLog) R(CreateProgram) R(DeleteProgram) R(AttachShader) R(BindAttribLocation)
  R(LinkProgram) R(GetProgramiv) R(GetProgramInfoLog) R(UseProgram) R(GetUniformLocation) R(Uniform1i) R(Uniform1f) R(Uniform2f)
  R(Uniform3f) R(Uniform4f) R(Uniform4i) R(Uniform3fv) R(Uniform2fv) R(Uniform4fv) R(CopyTexImage2D) R(Uniform1fv) R(UniformMatrix4fv) R(UniformMatrix3fv) R(GenVertexArrays)
  R(DeleteVertexArrays) R(BindVertexArray) R(GenBuffers) R(DeleteBuffers) R(BindBuffer) R(BufferData) R(VertexAttribPointer)
  R(VertexAttrib4f) R(EnableVertexAttribArray) R(DisableVertexAttribArray) R(DrawArrays) R(DrawElements) R(ReadPixels)
  R(GenFramebuffers) R(DeleteFramebuffers) R(BindFramebuffer) R(GenRenderbuffers) R(DeleteRenderbuffers) R(BindRenderbuffer)
  R(RenderbufferStorage) R(RenderbufferStorageMultisample) R(FramebufferRenderbuffer) R(FramebufferTexture2D)
  R(CheckFramebufferStatus) R(BlitFramebuffer) R(DrawBuffer) R(DrawBuffers) R(Flush) R(ReadBuffer)
  O(GenQueries) O(DeleteQueries) O(BeginQuery) O(EndQuery) O(GetQueryObjectiv) O(GetQueryObjectui64v) O(QueryCounter)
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
invariant gl_Position;   // (the depth-only pass must land on exactly the same depths)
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
uniform float u_opacity;        // of the whole model (a ship that cloaks)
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
    // (7 x 7 places. Every other one first: where these all agree, as on most of a hull, the rest are not needed)
    float lit = 0.0;
    for (int y = -3; y <= 3; y += 2)
      for (int x = -3; x <= 3; x += 2) {
        float k = texture(t_shadow, vec3(p.xy + vec2(x, y) * u_shadow_texel * u_shadow_soft, p.z - bias));
        s += (4.0 - abs(float(x))) * (4.0 - abs(float(y))) * k;
        lit += k;
      }
    if (lit <= 0.0) return 0.0;
    if (lit >= 16.0) return 1.0;
    for (int y = -3; y <= 3; ++y)
      for (int x = -3; x <= 3; ++x)
        if ((x & 1) == 0 || (y & 1) == 0)
          s += (4.0 - abs(float(x))) * (4.0 - abs(float(y))) * texture(t_shadow, vec3(p.xy + vec2(x, y) * u_shadow_texel * u_shadow_soft, p.z - bias));
    return s / 256.0;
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
      if (i == 0 && l.r + l.g + l.b > 0.0) l *= shadow_at(n, u_dir[i]);
      c += l;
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

  float alpha = (m_alpha == 2 ? base.a : 1.0) * u_opacity;
  // the glow: what the surface gives off, and only the brightest glints of reflected light
  o_glow = vec4(raw ? vec3(0.0) : (max(emis, 0.0) + max(c - emis - vec3(u_glint), 0.0)) * u_exposure, alpha);
  if (u_out == 1) {
    vec3 o = raw ? c : tone(c * u_exposure, u_tonemap);
    o_col = vec4(to_srgb(o), alpha);
  } else {
    // HDR target: debug views of plain values are shown as they are (inverse of the exposure)
    o_col = vec4(raw ? c / max(u_exposure, 1e-4) : c, alpha);
  }
#ifdef OWN_DEPTH   // (a shader that writes the depth is run for hidden surfaces too)
  if (u_game_depth) gl_FragDepth = clamp(u_depth_scale / max(v_ahead, 1e-3), 0.0, 1.0);
  else gl_FragDepth = gl_FragCoord.z;
#endif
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

// A ship drawn by itself, seen as through running water, over the scene (a cloak going up or down).
const char* kRippleFs = R"(
uniform sampler2D u_ship;       // premultiplied
uniform vec2 u_centre;          // the middle of the waves, pixels
uniform float u_size, u_length; // pixels
uniform float u_turns;          // waves gone by
uniform float u_opacity, u_depth;
out vec4 o_col;
void main() {
  float a = (length(gl_FragCoord.xy - u_centre) / u_length + u_turns) * 6.2831853;
  vec2 off = u_size * vec2(0.6 * sin(a + 1.3), sin(a));
  vec4 c = texture(u_ship, (gl_FragCoord.xy + off) / vec2(textureSize(u_ship, 0))) * u_opacity;
  if (c.a <= 0.002) discard;
  o_col = c;
  gl_FragDepth = u_depth;
})";

// A model drawn by itself and beamed away, over the scene. The light is in display values, the scene is not.
const char* kTransportFs = R"(
uniform sampler2D u_ship;       // premultiplied
uniform vec4 u_box;             // the model on the screen: left, bottom, width, height, pixels
uniform vec3 u_transport, u_shape;
uniform vec2 u_heart;
uniform float u_opacity, u_depth;
out vec4 o_col;
void main() {
  vec4 c = texelFetch(u_ship, ivec2(gl_FragCoord.xy), 0) * u_opacity;
  vec2 texel = vec2(gl_FragCoord.x - u_box.x, u_box.y + u_box.w - gl_FragCoord.y);
  // The curtain is made for someone who stands and fills his picture. Here it only reaches a little over the outline, further up and down.
  float reach = 0.13 * u_shape.y, near = c.a;
  if (any(lessThan(texel, vec2(-reach))) || any(greaterThan(texel, u_box.zw + reach))) discard;
  for (int j = -12; j <= 12 && near < 1.0; ++j)
    for (int i = -3; i <= 3; ++i) {
      vec2 way = vec2(float(i) / 3.0 * 0.35, float(j) / 12.0);
      ivec2 at = clamp(ivec2(gl_FragCoord.xy + way * reach), ivec2(0), textureSize(u_ship, 0) - 1);
      near = max(near, texelFetch(u_ship, at, 0).a * smoothstep(1.0, 0.0, length(way * vec2(2.6, 1.0))));
    }
  vec4 light = transporterLight(vec4(0, 0, 0, c.a), texel, u_box.zw, 1.0, u_transport, u_shape, u_heart) * near;
  vec4 lit = transporterLight(c.aaaa, texel, u_box.zw, 1.0, u_transport, u_shape, u_heart) * near;
  float keep = clamp((lit.g - light.g) / max(c.a, 1e-3), 0.0, 1.0);  // what the light and the fading leave of the model
  o_col = vec4(c.rgb * keep + pow(max(light.rgb, 0.0), vec3(2.2)), clamp(light.a, 0.0, 1.0));
  if (max(max(o_col.r, o_col.g), max(o_col.b, o_col.a)) <= 0.002) discard;
  gl_FragDepth = u_depth;
})";

const char* kCompositeFs = R"(
uniform sampler2D u_scene, u_bloom_tex;
uniform bool u_has_bloom;
uniform float u_bloom;
uniform float u_exposure;
uniform int u_tonemap;
uniform float u_fade, u_flash;
uniform bool u_enlarge;         // the scene is smaller than the picture
in vec2 v_uv;
out vec4 o_col;
// Catmull-Rom over 4 x 4 texels, with bright ones held back as tone mapping will, so that lit edges stay smooth
vec3 enlarged() {
  ivec2 size = textureSize(u_scene, 0);
  vec2 p = v_uv * vec2(size) - 0.5, f = fract(p);
  ivec2 at = ivec2(floor(p));
  vec2 w[4] = vec2[4](f * (-0.5 + f * (1.0 - 0.5 * f)), 1.0 + f * f * (1.5 * f - 2.5), f * (0.5 + f * (2.0 - 1.5 * f)), f * f * (0.5 * f - 0.5));
  vec3 sum = vec3(0.0), low = vec3(1.0), high = vec3(0.0);
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x) {
      vec3 c = max(texelFetch(u_scene, clamp(at + ivec2(x, y) - 1, ivec2(0), size - 1), 0).rgb, 0.0) * u_exposure;
      c /= 1.0 + max(c.r, max(c.g, c.b));
      sum += c * w[x].x * w[y].y;
      if (x == 1 || x == 2) if (y == 1 || y == 2) { low = min(low, c); high = max(high, c); }
    }
  sum = clamp(sum, low, high);  // (no dark or bright rims beside edges)
  return sum / max(1.0 - max(sum.r, max(sum.g, sum.b)), 1e-4) / max(u_exposure, 1e-6);
}
void main() {
  vec3 c = u_enlarge ? enlarged() : texture(u_scene, v_uv).rgb;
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
uniform float u_depth, u_bright, u_size;
uniform bool u_soft;                    // small and soft, as on film
uniform int u_distant;                  // this many of them are too far off to pass by: only the camera's turning moves them,
uniform float u_distant_speed;          // or they pass by at this part of the speed,
uniform vec3 u_distant_place;           // and this is how far, in boxes
uniform float u_turns;                  // boxes flown through along +Z (below 0: the same stars come round again)
uniform vec2 u_px;                      // the picture's size in pixels
flat out vec3 v_col;
flat out float v_len, v_r;
out vec2 v_at;                          // pixels along and across the streak
void main() {
  vec3 at = a_at;
  bool distant = gl_VertexID / 6 < u_distant;
  if (!distant && u_turns >= 0.0) at.xy = fract(at.xy + mod(u_turns + (at.z < u_place.z ? 1.0 : 0.0), 1024.0) * vec2(0.7548777, 0.5698403));
  vec3 q = fract(at - (distant ? u_distant_place : u_place)) - 0.5;
  float far = length(q) * 2.0;
  vec3 now = mat3(u_view) * (q * u_depth), then = mat3(u_open_view) * (q * u_depth + (distant ? u_back * u_distant_speed : u_back));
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
  float r = u_size * u_px.y / 1080.0 * (u_soft ? (0.95 + 0.55 * sqrt(b)) * (1.2 - 0.35 * far) : (1.1 + 1.1 * sqrt(b)) * (1.35 - 0.6 * far));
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

// The sides of solid letters: from each pixel outward from the vanishing point, the first letter met is what one sees there.
const char* kSidesVs = R"(
uniform vec4 u_rect;                    // the letters, pixels from the top left
uniform vec2 u_vanish, u_px;
uniform float u_depth;
out vec2 v_p;
void main() {
  vec4 far = u_vanish.xyxy + (u_rect - u_vanish.xyxy) / (1.0 + u_depth);
  vec2 a = min(u_rect.xy, far.xy), b = max(u_rect.zw, far.zw);
  v_p = mix(a, b, vec2(gl_VertexID & 1, gl_VertexID >> 1));
  gl_Position = vec4(v_p.x / u_px.x * 2.0 - 1.0, 1.0 - v_p.y / u_px.y * 2.0, 0.0, 1.0);
})";
const char* kSidesFs = R"(
in vec2 v_p;
out vec4 o_col;
uniform sampler2D u_tex;
uniform vec4 u_rect, u_colour;
uniform vec2 u_vanish, u_px;
uniform float u_depth;
float h1(float x) { return fract(sin(x * 91.3458) * 47453.5453); }
float n1(float x) { float i = floor(x), f = x - i; return mix(h1(i), h1(i + 1.0), f * f * (3.0 - 2.0 * f)); }
void main() {
  vec2 way = v_p - u_vanish, size = u_rect.zw - u_rect.xy, texel = vec2(textureSize(u_tex, 0)) / size;
  // the part of the way that lies in the letters' rectangle
  vec2 inv = 1.0 / (sign(way) * max(abs(way), vec2(1e-3)) + step(abs(way), vec2(0.0)) * 1e-3);
  vec2 k0 = (u_rect.xy - u_vanish) * inv, k1 = (u_rect.zw - u_vanish) * inv, near = min(k0, k1), far = max(k0, k1);
  float a = max(1.0, max(near.x, near.y)), b = min(1.0 + u_depth, min(far.x, far.y));
  if (a >= b) discard;
  const int N = 72;
  float len = length(way * texel) * (b - a) / float(N), lod = clamp(log2(max(len * 0.7, 1.0)), 0.0, 5.0);
  float left = 1.0, back = 0.0;
  for (int i = 0; i < N && left > 0.01; ++i) {
    float k = mix(a, b, (float(i) + 0.5) / float(N));
    float c = textureLod(u_tex, (u_vanish + way * k - u_rect.xy) / size, lod).r;
    c = smoothstep(0.15, 0.75, c);
    back += left * c * (k - 1.0) / u_depth;
    left *= 1.0 - c;
  }
  float on = 1.0 - left;
  if (on <= 0.01) discard;
  back /= on;                           // 0 at the letters' faces, 1 at the far end
  // streaks along the way, as if the letters had been drawn through the light
  float at = atan(way.x, -way.y);
  float s = n1(at * 34.0 + 5.0) * 0.45 + n1(at * 95.0) * 0.35 + n1(at * 230.0 + 9.0) * 0.20;
  float light = mix(0.10, 1.0, smoothstep(0.28, 0.70, s)) * mix(0.62, 1.0, smoothstep(0.0, 0.5, back));
  float end = smoothstep(1.0, 0.70 + 0.12 * n1(at * 60.0 + 3.0), back);
  o_col = vec4(u_colour.rgb * light * mix(0.35, 1.0, end), u_colour.a * on * end);
})";

// A beam of light: a flat strip that faces the camera, never thinner than a pixel or so (dimmer instead).
const char* kRayVs = R"(
uniform vec4 u_from, u_to;              // clip space, both in front of the camera
uniform vec2 u_px;                      // the picture's size in pixels
uniform float u_half;                   // half the beam's width, pixels at a distance of 1
uniform vec2 u_at;                      // metres from the beam's start to the two ends
uniform vec2 u_lift;                    // metres its depth is moved towards the camera, and the projection's depth term
noperspective out float v_x;            // across, in half widths
noperspective out float v_dim;
noperspective out vec2 v_at;            // metres along the beam and 1, both over the distance
void main() {
  vec2 p0 = u_from.xy / u_from.w * 0.5 * u_px, p1 = u_to.xy / u_to.w * 0.5 * u_px;
  vec2 d = p1 - p0;
  float len = length(d);
  vec2 along = len > 1e-3 ? d / len : vec2(1.0, 0.0);
  bool far = (gl_VertexID & 1) == 1;
  float side = (gl_VertexID & 2) == 2 ? 1.0 : -1.0;
  vec4 c = far ? u_to : u_from;
  float r = u_half / c.w, least = 0.8;
  v_dim = min(1.0, r / least);
  r = max(r, least);
  v_x = side * 4.0;
  vec2 p = (far ? p1 : p0) + vec2(-along.y, along.x) * side * 4.0 * r;
  v_at = vec2(far ? u_at.y : u_at.x, 1.0) / c.w;
  // light on a hull must not sink into it: only the depth moves, not the place in the picture
  float near = max(c.w - u_lift.x, c.w * 0.5);
  gl_Position = vec4(p / (0.5 * u_px), c.z / c.w + u_lift.y * (1.0 / near - 1.0 / c.w), 1.0);
})";
const char* kRayFs = R"(
noperspective in float v_x;
noperspective in float v_dim;
noperspective in vec2 v_at;
out vec4 o_col;
uniform vec3 u_colour;
uniform vec3 u_soft;                    // the beam's length, and the metres over which its start and end fade
float fade(float d, float over) {
  float f = over > 0.0 ? smoothstep(0.0, 1.0, d / over) : 1.0;
  return f * f;                         // (light is linear: squared, it looks even)
}
void main() {
  float d = abs(v_x), at = v_at.x / v_at.y;
  float shine = v_dim * fade(at, u_soft.y) * fade(u_soft.x - at, u_soft.z);
  float body = exp(-d * d * 1.6), halo = 0.10 * exp(-d * 1.1) * smoothstep(4.0, 2.5, d);
  float most = max(u_colour.r, max(u_colour.g, u_colour.b));
  o_col = vec4((u_colour * (body + halo) + vec3(most * 0.16) * exp(-d * d * 7.0)) * shine, 1.0);  // the middle a little whiter
})";

// A fire that burns on: v_p is the place on a strip that faces the camera, in metres from its middle.
const char* kFireballVs = R"(
uniform mat4 u_view, u_proj;
uniform vec3 u_at;
uniform float u_size;
out vec2 v_p;
void main() {
  v_p = vec2((gl_VertexID & 1) * 2 - 1, (gl_VertexID >> 1) * 2 - 1) * u_size;
  gl_Position = u_proj * (u_view * vec4(u_at, 1.0) + vec4(v_p, 0.0, 0.0));
})";
const char* kFireballFs = R"(
in vec2 v_p;
out vec4 o_col;
uniform vec3 u_colour;
uniform float u_size, u_core, u_rough, u_time, u_seed;
void main() {
  float r = length(v_p), whole = r / u_size;
  if (whole >= 1.0) discard;
  vec2 way = v_p / max(r, 1e-3);
  // flames: noise that streams outwards, finer near the core
  vec3 at = vec3(way * 2.6, u_seed);
  float slow = fbm(at + vec3(0.0, 0.0, r / u_size * 2.2 - u_time * 0.7), 4);
  float fine = fbm(vec3(v_p / u_size * 9.0, u_time * 0.9 + u_seed * 3.0) + slow, 5);
  float uneven = 1.0 + u_rough * (1.5 * (slow - 0.47) + 1.9 * (fine - 0.47));
  float d = max(r - u_core, 0.0) / max(u_size - u_core, 1e-3);   // 0 at the core's edge, 1 where the glow ends
  float glow = exp(-d * 5.2 / max(uneven, 0.35)) * smoothstep(1.0, 0.45, d) * max(uneven, 0.0);
  float edge = u_core * (1.0 + 0.10 * u_rough * (fine - 0.47));
  float ball = u_core > 0.0 ? smoothstep(edge * 1.12, edge * 0.80, r) : 0.0;
  float most = max(u_colour.r, max(u_colour.g, u_colour.b));
  vec3 hot = mix(u_colour, vec3(1.0, 0.52, 0.15) * most, u_core > 0.0 ? exp(-d * 11.0) : 0.0);  // yellow next to the core
  o_col = vec4(hot * glow + vec3(1.0, 0.95, 0.84) * most * 2.2 * ball, 1.0);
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
uniform int u_points;                   // above 1: light swelling out of a line, places in the quad's own measure
uniform vec4 u_line[8];                 // place, reach, how much of it is seen
vec2 line_light() {                     // (core, halo)
  vec2 sum = vec2(0.0);
  for (int i = 0; i + 1 < u_points; ++i) {
    vec2 a = u_line[i].xy, d = u_line[i + 1].xy - a;
    float t = clamp(dot(v_p - a, d) / max(dot(d, d), 1e-12), 0.0, 1.0);
    vec4 at = mix(u_line[i], u_line[i + 1], t);
    float r2 = dot(v_p - at.xy, v_p - at.xy) / max(at.z * at.z, 1e-10);
    vec2 k = at.w * vec2(3.0 * exp(-r2), 0.30 / (1.0 + r2) * exp(-r2 * 0.05));
    sum += k * k * k * k;               // the brightest piece rules, without a seam where two meet
  }
  return pow(sum, vec2(0.25));
}
uniform vec3 u_colour;
uniform float u_size, u_vertical, u_horizontal;
uniform bool u_beam, u_glow;
uniform vec4 u_band;                    // (glow) both ends, as v_p
uniform int u_sun;                      // 1 the disc of a sun, 2 its glare
uniform float u_glare;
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
// a sun as a camera sees it: far too bright for the picture, with a glare that thins out quickly and very faint, uneven rays
vec3 sun() {
  float r = length(v_p) / u_size, most = max(u_colour.r, max(u_colour.g, u_colour.b));
  if (u_sun == 1) {
    float soft = fwidth(r), edge = 1.0 - smoothstep(1.0 - soft, 1.0 + soft, r);
    float mid = sqrt(max(1.0 - r * r, 0.0));
    return mix(u_colour, vec3(most), 0.55 + 0.35 * mid) * (6.0 + 12.0 * mid) * edge;    // darker and redder towards its edge
  }
  float a = atan(v_p.y, v_p.x), rays = 0.0;
  for (int i = 0; i < 4; ++i) rays += pow(abs(cos(a * (3.0 + 2.0 * float(i)) + float(i * i) * 1.7 + 0.6)), 22.0) * (0.42 - 0.07 * float(i));
  float x = max(r, 0.6);
  float near = 1.15 * exp(-(r - 1.0) * 0.95), halo = 0.72 / (1.0 + x * x * 0.50), wide = 0.040 * exp(-r * 0.085);
  float ray = 0.15 * rays * exp(-r * 0.21) * smoothstep(0.8, 2.6, r);
  vec2 rim = smoothstep(vec2(1.0), vec2(0.55), abs(v_p) / vec2(u_horizontal, u_vertical));
  return (mix(u_colour, vec3(most), 0.40) * min(near, 1.6) + u_colour * (halo + wide + ray)) * u_glare * rim.x * rim.y;
}
// engines flaring up: a white heart about a line, with a hem of colour (display colours: drawn over the finished picture)
vec3 glow() {
  vec2 a = u_band.xy, b = u_band.zw - a;
  float d = length(v_p - a - b * clamp(dot(v_p - a, b) / max(dot(b, b), 1e-8), 0.0, 1.0));
  float h = max(u_vertical, 1e-4), w = max(d - u_size + h * 0.15, 0.0) / (h * 0.5), e = max(d - u_size, 0.0) / h;
  float most = max(u_colour.r, max(u_colour.g, u_colour.b)), noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
  vec3 c = vec3(most) * exp(-w * w) * smoothstep(0.0, 0.01, u_size);
  c += (1.0 - c) * u_colour * exp(-e * e * 0.85);
  return clamp(c + noise / 255.0 * step(0.004, c.b), 0.0, 1.0);
}
void main() {
  if (u_glow) { o_col = vec4(glow(), 1.0); return; }
  if (u_sun > 0) { o_col = vec4(sun(), 1.0); return; }
  if (u_beam) { o_col = vec4(beam(), 1.0); return; }
  if (u_points > 1) {
    vec2 k = line_light();
    float most = max(u_colour.r, max(u_colour.g, u_colour.b));
    o_col = vec4(mix(u_colour, vec3(most), 0.12 * min(k.x / 3.0, 1.0)) * (k.x + k.y), 1.0);
    return;
  }
  float r2 = dot(v_p, v_p) / (u_size * u_size);
  float k = 3.0 * exp(-r2) + 0.30 / (1.0 + r2) * exp(-r2 * 0.05);
  k += 1.6 * spike(v_p.y, v_p.x, u_vertical, u_size * 0.42);
  k += 1.0 * spike(v_p.x, v_p.y, u_horizontal, u_size * 0.30);
  vec2 q = vec2(v_p.x + v_p.y, v_p.y - v_p.x) * 0.70711;
  float ray = min(u_vertical, u_horizontal) * 0.7;
  k += 0.12 * (spike(q.x, q.y, ray, u_size * 0.16) + spike(q.y, q.x, ray, u_size * 0.16));
  o_col = vec4(u_colour * k, 1.0);
})";


// A beam: a ribbon between two points that faces the camera, never thinner than a pixel and a half.
const char* kBeamVs = R"(
uniform mat4 u_view, u_proj;
uniform vec3 u_a, u_b;
uniform vec2 u_width;                   // at a, at b
uniform float u_along, u_px;            // metres before a; the picture's height in pixels
out float v_s, v_across;
out float v_u;
flat out float v_len;
out float v_dim;
void main() {
  vec3 a = (u_view * vec4(u_a, 1.0)).xyz, b = (u_view * vec4(u_b, 1.0)).xyz;
  const float near = -2.0;
  float len = length(b - a), t0 = 0.0, t1 = 1.0;
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  v_s = 0.0; v_across = 0.0; v_u = 0.0; v_len = len; v_dim = 0.0;
  if (len <= 0.0 || (a.z > near && b.z > near)) return;
  if (a.z > near) t0 = (near - a.z) / (b.z - a.z);
  if (b.z > near) t1 = (near - a.z) / (b.z - a.z);
  float u = mix(t0, t1, float(gl_VertexID >> 1) / 64.0);
  vec3 p = mix(a, b, u);
  vec3 side = cross(normalize(b - a), normalize(-p));
  side = length(side) > 1e-4 ? normalize(side) : vec3(1.0, 0.0, 0.0);
  float w = mix(u_width.x, u_width.y, u) * 0.5, least = 0.75 * -p.z * 2.0 / (abs(u_proj[1][1]) * u_px);
  v_dim = min(1.0, w / least);
  w = max(w, least);
  v_across = (gl_VertexID & 1) == 0 ? -4.0 : 4.0;
  v_u = u;
  v_s = u_along + u * len;
  gl_Position = u_proj * vec4(p + side * v_across * w, 1.0);
})";
const char* kBeamFs = R"(
in float v_s, v_across;
in float v_u;
flat in float v_len;
in float v_dim;
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_glow;   // (tactical) as kModelFs
uniform bool u_inline;                   // (tactical) into the finished picture: no tone mapping comes after
uniform vec3 u_colour;
uniform bool u_tractor;
uniform float u_time;
float h1(float n) { return fract(sin(n * 127.1) * 43758.5453); }
float n1(float x) { float i = floor(x), f = fract(x); return mix(h1(i), h1(i + 1.0), f * f * (3.0 - 2.0 * f)); }
void main() {
  float r = v_across, most = max(u_colour.r, max(u_colour.g, u_colour.b));
  float ends = smoothstep(4.0, 3.0, abs(r));
  if (u_tractor) {
    // a soft shaft; light runs along it, and finer threads cross it
    float run = 0.55 + 0.45 * n1(v_s * 0.05 - u_time * 5.0) + 0.30 * (n1(v_s * 0.21 - u_time * 13.0) - 0.5);
    float thread = 0.75 + 0.5 * n1(r * 3.0 + sin(v_s * 0.02 + u_time * 2.0) * 2.0);
    float body = exp(-r * r * 0.9) * thread, halo = 0.16 * exp(-abs(r) * 1.1);
    vec3 c = u_colour * (body * run + halo) + vec3(most) * vec3(0.45, 0.75, 1.0) * 0.26 * exp(-r * r * 9.0) * run;
    // it has no hard end: the last of the way it thins out
    o_col = vec4(c * ends * v_dim * smoothstep(1.0, 0.965, v_u) * smoothstep(0.0, 0.02, v_u), 1.0);
    o_glow = vec4(o_col.rgb * 0.5, 0.0);
    if (u_inline) o_col = vec4(pow(1.0 - exp(-o_col.rgb), vec3(1.0 / 2.2)), 0.0);
    return;
  }
  float shimmer = 0.9 + 0.2 * n1(v_s * 0.08 - u_time * 40.0);
  vec3 c = u_colour * (1.3 * exp(-r * r * 1.1) + 0.12 * exp(-abs(r) * 1.0)) + mix(u_colour, vec3(most) * vec3(1.0, 0.75, 0.5), 0.35) * 0.9 * exp(-r * r * 7.0);
  o_col = vec4(c * shimmer * ends * v_dim, 1.0);
  o_glow = vec4(o_col.rgb * 0.5, 0.0);
  if (u_inline) o_col = vec4(pow(1.0 - exp(-o_col.rgb), vec3(1.0 / 2.2)), 0.0);
})";

// An explosion. Every puff of gas and every spark is worked out from its number and the time since the start.
const char* kBurstVs = R"(
uniform mat4 u_view, u_proj;
uniform vec3 u_at, u_drift;
uniform float u_age, u_life, u_radius, u_seed, u_px;
uniform bool u_sparks;
out vec2 v_q;
flat out vec4 v_rand;
flat out float v_heat, v_cover;
float rnd(float n, float k) { return fract(sin(dot(vec3(n, k, u_seed), vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
vec3 way(float n) {
  float z = rnd(n, 1.0) * 2.0 - 1.0, a = rnd(n, 2.0) * 6.2831853, s = sqrt(max(0.0, 1.0 - z * z));
  return vec3(s * cos(a), z, s * sin(a));
}
// gas and sparks leave more strongly in a few directions, so no two explosions are the same round ball
float lobe(vec3 d) {
  float s = 0.34;
  for (float i = 1.0; i < 7.0; i += 1.0) s = max(s, mix(0.7, 1.45, rnd(i, 9.0)) * pow(max(dot(d, way(i + 900.0)), 0.0), 3.0));
  return s;
}
void main() {
  int id = gl_VertexID / 6, k = gl_VertexID % 6;
  vec2 c = vec2((k == 1 || k == 2 || k == 4) ? 1.0 : -1.0, (k == 2 || k == 4 || k == 5) ? 1.0 : -1.0);
  float n = float(id) + 1.0;
  v_rand = vec4(rnd(n, 3.0), rnd(n, 4.0), rnd(n, 5.0), rnd(n, 6.0));
  v_q = c; v_heat = 0.0; v_cover = 0.0;
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  vec3 at = u_at + u_drift * u_age;
  if (u_sparks) {
    float life = u_life * mix(0.25, 1.0, v_rand.x), t = u_age / life;
    if (t >= 1.0) return;
    float speed = u_radius * mix(0.35, 2.6, v_rand.y * v_rand.y) / u_life * 1.6, back = min(u_age, 0.028);
    vec3 w = way(n), d = w * speed * lobe(w), p1 = (u_view * vec4(at + d * u_age, 1.0)).xyz, p0 = (u_view * vec4(at + d * (u_age - back) - u_drift * back, 1.0)).xyz;
    if (p1.z > -1.0 || p0.z > -1.0) return;
    vec4 q0 = u_proj * vec4(p0, 1.0), q1 = u_proj * vec4(p1, 1.0);
    vec2 aspect = vec2(u_proj[1][1] / u_proj[0][0], 1.0) * u_px * 0.5, s0 = q0.xy / q0.w * aspect, s1 = q1.xy / q1.w * aspect, e = s1 - s0;
    float len = length(e), size = min(u_radius * mix(0.002, 0.007, v_rand.z * v_rand.z) * u_proj[1][1] / -p1.z * u_px * 0.5, u_px * 0.0022);
    v_cover = min(1.0, size / 0.9);
    size = max(size, 0.9);
    vec2 along = len > 1e-3 ? e / len : vec2(1.0, 0.0);
    vec2 s = mix(s0, s1, c.x * 0.5 + 0.5) + along * c.x * size * 1.5 + vec2(-along.y, along.x) * c.y * size * 1.5;
    v_cover *= pow(size / (size + 0.35 * len), 0.5);
    v_heat = (1.0 - t) * (1.0 - t * 0.5);
    gl_Position = vec4(s / aspect, q1.z / q1.w, 1.0);
    return;
  }
  float life = u_life * mix(0.45, 1.0, v_rand.x), t = u_age / life;
  if (t >= 1.0) return;
  float out_ = 1.0 - exp(-u_age * 4.2 / u_life), reach = mix(0.08, 1.0, pow(v_rand.y, 0.8));
  vec3 w = way(n);
  reach *= lobe(w);
  vec3 p = (u_view * vec4(at + w * u_radius * reach * out_, 1.0)).xyz;
  if (p.z > -1.0) return;
  float size = u_radius * mix(0.14, 0.38, v_rand.z * v_rand.z) * (0.18 + 1.0 * out_) * (1.0 + 0.35 * t);
  v_heat = exp(-t * 3.4) * mix(1.1, 0.40, min(1.0, reach * out_)) * mix(0.6, 1.1, v_rand.w);
  v_cover = (1.0 - smoothstep(0.35, 1.0, t)) * min(1.0, u_age * 14.0);
  gl_Position = u_proj * vec4(p + vec3(c * size, 0.0), 1.0);
})";
const char* kBurstFs = R"(
in vec2 v_q;
flat in vec4 v_rand;
flat in float v_heat, v_cover;
out vec4 o_col;
uniform bool u_sparks;
uniform float u_bright, u_age;
uniform vec3 u_gas;               // black: fire
float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float n2(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
  float s = 0.0, a = 0.5;
  for (int i = 0; i < 5; ++i) { s += a * n2(p); p = mat2(1.6, 1.2, -1.2, 1.6) * p + 17.3; a *= 0.5; }
  return s;
}
// the colour of glowing gas: red, orange, yellow, white
vec3 glow(float h) {
  if (u_gas.r + u_gas.g + u_gas.b > 0.0) return u_gas * h * 1.6 + mix(u_gas, vec3(1.0), 0.55) * h * h * 2.2 + vec3(1.0) * h * h * h * h * 3.0;
  return vec3(1.0, 0.36, 0.07) * h * 1.6 + vec3(0.9, 0.75, 0.32) * h * h * 2.4 + vec3(0.6, 0.8, 1.0) * h * h * h * h * 3.0;
}
void main() {
  float r2 = dot(v_q, v_q);
  if (u_sparks) {
    float k = exp(-v_q.y * v_q.y * 4.0) * exp(-pow(abs(v_q.x), 6.0) * 3.0);
    o_col = vec4(glow(v_heat) * k * v_cover * u_bright * 0.9, 0.0);
    return;
  }
  if (r2 > 1.0) discard;
  float a = v_rand.w * 6.2831853 + (v_rand.x - 0.5) * u_age * 0.5, cs = cos(a), sn = sin(a);
  vec2 p = mat2(cs, sn, -sn, cs) * v_q;
  float warp = fbm(p * 1.7 + v_rand.xy * 40.0 + u_age * 0.12);
  float f = fbm(p * 2.6 + v_rand.yz * 60.0 + warp * 1.6 - u_age * 0.2);
  float body = smoothstep(0.25, 0.75, f + 0.62 * (1.0 - sqrt(r2)) - 0.22) * smoothstep(1.0, 0.55, r2);
  float heat = v_heat * (0.35 + 1.25 * f);
  float cover = body * v_cover * 0.5 * smoothstep(0.15 + min(0.3, u_age * 0.08), 0.45 + min(0.3, u_age * 0.08), f);  // it thins into shreds
  o_col = vec4(glow(heat) * cover * u_bright, cover * (0.35 + 0.35 * (1.0 - v_heat)));
})";

// Fire: a square that faces the camera around the burning gas.
const char* kFireVs = R"(
uniform mat4 u_view, u_proj;
uniform vec3 u_at, u_way;               // the source and the way the flames go
uniform float u_length, u_width;
uniform bool u_ball;
out vec3 v_ray;                         // from the eye, in the camera's axes
void main() {
  int k = gl_VertexID;
  vec2 c = vec2((k == 1 || k == 2 || k == 4) ? 1.0 : -1.0, (k == 2 || k == 4 || k == 5) ? 1.0 : -1.0);
  v_ray = vec3(0.0);
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  // the ball that holds all of the gas, and the square that covers it
  float reach = u_ball ? u_length : u_length * 0.58 + u_width;
  vec3 mid = (u_view * vec4(u_ball ? u_at : u_at + u_way * u_length * 0.46, 1.0)).xyz;
  float far = length(mid);
  if (mid.z > reach || far <= reach * 1.02) return;
  vec3 z = mid / far, x = normalize(cross(vec3(0.0, 1.0, 0.0), z)), y = cross(z, x);
  float wide = reach * far / sqrt(far * far - reach * reach);           // a ball looks a little wider than its middle
  v_ray = mid + (x * c.x + y * c.y) * wide;
  gl_Position = u_proj * vec4(v_ray, 1.0);
})";
const char* kFireFs = R"(
in vec3 v_ray;
out vec4 o_col;
uniform mat4 u_view, u_proj;
uniform vec3 u_at, u_way;
uniform float u_length, u_width, u_seed, u_time, u_bright;
uniform bool u_ball;
uniform vec3 u_gas;                     // black: fire
float h3(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float n3(vec3 p) {
  vec3 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(h3(i), h3(i + vec3(1, 0, 0)), f.x), mix(h3(i + vec3(0, 1, 0)), h3(i + vec3(1, 1, 0)), f.x), f.y),
             mix(mix(h3(i + vec3(0, 0, 1)), h3(i + vec3(1, 0, 1)), f.x), mix(h3(i + vec3(0, 1, 1)), h3(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
vec3 glow(float h) {
  if (u_gas.r + u_gas.g + u_gas.b > 0.0) return u_gas * h * 1.4 + mix(u_gas, vec3(1.0), 0.6) * h * h * 1.8;
  return vec3(1.0, 0.13, 0.010) * h * 1.2 + vec3(1.0, 0.30, 0.022) * h * h * 1.1 + vec3(0.8, 0.52, 0.14) * h * h * h * h * 0.5;
}
// the gas at one point: x how thick, y how hot
vec2 tongue(vec3 p) {                   // y along the flames in lengths, xz across them in widths
  float a = p.y;
  if (a < -0.12 || a > 1.08) return vec2(0.0);
  float ratio = u_length / u_width;
  vec3 q = vec3(p.x, a * ratio * 0.42 - u_time * 1.15, p.z) + u_seed;
  vec2 sway = vec2(n3(q * 0.8), n3(q * 0.8 + 31.7)) - 0.5;
  p.xz += sway * 1.9 * smoothstep(0.0, 0.5, a);
  float r = length(p.xz), wide = mix(0.92, 1.25, smoothstep(0.0, 0.25, a)) * (1.0 - 0.75 * smoothstep(0.25, 1.05, a));
  q.xz = p.xz * 1.5 + u_seed;
  float body = -0.22 - 0.55 * r / wide * r / wide - 0.40 * a * a - 0.30 * smoothstep(0.05, -0.12, a);
  if (body < -1.0) return vec2(0.0);    // (each noise only where it can still matter)
  body += 0.55 * n3(q * 1.6);
  if (body < -0.45) return vec2(0.0);
  body += 0.28 * n3(q * 3.7 + 7.1 - vec3(0.0, u_time * 0.6, 0.0));
  if (body < -0.17) return vec2(0.0);
  body += 0.17 * n3(q * 8.3 + 3.3 - vec3(0.0, u_time * 1.5, 0.0));
  float thick = smoothstep(0.0, 0.16, body);
  return vec2(thick, (0.45 + 2.4 * max(body, 0.0)) * (1.0 - 0.62 * a));
}
vec2 ball(vec3 p) {                     // in core radii
  float r = length(p), out_ = u_length / u_width, a = clamp((r - 1.0) / (out_ - 1.0), 0.0, 1.0);
  if (a >= 1.0) return vec2(0.0);
  vec3 w = p / max(r, 0.01), q = w * 3.2 + w * (r * 0.9 - u_time * 0.55) + u_seed;
  q += (n3(q * 1.3 + 9.0) - 0.5) * 0.9;
  float body = 0.52 * n3(q * 1.4) - 0.24 - 0.62 * pow(a, 0.62);
  if (body < -0.48) return vec2(0.0);
  body += 0.29 * n3(q * 3.3 + 5.0 - w * u_time * 0.5);
  if (body < -0.19) return vec2(0.0);
  body += 0.19 * n3(q * 7.9 + 11.0 - w * u_time * 1.1);
  return vec2(smoothstep(0.0, 0.22, body) * (1.0 - a), (0.55 + 2.0 * max(body, 0.0)) * (1.0 - 0.55 * a));
}
void main() {
  vec3 mid = (u_view * vec4(u_ball ? u_at : u_at + u_way * u_length * 0.46, 1.0)).xyz, d = normalize(v_ray);
  float reach = u_ball ? u_length : u_length * 0.58 + u_width;
  float b = dot(d, mid), h = b * b - dot(mid, mid) + reach * reach;
  if (h <= 0.0) discard;
  h = sqrt(h);
  vec3 at = (u_view * vec4(u_at, 1.0)).xyz, up = mat3(u_view) * u_way;
  float t0 = max(b - h, 0.0), t1 = b + h;
  vec3 x = normalize(cross(up, abs(up.x) < 0.8 ? vec3(1, 0, 0) : vec3(0, 0, 1))), z = cross(x, up);
  if (!u_ball) {                        // only the part of the ray near the flames' axis
    float wide = u_width * 2.0, du = dot(d, up);
    vec3 e = d - up * du, o = -at + up * dot(at, up);
    float A = dot(e, e), B = dot(e, o), C = dot(o, o) - wide * wide, D = B * B - A * C;
    if (A > 1e-6) {
      if (D <= 0.0) discard;
      t0 = max(t0, (-B - sqrt(D)) / A);
      t1 = min(t1, (-B + sqrt(D)) / A);
    }
    if (t1 <= t0) discard;
  }
  const int kSteps = 24;
  float step_ = (t1 - t0) / float(kSteps), jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  float unit = step_ / u_width * (u_ball ? 1.1 : 2.1), seen = 1.0, far = 0.0, sum = 0.0;
  vec3 light = vec3(0.0);
  for (int i = 0; i < kSteps; ++i) {
    float t = t0 + (float(i) + jitter) * step_;
    vec3 p = d * t - at;
    vec2 g = u_ball ? ball(vec3(dot(p, x), dot(p, up), dot(p, z)) / u_width) : tongue(vec3(dot(p, x) / u_width, dot(p, up) / u_length, dot(p, z) / u_width));
    if (g.x <= 0.0) continue;
    float k = g.x * unit;
    light += glow(g.y) * k * seen;
    far += t * k * seen;
    sum += k * seen;
    seen *= exp(-k * 0.55);
    if (seen < 0.02) break;
  }
  if (sum < 0.002) discard;
  // it stands where most of its light comes from (a ball: at its middle, so that what is around the core hides it)
  vec4 c = u_proj * vec4(u_ball ? d * b : d * (far / sum), 1.0);
  gl_FragDepth = clamp(c.z / c.w * 0.5 + 0.5, 0.0, 1.0);
  o_col = vec4(light * u_bright * 0.30, (1.0 - seen) * 0.55 * min(1.0, u_bright));
})";

// Sparks out of a broken place: each flies straight on at its own even speed, white-hot at first, then yellow, orange and dark red.
// Number 0 is the hot spot where they break loose.
const char* kSparksVs = R"(
uniform mat4 u_view, u_proj;
uniform vec3 u_at, u_way;
uniform float u_reach, u_spread, u_age, u_seed, u_px;
out vec2 v_q;
flat out float v_heat, v_cover, v_spot;
float rnd(float n, float k) { return fract(sin(dot(vec3(n, k, u_seed), vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
void main() {
  int id = gl_VertexID / 6, k = gl_VertexID % 6;
  vec2 c = vec2((k == 1 || k == 2 || k == 4) ? 1.0 : -1.0, (k == 2 || k == 4 || k == 5) ? 1.0 : -1.0);
  float n = float(id);
  v_q = c; v_heat = 0.0; v_cover = 0.0; v_spot = id == 0 ? 1.0 : 0.0;
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  vec2 aspect = vec2(u_proj[1][1] / u_proj[0][0], 1.0) * u_px * 0.5;
  if (id == 0) {
    vec3 p = (u_view * vec4(u_at, 1.0)).xyz;
    float t = u_age / 0.42;
    if (p.z > -1.0 || t >= 1.0) return;
    vec4 q = u_proj * vec4(p, 1.0);
    float size = max(u_reach * 0.022 * u_proj[1][1] / -p.z * u_px * 0.5, 1.5);
    v_heat = 1.0;
    v_cover = (1.0 - t) * (0.55 + 0.45 * sin(u_age * 71.0 + u_seed) * sin(u_age * 43.0));  // it sputters
    gl_Position = vec4(q.xy / q.w + c * size / aspect, q.z / q.w, 1.0);
    return;
  }
  float age = u_age - 0.40 * rnd(n, 1.0) * rnd(n, 2.0), life = mix(0.45, 1.7, rnd(n, 3.0) * rnd(n, 3.0)), t = age / life;
  if (age <= 0.0 || t >= 1.0) return;
  float open = u_spread * sqrt(rnd(n, 4.0)), a = rnd(n, 5.0) * 6.2831853;
  vec3 x = normalize(cross(u_way, abs(u_way.y) < 0.8 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), y = cross(u_way, x);
  vec3 d = (u_way * cos(open) + (x * cos(a) + y * sin(a)) * sin(open)) * u_reach / 1.7 * mix(0.35, 1.0, rnd(n, 6.0));
  vec3 p1 = (u_view * vec4(u_at + d * age, 1.0)).xyz, p0 = (u_view * vec4(u_at + d * max(0.0, age - 0.033), 1.0)).xyz;
  if (p1.z > -1.0 || p0.z > -1.0) return;
  vec4 q0 = u_proj * vec4(p0, 1.0), q1 = u_proj * vec4(p1, 1.0);
  vec2 s0 = q0.xy / q0.w * aspect, s1 = q1.xy / q1.w * aspect, e = s1 - s0;
  float len = length(e), size = min(u_reach * mix(0.0026, 0.0062, rnd(n, 7.0)) * u_proj[1][1] / -p1.z * u_px * 0.5, u_px * 0.0016);
  v_cover = min(1.0, size / 0.8);
  size = max(size, 0.8);
  v_cover *= pow(size / (size + 0.25 * len), 0.5) * (1.0 - smoothstep(0.55, 1.0, t));
  v_heat = pow(1.0 - t, 1.3);
  vec2 along = len > 1e-3 ? e / len : vec2(1.0, 0.0);
  vec2 s = mix(s0, s1, c.x * 0.5 + 0.5) + along * c.x * size * 1.5 + vec2(-along.y, along.x) * c.y * size * 1.5;
  float z0 = q0.z / q0.w, z1 = q1.z / q1.w;
  gl_Position = vec4(s / aspect, c.x > 0.0 ? z1 : z0, 1.0);
})";
const char* kSparksFs = R"(
in vec2 v_q;
flat in float v_heat, v_cover, v_spot;
out vec4 o_col;
uniform float u_bright;
void main() {
  float k = v_spot > 0.5 ? exp(-dot(v_q, v_q) * 7.0) : exp(-v_q.y * v_q.y * 4.0) * exp(-pow(abs(v_q.x), 6.0) * 3.0), h = v_heat;
  vec3 c = vec3(1.0, 0.20, 0.02) * (0.25 + h) + vec3(1.2, 0.75, 0.18) * h * h * 1.6 + vec3(1.4, 1.5, 1.6) * h * h * h * h * 1.6;
  o_col = vec4(c * k * v_cover * u_bright, 0.0);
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

// Planets are drawn point by point: each pixel's ray meets a perfect sphere (round at any size), wrapped in air. The
// surface is a pair of cube maps painted once by a shader (kSurfaceMain), or an equirectangular picture, or one colour.
const char* kPlanetFs = R"(
#define PI 3.14159265
uniform vec2 u_size;                // the picture in pixels
uniform mat3 u_axes;                // the camera's right, up and forward
uniform float u_zoom;               // 1 / tan(half the vertical field of view)
uniform vec3 u_eye;                 // the camera from the planet's centre, in radii
uniform mat3 u_turn;                // the world -> the planet
uniform float u_opacity;
uniform bool u_solid;               // the ground, or only the air around it
uniform vec2 u_depth;               // the projection's depth terms, for a distance ahead in radii
uniform sampler2D u_tex;            // equirectangular
uniform samplerCube u_paint, u_height;  // painted: the colour's square root and the cloud cover; the height
uniform int u_kind;                 // 0 one colour, 1 u_tex, 2 painted
uniform float u_texels;             // of a face
uniform int u_parts;                // finely painted parts, a later one over the ones before it
// PLAIN: a planet with at most one such part and without lights and a ring, which most are; shorter, so faster
uniform sampler2D u_paint0, u_paint1, u_paint2, u_paint3, u_paint4, u_paint5, u_height0, u_height1, u_height2, u_height3, u_height4, u_height5;
uniform mat3 u_part[6];             // the planet -> each part's right, up and outwards
uniform vec2 u_part_size[6];        // half its side at distance 1, its texels
uniform vec3 u_lamp, u_lamp_hot;    // the lights in the ground (their shapes are in the paint's alpha): brightness included
#ifdef PLAIN
const float u_range = 0.;
const int u_bands = 0;
#else
uniform float u_range;              // how far around a light its shape reaches, in radii (0: no lights)
uniform int u_bands;                // the ring's (0: no ring)
#endif
uniform vec4 u_band[24];            // light, cover
uniform float u_band_at[24];
uniform vec3 u_ring_axis;
uniform vec2 u_ring;                // its radius and its width in the planet's radii
uniform vec3 u_colour, u_cloud, u_atmo, u_sun_dir, u_sun_col;
uniform float u_relief, u_detail, u_night, u_thick, u_dense, u_haze;
out vec4 o_col;
float h1(vec3 p) {
  p = fract(p * .1031);
  p += dot(p, p.zyx + 31.32);
  return fract((p.x + p.y) * p.z);
}
float n3(vec3 x) {
  vec3 i = floor(x), f = fract(x);
  f = f * f * (3. - 2. * f);
  return mix(mix(mix(h1(i), h1(i + vec3(1, 0, 0)), f.x), mix(h1(i + vec3(0, 1, 0)), h1(i + vec3(1, 1, 0)), f.x), f.y),
             mix(mix(h1(i + vec3(0, 0, 1)), h1(i + vec3(1, 0, 1)), f.x),
                 mix(h1(i + vec3(0, 1, 1)), h1(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
// roughness finer than the maps, as far as the picture can show it (foot: a pixel on the surface, in radii)
float fine(vec3 n, float foot, float texel) {
  float s = 0., f = .47 / texel, a = 1.;
  for (int i = 0; i < 3; i++) {
    float w = smoothstep(.5, .16, foot * f);
    if (w > 0.) s += a * w * (n3(n * f + float(i) * 17.) - .5);
    f *= 2.1;
    a *= .5;
  }
  return s;
}
// where a direction lies on the finely painted part, and how much it counts there
vec3 part(vec3 n, int i) {
  vec3 k = u_part[i] * n;
  if (k.z <= 0.) return vec3(0.);
  vec2 u = k.xy / (k.z * u_part_size[i].x);
  return vec3(u * .5 + .5, 1. - smoothstep(.80, .98, max(abs(u.x), abs(u.y))));
}
int first = 0;                      // one more than the last part that this place or its surroundings lie in
void look_up(vec3 n) {
  for (first = u_parts; first > 0; first--) {
    vec3 k = u_part[first - 1] * n;
    if (k.z > 0. && max(abs(k.x), abs(k.y)) < k.z * u_part_size[first - 1].x * 1.1) break;
  }
}
#ifdef PLAIN
vec4 part_paint(int i, vec2 k, vec2 x, vec2 y) { return textureGrad(u_paint0, k, x, y); }
float part_height(int i, vec2 k, float lod) { return textureLod(u_height0, k, lod).r; }
#else
vec4 part_paint(int i, vec2 k, vec2 x, vec2 y) {
  return i == 0 ? textureGrad(u_paint0, k, x, y) : i == 1 ? textureGrad(u_paint1, k, x, y) : i == 2 ? textureGrad(u_paint2, k, x, y) : i == 3 ? textureGrad(u_paint3, k, x, y) : i == 4 ? textureGrad(u_paint4, k, x, y) : textureGrad(u_paint5, k, x, y);
}
float part_height(int i, vec2 k, float lod) {
  return i == 0 ? textureLod(u_height0, k, lod).r : i == 1 ? textureLod(u_height1, k, lod).r : i == 2 ? textureLod(u_height2, k, lod).r : i == 3 ? textureLod(u_height3, k, lod).r : i == 4 ? textureLod(u_height4, k, lod).r : textureLod(u_height5, k, lod).r;
}
#endif
float ground(vec3 n, float foot, float blur) {
  float h = 0., left = 1.;                    // what the parts looked at so far leave open
  for (int i = first - 1; i >= 0; i--) {
    vec3 k = part(n, i);
    if (k.z <= 0.) continue;
    h += left * k.z * part_height(i, k.xy, max(blur, log2(foot * u_part_size[i].y / (2. * u_part_size[i].x))));
    left *= 1. - k.z;
    if (left <= 0.) return h;
  }
  return h + left * textureLod(u_height, n, max(blur, log2(foot * u_texels / 1.5708))).r;
}
// the paint at n, lx and ly: a pixel's step on the planet; and a texel's size there
vec4 painted(vec3 n, vec3 lx, vec3 ly, out float texel) {
  vec4 t = vec4(0.);
  float left = 1.;
  texel = 0.;
  for (int i = first - 1; i >= 0 && left > 0.; i--) {
    vec3 k = part(n, i);
    if (k.z <= 0.) continue;
    t += left * k.z * part_paint(i, k.xy, part(n + lx, i).xy - k.xy, part(n + ly, i).xy - k.xy);
    texel += left * k.z * 2. * u_part_size[i].x / u_part_size[i].y;
    left *= 1. - k.z;
  }
  if (left > 0.) t += left * textureGrad(u_paint, n, lx, ly);
  texel += left * 1.5708 / u_texels;
  return t;
}
// the hoop where the ray meets it at t: its light and its cover (px1: a pixel's width at distance 1)
vec4 ring(vec3 d, float px1, float t) {
  if (t <= 0.) return vec4(0.);
  vec3 p = u_eye + d * t;
  float h = dot(p, u_ring_axis), x = h / u_ring.y + .5;
  vec3 out_ = (p - u_ring_axis * h) / u_ring.x;
  float w = max(t * px1 * length(vec2(1., dot(d, u_ring_axis) / max(abs(dot(d, out_)), .02))) / u_ring.y, 1e-5);  // a pixel's width across the bands
  if (x < -w || x > 1. + w) return vec4(0.);
  vec4 c = vec4(0.);
  for (int k = 0; k < 4; k++) {               // several places within the pixel, as the bands can be finer
    float y = x + w * (float(k) - 1.5) * .25;
    if (y < 0. || y > 1.) continue;
    int i = 1;
    while (i < u_bands - 1 && u_band_at[i] < y) i++;
    vec4 v = mix(u_band[i - 1], u_band[i], smoothstep(0., 1., clamp((y - u_band_at[i - 1]) / max(u_band_at[i] - u_band_at[i - 1], 1e-5), 0., 1.)));
    // threads finer than the bands
    float f = 1. + smoothstep(.02, .004, w) * .7 * (n3(vec3(y * 90., 3., 7.)) - .5) + smoothstep(.006, .001, w) * .6 * (n3(vec3(y * 410., 9., 2.)) - .5);
    c += v * vec4(vec3(f), 1.) * .25;
  }
  // more of it lies along the ray where it is seen from the side
  float more = min(1. / max(abs(dot(d, out_)), .12), 5.);
  return vec4(c.rgb * more, 1. - pow(1. - min(c.a, .99), more));
}
float high(vec3 n, float foot, float texel) {
  return ground(n, foot, 0.) + (u_detail > 0. ? u_detail * fine(n, foot, texel) * texel / 1.5708 : 0.);
}
// the air between two points of the ray, x from the point nearest the centre: (light towards the camera, depth)
vec4 air(vec3 q, vec3 d, float from, float to, float m2) {
  const int N = 8;
  float hs = u_thick * .22, mu = dot(d, u_sun_dir);
  float g = .76, mie = u_haze * (1. - g * g) / pow(1. + g * g - 2. * g * mu, 1.5) * .25;
  vec3 light = u_atmo * (.75 * (1. + mu * mu)) + mix(u_atmo, vec3(1.), .55) * mie;
  vec4 s = vec4(0.);
  for (int i = 0; i < N; i++) {
    float a = float(i) / float(N), b = float(i + 1) / float(N), x = (a + b) * .5;
    float at = to + (from - to) * x * x, wide = abs(from - to) * (b * b - a * a);
    float r = sqrt(m2 + at * at);
    float dn = exp(-max(r - 1., 0.) / hs) * smoothstep(1. + u_thick, 1. + u_thick * .7, r) * wide / hs * u_dense;
    vec3 p = q + d * at;
    float up = dot(p, u_sun_dir) / r, k = length(p - u_sun_dir * dot(p, u_sun_dir));
    float seen = up > 0. ? 1. : smoothstep(1. - hs, 1. + hs * 4., k);
    seen *= smoothstep(-.30, .12, up);
    vec3 red = exp(-vec3(.25, .7, 1.5) * u_dense * exp(-max(r - 1., 0.) / hs) / (max(up, 0.) + .07));
    s += vec4(light * red * seen, 1.) * dn;
  }
  return s;
}
void main() {
  vec2 p = (gl_FragCoord.xy * 2. - u_size) / u_size.y;
  vec3 d = normalize(u_axes * vec3(p, u_zoom));
  float b = dot(u_eye, d);
  vec3 q = u_eye - d * b;                     // where the ray passes nearest the centre
  float m2 = dot(q, q), m = sqrt(m2), px = max(-b, 0.) * 2. / (u_size.y * u_zoom);
  bool beside = b > 0. || m > 1. + max(u_thick, px);
  float cover = beside ? 0. : clamp((1. - m) / px + .5, 0., 1.);
  if ((cover > .5) != u_solid) discard;
  vec2 far = vec2(0.);                        // where the ray meets the ring: behind (or, inside it, anywhere) and before
  vec4 band = vec4(0.), fore = vec4(0.);
  if (u_bands > 1) {
    vec3 e = u_eye - u_ring_axis * dot(u_eye, u_ring_axis), k = d - u_ring_axis * dot(d, u_ring_axis);
    float A = max(dot(k, k), 1e-9), B = dot(e, k), D = B * B - A * (dot(e, e) - u_ring.x * u_ring.x);
    if (D > 0.) {
      far = (-B + vec2(1, -1) * sqrt(D)) / A;
      if (cover < 1.) band = ring(d, 2. / (u_size.y * u_zoom), far.x);  // (nothing of it shows through the planet)
      fore = ring(d, 2. / (u_size.y * u_zoom), far.y);
    }
  }
  if (beside) {                               // only the ring
    band = band * (1. - fore.a) + fore;
    if (band.a + band.r + band.g + band.b < .002) discard;
    o_col = band * u_opacity;
    gl_FragDepth = clamp((u_depth.x + u_depth.y / max((fore.a > 0. ? far.y : far.x) * dot(d, u_axes[2]), 1e-6)) * .5 + .5, 0., .9999999);
    return;
  }
  float into = sqrt(max(1. - m2, 0.));
  vec3 n = normalize(q - d * into), v = -d;
  vec3 l = u_turn * n;                        // the same point on the planet itself
  float day = dot(n, u_sun_dir), facing = max(dot(n, v), 0.);
  // a pixel's width on the ground: from close above it the ground is far nearer than the planet's middle
  float foot = (u_range > 0. && dot(u_eye, u_eye) < 1.21 ? max(-b - into, 0.) * 2. / (u_size.y * u_zoom) : px) / max(facing, .08);
  vec3 c = u_colour;
  float cloud = 0., lit = max(day, 0.);
  vec3 lamps = vec3(0.);
  if (u_kind == 1) c *= texture(u_tex, vec2(atan(-l.z, l.x) / (2. * PI), acos(clamp(l.y, -1., 1.)) / PI)).rgb;
  if (u_kind == 2) {
    vec3 lx = dFdx(l), ly = dFdy(l);
    float texel;
    look_up(l);
    vec4 t = painted(l, lx, ly, texel);
    c *= t.rgb * t.rgb;
    vec3 s = u_turn * u_sun_dir;
    vec3 a = normalize(cross(l, abs(l.y) < .9 ? vec3(0, 1, 0) : vec3(1, 0, 0))), e2 = cross(l, a);
    float e = max(texel * .8, foot * .7);
    float h = high(l, foot, texel);
    vec2 g = vec2(high(normalize(l + a * e), foot, texel), high(normalize(l + e2 * e), foot, texel)) - h;
    vec3 bump = normalize(l - (a * g.x + e2 * g.y) / e * u_relief * smoothstep(0., .25, facing));
    // the heights towards the sun throw shadows where it stands low
    vec3 along = normalize(s - l * dot(s, l));
    float shade = 1.;
    for (int i = 1; i <= 7; i++) {
      float w = texel * 1.6 * float(i * i);
      if (u_range > 0. && w < foot * .4) continue;  // (seen from far or flat: a shadow well within the pixel)
      float over = (ground(normalize(l + along * w), foot, float(i) * .5) - h) * u_relief - w * max(day, 0.);
      shade = min(shade, 1. - smoothstep(0., w * .30 + texel * .4, over));
    }
    float rough = max(dot(bump, s), 0.) * smoothstep(-.03, .10, day) * mix(1., shade, .8);
    if (u_detail > 0.) c *= 1. + .5 * u_detail * fine(l + 3., foot, texel);
    // clouds stand a little above the ground: their shadow falls away from the sun
    float under = 0.;
    if (u_range > 0.) {
      // lights: sharp where their shapes are larger than a pixel, by how much of it they fill where they are smaller
      float edge = max(foot * .5 / u_range, .02);
      float sharp = smoothstep(.5 - edge, .5 + edge, t.a);
      vec3 hue = mix(u_lamp, u_lamp_hot, smoothstep(.3, .7, n3(l * .02 / u_range)));
      lamps = hue * (mix(sharp, t.a * .5, smoothstep(.35, 1.2, max(foot, texel) / u_range)) + .035 * t.a * t.a);
    } else {
      float was;
      under = painted(normalize(l + along * .004), lx, ly, was).a;
      cloud = t.a;
    }
    lit = mix(rough * (1. - .45 * under), max(mix(day, dot(bump, s), .35), 0.), cloud);
    c = mix(c, u_cloud, cloud);
  }
  c = c / PI * (u_sun_col * lit + vec3(u_night)) + lamps;  // Lambert, as the models
  c *= cover;
  float a = cover;
  if (u_thick > 0. && u_dense > 0.) {
    float top = (1. + u_thick) * (1. + u_thick), edge = sqrt(max(top - m2, 0.));
    vec4 front = air(q, d, max(-edge, b), -into, m2), back = cover < 1. ? air(q, d, edge, 0., m2) * (1. - cover) : vec4(0.);
    float t1 = exp(-front.a), t2 = exp(-back.a);
    vec3 f = front.rgb / max(front.a, 1e-5) * (1. - t1), k = back.rgb / max(back.a, 1e-5) * (1. - t2);
    c = c * t1 + (f + k * t1) * u_sun_col / PI;
    a = 1. - (1. - cover) * t1 * t2;
  }
  if (u_bands > 1) {                          // the ring's far side behind the planet and its air, its near side before them
    c = (c + band.rgb * (1. - a)) * (1. - fore.a) + fore.rgb;
    a = 1. - (1. - a) * (1. - band.a) * (1. - fore.a);
  }
  if (a < .002) discard;
  o_col = vec4(c, a) * u_opacity;
  float ahead = (-b - into) * dot(d, u_axes[2]);
  gl_FragDepth = clamp((u_depth.x + u_depth.y / max(ahead, 1e-6)) * .5 + .5, 0., .9999999);
})";
// Paints a planet's surface (Enhancements/Planets/*.glsl) into one face of the two cube maps.
const char* kSurfaceHead = R"(
uniform int u_face;
uniform float u_texels;
uniform vec3 u_seed;                // moves the noise: another planet of the same kind
uniform float u_features;           // how many times smaller everything is than on the planet the shader describes
uniform mat3 u_part;                // face 6: the finely painted part's right, up and outwards
uniform float u_reach;
uniform int u_more;                 // more octaves of noise there
uniform float u_texel;              // a texel's size in planet radii
uniform float u_range;              // the scene's lights: see lamp()
// for a planet with lights, `cloud` holds their shapes: d is the distance to a light's edge in planet radii, below 0 inside it.
// Several lights: the largest value.
float lamp(float d) {
  float r = max(u_range, u_texel);
  return clamp(.5 - d / (2. * r), 0., 1.) * u_range / r;
}
#define MORE u_more
layout(location = 0) out vec4 o_paint;
layout(location = 1) out float o_height;
#define PI 3.14159265
)";
const char* kSurfaceMain = R"(
void main() {
  vec2 p = gl_FragCoord.xy / u_texels * 2. - 1.;
  vec3 n = u_face == 0 ? vec3(1, -p.y, -p.x) : u_face == 1 ? vec3(-1, -p.y, p.x) : u_face == 2 ? vec3(p.x, 1, p.y)
         : u_face == 3 ? vec3(p.x, -1, -p.y) : u_face == 4 ? vec3(p.x, -p.y, 1) : u_face == 5 ? vec3(-p.x, -p.y, -1)
         : u_part * vec3(p * u_reach, 1.);
  vec3 colour = vec3(.5);
  float height = 0., cloud = 0.;
  surface(normalize(n) * u_features, colour, height, cloud);
  o_paint = vec4(sqrt(clamp(colour, 0., 1.)), clamp(cloud, 0., 1.));
  o_height = height / u_features;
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
uniform vec2 u_whole;           // the whole picture in pixels (u_size: of the layer being painted)
uniform sampler2D u_wide_tex, u_soft_tex;
uniform sampler3D u_lattice;    // h1 at whole numbers, -64 to 63 each way, repeating
uniform sampler2D u_chart;      // chart()'s picture, if the shader has one
out vec4 o_col;
// a layer painted before, at this pixel: between its pixels a smooth curve through them (Catmull-Rom)
vec4 layer_at(sampler2D t) {
  vec2 n = vec2(textureSize(t, 0)), x = gl_FragCoord.xy / u_size * n;
  vec2 i = floor(x - .5) + .5, f = x - i;
  vec2 a = f * (-.5 + f * (1. - .5 * f)), b = 1. + f * f * (-2.5 + 1.5 * f), c = f * (.5 + f * (2. - 1.5 * f)), d = f * f * (-.5 + .5 * f);
  vec2 m = b + c, u0 = (i - 1.) / n, u1 = (i + c / m) / n, u2 = (i + 2.) / n;
  vec4 s = (texture(t, vec2(u0.x, u1.y)) * a.x + texture(t, u1) * m.x + texture(t, vec2(u2.x, u1.y)) * d.x) * m.y +
           texture(t, vec2(u1.x, u0.y)) * m.x * a.y + texture(t, vec2(u1.x, u2.y)) * m.x * d.y;
  return max(s / (m.x * m.y + m.y * (a.x + d.x) + m.x * (a.y + d.y)), 0.);
}
#define wide_layer() layer_at(u_wide_tex)
#define soft_layer() layer_at(u_soft_tex)
float cover = 1.0;              // a shader may lower it where the stars behind should show
#define PI 3.14159265
#define MORE 0
// the wide layer at any place in the picture
vec4 wide_at(vec2 p) { return textureLod(u_wide_tex, vec2(p.x * u_whole.y / u_whole.x, p.y) * .5 + .5, 0.); }
)";
// noise for the painted skies and planets
const char* kNoise = R"(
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
  vec3 i = floor(x), f = x - i;
  f = f * f * f * (f * (f * 6. - 15.) + 10.);
#ifdef LATTICE  // (the card blends the eight corners: one look-up instead of eight hashes)
  return textureLod(u_lattice, (i + f + .5) / 128., 0.).r;
#else
  return mix(mix(mix(h1(i), h1(i + vec3(1, 0, 0)), f.x), mix(h1(i + vec3(0, 1, 0)), h1(i + vec3(1, 1, 0)), f.x), f.y),
             mix(mix(h1(i + vec3(0, 0, 1)), h1(i + vec3(1, 0, 1)), f.x),
                 mix(h1(i + vec3(0, 1, 1)), h1(i + vec3(1, 1, 1)), f.x), f.y),
             f.z);
#endif
}
const mat3 Q = mat3(0., .8, .6, -.8, .36, -.48, -.6, -.48, .64);
float fbm(vec3 p, int o) {
  float a = .5, s = 0.;
  for (int i = 0; i < o + MORE; i++) {   // the finer octaves change the detail, not the level
    s += a * (n3(p) - (i < o ? 0. : .5));
    p = Q * p * 2.03;
    a *= .5;
  }
  return s;
}
float ridge(vec3 p, int o) {
  float a = .5, s = 0.;
  for (int i = 0; i < o + MORE; i++) {
    float n = 1. - abs(2. * n3(p) - 1.);
    s += a * (n * n - (i < o ? 0. : .5));
    p = Q * p * 2.07;
    a *= .5;
  }
  return s;
}
)";
const char* kBackdropTools = R"(
// round star field on the sky sphere: one star at most per cell
vec3 stars(vec3 d, float px) {
  vec3 c = vec3(0);
  for (int l = 0; l < 3; l++) {
    float g = 40. * pow(1.9, float(l));
    vec3 q = d * g, i = floor(q);
    for (int k = 0; k < 8; k++) {
      vec3 o = vec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
      vec3 j = floor(q - .5) + o;
      if (h1(j + 9.) > .055) continue;
      vec3 r = h3(j + float(l) * 71.);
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
// a backdrop's slow parts without fine detail, painted with fewer pixels first (docs/agent-notes/cinematic-format.md)
struct LayerKind { const char* name; int rows; };  // its function, and at most so many rows of pixels
constexpr int kLayers = 2;
const LayerKind kLayer[kLayers] = {{"wide", 540}, {"soft", 1080}};
std::string layer_main(int k) {
  return std::string("\nvoid main() {\n  vec2 p = (gl_FragCoord.xy / u_size * 2.0 - 1.0) * vec2(u_whole.x / u_whole.y, 1.0);\n  o_col = max(") +
         kLayer[k].name + "(p, normalize(u_view * vec3(p, u_zoom))), 0.0);\n}";
}
const char* kBackdropMain = R"(
void main() {
  vec2 p = (gl_FragCoord.xy * 2.0 - u_size) / u_size.y;
  vec3 c = max(backdrop(p, normalize(u_view * vec3(p, u_zoom))), 0.0);
  o_col = vec4(c * u_opacity, cover * u_opacity);  // (colour already weighed by cover)
})";

// The shader's map (vec4 chart(vec2 uv), uv 0..1 each way), painted once when it is loaded and then read from u_chart, which
// repeats and has mipmaps: for surfaces that are too rich to work out for every picture, or that are seen at a flat angle.
const char* kBackdropChartMain = R"(
void main() { o_col = clamp(chart(gl_FragCoord.xy / u_size), 0.0, 1.0); })";
constexpr int kChart = 4096;
constexpr int kLattice = 128;  // (as in kBackdropHead)

// kBackdropHead's h1
float lattice_value(float x, float y, float z) {
  auto fract = [](float v) { return v - std::floor(v); };
  float a = fract(x * .1031f), b = fract(y * .1031f), c = fract(z * .1031f);
  const float d = a * (c + 31.32f) + b * (b + 31.32f) + c * (a + 31.32f);
  a += d, b += d, c += d;
  return fract((a + b) * c);
}

GLuint compile(GLenum type, const char* body, std::string& error) {
  const std::string src = std::string("#version 330 core\n") + kCommon + body;
  const char* s = src.c_str();
  const GLuint sh = gl.CreateShader(type);
  gl.ShaderSource(sh, 1, &s, nullptr);
  gl.CompileShader(sh);
  GLint ok = 0;
  gl.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[3000] = {};
    gl.GetShaderInfoLog(sh, sizeof log, nullptr, log);
    error = std::string(type == GL_VERTEX_SHADER ? "vertex" : "fragment") + " shader: " + log;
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
    char log[3000] = {};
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
  float opacity = 1;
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
  Prog model, model_seen, model_depth, shadow, prefilter, down, up, composite, star, drift, flare, beam, burst, ray, fire, spark, fireball, sides, planet, plain_planet, line, ui, sky, glow_add;
  Prog* model_now = &model;         // (model: with its own depths, for combat)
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
  std::vector<RenderBeam> beams;
  std::vector<RenderBurst> bursts;
  std::vector<RenderRay> rays;
  std::vector<RenderFireball> fireballs;
  std::vector<RenderFire> fires;
  std::vector<RenderSparks> sparks;
  std::vector<RenderBackdrop> backdrops;
  struct Backdrop {
    Prog whole, layer[kLayers];           // (layer id 0: it has none)
    GLuint chart = 0;                // the shader's map (0: it has none)
    bool drawn = false;
    float scale = 1;                 // of its layers' rows: less on a slow card (RenderQuality::steady)
    int late = 0;                    // pictures in a row that took too long
  };
  std::vector<Backdrop> backdrop_progs;  // by handle (id 0: deleted)
  GLuint layer_fb[kLayers] = {}, layer_tex[kLayers] = {};
  int layer_w[kLayers] = {}, layer_h[kLayers] = {};
  bool layer_target(int k, int w, int h) {
    if (layer_fb[k] && layer_w[k] == w && layer_h[k] == h) return true;
    if (layer_fb[k]) { gl.DeleteFramebuffers(1, &layer_fb[k]); gl.DeleteTextures(1, &layer_tex[k]); }
    layer_w[k] = w, layer_h[k] = h;
    gl.ActiveTexture(GL_TEXTURE0);
    layer_tex[k] = make_tex(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    gl.GenFramebuffers(1, &layer_fb[k]);
    gl.BindFramebuffer(GL_FRAMEBUFFER, layer_fb[k]);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, layer_tex[k], 0);
    return gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "a backdrop's layer", w, h);
  }
  GLuint lattice = 0;                // the backdrops' noise
  // HDR targets
  int hdr_w = 0, hdr_h = 0, hdr_samples = 0, hdr_asked = 0;  // hdr_samples: what the driver gave, 0 if it gave nothing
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
  bool drift_soft = false;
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
  // lines
  GLuint line_vao = 0, line_vbo = 0;
  std::vector<float> line_data;  // x y z r g b a
  // 2D
  GLuint ui_vao = 0, ui_vbo = 0;
  // timing
  GLuint queries[2] = {};
  int query_frame = 0;
  bool query_live[2] = {};
  // Debug::profile: the card's clock after each pass of the frame
  std::vector<GLuint> marks;
  std::vector<const char*> mark_names;
  void mark(const char* name) {
    if (!gl.QueryCounter || !gl.GenQueries) return;
    if (mark_names.size() == marks.size()) { marks.push_back(0); gl.GenQueries(1, &marks.back()); }
    gl.QueryCounter(marks[mark_names.size()], GL_TIMESTAMP);
    mark_names.push_back(name);
  }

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

  void make_drift(int count, unsigned seed, bool soft) {
    if (count == drift_count && seed == drift_seed && soft == drift_soft) return;
    drift_count = count;
    drift_soft = soft;
    drift_seed = seed;
    std::vector<float> v;
    v.reserve(std::size_t(count) * 42);
    std::uint32_t s = seed * 2654435761u + 777u;
    auto rnd = [&] { s = s * 1664525u + 1013904223u; return float(s >> 8) / float(1u << 24); };
    for (int i = 0; i < count; ++i) {
      const float x = rnd(), y = rnd(), z = rnd(), k0 = rnd();
      // soft: many grey ones, few bright
      const float b = soft ? 0.05f + 0.20f * std::pow(k0, 1.6f) + 1.1f * std::pow(rnd(), 30.0f) : 0.10f + 1.6f * std::pow(k0, 5.0f), t = rnd();
      const Vec3 blue = soft ? Vec3{0.84f, 0.91f, 1.0f} : Vec3{0.75f, 0.85f, 1.0f}, red = soft ? Vec3{1.0f, 0.93f, 0.84f} : Vec3{1.0f, 0.88f, 0.72f};
      const Vec3 c = (t < 0.2f ? blue : t < 0.85f ? Vec3{1, 1, 1} : red) * b;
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

  // With fewer samples if the driver cannot make as many: Apple's graphics stop at 4.
  bool hdr_targets(int w, int h, int asked) {
    if (w == hdr_w && h == hdr_h && asked == hdr_asked) return hdr_samples > 0;
    int samples = asked;
    bool ok = false;
    while (!(ok = make_hdr_targets(w, h, samples)) && samples > 1) samples /= 2;
    hdr_w = w, hdr_h = h, hdr_asked = asked, hdr_samples = ok ? samples : 0;
    if (ok && samples < asked) log_once("graphics: the scene is drawn with " + std::to_string(samples) + " sample(s) instead of " + std::to_string(asked));
    return ok;
  }

  bool make_hdr_targets(int w, int h, int samples) {
    if (msaa_fb) {
      gl.DeleteFramebuffers(1, &msaa_fb); gl.DeleteRenderbuffers(1, &msaa_colour); gl.DeleteRenderbuffers(1, &msaa_depth);
      gl.DeleteFramebuffers(1, &resolve_fb); gl.DeleteTextures(1, &resolve_tex);
      for (int i = 0; i < kLevels; ++i)
        if (bloom_fb[i]) { gl.DeleteFramebuffers(1, &bloom_fb[i]); gl.DeleteTextures(1, &bloom_tex[i]); bloom_fb[i] = bloom_tex[i] = 0; }
      msaa_fb = msaa_colour = msaa_depth = resolve_fb = resolve_tex = 0;
    }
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
    if (!gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "the scene", w, h, samples)) return false;
    gl.GenFramebuffers(1, &resolve_fb);
    gl.BindFramebuffer(GL_FRAMEBUFFER, resolve_fb);
    resolve_tex = make_tex(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, resolve_tex, 0);
    if (!gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "the smoothed scene", w, h)) return false;
    bloom_levels = 0;
    int bw = w / 2, bh = h / 2;
    for (int i = 0; i < kLevels && bw >= 4 && bh >= 4; ++i, bw /= 2, bh /= 2) {
      bloom_w[i] = bw, bloom_h[i] = bh;
      gl.GenFramebuffers(1, &bloom_fb[i]);
      gl.BindFramebuffer(GL_FRAMEBUFFER, bloom_fb[i]);
      bloom_tex[i] = make_tex(bw, bh, GL_R11F_G11F_B10F, GL_RGB, GL_FLOAT, nullptr, false, false);
      gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloom_tex[i], 0);
      gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "the scene's glow", bw, bh);
      bloom_levels = i + 1;
    }
    return true;
  }

  void make_lattice() {
    if (lattice) return;
    std::vector<std::uint16_t> v(std::size_t(kLattice) * kLattice * kLattice);
    auto at = [](int k) { return float(k < kLattice / 2 ? k : k - kLattice); };
    std::size_t n = 0;
    for (int z = 0; z < kLattice; ++z)
      for (int y = 0; y < kLattice; ++y)
        for (int x = 0; x < kLattice; ++x) v[n++] = std::uint16_t(lattice_value(at(x), at(y), at(z)) * 65535.0f + 0.5f);
    gl.GenTextures(1, &lattice);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_3D, lattice);
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.TexImage3D(GL_TEXTURE_3D, 0, GL_R16, kLattice, kLattice, kLattice, 0, GL_RED, GL_UNSIGNED_SHORT, v.data());
    gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (const GLenum side : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) gl.TexParameteri(GL_TEXTURE_3D, side, GL_REPEAT);
    gl.BindTexture(GL_TEXTURE_3D, 0);
  }

  // Runs a backdrop's chart program over a texture of its own. In pieces, so that no single one keeps a slow card busy for long.
  GLuint paint_chart(Prog& prog, std::string& error) {
    GLint fbo = 0, vp[4] = {};
    gl.GetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    gl.GetIntegerv(GL_VIEWPORT, vp);
    const bool scissor = gl.IsEnabled(GL_SCISSOR_TEST), blend = gl.IsEnabled(GL_BLEND), depth = gl.IsEnabled(GL_DEPTH_TEST), cull = gl.IsEnabled(GL_CULL_FACE);
    GLint box[4] = {};
    gl.GetIntegerv(GL_SCISSOR_BOX, box);
    gl.ActiveTexture(GL_TEXTURE0);
    GLuint t = make_tex(kChart, kChart, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, true, true), fb = 0;
    gl.GenFramebuffers(1, &fb);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fb);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    const bool ok = gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "a backdrop's chart", kChart, kChart);
    if (ok) {
      gl.Viewport(0, 0, kChart, kChart);
      gl.Disable(GL_BLEND);
      gl.Disable(GL_DEPTH_TEST);
      gl.Disable(GL_CULL_FACE);
      gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
      gl.Enable(GL_SCISSOR_TEST);
      gl.UseProgram(prog.id);
      gl.Uniform2f(prog["u_size"], float(kChart), float(kChart));
      gl.Uniform1i(prog["u_lattice"], 0);
      gl.BindTexture(GL_TEXTURE_3D, lattice);
      gl.BindVertexArray(empty_vao);
      constexpr int kPiece = kChart / 8;
      for (int y = 0; y < kChart; y += kPiece)
        for (int x = 0; x < kChart; x += kPiece) {
          gl.Scissor(x, y, kPiece, kPiece);
          gl.DrawArrays(GL_TRIANGLES, 0, 3);
          gl.Flush();
        }
      gl.BindVertexArray(0);
      gl.BindTexture(GL_TEXTURE_2D, t);
      gl.GenerateMipmap(GL_TEXTURE_2D);
    } else {
      error = "no room for its chart";
    }
    auto back = [](GLenum what, bool on) { on ? gl.Enable(what) : gl.Disable(what); };
    back(GL_SCISSOR_TEST, scissor), back(GL_BLEND, blend), back(GL_DEPTH_TEST, depth), back(GL_CULL_FACE, cull);
    gl.Scissor(box[0], box[1], box[2], box[3]);
    gl.BindFramebuffer(GL_FRAMEBUFFER, GLuint(fbo));
    gl.Viewport(vp[0], vp[1], vp[2], vp[3]);
    gl.DeleteFramebuffers(1, &fb);
    if (!ok) gl.DeleteTextures(1, &t);
    return ok ? t : 0;
  }

  // a picture of one ship by itself, as large as the scene
  bool ship_target(int w, int h, int samples) {
    if (w == ship_w && h == ship_h && samples == ship_samples && ship_fb) return true;
    drop_ship();
    gl.GenFramebuffers(1, &ship_fb);
    gl.BindFramebuffer(GL_FRAMEBUFFER, ship_fb);
    const GLenum formats[2] = {GL_RGBA16F, GL_DEPTH_COMPONENT32F}, places[2] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
    for (int i = 0; i < 2; ++i) {
      gl.GenRenderbuffers(1, &ship_buffers[i]);
      gl.BindRenderbuffer(GL_RENDERBUFFER, ship_buffers[i]);
      if (samples > 1) gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, formats[i], w, h);
      else gl.RenderbufferStorage(GL_RENDERBUFFER, formats[i], w, h);
      gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, places[i], GL_RENDERBUFFER, ship_buffers[i]);
    }
    bool ok = gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "a ship by itself", w, h, samples);
    gl.GenFramebuffers(1, &ship_resolve_fb);
    gl.BindFramebuffer(GL_FRAMEBUFFER, ship_resolve_fb);
    ship_tex = make_tex(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ship_tex, 0);
    ok = ok && gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "a smoothed ship by itself", w, h);
    if (!ok) { drop_ship(); return false; }
    ship_w = w, ship_h = h, ship_samples = samples;
    return true;
  }
  void drop_ship() {
    if (!ship_fb) return;
    gl.DeleteFramebuffers(1, &ship_fb); gl.DeleteFramebuffers(1, &ship_resolve_fb);
    for (GLuint& b : ship_buffers) { gl.DeleteRenderbuffers(1, &b); b = 0; }
    gl.DeleteTextures(1, &ship_tex);
    ship_fb = ship_resolve_fb = ship_tex = 0;
    ship_w = ship_h = ship_samples = 0;
  }
  GLuint ship_fb = 0, ship_resolve_fb = 0, ship_buffers[2] = {}, ship_tex = 0;
  int ship_w = 0, ship_h = 0, ship_samples = 0;
  Prog ripple, transport;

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
    return gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "the shadows", size, size);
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
  struct Source { const char* name; Prog* p; const char* vs; const char* fs; };
  const std::string own_depth = std::string("#define OWN_DEPTH\n") + kModelFs;
  const std::string fireball = std::string("#define MORE 0\n") + kNoise + kFireballFs;
  const std::string transport = std::string(kTransporterLight) + kTransportFs;
  const std::string plain_planet = std::string("#define PLAIN\n") + kPlanetFs;
  const Source progs[] = {
      {"model", &P.model, kModelVs, own_depth.c_str()}, {"model_seen", &P.model_seen, kModelVs, kModelFs}, {"model_depth", &P.model_depth, kModelVs, kShadowFs}, {"shadow", &P.shadow, kShadowVs, kShadowFs}, {"prefilter", &P.prefilter, kFullVs, kPrefilterFs}, {"down", &P.down, kFullVs, kDownFs},
      {"up", &P.up, kFullVs, kUpFs}, {"composite", &P.composite, kFullVs, kCompositeFs}, {"star", &P.star, kStarVs, kStarFs}, {"drift", &P.drift, kDriftVs, kDriftFs}, {"flare", &P.flare, kFlareVs, kFlareFs},
      {"planet", &P.planet, kFullVs, kPlanetFs}, {"plain_planet", &P.plain_planet, kFullVs, plain_planet.c_str()},
      {"beam", &P.beam, kBeamVs, kBeamFs}, {"burst", &P.burst, kBurstVs, kBurstFs}, {"fire", &P.fire, kFireVs, kFireFs}, {"spark", &P.spark, kSparksVs, kSparksFs},
      {"ripple", &P.ripple, kFullVs, kRippleFs}, {"transport", &P.transport, kFullVs, transport.c_str()}, {"ray", &P.ray, kRayVs, kRayFs}, {"fireball", &P.fireball, kFireballVs, fireball.c_str()}, {"sides", &P.sides, kSidesVs, kSidesFs},
      {"line", &P.line, kLineVs, kLineFs}, {"ui", &P.ui, k2dVs, k2dFs}, {"sky", &P.sky, kFullVs, kSkyFs},
      {"glow_add", &P.glow_add, kFullVs, kGlowAddFs}};
  for (const Source& src : progs) {
    src.p->id = program(src.vs, src.fs, error);
    if (!src.p->id) {
      error = std::string("\"") + src.name + "\": " + error;
      return false;
    }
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
  // (the table repeats every 128 units, so a sky painted with larger numbers keeps the hashes)
  const char* lattice = source.find("#pragma lattice") != std::string::npos ? "#define LATTICE\n" : "";
  const std::string body = std::string(kBackdropHead) + lattice + kNoise + kBackdropTools + "#line 1\n" + source;
  Impl::Backdrop b;
  b.whole.id = program(kFullVs, (body + kBackdropMain).c_str(), error);
  if (!b.whole.id) return -1;
  for (int k = 0; k < kLayers; ++k) {
    if (source.find(std::string("vec4 ") + kLayer[k].name + "(") == std::string::npos) continue;
    b.layer[k].id = program(kFullVs, (body + layer_main(k)).c_str(), error);
    if (b.layer[k].id) continue;
    gl.DeleteProgram(b.whole.id);
    for (Prog& l : b.layer)
      if (l.id) gl.DeleteProgram(l.id);
    return -1;
  }
  p_->make_lattice();
  if (source.find("vec4 chart(") != std::string::npos) {
    Prog chart;
    chart.id = program(kFullVs, (body + kBackdropChartMain).c_str(), error);
    if (chart.id) {
      b.chart = p_->paint_chart(chart, error);
      gl.DeleteProgram(chart.id);
    }
    if (!b.chart) {
      gl.DeleteProgram(b.whole.id);
      for (Prog& l : b.layer)
        if (l.id) gl.DeleteProgram(l.id);
      return -1;
    }
  }
  p_->backdrop_progs.push_back(std::move(b));
  return int(p_->backdrop_progs.size()) - 1;
}
void ModelRenderer::delete_backdrop(int handle) {
  if (handle < 0 || std::size_t(handle) >= p_->backdrop_progs.size()) return;
  Impl::Backdrop& b = p_->backdrop_progs[std::size_t(handle)];
  if (b.whole.id) gl.DeleteProgram(b.whole.id);
  for (Prog& l : b.layer)
    if (l.id) gl.DeleteProgram(l.id);
  if (b.chart) gl.DeleteTextures(1, &b.chart);
  b = Impl::Backdrop{};
  while (!p_->backdrop_progs.empty() && !p_->backdrop_progs.back().whole.id) p_->backdrop_progs.pop_back();
}
PlanetSurface ModelRenderer::paint_planet(const std::string& source, int size, const Vec3& seed, float features, const std::vector<enhance::ScenePlanet::Close>& close,
                                          float light_range, std::string& error) {
  const std::string fs = std::string(kSurfaceHead) + kNoise + "#line 1\n" + source + kSurfaceMain;
  Prog prog;
  prog.id = program(kFullVs, fs.c_str(), error);
  if (!prog.id) return {};
  GLint draw_fb = 0, read_fb = 0, vao = 0, vp[4] = {}, box[4] = {};
  gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fb);
  gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fb);
  gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
  gl.GetIntegerv(GL_VIEWPORT, vp);
  gl.GetIntegerv(GL_SCISSOR_BOX, box);
  const bool on[4] = {gl.IsEnabled(GL_SCISSOR_TEST) != 0, gl.IsEnabled(GL_DEPTH_TEST) != 0, gl.IsEnabled(GL_CULL_FACE) != 0, gl.IsEnabled(GL_BLEND) != 0};
  PlanetSurface s;
  s.size = size;
  auto cube = [&](GLenum internal, GLenum format, GLenum type) {
    GLuint t = 0;
    gl.GenTextures(1, &t);
    gl.BindTexture(GL_TEXTURE_CUBE_MAP, t);
    for (int f = 0; f < 6; ++f) gl.TexImage2D(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f), 0, GLint(internal), size, size, 0, format, type, nullptr);
    gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
  };
  gl.ActiveTexture(GL_TEXTURE0);
  s.paint = cube(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
  if (p_->max_aniso > 1) gl.TexParameterf(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_ANISOTROPY, std::min(8.0f, p_->max_aniso));
  s.height = cube(GL_R16F, GL_RED, GL_FLOAT);
  for (const enhance::ScenePlanet::Close& c : close) {
    if (s.closes >= PlanetSurface::kMostClose) break;
    PlanetSurface::Close& part = s.close[s.closes++];
    auto flat = [&](GLenum internal, GLenum format, GLenum type) {
      GLuint t = 0;
      gl.GenTextures(1, &t);
      gl.BindTexture(GL_TEXTURE_2D, t);
      gl.TexImage2D(GL_TEXTURE_2D, 0, GLint(internal), c.size, c.size, 0, format, type, nullptr);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      return t;
    };
    part.size = c.size;
    part.reach = std::tan(std::min(c.spread, 60.0f) * 3.14159265f / 180);
    part.paint = flat(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
    if (p_->max_aniso > 1) gl.TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, std::min(8.0f, p_->max_aniso));
    part.height = flat(GL_R16F, GL_RED, GL_FLOAT);
    gl.BindTexture(GL_TEXTURE_2D, 0);
    const Vec3 out = enhance::normalized(c.at);
    const Vec3 right = enhance::normalized(enhance::cross(std::fabs(out.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, out)), up = enhance::cross(out, right);
    const float axes[9] = {right.x, right.y, right.z, up.x, up.y, up.z, out.x, out.y, out.z};
    std::copy(axes, axes + 9, part.axes);
  }
  GLuint fb = 0;
  gl.GenFramebuffers(1, &fb);
  gl.BindFramebuffer(GL_FRAMEBUFFER, fb);
  gl.Viewport(0, 0, size, size);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_CULL_FACE);
  gl.Disable(GL_BLEND);
  gl.Enable(GL_SCISSOR_TEST);
  gl.UseProgram(prog.id);
  gl.Uniform1f(prog["u_range"], light_range);
  set3(prog["u_seed"], seed);
  gl.Uniform1f(prog["u_features"], features);
  gl.BindVertexArray(p_->empty_vao);
  const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
  bool whole = true;
  for (int f = 0; f < 6 + s.closes && whole; ++f) {
    const PlanetSurface::Close* part = f >= 6 ? &s.close[f - 6] : nullptr;
    const int side = part ? part->size : size;
    const GLenum face = part ? GL_TEXTURE_2D : GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, face, part ? part->paint : s.paint, 0);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 1, face, part ? part->height : s.height, 0);
    gl.Viewport(0, 0, side, side);
    gl.Uniform1f(prog["u_texels"], float(side));
    const float texel = part ? 2 * part->reach / float(side) : 1.5708f / float(side);
    gl.Uniform1f(prog["u_texel"], texel);
    if (part) {
      gl.UniformMatrix3fv(prog["u_part"], 1, GL_FALSE, part->axes);
      gl.Uniform1f(prog["u_reach"], part->reach);
    }
    // as many more octaves as its texels are finer
    gl.Uniform1i(prog["u_more"], part ? std::clamp(int(std::lround(std::log2(1.5708f / float(size) / texel))), 0, 5) : 0);
    gl.DrawBuffers(2, both);
    whole = gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "a planet's surface", side, side);
    gl.Uniform1i(prog["u_face"], std::min(f, 6));
    // in pieces, so that a slow card is never busy with one of them for long
    for (int y = 0; y < side && whole; y += 512)
      for (int x = 0; x < side; x += 512) {
        gl.Scissor(x, y, 512, 512);
        gl.DrawArrays(GL_TRIANGLES, 0, 3);
        gl.Flush();
      }
  }
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(draw_fb));
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read_fb));
  gl.DeleteFramebuffers(1, &fb);
  gl.DeleteProgram(prog.id);
  for (GLuint t : {s.paint, s.height}) {
    gl.BindTexture(GL_TEXTURE_CUBE_MAP, t);
    gl.GenerateMipmap(GL_TEXTURE_CUBE_MAP);
  }
  gl.BindTexture(GL_TEXTURE_CUBE_MAP, 0);
  for (const PlanetSurface::Close& c : s.close)
    for (GLuint t : {c.paint, c.height}) {
      if (!t) continue;
      gl.BindTexture(GL_TEXTURE_2D, t);
      gl.GenerateMipmap(GL_TEXTURE_2D);
    }
  if (s.closes) gl.BindTexture(GL_TEXTURE_2D, 0);
  gl.BindVertexArray(GLuint(vao));
  gl.Viewport(vp[0], vp[1], vp[2], vp[3]);
  gl.Scissor(box[0], box[1], box[2], box[3]);
  const GLenum caps[4] = {GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_CULL_FACE, GL_BLEND};
  for (int k = 0; k < 4; ++k)
    if (on[k]) gl.Enable(caps[k]);
    else gl.Disable(caps[k]);
  if (!whole) {
    error = "the graphics card cannot paint into a cube map";
    delete_surface(s);
  }
  return s;
}
void ModelRenderer::delete_surface(PlanetSurface& s) {
  if (s.paint) gl.DeleteTextures(1, &s.paint);
  if (s.height) gl.DeleteTextures(1, &s.height);
  for (const PlanetSurface::Close& c : s.close) {
    if (c.paint) gl.DeleteTextures(1, &c.paint);
    if (c.height) gl.DeleteTextures(1, &c.height);
  }
  s = {};
}
unsigned ModelRenderer::hold_picture(unsigned fbo, int x, int y, int w, int h, unsigned old) {
  GLuint t = old;
  GLint read_fb = 0;
  gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fb);
  if (!t) gl.GenTextures(1, &t);
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D, t);
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
  gl.CopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, x, y, w, h, 0);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl.BindTexture(GL_TEXTURE_2D, 0);
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(read_fb));
  return t;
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
  p_->beams.clear();
  p_->bursts.clear();
  p_->rays.clear();
  p_->fireballs.clear();
  p_->fires.clear();
  p_->sparks.clear();
  p_->backdrops.clear();
  p_->line_data.clear();
}

void ModelRenderer::add(const Instance& instance) {
  if (asset(instance.model)) p_->instances.push_back(instance);
}
void ModelRenderer::add(const RenderPlanet& planet) { p_->planets.push_back(planet); }
void ModelRenderer::add(const RenderFlare& flare) { p_->flares.push_back(flare); }
void ModelRenderer::add(const RenderBeam& beam) { p_->beams.push_back(beam); }
void ModelRenderer::add(const RenderBurst& burst) { p_->bursts.push_back(burst); }
void ModelRenderer::add(const RenderRay& ray) { p_->rays.push_back(ray); }
void ModelRenderer::add(const RenderFireball& fireball) { p_->fireballs.push_back(fireball); }
void ModelRenderer::add(const RenderSparks& sparks) { p_->sparks.push_back(sparks); }
void ModelRenderer::add(const RenderFire& fire) { p_->fires.push_back(fire); }
void ModelRenderer::add(const RenderBackdrop& backdrop) { p_->backdrops.push_back(backdrop); }

namespace {

// Everything of one frame to draw, worked out once for the shadow and the colour pass.
struct FrameItems {
  std::vector<DrawItem> opaque, blend;
  std::vector<DrawItem> faint;  // the solid parts of models that are see-through as a whole
  struct Rippled { const ModelRenderer::Instance* ship; std::vector<DrawItem> solid, blend; };
  std::vector<Rippled> rippled;  // models seen as through running water or being beamed away, each drawn by itself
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
    if (in.opacity <= 0) continue;
    const bool ripples = (in.ripple > 0 && in.ripple_length > 0) || in.transport.seconds >= 0;  // drawn by itself
    if (ripples) items.rippled.push_back({&in, {}, {}});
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
        it.opacity = ripples ? 1.0f : std::min(1.0f, in.opacity);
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
        const bool glass = mat && mat->alpha == enhance::AlphaMode::Blend;
        if (ripples) (glass ? items.rippled.back().blend : items.rippled.back().solid).push_back(it);
        else (glass ? items.blend : it.opacity < 1 ? items.faint : items.opaque).push_back(it);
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
  auto far_first = [](const DrawItem& x, const DrawItem& y) { return x.depth > y.depth; };
  std::sort(items.blend.begin(), items.blend.end(), far_first);
  for (auto& r : items.rippled) std::sort(r.blend.begin(), r.blend.end(), far_first);
}

static void bind_texture(int unit, GLuint t) {
  gl.ActiveTexture(GLenum(GL_TEXTURE0 + unit));
  gl.BindTexture(GL_TEXTURE_2D, t);
}

static void draw_items(ModelRenderer::Impl& P, const std::vector<DrawItem>& items, bool blend, ModelRenderer::Stats& stats, const ModelRenderer::Debug& dbg) {
  Prog& pr = *P.model_now;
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
    gl.Uniform1f(pr["u_opacity"], it.opacity);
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

// The depths of the solid parts alone, so that the slow shader then runs once a pixel and not for what gets covered.
static void draw_depths(ModelRenderer::Impl& P, const std::vector<DrawItem>& items) {
  Prog& pr = P.model_depth;
  gl.UseProgram(pr.id);
  set_mat4(pr["u_view"], P.cam.view);
  set_mat4(pr["u_proj"], P.cam.projection);
  gl.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
#ifdef __APPLE__
  // Apple's OpenGL doesn't keep `invariant`: the two shaders' depths differ a little, and the hull came out full
  // of holes. A little farther away, these depths still hide what is covered but never the surface itself.
  gl.Enable(GL_POLYGON_OFFSET_FILL);
  gl.PolygonOffset(2, 16);
#endif
  for (const DrawItem& it : items) {
    const enhance::Material* m = it.prim->material >= 0 ? &it.model->asset->materials[std::size_t(it.prim->material)] : nullptr;
    if (m && m->alpha != enhance::AlphaMode::Opaque) continue;
    set_mat4(pr["u_model"], it.world);
    gl.FrontFace(it.flip ? GL_CW : GL_CCW);
    if (m && m->double_sided) gl.Disable(GL_CULL_FACE); else gl.Enable(GL_CULL_FACE);
    gl.BindVertexArray(it.prim->vao);
    gl.DrawElements(GL_TRIANGLES, it.prim->count, GL_UNSIGNED_INT, nullptr);
  }
#ifdef __APPLE__
  gl.Disable(GL_POLYGON_OFFSET_FILL);
#endif
  gl.FrontFace(GL_CCW);
  gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

// Model drawing uniforms common to both outputs.
static void model_uniforms(ModelRenderer::Impl& P, const RenderQuality& q, int out, int tonemap, float exposure, bool shadow, bool game_depth,
                           float depth_scale, const ModelRenderer::Debug& dbg) {
  P.model_now = game_depth ? &P.model : &P.model_seen;
  Prog& pr = *P.model_now;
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

void ModelRenderer::render_hdr(unsigned target_fbo, int x, int y, int full_w, int full_h, const RenderQuality& q, float cover) {
  Impl& P = *p_;
  stats_ = Stats{.gpu_ms = stats_.gpu_ms};
  if (full_w <= 0 || full_h <= 0 || !ready_) return;
  const bool smaller = q.max_lines > 0 && full_h > q.max_lines;  // the scene is drawn w x h and enlarged at the end
  const int h = smaller ? q.max_lines : full_h;
  const int w = smaller ? std::max(1, int((std::int64_t(full_w) * h + full_h / 2) / full_h)) : full_w;
  P.cam.width = w, P.cam.height = h;
  bool timed = false;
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
        timed = true;
      }
    }
    gl.BeginQuery(GL_TIME_ELAPSED, P.queries[slot]);
  }
  if (cover >= 1) P.mark_names.clear();
  auto mark = [&](const char* name) { if (debug.profile) P.mark(name); };
  mark("start");
  if (!P.hdr_targets(w, h, std::max(1, q.samples))) return;
  const int samples = P.hdr_samples;
  FrameItems items;
  gather(P, q, items, stats_, debug);
  const RenderLight* sun = nullptr;
  for (const RenderLight& l : P.lights)
    if (l.type == RenderLight::Type::Directional) { sun = &l; break; }
  const bool shadows = q.shadows && sun && sun->shadows && items.any_shadow && debug.view == 0;
  if (shadows) {
    // casters: the visible opaque parts (parts outside the view do not cast into it; enough for ships)
    std::vector<DrawItem> casters = items.opaque;
    casters.insert(casters.end(), items.faint.begin(), items.faint.end());
    for (const auto& r : items.rippled) casters.insert(casters.end(), r.solid.begin(), r.solid.end());
    render_shadow(P, items, *sun, std::max(256, q.shadow_size), casters);
  } else P.shadow_ready = false;
  mark("shadow");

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
    gl.Uniform1f(P.star["u_size"], std::max(1.0f, float(h) / 900.0f) * 1.6f * P.env.star_size);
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
    P.make_drift(P.env.drift_count, P.env.star_seed, P.env.star_soft);
    const float depth = std::max(1.0f, P.env.drift_depth);
    auto wrap = [&](float v) { v /= depth; return v - std::floor(v); };
    const enhance::Quat turn = P.env.star_turn, back{-turn.x, -turn.y, -turn.z, turn.w};
    const enhance::Quat turn0 = P.env.open_turn, back0{-turn0.x, -turn0.y, -turn0.z, turn0.w};
    const Mat4 turned = Mat4::trs({}, turn, {1, 1, 1});
    const Vec3 at = back.rotate(P.cam.eye) + P.env.star_travel, open = back0.rotate(P.env.open_eye) + P.env.open_travel;
    gl.UseProgram(P.drift.id);
    set_mat4(P.drift["u_view"], P.cam.view * turned);
    set_mat4(P.drift["u_open_view"], P.env.open_view * Mat4::trs({}, turn0, {1, 1, 1}));
    set_mat4(P.drift["u_proj"], P.cam.projection);
    set3(P.drift["u_place"], {wrap(at.x), wrap(at.y), wrap(at.z)});
    set3(P.drift["u_back"], at - open);
    gl.Uniform1f(P.drift["u_depth"], depth);
    gl.Uniform1i(P.drift["u_distant"], int(float(P.env.drift_count) * P.env.drift_distant + 0.5f));
    const Vec3 slow = at * P.env.distant_speed;
    gl.Uniform1f(P.drift["u_distant_speed"], P.env.distant_speed);
    set3(P.drift["u_distant_place"], {wrap(slow.x), wrap(slow.y), wrap(slow.z)});
    gl.Uniform1f(P.drift["u_turns"], float(P.env.star_turns));
    gl.Uniform1f(P.drift["u_bright"], P.env.star_brightness);
    gl.Uniform1f(P.drift["u_size"], P.env.star_size);
    gl.Uniform1i(P.drift["u_soft"], P.env.star_soft);
    gl.Uniform2f(P.drift["u_px"], float(w), float(h));
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    gl.BindVertexArray(P.drift_vao);
    gl.DrawArrays(GL_TRIANGLES, 0, P.drift_count * 6);
    gl.Disable(GL_BLEND);
  }
  mark("stars");
  // painted skies, over the stars
  for (const RenderBackdrop& b : P.backdrops) {
    if (b.shader < 0 || std::size_t(b.shader) >= P.backdrop_progs.size() || b.opacity <= 0) continue;
    Impl::Backdrop& bd = P.backdrop_progs[std::size_t(b.shader)];
    if (!bd.whole.id) continue;
    // (nothing shows in a black picture; the first time all the same, so that the driver has the shaders ready)
    if (P.env.fade >= 1 && P.env.flash <= 0 && bd.drawn) continue;
    bd.drawn = true;
    if (q.steady && timed && (bd.layer[0].id || bd.layer[1].id)) {
      // too slow for 60 pictures a second, several times running: coarser layers from here on (never finer again, which would show)
      constexpr double kLate = 15.5, kAim = 12.5;
      const double ms = stats_.gpu_ms * q.slower;
      bd.late = ms > kLate ? bd.late + 1 : 0;
      if (bd.late >= 5 && bd.scale > 0.6f) {
        bd.scale = std::max(0.6f, bd.scale * float(std::sqrt(std::max(0.4, kAim / ms))));
        bd.late = 0;
      }
    }
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_CULL_FACE);
    gl.DepthMask(GL_FALSE);
    gl.BindVertexArray(P.empty_vao);
    auto paint = [&](Prog& prog, int pw, int ph) {
      gl.UseProgram(prog.id);
      gl.Uniform2f(prog["u_size"], float(pw), float(ph));
      gl.Uniform2f(prog["u_whole"], float(w), float(h));
      gl.Uniform1i(prog["u_wide_tex"], 0);
      gl.Uniform1i(prog["u_soft_tex"], 1);
      gl.Uniform1i(prog["u_lattice"], 2);
      gl.Uniform1i(prog["u_chart"], 3);
      gl.ActiveTexture(GL_TEXTURE0 + 2);
      gl.BindTexture(GL_TEXTURE_3D, P.lattice);
      bind_texture(3, bd.chart ? bd.chart : P.black);
      gl.Uniform1f(prog["u_progress"], b.progress);
      set3(prog["u_eye"], P.cam.eye);
      const Mat4& v = P.cam.view;
      const float axes[9] = {v.at(0, 0), v.at(0, 1), v.at(0, 2), v.at(1, 0), v.at(1, 1), v.at(1, 2), -v.at(2, 0), -v.at(2, 1), -v.at(2, 2)};
      gl.UniformMatrix3fv(prog["u_view"], 1, GL_FALSE, axes);
      gl.Uniform1f(prog["u_zoom"], P.cam.projection.at(1, 1));
      set3(prog["u_sun"], enhance::normalized(b.sun));
      gl.Uniform1f(prog["u_opacity"], std::min(1.0f, b.opacity));
      gl.DrawArrays(GL_TRIANGLES, 0, 3);
    };
    stats_.layer_scale = std::min(bd.scale, q.layer_scale);
    bool whole = true;
    for (int k = 0; k < kLayers; ++k) {
      if (!bd.layer[k].id) continue;
      const int lh = std::min(h, std::max(1, int(float(kLayer[k].rows) * std::min(bd.scale, q.layer_scale)))), lw = std::max(1, int(std::ceil(double(w) * lh / h)));
      if (!P.layer_target(k, lw, lh)) { whole = false; break; }
      gl.BindFramebuffer(GL_FRAMEBUFFER, P.layer_fb[k]);
      gl.Viewport(0, 0, lw, lh);
      paint(bd.layer[k], lw, lh);
      bind_texture(k, P.layer_tex[k]);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, P.msaa_fb);
    gl.Viewport(0, 0, w, h);
    if (whole) {
      gl.Enable(GL_BLEND);
      gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      paint(bd.whole, w, h);
      gl.Disable(GL_BLEND);
    }
    gl.DepthMask(GL_TRUE);
    gl.ActiveTexture(GL_TEXTURE0);
  }
  mark("backdrops");
  gl.Enable(GL_DEPTH_TEST);
  gl.DepthFunc(GL_LEQUAL);
  // planets, the farthest first
  std::stable_sort(P.planets.begin(), P.planets.end(), [&](const RenderPlanet& a, const RenderPlanet& b) {
    return enhance::length(a.position - P.cam.eye) > enhance::length(b.position - P.cam.eye);
  });
  for (const RenderPlanet& pl : P.planets) {
    if (pl.radius <= 0 || pl.opacity <= 0) continue;
    Prog& prog = pl.surface.closes > 1 || (pl.more && (pl.more->lights > 0 || !pl.more->ring.empty())) ? P.planet : P.plain_planet;
    gl.UseProgram(prog.id);
    gl.Uniform1f(prog["u_opacity"], pl.opacity);
    gl.Uniform2f(prog["u_size"], float(w), float(h));
    const Mat4& v = P.cam.view;
    const float axes[9] = {v.at(0, 0), v.at(0, 1), v.at(0, 2), v.at(1, 0), v.at(1, 1), v.at(1, 2), -v.at(2, 0), -v.at(2, 1), -v.at(2, 2)};
    gl.UniformMatrix3fv(prog["u_axes"], 1, GL_FALSE, axes);
    gl.Uniform1f(prog["u_zoom"], P.cam.projection.at(1, 1));
    set3(prog["u_eye"], (P.cam.eye - pl.position) * (1 / pl.radius));
    const Mat4 turn = Mat4::rotation(pl.rotation) * Mat4::rotation(Quat::axis_angle({0, 1, 0}, pl.spin));
    float back[9];  // its inverse: the columns are the rotation's rows
    for (int c = 0; c < 3; ++c)
      for (int r = 0; r < 3; ++r) back[c * 3 + r] = turn.at(c, r);
    gl.UniformMatrix3fv(prog["u_turn"], 1, GL_FALSE, back);
    gl.Uniform2f(prog["u_depth"], -P.cam.projection.at(2, 2), P.cam.projection.at(2, 3) / pl.radius);
    Vec3 sd{0, 1, 0}, sc{1, 1, 1};
    if (sun) { sd = -enhance::normalized(sun->direction); sc = {sun->colour[0], sun->colour[1], sun->colour[2]}; }
    if (enhance::length(pl.sun) > 0) sd = -enhance::normalized(pl.sun);
    set3(prog["u_sun_dir"], sd);
    set3(prog["u_sun_col"], sc);
    gl.Uniform3f(prog["u_colour"], pl.colour[0], pl.colour[1], pl.colour[2]);
    gl.Uniform3f(prog["u_cloud"], pl.cloud[0], pl.cloud[1], pl.cloud[2]);
    gl.Uniform3f(prog["u_atmo"], pl.atmosphere[0], pl.atmosphere[1], pl.atmosphere[2]);
    gl.Uniform1f(prog["u_thick"], pl.atmosphere_thickness);
    gl.Uniform1f(prog["u_dense"], pl.atmosphere_density);
    gl.Uniform1f(prog["u_haze"], pl.haze);
    gl.Uniform1f(prog["u_night"], pl.night);
    gl.Uniform1f(prog["u_relief"], pl.relief);
    gl.Uniform1f(prog["u_detail"], pl.detail);
    gl.Uniform1i(prog["u_kind"], pl.surface.paint ? 2 : pl.texture ? 1 : 0);
    gl.Uniform1f(prog["u_texels"], float(std::max(1, pl.surface.size)));
    gl.Uniform1i(prog["u_tex"], 0);
    gl.Uniform1i(prog["u_paint"], 1);
    gl.Uniform1i(prog["u_height"], 2);
    bind_texture(0, pl.texture ? pl.texture : P.white_srgb);
    gl.ActiveTexture(GL_TEXTURE0 + 1);
    gl.BindTexture(GL_TEXTURE_CUBE_MAP, pl.surface.paint ? pl.surface.paint : P.black_cube);
    gl.ActiveTexture(GL_TEXTURE0 + 2);
    gl.BindTexture(GL_TEXTURE_CUBE_MAP, pl.surface.height ? pl.surface.height : P.black_cube);
    gl.Uniform1i(prog["u_parts"], pl.surface.closes);
    float axes_of[9 * PlanetSurface::kMostClose] = {}, size_of[2 * PlanetSurface::kMostClose] = {};
    for (int k = 0; k < PlanetSurface::kMostClose; ++k) {
      const PlanetSurface::Close& c = pl.surface.close[k];
      const std::string n = std::to_string(k);
      gl.Uniform1i(prog[("u_paint" + n).c_str()], 3 + 2 * k);
      gl.Uniform1i(prog[("u_height" + n).c_str()], 4 + 2 * k);
      bind_texture(3 + 2 * k, c.paint ? c.paint : P.white_srgb);
      bind_texture(4 + 2 * k, c.height ? c.height : P.white_srgb);
      std::copy(c.axes, c.axes + 9, axes_of + 9 * k);
      size_of[2 * k] = c.reach;
      size_of[2 * k + 1] = float(std::max(1, c.size));
    }
    gl.UniformMatrix3fv(prog["u_part"], PlanetSurface::kMostClose, GL_TRUE, axes_of);
    gl.Uniform2fv(prog["u_part_size"], PlanetSurface::kMostClose, size_of);
    const enhance::ScenePlanet* more = pl.more;
    const float lamps = more && pl.surface.paint ? more->lights : 0;
    gl.Uniform1f(prog["u_range"], more && more->lights > 0 ? more->light_range : 0);
    gl.Uniform3f(prog["u_lamp"], more ? more->light_colour[0] * lamps : 0, more ? more->light_colour[1] * lamps : 0, more ? more->light_colour[2] * lamps : 0);
    gl.Uniform3f(prog["u_lamp_hot"], more ? more->light_hot[0] * lamps : 0, more ? more->light_hot[1] * lamps : 0, more ? more->light_hot[2] * lamps : 0);
    const int bands = more ? int(std::min(more->ring.size(), enhance::ScenePlanet::kMostBands)) : 0;
    gl.Uniform1i(prog["u_bands"], bands);
    if (bands) {
      float band[4 * enhance::ScenePlanet::kMostBands] = {}, at[enhance::ScenePlanet::kMostBands] = {};
      for (int k = 0; k < bands; ++k) {
        const enhance::ScenePlanet::Band& one = more->ring[std::size_t(k)];
        for (int c = 0; c < 3; ++c) band[4 * k + c] = one.colour[c] * more->ring_brightness;
        band[4 * k + 3] = one.cover;
        at[k] = one.at;
      }
      gl.Uniform4fv(prog["u_band"], bands, band);
      gl.Uniform1fv(prog["u_band_at"], bands, at);
      const Vec3 ax = enhance::normalized(more->ring_axis);
      set3(prog["u_ring_axis"], {turn.at(0, 0) * ax.x + turn.at(0, 1) * ax.y + turn.at(0, 2) * ax.z, turn.at(1, 0) * ax.x + turn.at(1, 1) * ax.y + turn.at(1, 2) * ax.z,
                                 turn.at(2, 0) * ax.x + turn.at(2, 1) * ax.y + turn.at(2, 2) * ax.z});
      gl.Uniform2f(prog["u_ring"], more->ring_radius, more->ring_width);
    }
    const GLboolean seams = gl.IsEnabled(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    gl.Enable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.BindVertexArray(P.empty_vao);
    // the air hides behind what is nearer, but hides nothing itself (a sun can rise through it)
    gl.Uniform1i(prog["u_solid"], 0);
    gl.DepthMask(GL_FALSE);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.DepthMask(GL_TRUE);
    gl.Uniform1i(prog["u_solid"], 1);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND);
    if (!seams) gl.Disable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    gl.BindTexture(GL_TEXTURE_CUBE_MAP, 0);
    gl.ActiveTexture(GL_TEXTURE0 + 1);
    gl.BindTexture(GL_TEXTURE_CUBE_MAP, 0);
    gl.ActiveTexture(GL_TEXTURE0);
  }
  mark("planets");
  // models
  if (!debug.wireframe) draw_depths(P, items.opaque);
  model_uniforms(P, q, 0, int(q.tone_map), q.exposure * P.env.exposure, shadows, false, 1, debug);
  if (debug.wireframe) gl.PolygonMode(GL_FRONT_AND_BACK, GL_LINE);
  draw_items(P, items.opaque, false, stats_, debug);
  for (auto& r : items.rippled) {
    if (P.ship_target(w, h, samples)) continue;
    const float left = std::min(1.0f, r.ship->opacity) * (r.ship->transport.seconds >= 0 ? r.ship->transport.opacity : 1.0f);
    for (DrawItem& it : r.solid) it.opacity = left;  // (no room on the card: without the waves or the light)
    for (DrawItem& it : r.blend) it.opacity = left;
    items.faint.insert(items.faint.end(), r.solid.begin(), r.solid.end());
    items.blend.insert(items.blend.end(), r.blend.begin(), r.blend.end());
    r.ship = nullptr;
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, P.msaa_fb);
  if (!items.faint.empty()) {
    // depth first, so that the stars show through the nearest surface and not the ship's own inside
    gl.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    draw_items(P, items.faint, false, stats_, debug);
    gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.Enable(GL_BLEND);
    gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    draw_items(P, items.faint, true, stats_, debug);
    gl.Disable(GL_BLEND);
  }
  if (!items.blend.empty()) {
    gl.Enable(GL_BLEND);
    gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.DepthMask(GL_FALSE);
    draw_items(P, items.blend, true, stats_, debug);
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  }
  if (debug.wireframe) gl.PolygonMode(GL_FRONT_AND_BACK, GL_FILL);
  for (const auto& r : items.rippled) {
    if (!r.ship || r.solid.size() + r.blend.size() == 0) continue;
    const Vec3 mid = r.ship->world.point({0, 0, 0});
    const Mat4 m = P.cam.projection * P.cam.view;
    float c[4];
    for (int k = 0; k < 4; ++k) c[k] = m.at(k, 0) * mid.x + m.at(k, 1) * mid.y + m.at(k, 2) * mid.z + m.at(k, 3);
    const float ahead = std::max(c[3], 1.0f), metre = P.cam.projection.at(1, 1) * 0.5f * float(h) / ahead;  // pixels at the ship's middle
    gl.BindFramebuffer(GL_FRAMEBUFFER, P.ship_fb);
    gl.ClearColor(0, 0, 0, 0);
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl.UseProgram(P.model_now->id);
    draw_items(P, r.solid, false, stats_, debug);
    gl.Enable(GL_BLEND);
    if (!r.blend.empty()) {
      gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      gl.DepthMask(GL_FALSE);
      draw_items(P, r.blend, true, stats_, debug);
      gl.DepthMask(GL_TRUE);
    }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, P.ship_fb);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, P.ship_resolve_fb);
    gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, P.msaa_fb);
    bind_texture(0, P.ship_tex);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.Disable(GL_CULL_FACE);
    gl.BindVertexArray(P.empty_vao);
    if (const auto& beam = r.ship->transport; beam.seconds >= 0) {
      float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, nearest = 1;  // the model on the screen
      for (const auto* list : {&r.solid, &r.blend})
        for (const DrawItem& it : *list)
          for (int k = 0; k < 8; ++k) {
            const Vec3 a = it.prim->min, b = it.prim->max;
            const Vec3 v = it.world.point({k & 1 ? b.x : a.x, k & 2 ? b.y : a.y, k & 4 ? b.z : a.z});
            float e[4];
            for (int i = 0; i < 4; ++i) e[i] = m.at(i, 0) * v.x + m.at(i, 1) * v.y + m.at(i, 2) * v.z + m.at(i, 3);
            if (e[3] <= 0) continue;
            x0 = std::min(x0, (e[0] / e[3] * 0.5f + 0.5f) * float(w)), x1 = std::max(x1, (e[0] / e[3] * 0.5f + 0.5f) * float(w));
            y0 = std::min(y0, (e[1] / e[3] * 0.5f + 0.5f) * float(h)), y1 = std::max(y1, (e[1] / e[3] * 0.5f + 0.5f) * float(h));
            nearest = std::min(nearest, e[2] / e[3] * 0.5f + 0.5f);
          }
      if (x1 > x0 && y1 > y0) {
        gl.UseProgram(P.transport.id);
        gl.Uniform1i(P.transport["u_ship"], 0);
        gl.Uniform4f(P.transport["u_box"], x0, y0, x1 - x0, y1 - y0);
        gl.Uniform3f(P.transport["u_transport"], beam.seconds, beam.opacity, beam.progress);
        gl.Uniform3f(P.transport["u_shape"], beam.seed, beam.height * metre, beam.tail);
        const Vec3 at = r.ship->world.point(beam.heart);
        float e[4];
        for (int i = 0; i < 4; ++i) e[i] = m.at(i, 0) * at.x + m.at(i, 1) * at.y + m.at(i, 2) * at.z + m.at(i, 3);
        const float ex = (e[0] / std::max(e[3], 1e-3f) * 0.5f + 0.5f) * float(w), ey = (e[1] / std::max(e[3], 1e-3f) * 0.5f + 0.5f) * float(h);
        gl.Uniform2f(P.transport["u_heart"], (ex - (x0 + x1) * 0.5f) / (y1 - y0), (y1 - ey) / (y1 - y0));
        gl.Uniform1f(P.transport["u_opacity"], std::min(1.0f, r.ship->opacity));
        gl.Uniform1f(P.transport["u_depth"], std::clamp(nearest, 0.0f, 1.0f));  // its nearest corner hides and is hidden
        gl.DrawArrays(GL_TRIANGLES, 0, 3);
      }
      gl.Disable(GL_BLEND);
      continue;
    }
    gl.UseProgram(P.ripple.id);
    gl.Uniform1i(P.ripple["u_ship"], 0);
    gl.Uniform2f(P.ripple["u_centre"], (c[0] / ahead * 0.5f + 0.5f) * float(w), (c[1] / ahead * 0.5f + 0.5f) * float(h));
    gl.Uniform1f(P.ripple["u_size"], r.ship->ripple * metre);
    gl.Uniform1f(P.ripple["u_length"], std::max(1.0f, r.ship->ripple_length * metre));
    gl.Uniform1f(P.ripple["u_turns"], r.ship->ripple_period > 0 ? float(std::fmod(r.ship->time / r.ship->ripple_period, 1.0)) : 0.0f);
    gl.Uniform1f(P.ripple["u_opacity"], std::min(1.0f, r.ship->opacity));
    gl.Uniform1f(P.ripple["u_depth"], std::clamp(c[2] / ahead * 0.5f + 0.5f, 0.0f, 1.0f));  // the ship's middle hides and is hidden
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND);
  }
  mark("models");
  // fires (the farthest first), explosions, then beams (hidden by what stands in front of them)
  if (!P.fires.empty() || !P.sparks.empty() || !P.bursts.empty() || !P.beams.empty()) {
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.DepthMask(GL_FALSE);
    gl.BindVertexArray(P.empty_vao);
  }
  std::stable_sort(P.fires.begin(), P.fires.end(), [&](const RenderFire& a, const RenderFire& b) {
    return enhance::length(a.position - P.cam.eye) > enhance::length(b.position - P.cam.eye);
  });
  for (const RenderFire& f : P.fires) {
    if (f.brightness <= 0 || f.length <= 0 || f.width <= 0) continue;
    gl.UseProgram(P.fire.id);
    set_mat4(P.fire["u_view"], P.cam.view);
    set_mat4(P.fire["u_proj"], P.cam.projection);
    set3(P.fire["u_at"], f.position);
    set3(P.fire["u_way"], f.direction);
    gl.Uniform1f(P.fire["u_length"], f.length);
    gl.Uniform1f(P.fire["u_width"], f.width);
    gl.Uniform1f(P.fire["u_seed"], float(f.seed % 97) * 1.731f);
    gl.Uniform1f(P.fire["u_time"], f.time);
    gl.Uniform1f(P.fire["u_bright"], f.brightness);
    gl.Uniform3f(P.fire["u_gas"], f.colour[0], f.colour[1], f.colour[2]);
    gl.Uniform1i(P.fire["u_ball"], f.ball ? 1 : 0);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.DrawArrays(GL_TRIANGLES, 0, 6);
  }
  for (const RenderSparks& s : P.sparks) {
    gl.UseProgram(P.spark.id);
    set_mat4(P.spark["u_view"], P.cam.view);
    set_mat4(P.spark["u_proj"], P.cam.projection);
    set3(P.spark["u_at"], s.position);
    set3(P.spark["u_way"], s.direction);
    gl.Uniform1f(P.spark["u_reach"], s.reach);
    gl.Uniform1f(P.spark["u_spread"], s.spread);
    gl.Uniform1f(P.spark["u_age"], s.age);
    gl.Uniform1f(P.spark["u_seed"], float(s.seed % 997) * 0.731f);
    gl.Uniform1f(P.spark["u_px"], float(h));
    gl.Uniform1f(P.spark["u_bright"], s.brightness);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.DrawArrays(GL_TRIANGLES, 0, (s.count + 1) * 6);
  }
  for (const RenderBurst& b : P.bursts) {
    if (b.age <= 0 || b.age >= b.life) continue;
    gl.UseProgram(P.burst.id);
    set_mat4(P.burst["u_view"], P.cam.view);
    set_mat4(P.burst["u_proj"], P.cam.projection);
    set3(P.burst["u_at"], b.position);
    set3(P.burst["u_drift"], b.drift);
    gl.Uniform1f(P.burst["u_age"], b.age);
    gl.Uniform1f(P.burst["u_life"], b.life);
    gl.Uniform1f(P.burst["u_radius"], b.radius);
    gl.Uniform1f(P.burst["u_seed"], float(b.seed % 997) * 0.731f);
    gl.Uniform1f(P.burst["u_px"], float(h));
    gl.Uniform1f(P.burst["u_bright"], b.brightness);
    gl.Uniform3f(P.burst["u_gas"], b.colour[0], b.colour[1], b.colour[2]);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.Uniform1i(P.burst["u_sparks"], 0);
    if (b.puffs > 0) gl.DrawArrays(GL_TRIANGLES, 0, b.puffs * 6);
    gl.Uniform1i(P.burst["u_sparks"], 1);
    if (b.sparks > 0) gl.DrawArrays(GL_TRIANGLES, 0, b.sparks * 6);
  }
  for (const RenderBeam& b : P.beams) {
    if (b.colour[0] + b.colour[1] + b.colour[2] <= 0) continue;
    gl.UseProgram(P.beam.id);
    set_mat4(P.beam["u_view"], P.cam.view);
    set_mat4(P.beam["u_proj"], P.cam.projection);
    set3(P.beam["u_a"], b.a);
    set3(P.beam["u_b"], b.b);
    gl.Uniform2f(P.beam["u_width"], b.width_a, b.width_b);
    gl.Uniform1f(P.beam["u_along"], b.along);
    gl.Uniform1f(P.beam["u_px"], float(h));
    gl.Uniform3f(P.beam["u_colour"], b.colour[0], b.colour[1], b.colour[2]);
    gl.Uniform1i(P.beam["u_tractor"], b.tractor ? 1 : 0);
    gl.Uniform1f(P.beam["u_time"], b.time);
    gl.Uniform1i(P.beam["u_inline"], 0);
    gl.BlendFunc(GL_ONE, GL_ONE);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 130);
  }
  if (!P.fires.empty() || !P.sparks.empty() || !P.bursts.empty() || !P.beams.empty()) {
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  }
  auto draw_flare = [&](const RenderFlare& f) {
    const Mat4 m = P.cam.projection * P.cam.view;
    float c[4], e[4];
    for (int k = 0; k < 4; ++k) {
      c[k] = m.at(k, 0) * f.position.x + m.at(k, 1) * f.position.y + m.at(k, 2) * f.position.z + m.at(k, 3);
      e[k] = m.at(k, 0) * f.end.x + m.at(k, 1) * f.end.y + m.at(k, 2) * f.end.z + m.at(k, 3);
    }
    float reach_x = std::max({f.horizontal, f.size * 10, f.beam ? f.vertical : 0.0f}), reach_y = std::max(f.vertical, f.size * 10);
    float line[4] = {};
    if (f.glow) {  // the quad about the whole line
      if (c[3] <= 0 || e[3] <= 0) return;
      const float a = float(w) / float(h) / 2;
      const float x0 = c[0] / c[3] * a, y0 = c[1] / c[3] / 2, x1 = e[0] / e[3] * a, y1 = e[1] / e[3] / 2;
      const float mx = (x0 + x1) / 2, my = (y0 + y1) / 2, rim = f.size * 1.6f + f.vertical * 5;
      line[0] = x0 - mx, line[1] = y0 - my, line[2] = x1 - mx, line[3] = y1 - my;
      reach_x = std::abs(line[0]) + rim, reach_y = std::abs(line[1]) + rim;
      c[0] = mx / a, c[1] = my * 2, c[2] = 0, c[3] = 1;
    }
    if (c[3] <= 0 || f.size <= 0 || f.colour[0] + f.colour[1] + f.colour[2] <= 0) return;
    gl.UseProgram(P.flare.id);
    gl.Uniform4f(P.flare["u_centre"], c[0], c[1], c[2], c[3]);
    gl.Uniform2f(P.flare["u_reach"], reach_x, reach_y);
    gl.Uniform4f(P.flare["u_band"], line[0], line[1], line[2], line[3]);
    gl.Uniform1i(P.flare["u_glow"], f.glow);
    gl.Uniform1f(P.flare["u_aspect"], float(w) / float(h));
    gl.Uniform3f(P.flare["u_colour"], f.colour[0], f.colour[1], f.colour[2]);
    gl.Uniform1f(P.flare["u_size"], f.size);
    gl.Uniform1f(P.flare["u_vertical"], f.vertical);
    gl.Uniform1f(P.flare["u_horizontal"], f.horizontal);
    gl.Uniform1i(P.flare["u_beam"], f.beam);
    gl.Uniform1i(P.flare["u_sun"], f.disc ? 1 : 0);
    gl.Uniform1f(P.flare["u_glare"], f.glare);
    int points = f.points > 1 ? f.points : 0;
    if (points) {  // the whole picture as the quad; the line's places in it, as parts of its height from the middle
      float line[enhance::SceneFlare::kMostLine][4];
      for (int k = 0; k < f.points; ++k) {
        float p[4];
        for (int n = 0; n < 4; ++n) p[n] = m.at(n, 0) * f.line[k].x + m.at(n, 1) * f.line[k].y + m.at(n, 2) * f.line[k].z + m.at(n, 3);
        if (p[3] < 1) points = 0;  // (beside or behind the camera)
        const float z = std::max(p[3], 1.0f);
        line[k][0] = p[0] / z * 0.5f * float(w) / float(h);
        line[k][1] = p[1] / z * 0.5f;
        line[k][2] = f.width * P.cam.projection.at(1, 1) / z * 0.5f;
        line[k][3] = f.seen[k];
      }
      if (!points) return;
      gl.Uniform4f(P.flare["u_centre"], 0, 0, 0, 1);
      gl.Uniform2f(P.flare["u_reach"], 0.5f * float(w) / float(h), 0.5f);
      gl.Uniform4fv(P.flare["u_line"], points, &line[0][0]);
      gl.Disable(GL_DEPTH_TEST);
    }
    gl.Uniform1i(P.flare["u_points"], points);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, f.glow ? GL_ONE_MINUS_SRC_COLOR : GL_ONE);
    gl.DepthMask(GL_FALSE);
    gl.BindVertexArray(P.empty_vao);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    if (points) gl.Enable(GL_DEPTH_TEST);
    if (f.disc) {  // the glare arises in the camera: it lies over everything, unless the scene keeps it behind
      gl.Uniform1i(P.flare["u_sun"], 2);
      if (!f.behind) gl.Disable(GL_DEPTH_TEST);
      gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
      gl.Enable(GL_DEPTH_TEST);
    }
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  };
  // fireballs (added; hidden by what stands in front of their middle)
  for (const RenderFireball& f : P.fireballs) {
    if (f.size <= 0 || f.colour[0] + f.colour[1] + f.colour[2] <= 0) continue;
    gl.UseProgram(P.fireball.id);
    set_mat4(P.fireball["u_view"], P.cam.view);
    set_mat4(P.fireball["u_proj"], P.cam.projection);
    set3(P.fireball["u_at"], f.position);
    gl.Uniform3f(P.fireball["u_colour"], f.colour[0], f.colour[1], f.colour[2]);
    gl.Uniform1f(P.fireball["u_size"], f.size);
    gl.Uniform1f(P.fireball["u_core"], std::clamp(f.core, 0.0f, f.size * 0.95f));
    gl.Uniform1f(P.fireball["u_rough"], f.rough);
    gl.Uniform1f(P.fireball["u_time"], f.time);
    gl.Uniform1f(P.fireball["u_seed"], f.seed);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    gl.DepthMask(GL_FALSE);
    gl.BindVertexArray(P.empty_vao);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  }
  // beams (added; hidden by what stands in front of them)
  for (const RenderRay& r : P.rays) {
    if (r.points.size() < 2 || r.width <= 0 || r.colour[0] + r.colour[1] + r.colour[2] <= 0) continue;
    float all = 0;
    for (std::size_t i = 1; i < r.points.size(); ++i) all += length(r.points[i] - r.points[i - 1]);
    if (all <= 0) continue;
    const float soft = std::max(r.soft_start, 0.0f) + std::max(r.soft_end, 0.0f), fit = soft > all ? all / soft : 1.0f;  // a short beam: both fades shrink
    const Mat4 m = P.cam.projection * P.cam.view;
    gl.UseProgram(P.ray.id);
    gl.Uniform2f(P.ray["u_px"], float(w), float(h));
    gl.Uniform1f(P.ray["u_half"], r.width * 0.5f * P.cam.projection.at(1, 1) * 0.5f * float(h));
    gl.Uniform2f(P.ray["u_lift"], r.width * 1.5f, P.cam.projection.at(2, 3));
    gl.Uniform3f(P.ray["u_soft"], all, std::max(r.soft_start, 0.0f) * fit, std::max(r.soft_end, 0.0f) * fit);
    gl.Uniform3f(P.ray["u_colour"], r.colour[0], r.colour[1], r.colour[2]);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    gl.DepthMask(GL_FALSE);
    gl.BindVertexArray(P.empty_vao);
    float gone = 0;
    for (std::size_t i = 1; i < r.points.size(); ++i) {
      const Vec3 ends[2] = {r.points[i - 1], r.points[i]};
      float at[2] = {gone, gone + length(ends[1] - ends[0])};
      gone = at[1];
      float c[2][4];
      for (int e = 0; e < 2; ++e)
        for (int k = 0; k < 4; ++k) c[e][k] = m.at(k, 0) * ends[e].x + m.at(k, 1) * ends[e].y + m.at(k, 2) * ends[e].z + m.at(k, 3);
      constexpr float kNear = 1.0f;  // cut off what lies behind the camera
      if (c[0][3] < kNear && c[1][3] < kNear) continue;
      for (int e = 0; e < 2; ++e)
        if (c[e][3] < kNear) {
          const float u = (kNear - c[e][3]) / (c[1 - e][3] - c[e][3]);
          for (int k = 0; k < 4; ++k) c[e][k] += (c[1 - e][k] - c[e][k]) * u;
          at[e] += (at[1 - e] - at[e]) * u;
        }
      gl.Uniform4f(P.ray["u_from"], c[0][0], c[0][1], c[0][2], c[0][3]);
      gl.Uniform4f(P.ray["u_to"], c[1][0], c[1][1], c[1][2], c[1][3]);
      gl.Uniform2f(P.ray["u_at"], at[0], at[1]);
      gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
  }
  // bursts of light (added; hidden by what stands in front of them)
  for (const RenderFlare& f : P.flares)
    if (!f.glow) draw_flare(f);
  draw_lines(P, false);
  mark("effects");

  // resolve, bloom, composite
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, P.msaa_fb);
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, P.resolve_fb);
  gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_CULL_FACE);
  gl.BindVertexArray(P.empty_vao);
  mark("resolve");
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
  mark("bloom");
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fbo);
  gl.Viewport(x, y, full_w, full_h);
  gl.UseProgram(P.composite.id);
  gl.Uniform1i(P.composite["u_enlarge"], smaller ? 1 : 0);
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
  if (cover < 1) {
    gl.Enable(GL_BLEND);
    gl.BlendColor(0, 0, 0, std::max(0.0f, cover));
    gl.BlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
  }
  gl.DrawArrays(GL_TRIANGLES, 0, 3);
  if (cover < 1) gl.Disable(GL_BLEND);
  // engines flaring up: over the finished picture, so that their hem keeps its pure colour
  for (RenderFlare f : P.flares) {
    if (!f.glow) continue;
    for (float& k : f.colour) k *= (1 - std::clamp(P.env.fade, 0.0f, 1.0f)) * std::clamp(cover, 0.0f, 1.0f);
    draw_flare(f);
  }
  gl.BindVertexArray(0);
  gl.ActiveTexture(GL_TEXTURE0);
  if (P.queries[0] && gl.EndQuery) {
    gl.EndQuery(GL_TIME_ELAPSED);
    P.query_live[P.query_frame & 1] = true;
    P.query_frame++;
  }
  mark("composite");
}
std::vector<std::pair<std::string, double>> ModelRenderer::pass_times() {
  std::vector<std::pair<std::string, double>> out;
  std::uint64_t before = 0;
  for (std::size_t i = 0; i < p_->mark_names.size(); ++i) {
    std::uint64_t ns = 0;
    gl.GetQueryObjectui64v(p_->marks[i], GL_QUERY_RESULT, &ns);
    if (i) out.emplace_back(p_->mark_names[i], double(ns - before) / 1e6);
    before = ns;
  }
  return out;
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
  gl.Disable(GL_CULL_FACE);
  if (!P.beams.empty()) {
    gl.Enable(GL_BLEND);
    gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    gl.DepthMask(GL_FALSE);
    gl.BindVertexArray(P.empty_vao);
    gl.UseProgram(P.beam.id);
    for (const RenderBeam& b : P.beams) {
      set_mat4(P.beam["u_view"], P.cam.view);
      set_mat4(P.beam["u_proj"], P.cam.projection);
      set3(P.beam["u_a"], b.a);
      set3(P.beam["u_b"], b.b);
      gl.Uniform2f(P.beam["u_width"], b.width_a, b.width_b);
      gl.Uniform1f(P.beam["u_along"], b.along);
      gl.Uniform1f(P.beam["u_px"], float(vp[3]));
      gl.Uniform3f(P.beam["u_colour"], b.colour[0], b.colour[1], b.colour[2]);
      gl.Uniform1i(P.beam["u_tractor"], b.tractor ? 1 : 0);
      gl.Uniform1f(P.beam["u_time"], b.time);
      gl.Uniform1i(P.beam["u_inline"], 1);
      gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 130);
    }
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

void ModelRenderer::draw_sides_at(unsigned target_fbo, int x, int y, int w, int h, unsigned texture, const float rect[4], float vx, float vy,
                                  float depth, const float rgba[4]) {
  if (!texture || depth <= 0 || rgba[3] <= 0) return;
  Impl& P = *p_;
  gl.BindFramebuffer(GL_FRAMEBUFFER, target_fbo);
  gl.Viewport(x, y, w, h);
  gl.UseProgram(P.sides.id);
  gl.Uniform4f(P.sides["u_rect"], rect[0], rect[1], rect[2], rect[3]);
  gl.Uniform2f(P.sides["u_vanish"], vx, vy);
  gl.Uniform2f(P.sides["u_px"], float(w), float(h));
  gl.Uniform1f(P.sides["u_depth"], depth);
  gl.Uniform4f(P.sides["u_colour"], rgba[0], rgba[1], rgba[2], rgba[3]);
  gl.Uniform1i(P.sides["u_tex"], 0);
  bind_texture(0, texture);
  gl.Disable(GL_DEPTH_TEST);
  gl.Disable(GL_CULL_FACE);
  gl.Enable(GL_BLEND);
  gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  gl.BindVertexArray(P.empty_vao);
  gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  gl.Disable(GL_BLEND);
  gl.BindVertexArray(0);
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
