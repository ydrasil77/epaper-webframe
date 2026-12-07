#!/bin/sh
# Install everything needed to build and flash the ePaper WebFrame on Arch.
set -e

echo "== packages =="
sudo pacman -S --needed --noconfirm arduino-cli esptool python-pillow python-pyserial

echo "== arduino core =="
arduino-cli config init --overwrite >/dev/null 2>&1 || true
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json >/dev/null 2>&1 || true
arduino-cli core update-index
arduino-cli core install esp32:esp32@3.3.12

echo "== libraries =="
arduino-cli lib install "GxEPD2" "Adafruit GFX Library" "Adafruit BusIO" "ArduinoJson"

echo "== serial permissions =="
sudo cp "$(dirname "$0")/udev-99-esp32.rules" /etc/udev/rules.d/99-esp32.rules
sudo udevadm control --reload-rules
sudo udevadm trigger --subsystem-match=tty
sudo usermod -aG uucp "$USER" || true

echo
echo "Done. Log out and back in once, then run ./tools/build.sh"
