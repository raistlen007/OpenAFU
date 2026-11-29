# The x86 core that runs the original game code (see docs/engine/machine.md).
add_library(afu-machine STATIC
  cpu.cpp
  cpu_fpu.cpp
  fpu.cpp)
target_include_directories(afu-machine PUBLIC include)
target_compile_features(afu-machine PUBLIC cxx_std_20)
