cmake_minimum_required(VERSION 3.13)

# Under ESP-IDF this directory is a component (see idf_component.yml), not a
# project of its own
if(ESP_PLATFORM)
    include(${CMAKE_CURRENT_LIST_DIR}/cmake/esp_idf.cmake)
    return()
endif()

project(shapogfx LANGUAGES CXX)

# Options of the 3D renderer. Each is read by src/gfx3d/*.cpp only and changes
# no public type, so leaving one empty simply keeps the library default.
# Turning a feature off removes its code and shrinks the per-triangle and
# per-span working memory, so the same arena holds more geometry.
set(SHAPOGFX3D_CORRECT_PERSPECTIVE "" CACHE STRING
    "Perspective correction level: 0, 1 or 2 (empty = library default)")
set_property(CACHE SHAPOGFX3D_CORRECT_PERSPECTIVE PROPERTY STRINGS "" 0 1 2)
set(SHAPOGFX3D_PERSPECTIVE_STEP "" CACHE STRING
    "Level 2: pixels between exact texture coordinates (power of two)")
set(SHAPOGFX3D_GOURAUD_STEP "" CACHE STRING
    "Pixels between updates of the color modulating a texture (power of two)")
set(SHAPOGFX3D_TEXTURE "" CACHE STRING "Texture and environment mapping (0/1)")
set_property(CACHE SHAPOGFX3D_TEXTURE PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_GOURAUD "" CACHE STRING
    "Gouraud shading; 0 selects flat shading (0/1)")
set_property(CACHE SHAPOGFX3D_GOURAUD PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_BLEND "" CACHE STRING "Translucency (0/1)")
set_property(CACHE SHAPOGFX3D_BLEND PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_LINES "" CACHE STRING "LINES / LINE_STRIP / LINE_LOOP (0/1)")
set_property(CACHE SHAPOGFX3D_LINES PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_POINTS "" CACHE STRING "POINTS primitives (0/1)")
set_property(CACHE SHAPOGFX3D_POINTS PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_SHADER "" CACHE STRING "Custom shaders, shader.hpp (0/1)")
set_property(CACHE SHAPOGFX3D_SHADER PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_FOG "" CACHE STRING "Fog, enableFog() (0/1)")
set_property(CACHE SHAPOGFX3D_FOG PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_DEPTH_OUTPUT "" CACHE STRING "Depth output of render(), DepthOutput (0/1)")
set_property(CACHE SHAPOGFX3D_DEPTH_OUTPUT PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_DEPTH_MAP "" CACHE STRING "Depth maps drawn with the scene, beginDepthMap() (0/1)")
set_property(CACHE SHAPOGFX3D_DEPTH_MAP PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_SKIN "" CACHE STRING "Skinning, Graphics3D::setSkin() (0/1)")
set_property(CACHE SHAPOGFX3D_SKIN PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_SKIN_JOINTS "" CACHE STRING "Joint matrices of setSkin() that are used (1..256)")
set(SHAPOGFX3D_RIG "" CACHE STRING "Keyframe animation of 3D scenes, gfx3d/rig.hpp (0/1)")
set_property(CACHE SHAPOGFX3D_RIG PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_STACK_DEPTH "" CACHE STRING "Levels of the matrix stack")
set(SHAPOGFX3D_VCACHE_SIZE "" CACHE STRING
    "Entries of the vertex cache (power of two)")
set(SHAPOGFX3D_LAYER_MAX "" CACHE STRING "Layers a scene can hold (1..128)")
set(SHAPOGFX3D_ENV_MAP_DISC "" CACHE STRING
    "Deprecated: environment maps in the disc projection of ShapoGFX 1.31 and older (0/1)")
set_property(CACHE SHAPOGFX3D_ENV_MAP_DISC PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_FIXED_POINT "" CACHE STRING
    "Fixed-point vertex stage and setup, for cores without an FPU (0/1)")
set_property(CACHE SHAPOGFX3D_FIXED_POINT PROPERTY STRINGS "" 0 1)

set(SHAPOGFX3D_INTERSECT "" CACHE STRING
    "Cut surfaces that pass through each other where they meet (0/1)")
set_property(CACHE SHAPOGFX3D_INTERSECT PROPERTY STRINGS "" 0 1)
set(SHAPOGFX3D_DEPTH_BITS "" CACHE STRING
    "Depth resolution of the span records: 32 or 16 bits")
set_property(CACHE SHAPOGFX3D_DEPTH_BITS PROPERTY STRINGS "" 32 16)
set(SHAPOGFX3D_COMPACT_RECORDS "" CACHE STRING
    "Compact primitive records, smaller triangle buffer (0/1/2)")
set_property(CACHE SHAPOGFX3D_COMPACT_RECORDS PROPERTY STRINGS "" 0 1 2)

# Options of the 2D renderer, read by src/gfx2d/*.cpp only like the ones above
set(SHAPOGFX2D_STACK_DEPTH "" CACHE STRING "Levels of the 2D state stack")
set(SHAPOGFX2D_TRANSFORM "" CACHE STRING "2D transforms (0/1)")
set_property(CACHE SHAPOGFX2D_TRANSFORM PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_BLEND "" CACHE STRING "2D blend modes and opacity (0/1)")
set_property(CACHE SHAPOGFX2D_BLEND PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_COLOR_KEY "" CACHE STRING "Color key of drawImage() (0/1)")
set_property(CACHE SHAPOGFX2D_COLOR_KEY PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_RIG "" CACHE STRING "Skeletal animation, rig::Instance (0/1)")
set_property(CACHE SHAPOGFX2D_RIG PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_ANTIALIAS "" CACHE STRING
    "Antialiasing of the vector calls, fillPath() and friends (0/1)")
set_property(CACHE SHAPOGFX2D_ANTIALIAS PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_FPU_SQRT "" CACHE STRING
    "Seed the ellipse extents' integer square root with the FPU's sqrtf (0/1)")
set_property(CACHE SHAPOGFX2D_FPU_SQRT PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_FIXED_POINT "" CACHE STRING
    "Fixed-point setup of transformed images and rig matrices (0/1, empty = 1 without an FPU)")
set_property(CACHE SHAPOGFX2D_FIXED_POINT PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_LVGL_FONT "" CACHE STRING "LVGL fonts, lvfont.h (0/1)")
set_property(CACHE SHAPOGFX2D_LVGL_FONT PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_LVGL_FONT_COMPRESSED "" CACHE STRING
    "Compressed LVGL fonts, expanded into the arena (0/1)")
set_property(CACHE SHAPOGFX2D_LVGL_FONT_COMPRESSED PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_UNICODE "" CACHE STRING "UTF-8 strings (0/1; 0: a byte per character)")
set_property(CACHE SHAPOGFX2D_UNICODE PROPERTY STRINGS "" 0 1)
set(SHAPOGFX2D_TEXT_EFFECT "" CACHE STRING "Text outlines and shadows (0/1)")
set_property(CACHE SHAPOGFX2D_TEXT_EFFECT PROPERTY STRINGS "" 0 1)
set(SHAPOGFX_PIE "" CACHE STRING
    "Row kernels on the ESP32-S3 / ESP32-P4 PIE (0/1, empty = on for those targets)")
set_property(CACHE SHAPOGFX_PIE PROPERTY STRINGS "" 0 1)

# Shared by gfx2d and gfx3d and read by config.hpp, so it has to be the same
# in every translation unit: it is passed on to the users of the library.
set(SHAPOGFX_COORD_BITS "" CACHE STRING
    "Bits of a screen coordinate and of a surface size (1..15, default 11)")
# The pixel formats, likewise public (config.hpp): 1 compiles the format in
set(SHAPOGFX_FORMAT_OPTIONS
    SHAPOGFX_FORMAT_GRAY1 SHAPOGFX_FORMAT_RGB444 SHAPOGFX_FORMAT_ARGB4444
    SHAPOGFX_FORMAT_RGB565_SWAPPED SHAPOGFX_FORMAT_RGB565)
foreach(opt IN LISTS SHAPOGFX_FORMAT_OPTIONS)
    set(${opt} "" CACHE STRING "Pixel format ${opt} (0/1, empty = library default)")
    set_property(CACHE ${opt} PROPERTY STRINGS "" 0 1)
endforeach()

set(SHAPOGFX3D_OPTIONS
    SHAPOGFX3D_CORRECT_PERSPECTIVE SHAPOGFX3D_PERSPECTIVE_STEP
    SHAPOGFX3D_GOURAUD_STEP
    SHAPOGFX3D_TEXTURE SHAPOGFX3D_GOURAUD SHAPOGFX3D_BLEND
    SHAPOGFX3D_LINES SHAPOGFX3D_POINTS SHAPOGFX3D_SHADER
    SHAPOGFX3D_FOG SHAPOGFX3D_DEPTH_OUTPUT SHAPOGFX3D_DEPTH_MAP
    SHAPOGFX3D_SKIN SHAPOGFX3D_SKIN_JOINTS SHAPOGFX3D_RIG
    SHAPOGFX3D_STACK_DEPTH SHAPOGFX3D_VCACHE_SIZE SHAPOGFX3D_LAYER_MAX
    SHAPOGFX3D_FIXED_POINT SHAPOGFX3D_DEPTH_BITS SHAPOGFX3D_COMPACT_RECORDS
    SHAPOGFX3D_INTERSECT
    SHAPOGFX2D_STACK_DEPTH SHAPOGFX2D_TRANSFORM SHAPOGFX2D_BLEND
    SHAPOGFX2D_COLOR_KEY SHAPOGFX2D_FPU_SQRT SHAPOGFX2D_RIG
    SHAPOGFX2D_ANTIALIAS SHAPOGFX2D_FIXED_POINT
    SHAPOGFX2D_LVGL_FONT SHAPOGFX2D_LVGL_FONT_COMPRESSED SHAPOGFX2D_UNICODE
    SHAPOGFX2D_TEXT_EFFECT
    SHAPOGFX_PIE)
set(SHAPOGFX_FEATURE_DEFS "")
foreach(opt IN LISTS SHAPOGFX3D_OPTIONS)
    if(NOT "${${opt}}" STREQUAL "")
        list(APPEND SHAPOGFX_FEATURE_DEFS ${opt}=${${opt}})
    endif()
endforeach()

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(SHAPOGFX_TOP_LEVEL ON)
else()
    set(SHAPOGFX_TOP_LEVEL OFF)
endif()
option(SHAPOGFX_BUILD_TESTS "Build the tests (run with ctest)" ${SHAPOGFX_TOP_LEVEL})

file(GLOB SHAPOGFX_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx2d/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx2d/font/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx3d/*.cpp
)
add_library(shapogfx STATIC ${SHAPOGFX_SOURCES})
add_library(shapoco::gfx ALIAS shapogfx)
target_include_directories(shapogfx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(shapogfx PUBLIC cxx_std_17)
if(SHAPOGFX_FEATURE_DEFS)
    target_compile_definitions(shapogfx PRIVATE ${SHAPOGFX_FEATURE_DEFS})
endif()
# The type of a vertex shader's numbers depends on it (scalar.hpp), so the
# application must see it too
if(NOT "${SHAPOGFX3D_FIXED_POINT}" STREQUAL "")
    target_compile_definitions(shapogfx PUBLIC
        SHAPOGFX3D_FIXED_POINT=${SHAPOGFX3D_FIXED_POINT})
endif()
# (the projection of envMapUV() and envMapDir(), math3d.hpp)
if(NOT "${SHAPOGFX3D_ENV_MAP_DISC}" STREQUAL "")
    target_compile_definitions(shapogfx PUBLIC
        SHAPOGFX3D_ENV_MAP_DISC=${SHAPOGFX3D_ENV_MAP_DISC})
endif()
if(NOT "${SHAPOGFX_COORD_BITS}" STREQUAL "")
    target_compile_definitions(shapogfx PUBLIC
        SHAPOGFX_COORD_BITS=${SHAPOGFX_COORD_BITS})
endif()
foreach(opt IN LISTS SHAPOGFX_FORMAT_OPTIONS)
    if(NOT "${${opt}}" STREQUAL "")
        target_compile_definitions(shapogfx PUBLIC ${opt}=${${opt}})
    endif()
endforeach()

if(SHAPOGFX_BUILD_TESTS AND NOT EMSCRIPTEN)
    enable_testing()
    add_subdirectory(test)
endif()
