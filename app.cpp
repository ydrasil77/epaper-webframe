#include "app.h"
#include "store.h"
#include "netwifi.h"

#include <driver/usb_serial_jtag.h>

AppState app;

static int batteryPct(float v) {
  if (v < 3.0f) return -1;
  if (v >= 4.15f) return 100;
  if (v <= 3.30f) return 0;
  // simple piecewise LiPo curve
  static const float volts[] = {3.30f, 3.50f, 3.70f, 3.85f, 4.00f, 4.15f};
  static const int pcts[] = {0, 10, 35, 60, 85, 100};
  for (int i = 1; i < 6; i++) {
    if (v <= volts[i]) {
      float f = (v - volts[i - 1]) / (volts[i] - volts[i - 1]);
      return pcts[i - 1] + (int)(f * (pcts[i] - pcts[i - 1]));
    }
  }
  return 100;
}

void appBegin() {
  app.frame = (uint8_t *)calloc(1, FRAME_BYTES);
  app.hasFrame = false;
  app.pendingShow = false;
  app.pendingStatus = cfg.showIp;
  app.busy = false;
  app.playing = cfg.playing;
  app.interval = cfg.interval;
  app.lastAdvance = millis();
  app.playIndex = 0;
  app.bleConnected = false;
  app.cmdWifi = app.cmdMode = app.cmdScan = false;
  app.cmdModeVal = MODE_WIFI;
  app.cmdSsid[0] = 0;
  app.cmdPass[0] = 0;
}

void appShow(const uint8_t *fb) {
  if (!app.frame) return;
  if (fb != app.frame) memcpy(app.frame, fb, FRAME_BYTES);
  app.hasFrame = true;
  app.pendingShow = true;
}

void appAdd(const uint8_t *fb) {
  int n = frameCount();
  if (n >= MAX_FRAMES) return;
  frameWrite(n, fb);
}

void appBlank() {
  if (!app.frame) return;
  memset(app.frame, 0, FRAME_BYTES);
  app.hasFrame = true;
  app.pendingShow = true;
}

void appPlay(uint16_t seconds) {
  if (seconds < MIN_INTERVAL) seconds = MIN_INTERVAL;
  app.interval = seconds;
  cfg.interval = seconds;
  cfg.playing = true;
  settingsSave();
  app.playing = true;
  app.playIndex = 0;
  app.lastAdvance = 0;  // advance on the next pass
}

void appStop() {
  app.playing = false;
  cfg.playing = false;
  settingsSave();
}

void appRequestStatus() { app.pendingStatus = true; }

StatusInfo appStatusInfo() {
  StatusInfo st;
  memset(&st, 0, sizeof(st));
  st.wifiSta = wifiIsSta();
  st.apMode = wifiIsAp();
  strlcpy(st.ip, wifiIp().c_str(), sizeof(st.ip));
  strlcpy(st.ssid, st.apMode ? AP_SSID_DEFAULT : cfg.wifiSsid, sizeof(st.ssid));
  strlcpy(st.host, cfg.hostname, sizeof(st.host));
  st.bleOn = true;  // the device always advertises
  strlcpy(st.bleName, BLE_NAME_DEFAULT, sizeof(st.bleName));
  st.usbOn = usb_serial_jtag_is_connected();
  uint32_t mv = analogReadMilliVolts(BAT_ADC_PIN);
  st.vbat = mv / 1000.0f;
  st.pct = batteryPct(st.vbat);
  return st;
}

String appStatusJson() {
  StatusInfo st = appStatusInfo();
  String j = "{";
  j += "\"busy\":" + String(app.busy ? "true" : "false");
  j += ",\"playing\":" + String(app.playing ? "true" : "false");
  j += ",\"interval\":" + String(app.interval);
  j += ",\"frames\":" + String(frameCount());
  j += ",\"maxFrames\":" + String(MAX_FRAMES);
  j += ",\"minInterval\":" + String(MIN_INTERVAL);
  j += ",\"vbat\":" + String(st.vbat, 2);
  j += ",\"pct\":" + String(st.pct);
  j += ",\"ip\":\"" + String(st.ip) + "\"";
  j += ",\"rssi\":" + String(wifiRssi());
  j += ",\"fsUsed\":" + String((unsigned)storeUsed());
  j += ",\"fsTotal\":" + String((unsigned)storeTotal());
  j += ",\"showIp\":" + String(cfg.showIp ? "true" : "false");
  j += ",\"mode\":\"" + String(cfg.mode == MODE_BLE ? "ble" : "wifi") + "\"";
  j += ",\"ap\":" + String(st.apMode ? "true" : "false");
  j += ",\"ssid\":\"" + String(st.ssid) + "\"";
  j += ",\"host\":\"" + String(cfg.hostname) + "\"";
  j += ",\"usb\":" + String(st.usbOn ? "true" : "false");
  j += ",\"ble\":" + String(st.bleOn ? "true" : "false");
  j += ",\"epd\":\"" + String(epdLog) + "\"";
  j += "}";
  return j;
}

void appLoop() {
  // Animation advance
  if (app.playing && !app.busy && !app.pendingShow) {
    if (millis() - app.lastAdvance >= (uint32_t)app.interval * 1000UL) {
      int n = frameCount();
      if (n > 0) {
        if (app.playIndex >= n) app.playIndex = 0;
        if (frameRead(app.playIndex, app.frame)) {
          app.hasFrame = true;
          app.pendingShow = true;
        }
        app.playIndex = (app.playIndex + 1) % n;
      }
      app.lastAdvance = millis();
    }
  }

  if (app.busy) return;

  if (app.pendingStatus) {
    app.pendingStatus = false;
    app.busy = true;
    epdShowStatus(appStatusInfo());
    app.busy = false;
    app.lastAdvance = millis();
    return;
  }

  if (app.pendingShow && app.hasFrame) {
    app.pendingShow = false;
    app.busy = true;
    epdShowFrame(app.frame);
    app.busy = false;
    app.lastAdvance = millis();
  }
}

void appSetMode(uint8_t mode) {
  cfg.mode = mode;
  settingsSave();
  if (mode == MODE_BLE) {
    wifiStop();
  } else {
    wifiStart();
  }
  if (cfg.showIp) appRequestStatus();
}
