// app.h - shared application state and actions
#pragma once
#include <Arduino.h>
#include "config.h"
#include "epd.h"

struct AppState {
  uint8_t *frame;        // FRAME_BYTES scratch frame
  bool hasFrame;
  bool pendingShow;
  bool pendingStatus;    // draw the status page on the next loop pass
  bool busy;             // panel refresh in progress
  bool playing;
  uint16_t interval;
  uint32_t lastAdvance;
  int playIndex;
  bool bleConnected;

  // commands handed over from the BLE task to loop()
  volatile bool cmdWifi;
  volatile bool cmdMode;
  volatile bool cmdScan;
  uint8_t cmdModeVal;
  char cmdSsid[33];
  char cmdPass[65];
};

extern AppState app;

void appBegin();
void appLoop();

void appShow(const uint8_t *fb);            // copy frame, refresh soon
void appAdd(const uint8_t *fb);             // store as animation frame
void appBlank();
void appPlay(uint16_t seconds);
void appStop();
void appSetMode(uint8_t mode);
void appRequestStatus();

String appStatusJson();
StatusInfo appStatusInfo();
