cmake_minimum_required(VERSION 3.24)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS the program runs on")
project(OpenAFU VERSION 0.3.3 LANGUAGES CXX)
set(AFU_VERSION_TEXT "0.3.3-alpha")  # shown in the window title and the log

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Apple's compiler joins a multiplication and an addition into one rounding step on Apple silicon. The game's
# arithmetic follows the original's, step by step, so keep them apart as on the other systems.
if(APPLE)
  add_compile_options(-ffp-contract=off)
endif()

option(AFU_BUILD_PLATFORM "Build the SDL3 front end" ON)
option(AFU_BUILD_TESTS "Build tests" ON)

# Release builds keep a program database (same code; names for the sweep tools' backtraces)
if(MSVC)
  add_compile_options($<$<CONFIG:Release>:/Zi>)
  add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
endif()

add_subdirectory(src/formats)
add_subdirectory(src/machine)
add_subdirectory(src/dos)
add_subdirectory(src/game)
add_subdirectory(src/enhance)
add_subdirectory(src/tools)

if(AFU_BUILD_PLATFORM)
  include(FetchContent)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.30
    GIT_SHALLOW TRUE)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(SDL3)
  add_subdirectory(src/platform)
endif()

if(AFU_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
