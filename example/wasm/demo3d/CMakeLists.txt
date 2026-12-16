# Native build of the demo3d sample (renders a frame to a PPM file).
# The browser (WASM) build uses the Makefile in this directory instead.
set(DEMO3D_COMMON ${CMAKE_CURRENT_SOURCE_DIR}/../../common/demo3d)
file(GLOB DEMO3D_SOURCES CONFIGURE_DEPENDS ${DEMO3D_COMMON}/*.cpp)
add_executable(demo3d main.cpp ${DEMO3D_SOURCES})
target_include_directories(demo3d PRIVATE ${DEMO3D_COMMON})
# The library with SHAPOGFX3D_SHADER=1, defined in ../grassland3d/
target_link_libraries(demo3d PRIVATE shapogfx_shader)
