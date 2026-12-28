add_library(afu-glview STATIC gl_view.cpp window_state.cpp model_renderer.cpp tactical_models.cpp scene_view.cpp film_reel.cpp cinematic_player.cpp)
target_include_directories(afu-glview PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../game/include)
target_link_libraries(afu-glview PUBLIC afu-dos afu-enhance SDL3::SDL3)
if(WIN32)
  target_link_libraries(afu-glview PRIVATE dwmapi)
endif()

# The earlier version: the original program (STTNG.OVL) run in OpenAFU's own x86 emulator. Kept for
# developers, to compare the game against the original; not part of the player downloads.
add_executable(openafu-emu WIN32 emu_main.cpp)
target_link_libraries(openafu-emu PRIVATE afu-dos SDL3::SDL3)  # the original picture only: no graphics-card drawing
target_compile_definitions(openafu-emu PRIVATE AFU_VERSION="${AFU_VERSION_TEXT}")

# Draws a saved 3D frame (dos_run "ms:g" with AFU_R3D) with OpenGL into a picture, for checking the
# graphics-card drawing against the software one without the game.
add_executable(afu-gl-test gl_view_test.cpp)
target_link_libraries(afu-gl-test PRIVATE afu-glview)

# The game: OpenAFU's own engine (no original program code).
# The chooser's lettering (Antonio, SIL Open Font License: assets/Antonio-OFL.txt) is built into the program.
set(AFU_FONT ${CMAKE_CURRENT_SOURCE_DIR}/assets/Antonio-SemiBold.ttf)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/font_antonio.cpp
  COMMAND ${CMAKE_COMMAND} -DIN=${AFU_FONT} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/font_antonio.cpp -DNAME=afu_font_antonio
          -P ${CMAKE_CURRENT_SOURCE_DIR}/embed_file.cmake
  DEPENDS ${AFU_FONT} ${CMAKE_CURRENT_SOURCE_DIR}/embed_file.cmake)
# The window's icon: on Windows a resource with a picture for each size (SDL finds it by itself); elsewhere
# a PNG built into the program, which game.cpp gives to the window.
if(WIN32)
  enable_language(RC)
  set(AFU_ICON openafu.rc)
  set_source_files_properties(openafu.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets/openafu.ico)
else()
  set(AFU_ICON_PNG ${CMAKE_CURRENT_SOURCE_DIR}/assets/openafu-icon.png)
  set(AFU_ICON ${CMAKE_CURRENT_BINARY_DIR}/window_icon.cpp)
  add_custom_command(OUTPUT ${AFU_ICON}
    COMMAND ${CMAKE_COMMAND} -DIN=${AFU_ICON_PNG} -DOUT=${AFU_ICON} -DNAME=afu_window_icon
            -P ${CMAKE_CURRENT_SOURCE_DIR}/embed_file.cmake
    DEPENDS ${AFU_ICON_PNG} ${CMAKE_CURRENT_SOURCE_DIR}/embed_file.cmake)
endif()
add_executable(openafu WIN32 game.cpp language_export.cpp film_player.cpp film_subtitles.cpp combat_screen.cpp watchdog.cpp source_picker.cpp update_check.cpp launcher_fx.cpp lcars.cpp options_menu.cpp loading_screen.cpp display.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/font_antonio.cpp ${AFU_ICON})
# HEAD can change without reconfiguring. Only rewrite the header when its contents change.
find_package(Git QUIET)
add_custom_target(afu-build-info
  COMMAND ${CMAKE_COMMAND} "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/build_info.h" "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/build_info.cmake"
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
  BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/build_info.h"
  VERBATIM)
add_dependencies(openafu afu-build-info)
target_include_directories(openafu PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(openafu PRIVATE afu-game afu-dos afu-glview SDL3::SDL3)
if(WIN32)
  target_link_libraries(openafu PRIVATE dbghelp winhttp)  # the watchdog's stack traces; the launcher's update check
endif()
target_compile_definitions(openafu PRIVATE AFU_VERSION="${AFU_VERSION_TEXT}")

# Developer tool: the model and cinematic viewer (docs/agent-notes/enhanced-models-architecture.md).
# Opens a .glb, a ship folder or a scene (drag it onto the window or the program); not part of the game.
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/font_antonio_mv.cpp
  COMMAND ${CMAKE_COMMAND} -DIN=${AFU_FONT} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/font_antonio_mv.cpp -DNAME=afu_font_antonio_mv
          -P ${CMAKE_CURRENT_SOURCE_DIR}/embed_file.cmake
  DEPENDS ${AFU_FONT} ${CMAKE_CURRENT_SOURCE_DIR}/embed_file.cmake)
add_executable(openafu-modelview WIN32 model_view.cpp ${CMAKE_CURRENT_BINARY_DIR}/font_antonio_mv.cpp)
target_link_libraries(openafu-modelview PRIVATE afu-glview afu-enhance SDL3::SDL3)

# Developer tool: plays the films that are drawn anew, with the original beside them (docs/agent-notes/cinematic-format.md).
# It reads the scenes from the repository, so a changed scene needs no build. Not part of the player downloads.
add_executable(openafu-cutscenes WIN32 cutscene_view.cpp ${CMAKE_CURRENT_BINARY_DIR}/font_antonio_mv.cpp)
target_link_libraries(openafu-cutscenes PRIVATE afu-glview afu-dos afu-enhance SDL3::SDL3)
option(AFU_CUTSCENES_STANDALONE "openafu-cutscenes reads the scenes only from the folders beside it (to pass it on)" OFF)
if(NOT AFU_CUTSCENES_STANDALONE)
  target_compile_definitions(openafu-cutscenes PRIVATE AFU_SOURCE_ENHANCEMENTS="${PROJECT_SOURCE_DIR}/assets/Enhancements")
endif()
add_dependencies(openafu-cutscenes openafu-modelview)  # both use font_antonio_mv.cpp: made once
# A second version of the new cutscenes in the player: another checkout (a git worktree), whose scenes its own renderer draws.
set(AFU_COMPARE_WITH "" CACHE PATH "Another OpenAFU checkout whose new cutscenes openafu-cutscenes shows beside this one's")
set(AFU_COMPARE_NAME "OTHER" CACHE STRING "What the player calls that version")
if(AFU_COMPARE_WITH)
  file(GLOB AFU_COMPARE_SOURCES CONFIGURE_DEPENDS ${AFU_COMPARE_WITH}/src/enhance/*.cpp ${AFU_COMPARE_WITH}/src/platform/film_reel.cpp)
  list(FILTER AFU_COMPARE_SOURCES EXCLUDE REGEX "_main\\.cpp$")
  add_library(afu-compare SHARED compare/compare_scene.cpp ${AFU_COMPARE_SOURCES}
    ${AFU_COMPARE_WITH}/src/platform/model_renderer.cpp ${AFU_COMPARE_WITH}/src/platform/scene_view.cpp)
  target_include_directories(afu-compare PRIVATE ${AFU_COMPARE_WITH}/src/platform ${AFU_COMPARE_WITH}/src/enhance/include
    $<TARGET_PROPERTY:SDL3::Headers,INTERFACE_INCLUDE_DIRECTORIES>)
  target_link_libraries(afu-compare PRIVATE afu-formats)
  target_compile_definitions(afu-compare PRIVATE AFU_COMPARE_BUILD $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
  set_target_properties(afu-compare PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  target_link_libraries(openafu-cutscenes PRIVATE afu-compare)
  target_compile_definitions(openafu-cutscenes PRIVATE AFU_COMPARE_NAME="${AFU_COMPARE_NAME}")
  if(NOT AFU_CUTSCENES_STANDALONE)  # (else Enhancements-other beside the program)
    target_compile_definitions(openafu-cutscenes PRIVATE AFU_COMPARE_ENHANCEMENTS="${AFU_COMPARE_WITH}/assets/Enhancements")
  endif()
endif()

# The Enhancements folder (external ship models, each with its own licence and credits in its folder)
# beside the game and the viewer, where they look for it.
set(AFU_ENHANCEMENTS ${PROJECT_SOURCE_DIR}/assets/Enhancements)
add_custom_command(TARGET openafu POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${AFU_ENHANCEMENTS} $<TARGET_FILE_DIR:openafu>/Enhancements)
