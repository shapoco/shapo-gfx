# Native build of the grassland3d sample (renders frames to PPM files).
# The browser (WASM) build uses the Makefile in this directory instead.
set(GL3D_COMMON ${CMAKE_CURRENT_SOURCE_DIR}/../../common/grassland3d)
file(GLOB GL3D_SOURCES CONFIGURE_DEPENDS ${GL3D_COMMON}/*.cpp)
add_executable(grassland3d main.cpp ${GL3D_SOURCES})
target_include_directories(grassland3d PRIVATE ${GL3D_COMMON})
target_link_libraries(grassland3d PRIVATE shapoco::gfx)
