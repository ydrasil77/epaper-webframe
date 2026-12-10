#include "ota.h"
#include "config.h"
#include "store.h"
#include "netwifi.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <ArduinoJson.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

OtaState ota;
static String s_fetchErr;

static bool s_wantCheck = false;
static bool s_wantInstall = false;
static uint32_t s_lastAuto = 0;
static bool s_marked = false;
static esp_ota_handle_t s_handle = 0;
static const esp_partition_t *s_part = nullptr;

static int verPart(const String &v, int idx) {
  int part = 0, n = 0;
  for (size_t i = 0; i <= v.length(); i++) {
    char c = (i < v.length()) ? v[i] : '.';
    if (c == '.') {
      if (n == idx) return part;
      n++;
      part = 0;
    } else if (c >= '0' && c <= '9') {
      part = part * 10 + (c - '0');
    } else {
      break;  // suffix like -beta
    }
  }
  return 0;
}

static bool newerThan(const String &candidate, const String &current) {
  for (int i = 0; i < 3; i++) {
    int a = verPart(candidate, i), b = verPart(current, i);
    if (a != b) return a > b;
  }
  return false;
}

String otaVersion() { return String(FW_VERSION); }

void otaBegin() {
  // If the bootloader started a freshly flashed image, confirm it once the
  // firmware has run for a while. Until then a crash loop rolls back.
  ota.busy = false;
  ota.available = false;
  ota.latest = "";
  ota.error = "";
  ota.message = "";
  ota.lastCheck = 0;
  ota.progress = 0;
  ota.targetSize = 0;
  ota.target = "";
  const esp_partition_t *p = esp_ota_get_next_update_partition(NULL);
  if (p) {
    ota.target = p->label;
    ota.targetSize = (int)p->size;
  }
  s_marked = false;
  s_lastAuto = millis();
}

void otaSetUrl(const String &url) {
  strlcpy(cfg.otaUrl, url.c_str(), sizeof(cfg.otaUrl));
  settingsSave();
}

void otaRequestCheck(bool install) {
  s_wantCheck = true;
  s_wantInstall = install;
}

// ---------------------------------------------------------------- manifest
static bool fetchText(const String &url, String &body) {
  bool https = url.startsWith("https:");
  if (https) {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(12000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http.begin(client, url)) { s_fetchErr = "begin https"; return false; }
    int code = http.GET();
    bool ok = (code == HTTP_CODE_OK);
    if (ok) body = http.getString();
    else s_fetchErr = "https " + String(code);
    http.end();
    return ok;
  }
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(12000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(client, url)) { s_fetchErr = "begin http"; return false; }
  int code = http.GET();
  bool ok = (code == HTTP_CODE_OK);
  if (ok) body = http.getString();
  else s_fetchErr = "http " + String(code);
  http.end();
  return ok;
}

bool otaWriteBegin() {
  s_part = esp_ota_get_next_update_partition(NULL);
  if (!s_part) { ota.error = "no OTA partition"; return false; }
  esp_err_t e = esp_ota_begin(s_part, OTA_SIZE_UNKNOWN, &s_handle);
  if (e != ESP_OK) {
    ota.error = "begin " + String((int)e);
    s_handle = 0;
    return false;
  }
  return true;
}

bool otaWriteChunk(const uint8_t *d, size_t n) {
  if (!s_handle) { ota.error = "not started"; return false; }
  esp_err_t e = esp_ota_write(s_handle, d, n);
  if (e != ESP_OK) {
    ota.error = "write " + String((int)e);
    return false;
  }
  return true;
}

bool otaWriteEnd() {
  if (!s_handle) { ota.error = "not started"; return false; }
  esp_err_t e = esp_ota_end(s_handle);
  s_handle = 0;
  if (e != ESP_OK) {
    ota.error = "end " + String((int)e);
    return false;
  }
  e = esp_ota_set_boot_partition(s_part);
  if (e != ESP_OK) {
    ota.error = "set boot " + String((int)e);
    return false;
  }
  return true;
}

// Resumable download: fetch the image in 32 KB ranges so a dropped link only
// costs one range, not the whole transfer. GitHub and most servers support it.
#define OTA_CHUNK 8192

static bool httpGetRange(const String &url, int start, int end, String &contentRange, int &code) {
  bool https = url.startsWith("https:");
  WiFiClient plain;
  WiFiClientSecure sec;
  HTTPClient http;
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  http.setConnectTimeout(10000);
  http.setTimeout(30000);
  if (https) {
    sec.setInsecure();
    if (!http.begin(sec, url)) return false;
    sec.setTimeout(20000);
  } else {
    if (!http.begin(plain, url)) return false;
    plain.setTimeout(20000);
  }
  http.addHeader("Range", "bytes=" + String(start) + "-" + String(end));
  code = http.GET();
  contentRange = http.header("Content-Range");
  // The caller streams from http.getStreamPtr() while begin() is active, so we
  // hand the connection back through globals.
  return code == 206 || code == 200;
}

bool otaInstall(const String &url) {
  int total = -1;
  int written = 0;
  int fails = 0;
  static uint8_t s_chunk[OTA_CHUNK];
  uint8_t *buf = s_chunk;

  bool started = false;
  while ((total < 0 || written < total) && fails < 8) {
    int start = written;
    int end = start + OTA_CHUNK - 1;

    bool https = url.startsWith("https:");
    WiFiClient plain;
    WiFiClientSecure sec;
    HTTPClient http;
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    http.setConnectTimeout(10000);
    http.setTimeout(30000);
    if (https) {
      sec.setInsecure();
      if (!http.begin(sec, url)) { fails++; continue; }
      sec.setTimeout(20000);
    } else {
      if (!http.begin(plain, url)) { fails++; continue; }
      plain.setTimeout(20000);
    }
    http.addHeader("Range", "bytes=" + String(start) + "-" + String(end));
    int code = http.GET();
    if (code != 206 && code != 200) {
      ota.error = "http " + String(code);
      http.end();
      fails++;
      delay(500);
      continue;
    }
    if (total < 0) {
      String cr = http.header("Content-Range");  // bytes 0-32767/1234567
      int slash = cr.lastIndexOf('/');
      if (slash > 0) total = cr.substring(slash + 1).toInt();
      if (total <= 0) total = http.getSize();    // no range support: full size
      if (total <= 0) { ota.error = "no size"; http.end();  return false; }
      Serial.printf("OTA: total %d bytes\n", total);
      if (!otaWriteBegin()) { http.end();  return false; }
      started = true;
    }
    int want = total - written;
    if (want > OTA_CHUNK) want = OTA_CHUNK;
    WiFiClient *stream = http.getStreamPtr();
    int got = 0;
    uint32_t last = millis();
    while (got < want) {
      int n = stream->readBytes(buf + got, want - got);
      if (n <= 0) {
        if (millis() - last > 20000) break;
        delay(20);
        continue;
      }
      got += n;
      last = millis();
    }
    http.end();
    if (got != want) {
      ota.error = "range " + String(start) + " lost " + String(got) + "/" + String(want);
      Serial.printf("OTA: %s\n", ota.error.c_str());
      fails++;
      delay(500);
      continue;
    }
    if (!otaWriteChunk(buf, got)) {  return false; }
    written += got;
    ota.progress = written;
    fails = 0;
  }

  
  if (!started) { ota.error = "download failed"; return false; }
  if (total > 0 && written < total) {
    ota.error = "incomplete " + String(written) + "/" + String(total);
    return false;
  }
  return otaWriteEnd();
}

static void doCheck(bool install) {
  ota.busy = true;
  ota.error = "";
  ota.progress = 0;
  ota.message = "";
  ota.lastCheck = millis();
  ota.available = false;

  if (!wifiIsSta()) {
    ota.error = "no internet";
    ota.busy = false;
    return;
  }
  if (!cfg.otaUrl[0]) {
    ota.error = "no update URL";
    ota.busy = false;
    return;
  }

  String body;
  if (!fetchText(cfg.otaUrl, body)) {
    ota.error = s_fetchErr.length() ? s_fetchErr : "manifest download failed";
    ota.busy = false;
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body) != DeserializationError::Ok) {
    ota.error = "bad manifest";
    ota.busy = false;
    return;
  }
  String latest = doc["version"] | "";
  String url = doc["url"] | "";
  ota.latest = latest;
  if (!latest.length() || !url.length()) {
    ota.error = "manifest needs version and url";
    ota.busy = false;
    return;
  }
  if (!newerThan(latest, otaVersion())) {
    ota.message = "up to date";
    ota.busy = false;
    return;
  }
  ota.available = true;
  if (!install) {
    ota.message = "update available";
    ota.busy = false;
    return;
  }
  ota.message = "installing " + latest;
  ota.busy = false;
  if (!otaInstall(url)) {
    ota.busy = false;
    return;
  }
  Serial.println("OTA: image written, rebooting");
  delay(500);
  ESP.restart();
}

void otaLoop() {
  if (!s_marked && millis() > 10000) {
    s_marked = true;
#ifdef CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
    esp_ota_mark_app_valid_cancel_rollback();
#endif
  }

  if (s_wantCheck) {
    s_wantCheck = false;
    bool install = s_wantInstall;
    s_wantInstall = false;
    doCheck(install);
    s_lastAuto = millis();
    return;
  }

  if (cfg.otaAuto && cfg.otaUrl[0] && wifiIsSta() && !ota.busy &&
      millis() - s_lastAuto > 6UL * 60UL * 60UL * 1000UL) {
    s_lastAuto = millis();
    doCheck(true);
  }
}
