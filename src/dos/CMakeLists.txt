# The PC around the original game program (see docs/engine/machine.md).
add_library(afu-dos STATIC
  dos_machine.cpp
  game_files.cpp
  scene3d.cpp shadow.cpp natives.cpp natives_script.cpp
  le_loader.cpp
  sound_blaster.cpp)
target_include_directories(afu-dos PUBLIC include)
target_link_libraries(afu-dos PUBLIC afu-machine afu-game)
