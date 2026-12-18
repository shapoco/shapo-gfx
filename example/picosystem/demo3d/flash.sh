#!/bin/bash
# Write build/demo3d.elf through a CMSIS-DAP probe (Debugprobe) on the SWD
# pins with OpenOCD, and reset
set -e
cd "$(dirname "$0")"
BUILD_DIR="${BUILD_DIR:-build}"
openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c "adapter speed 5000" \
  -c "program ${BUILD_DIR}/demo3d.elf verify reset exit"
