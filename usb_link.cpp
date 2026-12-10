#include "usb_link.h"
#include "app.h"
#include "store.h"
#include "netwifi.h"
#include "screens.h"
#include "screens.h"

#include <driver/usb_serial_jtag.h>
#include <ArduinoJson.h>

// frame: 'E' 'F' type len_lo len_hi payload[0..len-1] crc_lo crc_hi
enum : uint8_t {
  USB_INFO = 1,
  USB_SHOW = 2,
  USB_ADD = 3,
  USB_CLEAR = 4,
  USB_PLAY = 5,
  USB_STOP = 6,
  USB_STATUS_SCREEN = 7,
  USB_SETTINGS = 8,
  USB_WIFI = 9,
  USB_MODE = 10,
  USB_REBOOT = 11,
  USB_SCREEN = 12,
};

static uint8_t s_buf[FRAME_BYTES];
static size_t s_len = 0;
static uint16_t s_need = 0;
static uint8_t s_type = 0;
static uint8_t s_state = 0;  // 0 magic0, 1 magic1, 2 type, 3 len_lo, 4 len_hi, 5 payload

static uint16_t crc16(const uint8_t *d, size_t n) {
  uint16_t c = 0xFFFF;
  for (size_t i = 0; i < n; i++) {
    c ^= (uint16_t)d[i] << 8;
    for (int b = 0; b < 8; b++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
  }
  return c;
}

bool usbConnected() { return usb_serial_jtag_is_connected(); }

void usbBegin() {
  Serial.setRxBufferSize(16384);
  Serial.setTxBufferSize(4096);
  Serial.begin(USB_BAUD);
}

static void reply(const String &json, uint8_t type) {
  uint16_t n = json.length();
  uint8_t hdr[5] = {USB_MAGIC0, USB_MAGIC1, (uint8_t)(type | 0x80), (uint8_t)(n & 0xFF), (uint8_t)(n >> 8)};
  Serial.write(hdr, 5);
  Serial.write((const uint8_t *)json.c_str(), n);
  uint8_t c[2];
  // CRC covers type..payload
  uint8_t tmp[3] = {(uint8_t)(type | 0x80), (uint8_t)(n & 0xFF), (uint8_t)(n >> 8)};
  uint16_t crc = crc16(tmp, 3);
  // continue over payload
  uint16_t cc = 0xFFFF;
  for (int i = 0; i < 3; i++) {
    cc ^= (uint16_t)tmp[i] << 8;
    for (int b = 0; b < 8; b++) cc = (cc & 0x8000) ? (uint16_t)((cc << 1) ^ 0x1021) : (uint16_t)(cc << 1);
  }
  const uint8_t *p = (const uint8_t *)json.c_str();
  for (uint16_t i = 0; i < n; i++) {
    cc ^= (uint16_t)p[i] << 8;
    for (int b = 0; b < 8; b++) cc = (cc & 0x8000) ? (uint16_t)((cc << 1) ^ 0x1021) : (uint16_t)(cc << 1);
  }
  c[0] = cc & 0xFF;
  c[1] = cc >> 8;
  Serial.write(c, 2);
  (void)crc;
}

static void handle(uint8_t type, const uint8_t *p, uint16_t n) {
  switch (type) {
    case USB_INFO: {
      StatusInfo st = appStatusInfo();
      String j = String("{\"name\":\"") + FW_NAME + "\",\"version\":\"" + FW_VERSION + "\"" +
                 ",\"ip\":\"" + st.ip + "\",\"mode\":\"" + (cfg.mode == MODE_BLE ? "ble" : "wifi") + "\"" +
                 ",\"frames\":" + String(frameCount()) + ",\"free\":" + String((unsigned)(storeTotal() - storeUsed())) +
                 ",\"epd\":\"" + String(epdLog) + "\"" +
                 ",\"diag\":\"" + String(app.busy) + "/" + String(epdBusy()) + "/" +
                 String(screensDirty()) + "/" + String(cfg.screen) + "\"" +
                 ",\"up\":\"" + String((unsigned long)millis()) + "/" +
                 String((unsigned long)epdUntil()) + "/" + String((unsigned long)epdCalls) + "\"" +
                 ",\"heap\":" + String((unsigned)ESP.getFreeHeap()) + ",\"rst\":" + String(cfg.rstPin) + "}";
      reply(j, type);
      break;
    }
    case USB_SHOW:
      if (n >= FRAME_BYTES) {
        appShow(p);
        reply("{\"ok\":true}", type);
      } else {
        reply("{\"error\":\"expected 9472 bytes\"}", type);
      }
      break;
    case USB_ADD:
      if (n >= FRAME_BYTES) {
        appAdd(p);
        reply("{\"ok\":true,\"frames\":" + String(frameCount()) + "}", type);
      } else {
        reply("{\"error\":\"expected 9472 bytes\"}", type);
      }
      break;
    case USB_CLEAR:
      appBlank();
      reply("{\"ok\":true}", type);
      break;
    case USB_PLAY: {
      uint16_t iv = (n >= 2) ? (uint16_t)(p[0] | (p[1] << 8)) : 30;
      appPlay(iv);
      reply("{\"ok\":true,\"interval\":" + String(iv) + "}", type);
      break;
    }
    case USB_STOP:
      appStop();
      reply("{\"ok\":true}", type);
      break;
    case USB_STATUS_SCREEN:
      appRequestStatus();
      reply("{\"ok\":true}", type);
      break;
    case USB_SETTINGS: {
      JsonDocument doc;
      if (deserializeJson(doc, p, n) == DeserializationError::Ok) {
        if (doc["showIp"].is<int>()) cfg.showIp = doc["showIp"].as<int>() != 0;
        if (doc["rst"].is<int>()) cfg.rstPin = (uint8_t)doc["rst"].as<int>();
        if (doc["sck"].is<int>()) cfg.sckPin = (uint8_t)doc["sck"].as<int>();
        if (doc["mosi"].is<int>()) cfg.mosiPin = (uint8_t)doc["mosi"].as<int>();
        if (doc["cs"].is<int>()) cfg.csPin = (uint8_t)doc["cs"].as<int>();
        if (doc["dc"].is<int>()) cfg.dcPin = (uint8_t)doc["dc"].as<int>();
        if (doc["busy"].is<int>()) cfg.busyPin = (uint8_t)doc["busy"].as<int>();
        if (doc["rotation"].is<int>()) cfg.rotation = (uint8_t)doc["rotation"].as<int>() & 3;
        settingsSave();
        reply("{\"ok\":true}", type);
      } else {
        reply("{\"error\":\"bad json\"}", type);
      }
      break;
    }
    case USB_WIFI: {
      JsonDocument doc;
      if (deserializeJson(doc, p, n) == DeserializationError::Ok) {
        const char *s2 = doc["ssid"] | "";
        const char *pw = doc["pass"] | "";
        if (!s2[0]) {
          reply("{\"error\":\"ssid missing\"}", type);
        } else {
          strlcpy(app.cmdSsid, s2, sizeof(app.cmdSsid));
          strlcpy(app.cmdPass, pw, sizeof(app.cmdPass));
          app.cmdWifi = true;
          reply("{\"ok\":true,\"note\":\"connecting\"}", type);
        }
      } else {
        reply("{\"error\":\"bad json\"}", type);
      }
      break;
    }
    case USB_MODE: {
      JsonDocument doc;
      if (deserializeJson(doc, p, n) == DeserializationError::Ok) {
        const char *m = doc["mode"] | "";
        app.cmdModeVal = strcmp(m, "ble") ? MODE_WIFI : MODE_BLE;
        app.cmdMode = true;
        reply("{\"ok\":true}", type);
      } else {
        reply("{\"error\":\"bad json\"}", type);
      }
      break;
    }
    case USB_SCREEN:
      if (n >= 1) {
        appSetScreen(p[0]);
        reply("{\"ok\":true,\"screen\":" + String(p[0]) + "}", type);
      } else {
        reply("{\"error\":\"screen index missing\"}", type);
      }
      break;
    case USB_REBOOT:
      reply("{\"ok\":true,\"reboot\":true}", type);
      delay(250);
      ESP.restart();
      break;
    default:
      reply("{\"error\":\"unknown type\"}", type);
  }
}

void usbLoop() {
  while (Serial.available() > 0) {
    uint8_t b = (uint8_t)Serial.read();
    switch (s_state) {
      case 0:
        if (b == USB_MAGIC0) s_state = 1;
        break;
      case 1:
        s_state = (b == USB_MAGIC1) ? 2 : (b == USB_MAGIC0 ? 1 : 0);
        break;
      case 2:
        s_type = b;
        s_state = 3;
        break;
      case 3:
        s_need = b;
        s_state = 4;
        break;
      case 4:
        s_need |= (uint16_t)b << 8;
        s_len = 0;
        if (s_need > FRAME_BYTES) {
          s_state = 0;
        } else {
          s_state = 5;
        }
        break;
      case 5: {
        if (s_len < s_need) {
          s_buf[s_len++] = b;
        } else if (s_len == s_need) {
          s_buf[s_len++] = b;  // crc lo
        } else {
          // crc hi
          uint16_t want = (uint16_t)(s_buf[s_need] | (b << 8));
          uint8_t tmp1[3] = {(uint8_t)s_type, (uint8_t)(s_need & 0xFF), (uint8_t)(s_need >> 8)};
          uint16_t cc = 0xFFFF;
          auto feed = [&](uint8_t x) {
            cc ^= (uint16_t)x << 8;
            for (int i = 0; i < 8; i++) cc = (cc & 0x8000) ? (uint16_t)((cc << 1) ^ 0x1021) : (uint16_t)(cc << 1);
          };
          for (int i = 0; i < 3; i++) feed(tmp1[i]);
          for (uint16_t i = 0; i < s_need; i++) feed(s_buf[i]);
          if (cc == want) {
            handle(s_type, s_buf, s_need);
          } else {
            reply("{\"error\":\"crc\"}", s_type);
          }
          s_state = 0;
        }
        break;
      }
      default:
        s_state = 0;
    }
  }
}
