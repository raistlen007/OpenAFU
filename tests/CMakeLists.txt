add_executable(afu-unit-tests unit_tests.cpp)
target_link_libraries(afu-unit-tests PRIVATE afu-game)
add_test(NAME unit COMMAND afu-unit-tests)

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
