# Native build of the shader3d sample (renders frames to PPM files).
# The browser (WASM) build uses the Makefile in this directory instead.
set(SHADER3D_COMMON ${CMAKE_CURRENT_SOURCE_DIR}/../../common/shader3d)
file(GLOB SHADER3D_SOURCES CONFIGURE_DEPENDS ${SHADER3D_COMMON}/*.cpp)
add_executable(shader3d main.cpp ${SHADER3D_SOURCES})
target_include_directories(shader3d PRIVATE ${SHADER3D_COMMON})
# The library with SHAPOGFX3D_SHADER=1, defined in ../grassland3d/
target_link_libraries(shader3d PRIVATE shapogfx_shader)
