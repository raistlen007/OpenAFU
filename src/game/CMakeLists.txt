add_library(afu-game STATIC game.cpp)
target_include_directories(afu-game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(afu-game PUBLIC afu-formats)
