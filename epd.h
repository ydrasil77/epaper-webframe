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

// Optional: called while the panel refresh is in progress, so the USB link
// and the web server stay responsive.
extern void (*epdIdleHook)();
extern char epdLog[192];

void epdBegin();
void epdSleep();
void epdPower(bool on);
void epdShowFrame(const uint8_t *frame);  // full 9472-byte frame, blocking refresh
void epdDrawPlanes(const uint8_t *black, const uint8_t *red, int w, int h, uint8_t rotation);
bool epdBusy();     // true while the panel is running its refresh
void epdService();
uint32_t epdUntil();
extern uint32_t epdCalls;  // call from loop(): finishes the refresh, then hibernates
void epdShowStatus(const StatusInfo &st);
void epdClear();
