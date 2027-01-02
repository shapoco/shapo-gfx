#!/bin/bash
# Installs the tools for developing ShapoGFX on Ubuntu (written for 24.04).
# Tools that are already installed are left as they are, so it can be run again.
#
# Usage: ./install_dev_tools_ubuntu.sh [--arduino-cores]
#   --arduino-cores   also install what sgfx-arduino/extras/check.sh needs to
#                     compile: the esp32 and rp2040 cores (several GB) and the
#                     Adafruit ILI9341 library
#
# Not covered: ESP-IDF and Pico SDK. Install the Pico SDK and set PICO_SDK_PATH
# first if you can: picotool is then built in the version that SDK asks for.

set -euo pipefail

cd "$(dirname "$0")"

arduino_cores=0
for arg in "$@"; do
  case "$arg" in
    --arduino-cores) arduino_cores=1 ;;
    *) echo "Unknown option: $arg" >&2; exit 1 ;;
  esac
done

has() { command -v "$1" > /dev/null 2>&1; }

# Appends a line to ~/.bashrc unless it is already there. ~/.bashrc itself is of
# no use in this script: Ubuntu's returns at once in a non-interactive shell.
add_to_bashrc() {
  grep -qxF -- "$1" ~/.bashrc 2> /dev/null || echo "$1" >> ~/.bashrc
}

sudo apt update

# common
sudo apt install -y \
  build-essential cmake ninja-build curl git autoconf automake libtool pkg-config \
  python3 python3-pip python3-serial \
  gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib

# ~/.local/bin (arduino-cli, arduino-lint, Python scripts)
mkdir -p ~/.local/bin
if [[ ":$PATH:" != *":$HOME/.local/bin:"* ]]; then
  export PATH="$HOME/.local/bin:$PATH"
  add_to_bashrc 'export PATH="$HOME/.local/bin:$PATH"'
fi

# Python packages of bin/ and docsrc/, and unicorn for the simulator of
# demo3d_tamapara. Ubuntu refuses pip outside a venv without
# --break-system-packages; with --user only ~/.local is written.
python3 -m pip install --user --break-system-packages -r requirements.txt unicorn

# perf (/usr/bin/perf is a wrapper that fails without the tools of the running kernel)
if ! perf --version > /dev/null 2>&1; then
  echo "Installing perf..."
  sudo apt install -y linux-tools-common linux-tools-generic "linux-tools-$(uname -r)"
fi

# node
export NVM_DIR="${NVM_DIR:-$HOME/.nvm}"
load_nvm() {
  # nvm is not written for set -eu
  set +eu
  [ -s "$NVM_DIR/nvm.sh" ] && . "$NVM_DIR/nvm.sh"
  set -eu
}
has node || load_nvm
if ! has node; then
  mkdir -p "$NVM_DIR"
  curl -fsSL https://raw.githubusercontent.com/nvm-sh/nvm/v0.42.0/install.sh | bash
  load_nvm
  set +u
  nvm install --lts
  set -u
fi

# Playwright and its browsers, to check the pages of docsrc/ and the WebAssembly
# demos. Scripts find the global package with NODE_PATH="$(npm root -g)".
if ! has playwright; then
  if [ -w "$(npm root -g)" ]; then
    npm install -g playwright
  else
    sudo npm install -g playwright  # node of the system, not of nvm
  fi
fi
# The browsers belong to the version of the package. Does nothing when they are there;
# --with-deps installs the libraries they need with apt.
playwright install --with-deps

# picotool. Its version has to match the Pico SDK, or the SDK builds its own copy
# in every project. Building it takes the sources of the SDK with mbedtls (for
# signing), which are fetched temporarily: the SDK of the user is not touched.
if ! has picotool; then
  sudo apt install -y libusb-1.0-0-dev
  picotool_version=2.3.1
  sdk_version_file="${PICO_SDK_PATH:-}/pico_sdk_version.cmake"
  if [ -n "${PICO_SDK_PATH:-}" ] && [ -e "$sdk_version_file" ]; then
    picotool_version=$(sed -nE 's/^ *set\(PICO_SDK_VERSION_(MAJOR|MINOR|REVISION) ([0-9]+)\).*/\2/p' \
      "$sdk_version_file" | paste -sd.)
  fi
  echo "Installing picotool $picotool_version..."
  picotool_src=$(mktemp -d)
  git clone --depth 1 -b "$picotool_version" https://github.com/raspberrypi/picotool.git "$picotool_src/picotool"
  git clone --depth 1 -b "$picotool_version" https://github.com/raspberrypi/pico-sdk.git "$picotool_src/pico-sdk"
  git -C "$picotool_src/pico-sdk" submodule update --init --depth 1 lib/mbedtls
  cmake -S "$picotool_src/picotool" -B "$picotool_src/build" \
    -DCMAKE_BUILD_TYPE=Release -DPICO_SDK_PATH="$picotool_src/pico-sdk"
  cmake --build "$picotool_src/build" -j"$(nproc)"
  sudo cmake --install "$picotool_src/build"
  # Access to boards in BOOTSEL mode without sudo
  sudo cp "$picotool_src/picotool/udev/60-picotool.rules" /etc/udev/rules.d/
  sudo udevadm control --reload
  sudo udevadm trigger
  rm -rf "$picotool_src"
fi

# openocd (libusb: CMSIS-DAP v2 such as the Pico debug probe, hidapi: CMSIS-DAP v1)
if ! has openocd; then
  sudo apt install -y libusb-1.0-0-dev libhidapi-dev jimsh libjim-dev
  openocd_src=$(mktemp -d)
  git clone --depth 1 --recursive --shallow-submodules \
    https://github.com/openocd-org/openocd.git "$openocd_src"
  (
    cd "$openocd_src"
    ./bootstrap
    ./configure --enable-cmsis-dap-v2
    make -j"$(nproc)"
    sudo make install
  )
  rm -rf "$openocd_src"
fi

# Access to debug probes without sudo
openocd_rules=/usr/local/share/openocd/contrib/60-openocd.rules
if [ -e "$openocd_rules" ] && [ ! -e /etc/udev/rules.d/60-openocd.rules ]; then
  sudo cp "$openocd_rules" /etc/udev/rules.d/
  sudo udevadm control --reload
  sudo udevadm trigger
fi

# Access to serial ports (dialout) and USB devices (plugdev) without sudo
for group in dialout plugdev; do
  if ! id -nG "$(id -un)" | grep -qw "$group"; then
    sudo usermod -aG "$group" "$(id -un)"
    echo "Added to the group $group: log in again for it to take effect."
  fi
done

# arduino-cli, arduino-lint
if ! has arduino-cli; then
  curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | BINDIR=~/.local/bin sh
fi
if ! has arduino-lint; then
  curl -fsSL https://raw.githubusercontent.com/arduino/arduino-lint/main/etc/install.sh | BINDIR=~/.local/bin sh
fi
if [ "$arduino_cores" = 1 ]; then
  for url in \
    https://espressif.github.io/arduino-esp32/package_esp32_index.json \
    https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
  do
    if ! arduino-cli config get board_manager.additional_urls 2> /dev/null | grep -qF "$url"; then
      arduino-cli config add board_manager.additional_urls "$url"
    fi
  done
  arduino-cli core update-index
  arduino-cli core install esp32:esp32 rp2040:rp2040
  arduino-cli lib install "Adafruit ILI9341"
fi

# emsdk
if ! has emcc && [ ! -e ~/emsdk/upstream/emscripten/emcc ]; then
  if [ ! -e ~/emsdk ]; then
    git clone https://github.com/emscripten-core/emsdk.git ~/emsdk
  fi
  ~/emsdk/emsdk install latest
  ~/emsdk/emsdk activate latest
fi
if ! has emcc && ! grep -q 'emsdk_env\.sh' ~/.bashrc 2> /dev/null; then
  echo 'EMSDK_QUIET=1 source ~/emsdk/emsdk_env.sh' >> ~/.bashrc
fi

echo
echo "Done. Open a new terminal to pick up the changes of ~/.bashrc."
if [ "$(cat /proc/sys/kernel/perf_event_paranoid)" -gt 2 ]; then
  echo "Note: perf needs root with the current kernel.perf_event_paranoid. To allow it for users until the next boot:"
  echo "  sudo sysctl kernel.perf_event_paranoid=2"
fi
