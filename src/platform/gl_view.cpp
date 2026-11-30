// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif
#include "gl_view.h"

#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <cstddef>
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
  AFU_GL(GLenum, CheckFramebufferStatus, (GLenum))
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
  AFU_LOAD(FramebufferRenderbuffer) AFU_LOAD(CheckFramebufferStatus)
#undef AFU_LOAD
  return true;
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
in vec2 v_uv;
out vec4 colour;
void main() { colour = vec4(texture(screen, v_uv).rgb, 1.0); })";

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
  screen_prog_ = compile(kScreenVs, kScreenFs, error_);
  scene_prog_ = screen_prog_ ? compile(kSceneVs, kSceneFs, error_) : 0;
  if (!scene_prog_) return false;
  gl.UseProgram(scene_prog_);
  gl.Uniform1i(gl.GetUniformLocation(scene_prog_, "atlas"), 0);
  gl.Uniform1i(gl.GetUniformLocation(scene_prog_, "shade"), 1);
  gl.Uniform1i(gl.GetUniformLocation(scene_prog_, "palette"), 2);
  gl.Uniform1i(gl.GetUniformLocation(scene_prog_, "hidden"), 3);
  gl.UseProgram(screen_prog_);
  gl.Uniform1i(gl.GetUniformLocation(screen_prog_, "screen"), 0);

  gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  atlas_ = make_texture(GL_R8UI, kAtlas, kAtlas, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
  shade_tex_ = make_texture(GL_R8UI, 256, 33, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
  palette_tex_ = make_texture(GL_RGBA8, 256, 1, GL_BGRA, GL_UNSIGNED_BYTE, GL_NEAREST);
  hidden_tex_ = make_texture(GL_R8UI, 640, 480, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);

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
  gl.BindVertexArray(0);
  if (gl.GetError() != GL_NO_ERROR) {
    error_ = "OpenGL setup failed";
    return false;
  }
  return true;
}

GlView::~GlView() {
  if (context_) SDL_GL_DestroyContext(context_);
}

// Finds (or makes) the texture's place in the atlas; false when it does not fit even when emptied.
bool GlView::place(const dos::GpuFrame::Texture& t, int& x, int& y) {
  if (auto it = placed_.find(t.key); it != placed_.end()) {
    x = it->second.first;
    y = it->second.second;
    return true;
  }
  if (t.width > kAtlas || t.height > kAtlas) return false;
  if (shelf_x_ + t.width > kAtlas) {  // next shelf
    shelf_y_ += shelf_h_;
    shelf_x_ = 0;
    shelf_h_ = 0;
  }
  if (shelf_y_ + t.height > kAtlas) return false;
  x = shelf_x_;
  y = shelf_y_;
  shelf_x_ += t.width;
  shelf_h_ = std::max(shelf_h_, t.height);
  gl.BindTexture(GL_TEXTURE_2D, atlas_);
  gl.TexSubImage2D(GL_TEXTURE_2D, 0, x, y, t.width, t.height, GL_RED_INTEGER, GL_UNSIGNED_BYTE, t.pixels.data());
  placed_[t.key] = {x, y};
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
  gl.UseProgram(screen_prog_);
  gl.BindVertexArray(quad_vao_);
  gl.DrawArrays(GL_TRIANGLES, 0, 6);

  if (!frame || frame->triangles.empty() || frame->hidden.size() != 640 * 480) return;
  // Textures into the atlas (emptied and filled again when they no longer fit).
  std::vector<std::pair<int, int>> where(frame->textures.size(), {-1, -1});
  for (int attempt = 0; attempt < 2; ++attempt) {
    bool fits = true;
    for (size_t i = 0; i < frame->textures.size() && fits; ++i) fits = place(frame->textures[i], where[i].first, where[i].second);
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

void GlView::present(const uint32_t* rgb, int width, int height, const dos::GpuFrame* frame,
                     const uint32_t palette[256]) {
  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(window_, &w, &h);
  int x, y, pw, ph;
  fit(w, h, x, y, pw, ph);
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  draw(rgb, width, height, frame, palette, x, h - y - ph, pw, ph, w, h);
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

void GlView::to_game(float wx, float wy, float& gx, float& gy) const {
  int w = 0, h = 0;
  SDL_GetWindowSize(window_, &w, &h);
  int x, y, pw, ph;
  fit(w, h, x, y, pw, ph);
  gx = pw > 0 ? (wx - float(x)) * 640.0f / float(pw) : 0;
  gy = ph > 0 ? (wy - float(y)) * 480.0f / float(ph) : 0;
}

}  // namespace afu::platform
