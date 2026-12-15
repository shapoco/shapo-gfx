# shader3d on the Waveshare RP2350-Touch-LCD-2 (240x320 upright, two cores,
# touch). See example/rp2350-touch-lcd-2/README.md.
#
#   ../build.sh shader3d   # cmake -B build && cmake --build build
#   ../flash.sh shader3d

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD waveshare_rp2350_touch_lcd_2)
include(${CMAKE_CURRENT_LIST_DIR}/../../rp2common/pico_project.cmake)

project(shader3d C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# The code of the renderer and of the shaders in RAM (rp2common_code_in_ram):
# every pixel runs a shader and the noise, and through the 16 KB XIP cache
# they would push each other and the rasterizer out
option(SHADER3D_CODE_IN_RAM "Run the renderer's and the shaders' code from RAM" ON)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../rp2common rp2common)
# The custom shaders of gfx3d (off by default)
target_compile_definitions(shapogfx PUBLIC SHAPOGFX3D_SHADER=1)

# The demo: example/common/shader3d/ (shared with the WASM and CYD builds)
set(SHADER3D_COMMON ${CMAKE_CURRENT_LIST_DIR}/../../common/shader3d)
add_executable(shader3d main.cpp ${SHADER3D_COMMON}/shader3d.cpp
    ${SHADER3D_COMMON}/models.cpp ${SHADER3D_COMMON}/shaders.cpp)
target_include_directories(shader3d PRIVATE ${SHADER3D_COMMON})
target_link_libraries(shader3d PRIVATE rp2common)
if(SHADER3D_CODE_IN_RAM)
    rp2common_code_in_ram(shader3d *libshapogfx.a:gfx3d.cpp.o
        *libshapogfx.a:scene.cpp.o *common/shader3d/shaders.cpp.o)
endif()
rp2common_setup(shader3d)
