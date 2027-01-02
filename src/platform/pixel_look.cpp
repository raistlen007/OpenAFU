// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif
#include "pixel_look.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "gl_log.h"

#ifndef APIENTRY
#define APIENTRY
#endif

namespace afu::platform {

namespace {

#define AFU_PIXEL_GL(X)                                                                                                     \
  X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))                                                                       \
  X(void, Enable, (GLenum))                                                                                                 \
  X(void, Disable, (GLenum))                                                                                                \
  X(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))                                                          \
  X(void, GenTextures, (GLsizei, GLuint*))                                                                                  \
  X(void, BindTexture, (GLenum, GLuint))                                                                                    \
  X(void, ActiveTexture, (GLenum))                                                                                          \
  X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))                         \
  X(void, TexParameteri, (GLenum, GLenum, GLint))                                                                           \
  X(GLuint, CreateShader, (GLenum))                                                                                         \
  X(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))                                              \
  X(void, CompileShader, (GLuint))                                                                                          \
  X(void, DeleteShader, (GLuint))                                                                                           \
  X(GLuint, CreateProgram, ())                                                                                              \
  X(void, AttachShader, (GLuint, GLuint))                                                                                   \
  X(void, LinkProgram, (GLuint))                                                                                            \
  X(void, GetProgramiv, (GLuint, GLenum, GLint*))                                                                           \
  X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))                                                          \
  X(void, UseProgram, (GLuint))                                                                                             \
  X(GLint, GetUniformLocation, (GLuint, const GLchar*))                                                                     \
  X(void, Uniform1i, (GLint, GLint))                                                                                        \
  X(void, Uniform2i, (GLint, GLint, GLint))                                                                                 \
  X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                                                           \
  X(void, GenVertexArrays, (GLsizei, GLuint*))                                                                              \
  X(void, BindVertexArray, (GLuint))                                                                                        \
  X(void, DrawArrays, (GLenum, GLint, GLsizei))                                                                             \
  X(void, GenFramebuffers, (GLsizei, GLuint*))                                                                              \
  X(void, BindFramebuffer, (GLenum, GLuint))                                                                                \
  X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                                                    \
  X(GLenum, CheckFramebufferStatus, (GLenum))                                                                               \
  X(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))

struct Gl {
#define X(ret, name, args) ret(APIENTRY* name) args = nullptr;
  AFU_PIXEL_GL(X)
#undef X
};
Gl gl;

const char* kVs = R"(#version 330 core
void main() {
  gl_Position = vec4(vec2(gl_VertexID == 1 ? 3 : -1, gl_VertexID == 2 ? 3 : -1), 0, 1);
})";

// grid: the first of the game's pixels starts at xy (from the rectangle's left and top, at or before it) and is zw large.
// Both shaders go by the middles of the picture's pixels, like the game's enlarged pictures, so the borders fall together.
const char* kShrinkFs = R"(#version 330 core
uniform sampler2D picture;
uniform vec4 grid;
uniform ivec2 size;
out vec4 colour;
void main() {
  vec2 cell = floor(gl_FragCoord.xy);
  ivec2 from = clamp(ivec2(ceil(grid.xy + cell * grid.zw - 0.501)), ivec2(0), size - 1);
  ivec2 to = clamp(ivec2(ceil(grid.xy + (cell + 1.0) * grid.zw - 0.501)), from + 1, size);
  vec3 sum = vec3(0);
  for (int y = from.y; y < to.y; ++y)
    for (int x = from.x; x < to.x; ++x) {
      vec3 c = texelFetch(picture, ivec2(x, size.y - 1 - y), 0).rgb;
      sum += c * c;
    }
  colour = vec4(sqrt(sum / float((to.x - from.x) * (to.y - from.y))), 1);
})";
const char* kEnlargeFs = R"(#version 330 core
uniform sampler2D picture;
uniform vec4 grid;
uniform ivec2 size, corner;
out vec4 colour;
void main() {
  vec2 at = vec2(gl_FragCoord.x - float(corner.x), float(size.y) - (gl_FragCoord.y - float(corner.y)));
  ivec2 cell = ivec2(floor((at - grid.xy + 0.001) / grid.zw));
  colour = vec4(texelFetch(picture, clamp(cell, ivec2(0), textureSize(picture, 0) - 1), 0).rgb, 1);
})";

unsigned program(const char* fs) {
  const GLuint p = gl.CreateProgram();
  for (const auto& [kind, text] : {std::pair<GLenum, const char*>{GL_VERTEX_SHADER, kVs}, {GL_FRAGMENT_SHADER, fs}}) {
    const GLuint s = gl.CreateShader(kind);
    gl.ShaderSource(s, 1, &text, nullptr);
    gl.CompileShader(s);
    gl.AttachShader(p, s);
    gl.DeleteShader(s);  // (goes with the program)
  }
  gl.LinkProgram(p);
  GLint ok = 0;
  gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
  if (ok) return p;
  char why[600] = "";
  gl.GetProgramInfoLog(p, sizeof why, nullptr, why);
  log_once(std::string("graphics: the pixel look's shader failed: ") + why);
  return 0;
}

}  // namespace

PixelGrid PixelGrid::screen(int w, int h) {
  const double s = std::min(w / 640.0, h / 480.0);
  return {std::floor((w - std::floor(640 * s)) / 2), std::floor((h - std::floor(480 * s)) / 2), s, s};
}

bool PixelLook::init() {
  if (ready_ || failed_) return ready_;
  failed_ = true;
#define X(ret, name, args)                                                                  \
  gl.name = reinterpret_cast<decltype(gl.name)>(SDL_GL_GetProcAddress("gl" #name));         \
  if (!gl.name) { log_once("graphics: no pixel look: gl" #name " is missing"); return false; }
  AFU_PIXEL_GL(X)
#undef X
  shrink_ = program(kShrinkFs);
  enlarge_ = program(kEnlargeFs);
  if (!shrink_ || !enlarge_) return false;
  gl.GenVertexArrays(1, &vao_);
  failed_ = false;
  return ready_ = true;
}

bool PixelLook::room(int k, int w, int h) {
  if (fb_[k] && w_[k] == w && h_[k] == h) return true;
  if (!fb_[k]) {
    gl.GenFramebuffers(1, &fb_[k]);
    gl.GenTextures(1, &tex_[k]);
  }
  gl.BindTexture(GL_TEXTURE_2D, tex_[k]);
  gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl.BindFramebuffer(GL_FRAMEBUFFER, fb_[k]);
  gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex_[k], 0);
  w_[k] = w, h_[k] = h;
  return gl_complete(gl.CheckFramebufferStatus(GL_FRAMEBUFFER), "the pixel look", w, h);
}

void PixelLook::apply(unsigned fbo, int fb_h, int x, int y, int w, int h, const PixelGrid& g) {
  if (w < 1 || h < 1 || g.sx <= 0 || g.sy <= 0 || (g.sx <= 1.001 && g.sy <= 1.001)) return;
  if (!init()) return;
  // the rectangle from its own left and top; the game's pixels it touches
  const double left = g.x - x, top = g.y - (fb_h - y - h);
  const double i0 = std::floor((0.5 - left) / g.sx), i1 = std::floor((w - 0.5 - left) / g.sx);
  const double j0 = std::floor((0.5 - top) / g.sy), j1 = std::floor((h - 0.5 - top) / g.sy);
  const int cols = int(i1 - i0) + 1, rows = int(j1 - j0) + 1;
  const float grid[4] = {float(left + i0 * g.sx), float(top + j0 * g.sy), float(g.sx), float(g.sy)};
  gl.ActiveTexture(GL_TEXTURE0);
  const bool ok = room(0, w, h) && room(1, cols, rows);
  for (const GLenum off : {GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_SAMPLE_ALPHA_TO_COVERAGE}) gl.Disable(off);
  if (ok) {
    gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, fb_[0]);
    gl.BlitFramebuffer(x, y, x + w, y + h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);  // (an anti-aliased one is resolved)
    gl.BindVertexArray(vao_);
    for (int k = 0; k < 2; ++k) {
      const unsigned p = k ? enlarge_ : shrink_;
      gl.BindFramebuffer(GL_FRAMEBUFFER, k ? fbo : fb_[1]);
      if (k) gl.Viewport(x, y, w, h);
      else gl.Viewport(0, 0, cols, rows);
      gl.UseProgram(p);
      gl.BindTexture(GL_TEXTURE_2D, tex_[k]);
      gl.Uniform1i(gl.GetUniformLocation(p, "picture"), 0);
      gl.Uniform4f(gl.GetUniformLocation(p, "grid"), grid[0], grid[1], grid[2], grid[3]);
      gl.Uniform2i(gl.GetUniformLocation(p, "size"), w, h);
      if (k) gl.Uniform2i(gl.GetUniformLocation(p, "corner"), x, y);
      gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
    gl.BindVertexArray(0);
    gl.BindTexture(GL_TEXTURE_2D, 0);
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER, fbo);
}

}  // namespace afu::platform
