// store.h - settings (NVS) and frames (LittleFS)
#pragma once
#include <Arduino.h>
#include "config.h"

struct Settings {
  char wifiSsid[33];
  char wifiPass[65];
  char hostname[33];
  bool showIp;
  uint8_t mode;  // 0 = Wi-Fi (with AP fallback), 1 = Bluetooth only
  uint16_t interval;
  bool playing;
};

enum FrameMode : uint8_t { MODE_WIFI = 0, MODE_BLE = 1 };

extern Settings cfg;

void settingsLoad();
void settingsSave();

bool storeBegin();
int frameCount();
bool frameRead(int index, uint8_t *buf);
bool frameWrite(int index, const uint8_t *buf);
bool frameDeleteAll();

size_t storeUsed();
size_t storeTotal();
