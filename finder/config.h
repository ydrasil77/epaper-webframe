// config.h - keychain finder: MAX98357A speaker + INMP441 microphone
#pragma once

#define FINDER_NAME "Finder"
#define FINDER_VERSION "1.1.1"

// I2S pins on the ESP32-C3 expansion board (shared clock for amp and mic).
#define PIN_BCLK 4   // to MAX98357A BCLK and INMP441 SCK
#define PIN_WS 5     // to MAX98357A LRC and INMP441 WS
#define PIN_DOUT 6   // ESP32 -> MAX98357A DIN
#define PIN_DIN 7    // INMP441 SD -> ESP32
#define PIN_AMP_SD 10  // MAX98357A SD (high = on); tie to 3V3 if unused

#define AP_SSID "Finder-Setup"
#define AP_PASS "epaper123"

#define SAMPLE_RATE 16000
#define DEFAULT_THRESHOLD 70
#define DEFAULT_SECONDS 10
