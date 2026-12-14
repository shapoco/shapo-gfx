#!/bin/bash
# Build a distributable image of shader3d for the Cheap Yellow Display
# (ESP32-2432S028R; for esptool or anything that flashes one image at 0x0).
# IDF_PATH is the ESP-IDF directory (the one that holds export.sh); v5.5 is
# what this is built against.
#
# The firmware is built from scratch in build_release/build/ (the ordinary
# build/ is left alone), and build_release/ then holds:
#
#   shader3d-cyd-<version>.bin     the whole flash image: bootloader,
#                                  partition table and app; flash at 0x0
#   shader3d-cyd-<version>.elf     the matching symbols, for decoding a
#                                  backtrace from the serial log
#   shader3d-cyd-<version>.sha256
#   parts/                         the three images separately, with
#                                  flash_args (their offsets) for
#                                  idf.py-style flashing
#   FLASH.txt                      how to flash
#
# <version> is ShapoGFX's version (include/shapoco/gfx2d/version.hpp); the
# commit (and -dirty when the tree has uncommitted changes) is in FLASH.txt.
set -eu
IDF_PATH="${IDF_PATH:-${HOME}/esp/esp-idf}"
cd "$(dirname "$0")"
PROJECT_DIR="$(pwd)"
REPO_DIR="$(cd ../../.. && pwd)"

GFX_VERSION="$(sed -n 's/^#define SHAPOGFX_VERSION_STRING "\([^"]*\)"/\1/p' \
  "${REPO_DIR}/include/shapoco/gfx2d/version.hpp")"
COMMIT="$(git -C "${REPO_DIR}" rev-parse --short HEAD)"
DIRTY=""
if [ -n "$(git -C "${REPO_DIR}" status --porcelain --untracked-files=no)" ]; then
  DIRTY="-dirty"
fi
NAME="shader3d-cyd-v${GFX_VERSION}"

OUT_DIR="${PROJECT_DIR}/build_release"
BUILD_DIR="${OUT_DIR}/build"
rm -rf "${OUT_DIR}"
mkdir -p "${OUT_DIR}/parts"

source "${IDF_PATH}/export.sh"
idf.py -B "${BUILD_DIR}" build
# One raw image from 0x0 (bootloader at 0x1000, partition table at 0x8000,
# app at 0x10000), not padded to the flash size. What lies in between is
# erased, with it the calibration of the touch panel.
idf.py -B "${BUILD_DIR}" merge-bin -f raw -o "${OUT_DIR}/${NAME}.bin"

cp "${BUILD_DIR}/shader3d.elf" "${OUT_DIR}/${NAME}.elf"
cp "${BUILD_DIR}/bootloader/bootloader.bin" \
   "${BUILD_DIR}/partition_table/partition-table.bin" \
   "${BUILD_DIR}/shader3d.bin" \
   "${OUT_DIR}/parts/"
# (the files are in directories of their own there)
sed 's|[^ ]*/||' "${BUILD_DIR}/flash_args" > "${OUT_DIR}/parts/flash_args"
(cd "${OUT_DIR}" && sha256sum "${NAME}.bin" > "${NAME}.sha256")

cat > "${OUT_DIR}/FLASH.txt" <<EOT
shader3d for the Cheap Yellow Display (ESP32-2432S028R, ESP32)
ShapoGFX ${GFX_VERSION}, commit ${COMMIT}${DIRTY}, built $(date -u +%Y-%m-%dT%H:%MZ)

${NAME}.bin is the whole flash image. Flash it at address 0x0:

  esptool.py --chip esp32 --baud 921600 write_flash 0x0 ${NAME}.bin

parts/ holds the same image as the three files idf.py flashes
(offsets in parts/flash_args); this keeps the calibration of the touch panel:

  (cd parts && esptool.py --chip esp32 --baud 921600 write_flash @flash_args)

The touch panel is calibrated at the first start: follow the
instructions on the screen. To do it again, hold the screen while resetting the board.

sha256: $(cut -d' ' -f1 "${OUT_DIR}/${NAME}.sha256")
EOT

rm -rf "${BUILD_DIR}"
echo
echo "Release written to ${OUT_DIR}:"
ls -l "${OUT_DIR}" "${OUT_DIR}/parts"
