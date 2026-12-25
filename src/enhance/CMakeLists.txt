# Enhancement assets: external glTF models, ship descriptions and real-time cinematic scenes.
# Plain C++ (no SDL, no OpenGL): the platform's renderer uploads what this library loads.
# Third-party code (src/third_party): cgltf 1.15 (MIT), stb_image 2.34 and stb_image_write (public domain / MIT).
add_library(afu-enhance STATIC json.cpp math.cpp model_asset.cpp ship_config.cpp cinematic.cpp lettering.cpp image_io.cpp test_ship.cpp asset_check.cpp)
target_include_directories(afu-enhance PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(MSVC)
  target_compile_definitions(afu-enhance PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Checks an Enhancements folder (or one .glb / ship.json / scene) and prints a report.
add_executable(afu-asset-check asset_check_main.cpp)
target_link_libraries(afu-asset-check PRIVATE afu-enhance)
