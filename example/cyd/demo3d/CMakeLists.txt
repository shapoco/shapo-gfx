# demo3d for the Cheap Yellow Display (ESP32-2432S028R: ESP32, 4 MB flash,
# no PSRAM, 320x240 in landscape, resistive touch). ESP-IDF 5.5.
#
#   ./build.sh    # or: source $IDF_PATH/export.sh; idf.py build
#   ./run.sh      # build and flash (the CH340 is /dev/ttyUSB0 on most Linux machines)
#   ./monitor.sh  # serial log (frame rate and timings every 2 seconds)
#
# The first start asks to calibrate screen and touch, see cyd_board.hpp; keep
# a finger on the screen during a reset to do it again.
#
# The demo (example/common/demo3d/) and the board are components under
# example/cyd/components/, and ShapoGFX is this repository itself. A project of
# its own would write set(EXTRA_COMPONENT_DIRS $ENV{SHAPOGFX_PATH}).

cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS
    ${CMAKE_CURRENT_LIST_DIR}/../components
    ${CMAKE_CURRENT_LIST_DIR}/../../..)
# (of example/cyd/components/ this project uses the board and the demo only)
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(demo3d)
