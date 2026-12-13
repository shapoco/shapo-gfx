# Native build of the grassland3d sample (renders frames to PPM files).
# The browser (WASM) build uses the Makefile in this directory instead.
set(GL3D_COMMON ${CMAKE_CURRENT_SOURCE_DIR}/../../common/grassland3d)
file(GLOB GL3D_SOURCES CONFIGURE_DEPENDS ${GL3D_COMMON}/*.cpp)
# The lakes are drawn by a span shader (water.cpp), an option that is off in
# the library of the other samples, so this one compiles the renderer itself
set(GL3D_DEFS ${SHAPOGFX_FEATURE_DEFS})
list(FILTER GL3D_DEFS EXCLUDE REGEX "^SHAPOGFX3D_SHADER=")
add_library(shapogfx_shader STATIC ${SHAPOGFX_SOURCES})
target_include_directories(shapogfx_shader PUBLIC
    $<TARGET_PROPERTY:shapogfx,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_features(shapogfx_shader PUBLIC cxx_std_17)
target_compile_definitions(shapogfx_shader
    PUBLIC $<TARGET_PROPERTY:shapogfx,INTERFACE_COMPILE_DEFINITIONS>
    PRIVATE ${GL3D_DEFS} SHAPOGFX3D_SHADER=1)
add_executable(grassland3d main.cpp ${GL3D_SOURCES})
target_include_directories(grassland3d PRIVATE ${GL3D_COMMON})
target_link_libraries(grassland3d PRIVATE shapogfx_shader)
