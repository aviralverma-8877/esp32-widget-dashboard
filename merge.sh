#!/bin/sh
set -eu
packages="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages"
build=.pio/build/esp32dev
python "$packages/tool-esptoolpy/esptool.py" --chip esp32 merge_bin -o dashboard.bin --flash_mode dio --flash_freq 40m --flash_size 4MB \
  0x1000 "$build/bootloader.bin" 0x8000 "$build/partitions.bin" \
  0xe000 "$packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" 0x10000 "$build/firmware.bin"
