add_library(afu-formats STATIC file_io.cpp palette.cpp background.cpp audio.cpp sprite.cpp bitmaps.cpp textures.cpp records.cpp worldfiles.cpp maps.cpp options.cpp)
target_include_directories(afu-formats PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
