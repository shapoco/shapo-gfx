#!/bin/bash
# Build and flash. Pass the port as the first argument, or let esptool find it.
set -eux
IDF_PATH="${IDF_PATH:-${HOME}/esp/esp-idf}"
cd "$(dirname "$0")"
source "${IDF_PATH}/export.sh"
idf.py build
if [ $# -ge 1 ]; then idf.py -p "$1" flash; else idf.py flash; fi
