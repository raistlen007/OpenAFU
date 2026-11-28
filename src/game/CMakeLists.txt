add_library(afu-game STATIC game.cpp script/condition.cpp script/alter.cpp script/react.cpp script/command.cpp script/screen.cpp script/small.cpp script/misc.cpp script/object_ops.cpp script/runner.cpp script/event.cpp script/setup.cpp conversation/store.cpp conversation/step.cpp)
target_include_directories(afu-game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(afu-game PUBLIC afu-formats)
