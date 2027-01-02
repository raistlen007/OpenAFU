add_executable(afu-language-tests language_tests.cpp)
target_link_libraries(afu-language-tests PRIVATE afu-game)
add_test(NAME language COMMAND afu-language-tests)
add_executable(afu-language-import-tests language_import_tests.cpp)
target_link_libraries(afu-language-import-tests PRIVATE afu-game)
add_test(NAME language_import COMMAND afu-language-import-tests)

add_executable(afu-letters-tests letters_tests.cpp)
target_link_libraries(afu-letters-tests PRIVATE afu-game)
if(MSVC)
  target_compile_options(afu-letters-tests PRIVATE /utf-8)
endif()
add_test(NAME letters COMMAND afu-letters-tests ${PROJECT_SOURCE_DIR}/src/platform/assets)

add_executable(afu-unit-tests unit_tests.cpp)
target_link_libraries(afu-unit-tests PRIVATE afu-game)
add_test(NAME unit COMMAND afu-unit-tests)

add_executable(afu-game-files-tests game_files_tests.cpp)
target_link_libraries(afu-game-files-tests PRIVATE afu-dos)
add_test(NAME game_files COMMAND afu-game-files-tests)

add_executable(afu-save-slot-tests save_slot_tests.cpp)
target_link_libraries(afu-save-slot-tests PRIVATE afu-game)
add_test(NAME save_slots COMMAND afu-save-slot-tests)
if(AFU_BUILD_PLATFORM)
  add_executable(afu-window-tests window_tests.cpp)
  target_link_libraries(afu-window-tests PRIVATE afu-glview)
  add_test(NAME window_state COMMAND afu-window-tests)
  set_tests_properties(window_state PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")
  add_executable(afu-settings-tests settings_tests.cpp ${PROJECT_SOURCE_DIR}/src/platform/display.cpp)
  target_link_libraries(afu-settings-tests PRIVATE afu-glview)
  add_test(NAME settings COMMAND afu-settings-tests)
  add_executable(afu-crash-log-tests crash_log_tests.cpp ${PROJECT_SOURCE_DIR}/src/platform/watchdog.cpp)
  target_link_libraries(afu-crash-log-tests PRIVATE afu-glview ${CMAKE_DL_LIBS})
  if(WIN32)
    target_link_libraries(afu-crash-log-tests PRIVATE dbghelp)
  elseif(NOT APPLE)
    target_link_options(afu-crash-log-tests PRIVATE -rdynamic)  # function names in the stacks
  endif()
  add_test(NAME crash_log COMMAND afu-crash-log-tests)
endif()

add_executable(afu-golden-tests golden_test.cpp)
target_link_libraries(afu-golden-tests PRIVATE afu-formats)
add_test(NAME golden COMMAND afu-golden-tests)
set_tests_properties(golden PROPERTIES SKIP_RETURN_CODE 77)

add_executable(afu-script-tests script_tests.cpp)
target_link_libraries(afu-script-tests PRIVATE afu-game)
add_test(NAME script COMMAND afu-script-tests ${CMAKE_CURRENT_SOURCE_DIR}/vectors)

add_executable(afu-format-tests format_tests.cpp)
target_link_libraries(afu-format-tests PRIVATE afu-formats)
add_test(NAME formats COMMAND afu-format-tests ${CMAKE_CURRENT_SOURCE_DIR}/vectors)

add_executable(afu-store-tests store_tests.cpp)
target_link_libraries(afu-store-tests PRIVATE afu-game)
add_test(NAME store COMMAND afu-store-tests ${CMAKE_CURRENT_SOURCE_DIR}/vectors)

add_executable(afu-ship-console-tests ship_console_tests.cpp)
target_link_libraries(afu-ship-console-tests PRIVATE afu-game)
add_test(NAME ship-console COMMAND afu-ship-console-tests)

add_executable(afu-step-tests step_tests.cpp)
target_link_libraries(afu-step-tests PRIVATE afu-game)
add_test(NAME step COMMAND afu-step-tests ${CMAKE_CURRENT_SOURCE_DIR}/vectors)

# Lockstep check of the x86 core; needs a snapshot and reference trace made from the
# user's own copy of the game, so it is run by hand (see tests/machine_lockstep.cpp).
add_executable(afu-machine-lockstep machine_lockstep.cpp)
target_link_libraries(afu-machine-lockstep PRIVATE afu-machine)

# Runs the original game without a window (needs the user's game files; run by hand).
add_executable(afu-dos-run dos_run.cpp)
target_link_libraries(afu-dos-run PRIVATE afu-dos)
add_executable(afu-combat-host combat_host_run.cpp)
target_link_libraries(afu-combat-host PRIVATE afu-game)

# Native sprite drawing against a snapshot of the original (development check tool).
add_executable(afu-away-render away_render.cpp)
target_link_libraries(afu-away-render PRIVATE afu-game afu-formats)

# An away-team screen built natively from the game files (development tool).
add_executable(afu-away-room away_room.cpp)
target_link_libraries(afu-away-room PRIVATE afu-game afu-formats)
add_executable(afu-away-script away_script.cpp)
target_link_libraries(afu-away-script PRIVATE afu-game afu-formats)

# Checks the game's files read from a picked game copy against unpacked reference folders (not run by ctest).
add_executable(afu-game-source-check game_source_check.cpp)
target_link_libraries(afu-game-source-check PRIVATE afu-dos)

# Builds savegame.0 for a game copy and compares it with one the original wrote (not run by ctest).
add_executable(afu-new-game-check new_game_check.cpp)
target_link_libraries(afu-new-game-check PRIVATE afu-dos)

# Enhancement assets: glTF loading, ship.json, the Enhancements folder and cinematic timelines.
add_executable(afu-enhance-tests enhance_tests.cpp)
target_link_libraries(afu-enhance-tests PRIVATE afu-enhance)
add_test(NAME enhance COMMAND afu-enhance-tests)
target_compile_definitions(afu-enhance-tests PRIVATE AFU_SOURCE_ENHANCEMENTS="${CMAKE_SOURCE_DIR}/assets/Enhancements")
