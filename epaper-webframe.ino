// ePaper WebFrame - ESP32-C3, 2.9" 296x128 black/white/red e-paper
//
// Modes: picture, table stand (clock + weather), board-game scoreboard, setup.
// Wi-Fi web UI, BLE provisioning + picture transfer, USB-C upload.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <time.h>
#include <Update.h>

#include "config.h"
#include "store.h"
#include "epd.h"
#include "app.h"
#include "screens.h"
#include "weather.h"
#include "netwifi.h"
#include "ble_epaper.h"
#include "usb_link.h"
#include "ota.h"
#include "webui.h"

WebServer server(80);

// ---------------------------------------------------------------- helpers
static void sendJson(const String &j, int code = 200) {
  server.send(code, "application/json", j);
}

static void sendPage(const uint8_t *gz, size_t len) {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html; charset=utf-8", (PGM_P)gz, len);
}

// ---------------------------------------------------------------- pages
static void hRoot() { sendPage(INDEX_HTML_GZ, INDEX_HTML_GZ_LEN); }

static void sendAsset(const uint8_t *gz, size_t len, const char *type) {
  server.sendHeader("Cache-Control", "max-age=3600");
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, type, (PGM_P)gz, len);
}
static void hCss() { sendAsset(APP_CSS_GZ, APP_CSS_GZ_LEN, "text/css"); }
static void hJs() { sendAsset(APP_JS_GZ, APP_JS_GZ_LEN, "application/javascript"); }
static void hBle() { sendPage(BLE_HTML_GZ, BLE_HTML_GZ_LEN); }
static void hUsb() { sendPage(USB_HTML_GZ, USB_HTML_GZ_LEN); }

// ---------------------------------------------------------------- frames
static void hStatus() { sendJson(appStatusJson()); }

static size_t uploadGot = 0;

static int b64val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+' || c == '-') return 62;
  if (c == '/' || c == '_') return 63;
  return -1;
}

// The web server hands POST bodies over as C strings, so raw binary is cut at
// the first zero byte. Chunks are therefore base64 encoded.
static size_t b64decode(const char *in, size_t n, uint8_t *out) {
  size_t o = 0;
  int acc = 0, bits = 0;
  for (size_t i = 0; i < n; i++) {
    if (in[i] == '=') break;
    int v = b64val(in[i]);
    if (v < 0) continue;
    acc = (acc << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[o++] = (acc >> bits) & 0xFF;
    }
  }
  return o;
}

static void hFrameChunk() {
  if (!server.hasArg("off") || !server.hasArg("plain")) {
    sendJson("{\"error\":\"off and body required\"}", 400);
    return;
  }
  size_t off = (size_t)server.arg("off").toInt();
  const String &body = server.arg("plain");
  if (off >= FRAME_BYTES) {
    sendJson("{\"error\":\"overflow\"}", 400);
    return;
  }
  if (off == 0) uploadGot = 0;
  size_t n = b64decode(body.c_str(), body.length(), app.frame + off);
  if (n == 0) {
    sendJson("{\"error\":\"empty chunk\"}", 400);
    return;
  }
  if (off + n > uploadGot) uploadGot = off + n;
  sendJson("{\"ok\":true,\"got\":" + String((unsigned)uploadGot) + "}");
}

static bool frameFromRequest(const uint8_t **out) {
  if (server.hasArg("plain") && server.arg("plain").length() == FRAME_BYTES) {
    *out = (const uint8_t *)server.arg("plain").c_str();
    return true;
  }
  if (uploadGot == FRAME_BYTES) {
    *out = app.frame;
    return true;
  }
  return false;
}

static void hShow() {
  const uint8_t *fb = nullptr;
  if (!frameFromRequest(&fb)) {
    sendJson("{\"error\":\"expected 9472 bytes\"}", 400);
    return;
  }
  appShow(fb);
  uploadGot = 0;
  sendJson("{\"ok\":true}");
}

static void hAddFrame() {
  const uint8_t *fb = nullptr;
  if (!frameFromRequest(&fb)) {
    sendJson("{\"error\":\"expected 9472 bytes\"}", 400);
    return;
  }
  if (frameCount() >= frameCapacity()) {
    sendJson("{\"error\":\"frame rejected (size or storage full)\"}", 400);
    return;
  }
  appAdd(fb);
  uploadGot = 0;
  sendJson("{\"ok\":true,\"frames\":" + String(frameCount()) + "}");
}

static void hFramesClear() {
  frameDeleteAll();
  appStop();
  sendJson("{\"ok\":true}");
}

static void hPlay() {
  uint16_t iv = server.hasArg("interval") ? (uint16_t)server.arg("interval").toInt() : 30;
  appPlay(iv);
  sendJson("{\"ok\":true}");
}

static void hStop() {
  appStop();
  sendJson("{\"ok\":true}");
}

static void hClear() {
  appBlank();
  sendJson("{\"ok\":true}");
}

static void hInfo() {
  appRequestStatus();
  sendJson("{\"ok\":true}");
}

static void hSettings() {
  if (server.hasArg("showIp")) cfg.showIp = server.arg("showIp").toInt() != 0;
  settingsSave();
  sendJson("{\"ok\":true}");
}

static void hWifi() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  if (!ssid.length()) {
    sendJson("{\"error\":\"ssid missing\"}", 400);
    return;
  }
  strlcpy(app.cmdSsid, ssid.c_str(), sizeof(app.cmdSsid));
  strlcpy(app.cmdPass, pass.c_str(), sizeof(app.cmdPass));
  app.cmdWifi = true;
  sendJson("{\"ok\":true}");
}

static void hMode() {
  int ble = server.hasArg("ble") ? server.arg("ble").toInt() : -1;
  if (ble < 0) {
    sendJson("{\"error\":\"ble=0|1 expected\"}", 400);
    return;
  }
  app.cmdModeVal = ble ? 1 : 0;
  app.cmdMode = true;
  sendJson("{\"ok\":true}");
}

// ---------------------------------------------------------------- screens
static void hScreen() {
  String v = server.arg("value");
  uint8_t s = SCREEN_PICTURE;
  if (v == "table") s = SCREEN_TABLE;
  else if (v == "game") s = SCREEN_GAME;
  else if (v == "settings") s = SCREEN_SETTINGS;
  else if (v != "picture" && v.length()) {
    sendJson("{\"error\":\"value=picture|table|game|settings\"}", 400);
    return;
  }
  appSetScreen(s);
  sendJson("{\"ok\":true,\"screen\":\"" + v + "\"}");
}

static void hSetup() {
  bool needWeather = false;
  float oldLat = cfg.lat, oldLon = cfg.lon;
  if (server.hasArg("rotation")) cfg.rotation = server.arg("rotation").toInt() & 3;
  if (server.hasArg("tz") && server.arg("tz").length()) {
    strlcpy(cfg.tz, server.arg("tz").c_str(), sizeof(cfg.tz));
    configTzTime(cfg.tz, "pool.ntp.org", "time.cloudflare.com");
  }
  if (server.hasArg("place")) strlcpy(cfg.place, server.arg("place").c_str(), sizeof(cfg.place));
  if (server.hasArg("lat")) cfg.lat = server.arg("lat").toFloat();
  if (server.hasArg("lon")) cfg.lon = server.arg("lon").toFloat();
  if ((cfg.lat != oldLat || cfg.lon != oldLon) && (cfg.lat != 0.0f || cfg.lon != 0.0f)) {
    needWeather = true;
  }
  settingsSave();
  if (needWeather) weatherInvalidate();
  screensRequest();
  sendJson("{\"ok\":true}");
}

static void hGeocode() {
  if (!server.hasArg("name") || !server.arg("name").length()) {
    sendJson("{\"error\":\"name missing\"}", 400);
    return;
  }
  float lat = 0, lon = 0;
  char label[48] = "";
  if (!geoLookup(server.arg("name").c_str(), &lat, &lon, label, sizeof(label))) {
    sendJson("{\"error\":\"location not found\"}", 404);
    return;
  }
  cfg.lat = lat;
  cfg.lon = lon;
  strlcpy(cfg.place, label, sizeof(cfg.place));
  settingsSave();
  weatherInvalidate();
  screensRequest();
  sendJson("{\"ok\":true,\"place\":\"" + String(label) + "\",\"lat\":" + String(lat, 4) +
           ",\"lon\":" + String(lon, 4) + "}");
}

static void hWeather() {
  bool ok = weatherFetch();
  screensRequest();
  sendJson(ok ? "{\"ok\":true}" : "{\"error\":\"weather fetch failed\"}", ok ? 200 : 502);
}

static void hGame() {
  if (!server.hasArg("plain")) {
    sendJson("{\"error\":\"json body required\"}", 400);
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain")) != DeserializationError::Ok) {
    sendJson("{\"error\":\"bad json\"}", 400);
    return;
  }
  if (doc["type"].is<int>()) cfg.game = doc["type"].as<uint8_t>() % 3;
  if (doc["round"].is<int>()) cfg.round = doc["round"].as<uint16_t>();
  JsonArray arr = doc["players"].as<JsonArray>();
  if (!arr.isNull()) {
    int n = 0;
    for (JsonObject o : arr) {
      if (n >= MAX_PLAYERS) break;
      strlcpy(cfg.players[n].name, (const char *)(o["n"] | ""), sizeof(cfg.players[n].name));
      cfg.players[n].score = o["s"] | 0;
      n++;
    }
    cfg.nplayers = n;
  }
  appGameChanged();
  sendJson("{\"ok\":true}");
}

// Force the setup hotspot, so a phone can join and enter the home network.
static void hAp() {
  int on = server.hasArg("on") ? server.arg("on").toInt() : 1;
  sendJson("{\"ok\":true}");
  delay(200);
  if (on) {
    wifiStartAp();
    screensRequest();
  } else {
    wifiReconnect();
    screensRequest();
  }
}

// ---------------------------------------------------------------- OTA
static bool s_otaUploadOk = false;

static void hOta() {
  String j = "{\"current\":\"" + otaVersion() + "\",\"latest\":\"" + ota.latest +
             "\",\"available\":" + String(ota.available ? "true" : "false") +
             ",\"busy\":" + String(ota.busy ? "true" : "false") +
             ",\"auto\":" + String(cfg.otaAuto ? "true" : "false") +
             ",\"url\":\"" + String(cfg.otaUrl) + "\"" +
             ",\"error\":\"" + ota.error + "\",\"message\":\"" + ota.message + "\"" +
             ",\"progress\":" + String(ota.progress) + ",\"target\":\"" + ota.target + "\",\"targetSize\":" + String(ota.targetSize) + "}";
  sendJson(j);
}

static void hOtaCheck() {
  bool install = server.hasArg("install") && server.arg("install").toInt() != 0;
  otaRequestCheck(install);
  sendJson("{\"ok\":true}");
}

static void hOtaUrl() {
  if (server.hasArg("url")) otaSetUrl(server.arg("url"));
  if (server.hasArg("auto")) {
    cfg.otaAuto = server.arg("auto").toInt() != 0;
    settingsSave();
  }
  sendJson("{\"ok\":true}");
}

static void hOtaUploadWrite() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    s_otaUploadOk = otaWriteBegin();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (s_otaUploadOk && !otaWriteChunk(up.buf, up.currentSize)) s_otaUploadOk = false;
  } else if (up.status == UPLOAD_FILE_END) {
    if (s_otaUploadOk && !otaWriteEnd()) s_otaUploadOk = false;
  }
}

static void hOtaUploadDone() {
  bool ok = s_otaUploadOk;
  s_otaUploadOk = false;
  if (ok) {
    sendJson("{\"ok\":true,\"reboot\":true}");
    delay(400);
    ESP.restart();
  } else {
    sendJson("{\"error\":\"" + ota.error + "\"}", 500);
  }
}

static void hNotFound() { sendJson("{\"error\":\"not found\"}", 404); }

// ---------------------------------------------------------------- setup
static void httpBegin() {
  server.on("/", hRoot);
  server.on("/app.css", hCss);
  server.on("/app.js", hJs);
  server.on("/ble", hBle);
  server.on("/usb", hUsb);
  server.on("/api/status", HTTP_GET, hStatus);
  server.on("/api/frame/chunk", HTTP_POST, hFrameChunk);
  server.on("/api/show", HTTP_POST, hShow);
  server.on("/api/frames", HTTP_POST, hAddFrame);
  server.on("/api/frames/clear", HTTP_GET, hFramesClear);
  server.on("/api/play", HTTP_GET, hPlay);
  server.on("/api/stop", HTTP_GET, hStop);
  server.on("/api/clear", HTTP_GET, hClear);
  server.on("/api/info", HTTP_GET, hInfo);
  server.on("/api/settings", HTTP_GET, hSettings);
  server.on("/api/wifi", HTTP_POST, hWifi);
  server.on("/api/ap", HTTP_POST, hAp);
  server.on("/api/ota", HTTP_GET, hOta);
  server.on("/api/ota/check", HTTP_POST, hOtaCheck);
  server.on("/api/ota/url", HTTP_POST, hOtaUrl);
  server.on("/api/ota/upload", HTTP_POST, hOtaUploadDone, hOtaUploadWrite);
  server.on("/api/mode", HTTP_POST, hMode);
  server.on("/api/screen", HTTP_POST, hScreen);
  server.on("/api/setup", HTTP_POST, hSetup);
  server.on("/api/geocode", HTTP_POST, hGeocode);
  server.on("/api/weather", HTTP_POST, hWeather);
  server.on("/api/game", HTTP_POST, hGame);
  server.on("/api/ap", HTTP_POST, hAp);
  server.onNotFound(hNotFound);
  server.begin();
}

void setup() {
  usbBegin();
  settingsLoad();
  storeBegin();

  epdBegin();
  appBegin();

  if (cfg.screen == SCREEN_TABLE && weather.updated == 0) {
    // first table draw fetches the weather from screensTick()
  }

  if (cfg.mode == 1) {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
  }
  Serial.println("setup: wifi");
  wifiStart();
  Serial.println("setup: time");
  configTzTime(cfg.tz, "pool.ntp.org", "time.cloudflare.com");
  Serial.println("setup: http");
  httpBegin();
  otaBegin();
  Serial.println("setup: done");


  Serial.printf("\n%s %s\n", FW_NAME, FW_VERSION);
  if (wifiIsSta()) {
    String ip = wifiIp();
    Serial.printf("Web UI: http://%s  (http://%s.local)\n", ip.c_str(), cfg.hostname);
  } else if (wifiIsAp()) {
    Serial.printf("Access point: %s / %s  http://%s\n", AP_SSID_DEFAULT, AP_PASS_DEFAULT, wifiIp().c_str());
  } else {
    Serial.println("Wi-Fi off - Bluetooth only");
  }
}

static uint32_t wifiDownSince = 0;
static uint32_t s_lastProbe = 0;
static uint8_t s_probeFails = 0;

// The mesh access points sometimes drop the station without telling the
// Wi-Fi stack, so WiFi.status() keeps saying "connected". Probe the gateway
// and force a reconnect when it stops answering.
static void linkProbe() {
  if (millis() - s_lastProbe < 60000UL) return;
  s_lastProbe = millis();
  IPAddress gw = WiFi.gatewayIP();
  if ((uint32_t)gw == 0) return;
  WiFiClient c;
  bool ok = c.connect(gw, 80, 700);
  if (!ok) ok = c.connect(gw, 53, 700);
  c.stop();
  if (ok) {
    s_probeFails = 0;
  } else if (++s_probeFails >= 2) {
    s_probeFails = 0;
    Serial.println("gateway unreachable, reconnecting");
    wifiReconnect();
    screensRequest();
  }
}

static void wifiWatchdog() {
  if (cfg.mode != 0 || wifiIsAp()) {
    wifiDownSince = 0;
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    wifiDownSince = 0;
    linkProbe();
    return;
  }
  if (wifiDownSince == 0) {
    wifiDownSince = millis();
  } else if (millis() - wifiDownSince > 30000UL && !app.busy) {
    wifiDownSince = 0;
    Serial.println("Wi-Fi lost, reconnecting");
    wifiReconnect();
    screensRequest();
  }
}

void loop() {
  server.handleClient();
  usbLoop();
  epdService();
  wifiWatchdog();

  // Commands queued by the BLE task
  if (app.cmdScan) {
    app.cmdScan = false;
    bool radioWasOff = (cfg.mode == 1);
    if (radioWasOff) {
      WiFi.mode(WIFI_STA);
      WiFi.disconnect();
      delay(150);
    }
    bleScanAndReport();
    if (radioWasOff) WiFi.mode(WIFI_OFF);
  }
  if (app.cmdWifi) {
    app.cmdWifi = false;
    wifiSetCredentials(app.cmdSsid, app.cmdPass);
    screensRequest();
    bleSendJson(appStatusJson());
  }
  if (app.cmdMode) {
    app.cmdMode = false;
    appSetMode(app.cmdModeVal);
    bleSendJson(appStatusJson());
  }

  // Bluetooth starts in its own task and only after the network has settled:
  // initialising the radio for Wi-Fi and BLE at the same time breaks the join.
  static bool bleStarted = false;
  if (!bleStarted && millis() > 12000) {
    bleStarted = true;
    Serial.println("ble: starting task");
    xTaskCreate([](void *) { bleBegin(); vTaskDelete(NULL); }, "ble", 8192, nullptr, 3, nullptr);
  }

  otaLoop();
  appLoop();
}
