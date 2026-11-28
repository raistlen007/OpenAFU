add_executable(afu-unit-tests unit_tests.cpp)
target_link_libraries(afu-unit-tests PRIVATE afu-game)
add_test(NAME unit COMMAND afu-unit-tests)

add_executable(afu-golden-tests golden_test.cpp)
target_link_libraries(afu-golden-tests PRIVATE afu-formats)
add_test(NAME golden COMMAND afu-golden-tests)
set_tests_properties(golden PROPERTIES SKIP_RETURN_CODE 77)
