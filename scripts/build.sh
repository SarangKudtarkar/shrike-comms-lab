#!/usr/bin/env bash
# Cross-compile the firmware for the RP2040 with arm-none-eabi-gcc.
#   scripts/build.sh [--fetch-sdk]
# Output: build/fw/shrike_comms_lab.{uf2,elf,map}
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
if [ -z "${PICO_SDK_PATH:-}" ] && [ -d "$HOME/pico-sdk" ]; then
  export PICO_SDK_PATH="$HOME/pico-sdk"
fi

if [ "${1:-}" = "--fetch-sdk" ] && [ -z "${PICO_SDK_PATH:-}" ]; then
  export PICO_SDK_PATH="$HOME/pico-sdk"
  if [ ! -d "$PICO_SDK_PATH" ]; then
    git clone --depth 1 --branch 2.1.1 --recurse-submodules --shallow-submodules \
      https://github.com/raspberrypi/pico-sdk.git "$PICO_SDK_PATH"
  fi
fi
: "${PICO_SDK_PATH:?set PICO_SDK_PATH, or run: scripts/build.sh --fetch-sdk}"
command -v arm-none-eabi-gcc >/dev/null || {
  echo "arm-none-eabi-gcc not found (Debian/Ubuntu: sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi cmake)" >&2
  exit 1; }

cmake -S "$ROOT" -B "$ROOT/build/fw" -DPICO_BOARD=pico
cmake --build "$ROOT/build/fw" -j"$(nproc 2>/dev/null || echo 2)"
arm-none-eabi-size "$ROOT/build/fw/shrike_comms_lab.elf"
echo "UF2: $ROOT/build/fw/shrike_comms_lab.uf2"
echo "Map: $ROOT/build/fw/shrike_comms_lab.map  (read .text/.data/.bss sizes and symbol placement)"
