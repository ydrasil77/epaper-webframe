#include "ble_epaper.h"
#include "app.h"
#include "store.h"
#include "netwifi.h"
#include <WiFi.h>

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <ArduinoJson.h>

static BLEServer *srv = nullptr;
static BLECharacteristic *chStatus = nullptr;
static BLECharacteristic *chCmd = nullptr;
static BLECharacteristic *chFrame = nullptr;
static BLECharacteristic *chInfo = nullptr;

static uint8_t *s_frameBuf = nullptr;
static size_t s_frameGot = 0;
static bool s_connected = false;
static uint8_t s_msgId = 0;

// ---------------------------------------------------------------- helpers
static String jsonEscape(const char *s) {
  String o;
  for (const char *p = s; p && *p; p++) {
    char c = *p;
    if (c == '"' || c == '\\') {
      o += '\\';
      o += c;
    } else if ((unsigned char)c < 0x20) {
      char b[7];
      snprintf(b, sizeof(b), "\\u%04x", (unsigned char)c);
      o += b;
    } else {
      o += c;
    }
  }
  return o;
}

// Notifications carry: 0x4A, msgId, seq, totalChunks, then up to 15 bytes.
void bleSendJson(const String &json) {
  if (!chStatus || !s_connected) return;
  const uint8_t *d = (const uint8_t *)json.c_str();
  size_t len = json.length();
  const size_t CH = 15;
  uint8_t total = (len + CH - 1) / CH;
  if (total == 0) total = 1;
  uint8_t id = ++s_msgId;
  for (uint8_t seq = 0; seq < total; seq++) {
    uint8_t buf[19];
    buf[0] = 0x4A;
    buf[1] = id;
    buf[2] = seq;
    buf[3] = total;
    size_t n = len - seq * CH;
    if (n > CH) n = CH;
    memcpy(buf + 4, d + seq * CH, n);
    chStatus->setValue(buf, 4 + n);
    chStatus->notify();
    delay(8);
  }
}

// ---------------------------------------------------------------- callbacks
class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *) override {
    s_connected = true;
    app.bleConnected = true;
  }
  void onDisconnect(BLEServer *s) override {
    s_connected = false;
    app.bleConnected = false;
    s->startAdvertising();
  }
};

class CmdCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String v = c->getValue();
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, v.c_str(), v.length());
    if (err) {
      bleSendJson("{\"error\":\"bad json\"}");
      return;
    }
    const char *cmd = doc["cmd"] | "";
    if (!strcmp(cmd, "status")) {
      bleSendJson(appStatusJson());
    } else if (!strcmp(cmd, "show")) {
      if (s_frameGot >= FRAME_BYTES) {
        appShow(s_frameBuf);
        bleSendJson("{\"ok\":true,\"show\":true}");
      } else {
        bleSendJson("{\"error\":\"no frame uploaded\"}");
      }
    } else if (!strcmp(cmd, "add")) {
      if (s_frameGot >= FRAME_BYTES) {
        appAdd(s_frameBuf);
        char b[48];
        snprintf(b, sizeof(b), "{\"ok\":true,\"frames\":%d}", frameCount());
        bleSendJson(b);
      } else {
        bleSendJson("{\"error\":\"no frame uploaded\"}");
      }
    } else if (!strcmp(cmd, "blank")) {
      appBlank();
      bleSendJson("{\"ok\":true}");
    } else if (!strcmp(cmd, "play")) {
      appPlay((uint16_t)(doc["interval"] | 30));
      bleSendJson("{\"ok\":true}");
    } else if (!strcmp(cmd, "stop")) {
      appStop();
      bleSendJson("{\"ok\":true}");
    } else if (!strcmp(cmd, "wifi")) {
      const char *ssid = doc["ssid"] | "";
      const char *pass = doc["pass"] | "";
      if (!ssid[0]) {
        bleSendJson("{\"error\":\"ssid missing\"}");
      } else {
        strlcpy(app.cmdSsid, ssid, sizeof(app.cmdSsid));
        strlcpy(app.cmdPass, pass, sizeof(app.cmdPass));
        app.cmdWifi = true;
        bleSendJson("{\"ok\":true,\"note\":\"connecting\"}");
      }
    } else if (!strcmp(cmd, "mode")) {
      const char *v2 = doc["value"] | "";
      app.cmdModeVal = strcmp(v2, "ble") ? MODE_WIFI : MODE_BLE;
      app.cmdMode = true;
      bleSendJson("{\"ok\":true}");
    } else if (!strcmp(cmd, "scan")) {
      app.cmdScan = true;
      bleSendJson("{\"ok\":true,\"note\":\"scanning\"}");
    } else if (!strcmp(cmd, "info")) {
      appRequestStatus();
      bleSendJson("{\"ok\":true}");
    } else {
      bleSendJson("{\"error\":\"unknown cmd\"}");
    }
  }
};

class FrameCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String v = c->getValue();
    if (v.length() < 5 || !s_frameBuf) return;
    uint32_t off = (uint8_t)v[0] | ((uint32_t)(uint8_t)v[1] << 8) |
                   ((uint32_t)(uint8_t)v[2] << 16) | ((uint32_t)(uint8_t)v[3] << 24);
    size_t n = v.length() - 4;
    if (off == 0) s_frameGot = 0;
    if (off + n > FRAME_BYTES) return;
    memcpy(s_frameBuf + off, v.c_str() + 4, n);
    if (off + n > s_frameGot) s_frameGot = off + n;
  }
};

class InfoCB : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic *c) override {
    String j = String("{\"name\":\"") + FW_NAME + "\",\"version\":\"" + FW_VERSION + "\",\"ip\":\"" + wifiIp().c_str() + "\"}";
    c->setValue((uint8_t *)j.c_str(), j.length());
  }
};

// ---------------------------------------------------------------- public
bool bleIsConnected() { return s_connected; }

void bleBegin() {
  if (!s_frameBuf) s_frameBuf = (uint8_t *)calloc(1, FRAME_BYTES);
  Serial.println("ble: init");
  if (!BLEDevice::init(BLE_NAME_DEFAULT)) { Serial.println("ble: init failed"); return; }
  Serial.println("ble: init ok");
  Serial.println("ble: server");
  srv = BLEDevice::createServer();
  Serial.println("ble: service");
  srv->setCallbacks(new ServerCB());
  srv->advertiseOnDisconnect(true);

  BLEService *svc = srv->createService(BLE_UUID_SERVICE);
  Serial.println("ble: chars");

  chStatus = svc->createCharacteristic(BLE_UUID_STATUS, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  chStatus->addDescriptor(new BLE2902());
  chStatus->setValue("{}");

  chCmd = svc->createCharacteristic(BLE_UUID_CMD, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  chCmd->setCallbacks(new CmdCB());

  chFrame = svc->createCharacteristic(BLE_UUID_FRAME, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  chFrame->setCallbacks(new FrameCB());

  chInfo = svc->createCharacteristic(BLE_UUID_INFO, BLECharacteristic::PROPERTY_READ);
  chInfo->setCallbacks(new InfoCB());

  svc->start();
  Serial.println("ble: started");

  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_UUID_SERVICE);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);
  adv->setMaxPreferred(0x12);
  BLEDevice::startAdvertising();
  Serial.println("ble: advertising");
}

void bleScanAndReport() {
  int n = WiFi.scanNetworks();
  String head = "{\"scanCount\":" + String(n) + "}";
  bleSendJson(head);
  for (int i = 0; i < n; i++) {
    String j = "{\"scan\":{\"i\":" + String(i) + ",\"n\":" + String(n) +
               ",\"ssid\":\"" + jsonEscape(WiFi.SSID(i).c_str()) + "\"" +
               ",\"rssi\":" + String(WiFi.RSSI(i)) +
               ",\"enc\":" + String((int)WiFi.encryptionType(i)) + "}}";
    bleSendJson(j);
  }
  WiFi.scanDelete();
}
