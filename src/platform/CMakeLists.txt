add_executable(openafu WIN32 main.cpp)
target_link_libraries(openafu PRIVATE afu-dos SDL3::SDL3)
