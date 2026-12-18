#!/bin/bash
# Build build/demo3d.uf2 (and .elf). Arguments go to the cmake configure
# step, e.g. ./build.sh -DPICOSYSTEM_ARENA_KB=96 -DPICOSYSTEM_CODE_IN_RAM=
# The Pico SDK comes from $PICO_SDK_PATH (default ~/pico/pico-sdk).
set -e
cd "$(dirname "$0")"
BUILD_DIR="${BUILD_DIR:-build}"
cmake -S . -B "${BUILD_DIR}" -G Ninja "$@"
cmake --build "${BUILD_DIR}"
