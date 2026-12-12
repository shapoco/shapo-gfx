#!/bin/bash
# Build the firmware. IDF_PATH is the ESP-IDF directory (the one that holds
# export.sh); v5.5 is what this is built against.
set -eux
IDF_PATH="${IDF_PATH:-${HOME}/esp/esp-idf}"
cd "$(dirname "$0")"
source "${IDF_PATH}/export.sh"
idf.py build
