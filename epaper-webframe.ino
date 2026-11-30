// ePaper WebFrame - ESP32-C3, 2.9" 296x128 black/white/red e-paper
//
// Wi-Fi web UI, BLE provisioning + picture transfer, USB-C upload.
// See README.md for wiring, build and usage instructions.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>

#include "config.h"
#include "store.h"
#include "epd.h"
#include "app.h"
#include "netwifi.h"
#include "ble_epaper.h"
#include "usb_link.h"
#include "webui.h"

WebServer server(80);

// ---------------------------------------------------------------- helpers
static void sendJson(const String &j, int code = 200) {
  server.send(code, "application/json", j);
}

static void sendPage(const char *html) {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", html);
}

// ---------------------------------------------------------------- handlers
static void hRoot() { sendPage(INDEX_HTML); }
static void hBle() { sendPage(BLE_HTML); }
static void hUsb() { sendPage(USB_HTML); }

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
    *out = app.frame;  // already assembled by /api/frame/chunk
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
  if (frameCount() >= MAX_FRAMES) {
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
  app.cmdModeVal = ble ? MODE_BLE : MODE_WIFI;
  app.cmdMode = true;
  sendJson("{\"ok\":true}");
}

static void hNotFound() { sendJson("{\"error\":\"not found\"}", 404); }

// ---------------------------------------------------------------- setup
static void httpBegin() {
  server.on("/", hRoot);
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
  server.on("/api/mode", HTTP_POST, hMode);
  server.onNotFound(hNotFound);
  server.begin();
}

void setup() {
  usbBegin();
  settingsLoad();
  storeBegin();

  epdBegin();
  appBegin();

  if (cfg.mode == MODE_BLE) {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
  }
  wifiStart();

  bleBegin();
  httpBegin();

  Serial.printf("\n%s %s\n", FW_NAME, FW_VERSION);
  if (wifiIsSta()) {
    String ip = wifiIp();
    Serial.printf("Web UI: http://%s  (http://%s.local)\n", ip.c_str(), cfg.hostname);
  } else if (wifiIsAp()) {
    Serial.printf("Access point: %s / %s  http://%s\n", AP_SSID_DEFAULT, AP_PASS_DEFAULT, wifiIp().c_str());
  } else {
    Serial.println("Wi-Fi off - Bluetooth only");
  }
  Serial.printf("USB upload ready, BLE name: %s\n", BLE_NAME_DEFAULT);

  // Panel stays powered down (retaining its image) until a refresh is queued.
  epdSleep();
}

static uint32_t wifiDownSince = 0;

// Recover from a dropped link (mesh roaming, AP reboot) without a power cycle.
static void wifiWatchdog() {
  if (cfg.mode != MODE_WIFI || wifiIsAp()) {
    wifiDownSince = 0;
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    wifiDownSince = 0;
    return;
  }
  if (wifiDownSince == 0) {
    wifiDownSince = millis();
  } else if (millis() - wifiDownSince > 30000UL && !app.busy) {
    wifiDownSince = 0;
    Serial.println("Wi-Fi lost, reconnecting");
    wifiReconnect();
    if (cfg.showIp) app.pendingStatus = true;
  }
}

void loop() {
  server.handleClient();
  usbLoop();
  wifiWatchdog();

  // Commands queued by the BLE task
  if (app.cmdScan) {
    app.cmdScan = false;
    bool radioWasOff = (cfg.mode == MODE_BLE);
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
    app.pendingStatus = cfg.showIp;
    bleSendJson(appStatusJson());
  }
  if (app.cmdMode) {
    app.cmdMode = false;
    appSetMode(app.cmdModeVal);
    bleSendJson(appStatusJson());
  }

  appLoop();
}
