// SPDX-License-Identifier: GPL-3.0-or-later
// What OpenGL refuses, in words, for openafu.log. Each thing is told once: a picture that fails does so 60 times a second.
#pragma once
#include <cstdio>
#include <string>

#include "log_file.h"

namespace afu::platform {

// The answer of glCheckFramebufferStatus for a picture that is drawn into: true if it can be.
inline bool gl_complete(unsigned status, const char* what, int w, int h, int samples = 1) {
  if (status == 0x8CD5) return true;  // GL_FRAMEBUFFER_COMPLETE
  const char* why = status == 0x8CD6 ? "incomplete attachment"
                    : status == 0x8CD7 ? "no attachment"
                    : status == 0x8CDB ? "incomplete draw buffer"
                    : status == 0x8CDC ? "incomplete read buffer"
                    : status == 0x8CDD ? "unsupported"
                    : status == 0x8D56 ? "incomplete multisample"
                    : status == 0x8219 ? "undefined"
                                       : "error";
  char t[200];
  std::snprintf(t, sizeof t, "graphics: no picture for %s, %d x %d, %d sample(s): framebuffer %s (0x%04x)", what, w, h, samples, why, status);
  log_once(t);
  return false;
}

inline const char* gl_error_name(unsigned e) {
  return e == 0x0500 ? "GL_INVALID_ENUM"
         : e == 0x0501 ? "GL_INVALID_VALUE"
         : e == 0x0502 ? "GL_INVALID_OPERATION"
         : e == 0x0505 ? "GL_OUT_OF_MEMORY"
         : e == 0x0506 ? "GL_INVALID_FRAMEBUFFER_OPERATION"
                       : "error";
}

}  // namespace afu::platform
