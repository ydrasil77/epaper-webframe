#!/bin/sh
# Build and check that the image still fits the A/B slot (1,625 KB).
set -e
cd "$(dirname "$0")/.."
FQBN="esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=custom"
arduino-cli compile --fqbn "$FQBN" .
BIN=$(ls -t ~/.cache/arduino/sketches/*/epaper-webframe.ino.bin | head -1)
SIZE=$(stat -c %s "$BIN")
MAX=$((0x1A0000))
echo "image: $SIZE bytes, slot: $MAX bytes"
if [ "$SIZE" -gt "$MAX" ]; then
  echo "ERROR: image does not fit the OTA slot" >&2
  exit 1
fi
echo "OK: $((MAX - SIZE)) bytes free"
