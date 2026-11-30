// config.h - hardware and build configuration for the ePaper WebFrame (ESP32-C3)
//
// Pin map recovered from the original firmware image (see README, "Pin map").
// Change these if your board is wired differently.
#pragma once

#define FW_NAME "ePaper WebFrame"
#define FW_VERSION "2.0.0"

// ---- e-paper panel (SSD1680 class, 2.9", 296x128, black/white/red) ----------
#define EPD_CS 7
#define EPD_DC 1
#define EPD_RST 10
#define EPD_BUSY 3
#define EPD_SCK 4
#define EPD_MOSI 6
#define EPD_PWR 8  // panel power switch, active HIGH

// ---- battery ---------------------------------------------------------------
#define BAT_ADC_PIN 0

// ---- defaults --------------------------------------------------------------
#define AP_SSID_DEFAULT "EPaper-Frame"
#define AP_PASS_DEFAULT "epaper123"
#define HOSTNAME_DEFAULT "epaper"
#define BLE_NAME_DEFAULT "EPaper-Frame"

// ---- frame geometry --------------------------------------------------------
#define EPD_W 296
#define EPD_H 128
#define FRAME_ROW_BYTES 37                  // (EPD_W + 7) / 8
#define FRAME_PLANE_BYTES (FRAME_ROW_BYTES * EPD_H)  // 4736
#define FRAME_BYTES (FRAME_PLANE_BYTES * 2)          // 9472
#define MAX_FRAMES 120
#define MIN_INTERVAL 20

// ---- BLE GATT UUIDs --------------------------------------------------------
// 128-bit, fixed base so the Web Bluetooth page can hard-code them.
#define BLE_UUID_SERVICE "9e5d0001-3c17-4a6b-9f2e-1a7c5b8d0000"
#define BLE_UUID_STATUS "9e5d0002-3c17-4a6b-9f2e-1a7c5b8d0000"
#define BLE_UUID_CMD "9e5d0003-3c17-4a6b-9f2e-1a7c5b8d0000"
#define BLE_UUID_FRAME "9e5d0004-3c17-4a6b-9f2e-1a7c5b8d0000"
#define BLE_UUID_INFO "9e5d0005-3c17-4a6b-9f2e-1a7c5b8d0000"

// ---- USB serial protocol ---------------------------------------------------
#define USB_MAGIC0 'E'
#define USB_MAGIC1 'F'
#define USB_BAUD 115200
