// SPDX-License-Identifier: GPL-3.0-or-later
// Another checkout's new cutscenes, drawn by that checkout's own renderer (CMake: AFU_COMPARE_WITH=<its folder>), for
// openafu-cutscenes. That code has the same names as ours, so it is a library of its own behind these plain functions.
#pragma once

#ifdef _WIN32
#ifdef AFU_COMPARE_BUILD
#define AFU_COMPARE_API extern "C" __declspec(dllexport)
#else
#define AFU_COMPARE_API extern "C" __declspec(dllimport)
#endif
#else
#define AFU_COMPARE_API extern "C" __attribute__((visibility("default")))
#endif

// Texts returned here stay valid until the next call of the same function.
using CompareGl = void (*(*)(const char*))();  // SDL_GL_GetProcAddress of the program (its context must be current)

AFU_COMPARE_API bool compare_start(CompareGl gl, const char* enhancements);
AFU_COMPARE_API void compare_stop();
AFU_COMPARE_API const char* compare_message();  // what went wrong last ("": nothing)
// Reads the folder's list again; the number of films.
AFU_COMPARE_API int compare_scan();
AFU_COMPARE_API const char* compare_film(int k, const char** title, double* seconds);
// Loads the scene that replaces the film (models: read them again too). Its length in seconds, 0: there is none.
AFU_COMPARE_API double compare_open(const char* film, bool models);
AFU_COMPARE_API void compare_close();
// Draws it into a rectangle (from the top left) of the window, which is window_h pixels high.
AFU_COMPARE_API void compare_draw(double t, int x, int y, int w, int h, int window_h, bool playing);
// The card's time for a recent picture (ms), the detail its skies have now (1: all) and the bytes its models take.
AFU_COMPARE_API double compare_gpu_ms(double* detail, double* model_bytes);
