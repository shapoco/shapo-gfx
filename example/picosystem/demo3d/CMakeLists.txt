# demo3d on the Pimoroni PicoSystem (RP2040, 240x240 ST7789, no touch): the
# scenes of example/common/demo3d/ streamed to the panel in short strips by
# both cores. Any button goes on to the next scene. A plain Pico SDK project:
# the PicoSystem SDK is not used (its 115 KB frame buffer would leave no room
# for the renderer's arena).
#
#   ./build.sh        # cmake -B build && cmake --build build: build/demo3d.uf2
#   ./flash.sh        # through a CMSIS-DAP probe on the SWD pins (OpenOCD)
#
# Or hold X while switching the PicoSystem on and copy build/demo3d.uf2 to the
# drive that appears. The log goes to SEGGER RTT (see flash.sh, rtt.sh).

cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pimoroni_picosystem)
set(PICO_PLATFORM rp2040)
if(NOT PICO_SDK_PATH)
    if(DEFINED ENV{PICO_SDK_PATH})
        set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
    else()
        set(PICO_SDK_PATH $ENV{HOME}/pico/pico-sdk)
    endif()
endif()
set(PICO_SDK_PATH ${PICO_SDK_PATH} CACHE PATH "Path to the Pico SDK")
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(demo3d C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# The renderer's options (read by the library's CMakeLists.txt). No FPU: the
# vertex stage and the primitive setup in integers. Smaller primitive records,
# for a smaller arena (main.cpp)
set(SHAPOGFX3D_FIXED_POINT 1 CACHE STRING "" FORCE)
set(SHAPOGFX3D_COMPACT_RECORDS 2 CACHE STRING "")

# ShapoGFX: this repository. A project of its own would write
# add_subdirectory($ENV{SHAPOGFX_PATH} shapo-gfx).
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../.. shapo-gfx)
# hardware_interp_headers turns the RP2 interpolator paths of the library on
target_link_libraries(shapogfx PRIVATE hardware_interp_headers)
# The SDK gives its code generation flags only to the executable's own
# sources: without them the unused functions of the library stay
target_compile_options(shapogfx PRIVATE
    -ffunction-sections -fdata-sections -fno-exceptions -fno-unwind-tables -fno-rtti)
target_compile_definitions(shapogfx PUBLIC
    # The scenes paint with custom shaders
    SHAPOGFX3D_SHADER=1
    # Only RGB565_SWAPPED is drawn into (each target format costs RAM code)
    SHAPOGFX_FORMAT_RGB565=0
)
target_compile_definitions(shapogfx PRIVATE
    # The span loops in RAM: the 16 KB XIP cache is shared by both cores
    "SHAPOGFX3D_HOT_ATTR=__attribute__((section(\".time_critical.gfx3d\")))"
    SHAPOGFX3D_HOT_INSTANTIATE=1
)
set(DEMO3D_COMMON ${CMAKE_CURRENT_LIST_DIR}/../../common/demo3d)
file(GLOB DEMO3D_SOURCES ${DEMO3D_COMMON}/*.cpp)
add_executable(demo3d main.cpp ${DEMO3D_SOURCES})
target_include_directories(demo3d PRIVATE ${DEMO3D_COMMON})
set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra)
target_link_libraries(demo3d PRIVATE
    shapoco::gfx
    pico_stdlib
    pico_multicore
    hardware_dma
    hardware_interp
    hardware_pwm
    hardware_spi
    hardware_vreg
)
target_compile_definitions(demo3d PRIVATE
    # The stacks in SCRATCH_X / SCRATCH_Y, 4 KB each
    PICO_STACK_SIZE=4096
    PICO_CORE1_STACK_SIZE=4096
    # A larger RTT buffer, so that the lines of a log are not cut
    BUFFER_SIZE_UP=4096
    # The SDK's float wrappers in RAM: the scenes' shaders are float
    PICO_FLOAT_IN_RAM=1
)

# The log through the SWD probe (RTT); no USB stdio (its interrupts and RAM)
pico_enable_stdio_usb(demo3d 0)
pico_enable_stdio_uart(demo3d 0)
pico_enable_stdio_rtt(demo3d 1)
pico_add_extra_outputs(demo3d)

# All of the renderer's code in RAM (rp2common_code_in_ram() of the RP2350
# builds): with only the span loops there, the scene build (the vertex stage
# and the primitive setup, on core0 alone) went through the XIP cache and took
# twice as long. 63 KB, paid for by the smaller arena and strip ring of
# main.cpp. The pattern is that of a linker script's EXCLUDE_FILE: the flash
# .text rule leaves the object out, so the catch-all *(.text*) of .data
# (copied to RAM at startup) takes it. Empty: the span loops alone.
set(PICOSYSTEM_CODE_IN_RAM "*libshapogfx.a:gfx3d.cpp.o" CACHE STRING
    "Object files whose code runs from RAM")
if(PICOSYSTEM_CODE_IN_RAM)
    set(INCL ${PICO_SDK_PATH}/src/rp2_common/pico_standard_link/script_include/default_text_excludes.incl)
    if(NOT EXISTS ${INCL})
        message(FATAL_ERROR "PICOSYSTEM_CODE_IN_RAM needs Pico SDK 2.3 or later")
    endif()
    file(READ ${INCL} TEXT)
    string(REPLACE "*(EXCLUDE_FILE(" "*(EXCLUDE_FILE(${PICOSYSTEM_CODE_IN_RAM} " TEXT "${TEXT}")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/code_in_ram/default_text_excludes.incl "${TEXT}")
    pico_add_linker_script_override_path(demo3d ${CMAKE_CURRENT_BINARY_DIR}/code_in_ram
        FILES default_text_excludes.incl)
endif()
# main.cpp's sizes and clock, for comparisons: -DPICOSYSTEM_ARENA_KB=96 etc.
foreach(opt PICOSYSTEM_ARENA_KB PICOSYSTEM_STRIP_ROWS PICOSYSTEM_STRIPS PICOSYSTEM_SYS_KHZ
        PICOSYSTEM_BACKLIGHT)
    if(DEFINED ${opt})
        target_compile_definitions(demo3d PRIVATE ${opt}=${${opt}})
    endif()
endforeach()
