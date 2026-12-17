# demo3d on the Waveshare RP2350-Touch-LCD-2 (320x240 landscape, two cores,
# touch). See example/rp2350-touch-lcd-2/README.md.
#
#   ../build.sh demo3d     # cmake -B build && cmake --build build
#   ../flash.sh demo3d

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD waveshare_rp2350_touch_lcd_2)
include(${CMAKE_CURRENT_LIST_DIR}/../../rp2common/pico_project.cmake)

project(demo3d C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# The code of the renderer and of the scenes with their shaders in RAM
# (rp2common_code_in_ram): through the 16 KB XIP cache they would push each
# other out.
option(DEMO3D_CODE_IN_RAM "Run the renderer's and the scenes' code from RAM" ON)
# The scenes' models (meshes and textures, constant data made for flash) in
# RAM too, about 100 KB: the shaders read the textures for every pixel, and
# through the XIP cache the lace alone cost a quarter of the frame. Not the
# arowana tank's (124 KB): the heap would be left too small for the two
# strips, and it runs at 31 to 35 fps from flash
option(DEMO3D_MODELS_IN_RAM "Keep the scenes' meshes and textures in RAM" ON)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../rp2common rp2common)
# The custom shaders of gfx3d (off by default)
target_compile_definitions(shapogfx PUBLIC SHAPOGFX3D_SHADER=1)

# The demo: example/common/demo3d/ (shared with the WASM and CYD builds)
set(DEMO3D_COMMON ${CMAKE_CURRENT_LIST_DIR}/../../common/demo3d)
file(GLOB DEMO3D_SOURCES ${DEMO3D_COMMON}/*.cpp)
add_executable(demo3d main.cpp ${DEMO3D_SOURCES})
target_include_directories(demo3d PRIVATE ${DEMO3D_COMMON})
target_link_libraries(demo3d PRIVATE rp2common)
if(DEMO3D_CODE_IN_RAM)
    rp2common_code_in_ram(demo3d *libshapogfx.a:gfx3d.cpp.o
        *libshapogfx.a:scene.cpp.o *common/demo3d/plant_by_the_window.cpp.o
        *common/demo3d/snowy_mountain.cpp.o *common/demo3d/nightmare_city.cpp.o
        *common/demo3d/arowana_tank.cpp.o)
endif()
if(DEMO3D_MODELS_IN_RAM)
    rp2common_rodata_in_ram(demo3d *common/demo3d/plant_by_the_window.cpp.o
        *common/demo3d/snowy_mountain.cpp.o *common/demo3d/nightmare_city.cpp.o)
endif()
rp2common_setup(demo3d)
