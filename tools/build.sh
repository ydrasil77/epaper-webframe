#!/bin/sh
# Build both panel profiles and check that each image fits the A/B slot.
set -e
cd "$(dirname "$0")/.."

FQBN="esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=custom"
MAX=$((0x1A0000))
mkdir -p dist

build() {
  name=$1
  flags=$2
  echo "== $name =="
  if [ -n "$flags" ]; then
    arduino-cli compile --fqbn "$FQBN" --build-property "compiler.cpp.extra_flags=$flags" .
  else
    arduino-cli compile --fqbn "$FQBN" .
  fi
  BIN=$(ls -t ~/.cache/arduino/sketches/*/epaper-webframe.ino.bin | head -1)
  SIZE=$(stat -c %s "$BIN")
  echo "$name: $SIZE bytes (slot $MAX)"
  if [ "$SIZE" -gt "$MAX" ]; then
    echo "ERROR: $name does not fit the OTA slot" >&2
    exit 1
  fi
  cp "$BIN" "dist/firmware-$name.bin"
}

build standard ""
build expansion "-DPANEL_PROFILE=1"
echo "OK: both images built into dist/"
