// epd.h - e-paper panel and on-screen status page
#pragma once
#include <Arduino.h>
#include "config.h"

struct StatusInfo {
  bool wifiSta;     // connected as station
  bool apMode;      // access-point fallback active
  char ip[16];      // station IP, or AP IP
  char ssid[33];    // joined SSID, or AP SSID
  char host[33];    // mDNS name
  bool bleOn;
  bool usbOn;
  char bleName[24];
  float vbat;       // volts; < 3.0 means "no battery / USB power"
  int pct;          // -1 when unknown
};

void epdBegin();
void epdSleep();
void epdPower(bool on);
void epdShowFrame(const uint8_t *frame);  // full 9472-byte frame, blocking refresh
void epdShowStatus(const StatusInfo &st);
void epdClear();
