add_executable(afu-tests tests.cpp)
target_link_libraries(afu-tests PRIVATE afu-game)
add_test(NAME afu-tests COMMAND afu-tests)
