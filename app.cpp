#include "app.h"
#include "store.h"
#include "netwifi.h"
#include "screens.h"
#include "weather.h"
#include "ota.h"

#include <driver/usb_serial_jtag.h>

AppState app;

static int batteryPct(float v) {
  if (v < 3.0f) return -1;
  if (v >= 4.15f) return 100;
  if (v <= 3.30f) return 0;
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
  app.busy = false;
  app.playing = cfg.playing;
  app.interval = cfg.interval;
  app.lastAdvance = millis();
  app.playIndex = 0;
  app.bleConnected = false;
  app.cmdWifi = app.cmdMode = app.cmdScan = false;
  app.cmdModeVal = 0;
  app.cmdSsid[0] = 0;
  app.cmdPass[0] = 0;
  screensBegin();
}

void appShow(const uint8_t *fb) {
  if (!app.frame) return;
  if (fb != app.frame) memcpy(app.frame, fb, FRAME_BYTES);
  app.hasFrame = true;
  cfg.screen = SCREEN_PICTURE;
  settingsSave();
  screensRequest();
}

void appAdd(const uint8_t *fb) {
  int n = frameCount();
  if (n >= frameCapacity()) return;
  frameWrite(n, fb);
}

void appBlank() {
  if (!app.frame) return;
  memset(app.frame, 0, FRAME_BYTES);
  app.hasFrame = true;
  cfg.screen = SCREEN_PICTURE;
  screensRequest();
}

void appPlay(uint16_t seconds) {
  if (seconds < MIN_INTERVAL) seconds = MIN_INTERVAL;
  app.interval = seconds;
  cfg.interval = seconds;
  cfg.playing = true;
  cfg.screen = SCREEN_PICTURE;
  settingsSave();
  app.playing = true;
  app.playIndex = 0;
  app.lastAdvance = 0;
  screensRequest();
}

void appStop() {
  app.playing = false;
  cfg.playing = false;
  settingsSave();
}

void appSetMode(uint8_t mode) {
  cfg.mode = mode;
  settingsSave();
  if (mode == 1) {
    wifiStop();
  } else {
    wifiStart();
  }
  if (cfg.screen == SCREEN_SETTINGS) screensRequest();
}

void appSetScreen(uint8_t screen) {
  if (screen > SCREEN_SETTINGS) screen = SCREEN_PICTURE;
  cfg.screen = screen;
  settingsSave();
  screensRequest();
}

void appRequestStatus() { appSetScreen(SCREEN_SETTINGS); }

void appGameChanged() {
  settingsSave();
  if (cfg.screen == SCREEN_GAME) screensRequest();
}

StatusInfo appStatusInfo() {
  StatusInfo st;
  memset(&st, 0, sizeof(st));
  st.wifiSta = wifiIsSta();
  st.apMode = wifiIsAp();
  strlcpy(st.ip, wifiIp().c_str(), sizeof(st.ip));
  strlcpy(st.ssid, st.apMode ? AP_SSID_DEFAULT : cfg.wifiSsid, sizeof(st.ssid));
  strlcpy(st.host, cfg.hostname, sizeof(st.host));
  st.bleOn = true;
  strlcpy(st.bleName, BLE_NAME_DEFAULT, sizeof(st.bleName));
  st.usbOn = usb_serial_jtag_is_connected();
  uint32_t mv = analogReadMilliVolts(BAT_ADC_PIN);
  st.vbat = mv / 1000.0f;
  st.pct = batteryPct(st.vbat);
  return st;
}

static const char *screenName(uint8_t s) {
  switch (s) {
    case SCREEN_TABLE: return "table";
    case SCREEN_GAME: return "game";
    case SCREEN_SETTINGS: return "settings";
    default: return "picture";
  }
}

String appStatusJson() {
  StatusInfo st = appStatusInfo();
  String j = "{";
  j += "\"busy\":" + String((app.busy || epdBusy()) ? "true" : "false");
  j += ",\"playing\":" + String(app.playing ? "true" : "false");
  j += ",\"interval\":" + String(app.interval);
  j += ",\"frames\":" + String(frameCount());
  j += ",\"maxFrames\":" + String(frameCapacity());
  j += ",\"minInterval\":" + String(MIN_INTERVAL);
  j += ",\"vbat\":" + String(st.vbat, 2);
  j += ",\"pct\":" + String(st.pct);
  j += ",\"ip\":\"" + String(st.ip) + "\"";
  j += ",\"rssi\":" + String(wifiRssi());
  j += ",\"fsUsed\":" + String((unsigned)storeUsed());
  j += ",\"fsTotal\":" + String((unsigned)storeTotal());
  j += ",\"showIp\":" + String(cfg.showIp ? "true" : "false");
  j += ",\"mode\":\"" + String(cfg.mode == 1 ? "ble" : "wifi") + "\"";
  j += ",\"ap\":" + String(st.apMode ? "true" : "false");
  j += ",\"ssid\":\"" + String(st.ssid) + "\"";
  j += ",\"host\":\"" + String(cfg.hostname) + "\"";
  j += ",\"usb\":" + String(st.usbOn ? "true" : "false");
  j += ",\"ble\":" + String(st.bleOn ? "true" : "false");
  j += ",\"screen\":\"" + String(screenName(cfg.screen)) + "\"";
  j += ",\"rotation\":" + String(cfg.rotation);
  j += ",\"place\":\"" + String(cfg.place) + "\"";
  j += ",\"weather\":{\"ok\":" + String(weather.valid ? "true" : "false") +
       ",\"temp\":" + String(weather.temp, 1) +
       ",\"code\":" + String(weather.code) +
       ",\"text\":\"" + String(weatherText(weather.code)) + "\"" +
       ",\"tmin\":" + String(weather.tmin, 0) +
       ",\"tmax\":" + String(weather.tmax, 0) +
       ",\"wind\":" + String(weather.wind, 0) +
       ",\"precip\":" + String(weather.precip) + "}";
  j += ",\"game\":{\"type\":" + String(cfg.game) + ",\"name\":\"" + String(gameName(cfg.game)) +
       "\",\"round\":" + String(cfg.round) + ",\"players\":[";
  for (int i = 0; i < cfg.nplayers; i++) {
    if (i) j += ",";
    j += "{\"n\":\"" + String(cfg.players[i].name) + "\",\"s\":" + String(cfg.players[i].score) + "}";
  }
  j += "]}";
  j += ",\"epd\":\"" + String(epdLog) + "\"";
  j += ",\"heap\":" + String((unsigned)ESP.getFreeHeap());
  j += ",\"ota\":{\"current\":\"" + otaVersion() + "\",\"latest\":\"" + ota.latest +
       "\",\"available\":" + String(ota.available ? "true" : "false") +
       ",\"busy\":" + String(ota.busy ? "true" : "false") +
       ",\"auto\":" + String(cfg.otaAuto ? "true" : "false") +
       ",\"url\":\"" + String(cfg.otaUrl) + "\"" +
       ",\"error\":\"" + ota.error + "\",\"message\":\"" + ota.message + "\"" +
       ",\"progress\":" + String(ota.progress) + ",\"target\":\"" + ota.target + "\",\"targetSize\":" + String(ota.targetSize) + "}";
  j += "}";
  return j;
}

void appLoop() {
  // Animation: advance the stored frames.
  if (app.playing && cfg.screen == SCREEN_PICTURE && !app.busy) {
    if (millis() - app.lastAdvance >= (uint32_t)app.interval * 1000UL) {
      int n = frameCount();
      if (n > 0) {
        if (app.playIndex >= n) app.playIndex = 0;
        if (frameRead(app.playIndex, app.frame)) {
          app.hasFrame = true;
          screensRequest();
        }
        app.playIndex = (app.playIndex + 1) % n;
      }
      app.lastAdvance = millis();
    }
  }

  screensTick();

  if (epdBusy()) return;
  if (!screensDirty()) return;

  app.busy = true;
  screensDraw();
  app.busy = false;
  app.lastAdvance = millis();
}
