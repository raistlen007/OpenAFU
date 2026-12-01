cmake_minimum_required(VERSION 3.24)
project(OpenAFU VERSION 0.1.2 LANGUAGES CXX)
set(AFU_VERSION_TEXT "0.1.2-alpha")  # shown in the window title and the log

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AFU_BUILD_PLATFORM "Build the SDL3 front end" ON)
option(AFU_BUILD_TESTS "Build tests" ON)

add_subdirectory(src/formats)
add_subdirectory(src/machine)
add_subdirectory(src/dos)
add_subdirectory(src/game)

if(AFU_BUILD_PLATFORM)
  include(FetchContent)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.0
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
