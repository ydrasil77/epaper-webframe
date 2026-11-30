#include "store.h"
#include <LittleFS.h>
#include <Preferences.h>

Settings cfg;

static Preferences prefs;

void settingsLoad() {
  prefs.begin("epaper", false);
  strlcpy(cfg.wifiSsid, prefs.getString("ssid", "").c_str(), sizeof(cfg.wifiSsid));
  strlcpy(cfg.wifiPass, prefs.getString("pass", "").c_str(), sizeof(cfg.wifiPass));
  strlcpy(cfg.hostname, prefs.getString("host", HOSTNAME_DEFAULT).c_str(), sizeof(cfg.hostname));
  cfg.showIp = prefs.getBool("showIp", true);
  cfg.mode = prefs.getUChar("mode", MODE_WIFI);
  cfg.interval = prefs.getUShort("interval", 30);
  cfg.playing = prefs.getBool("playing", false);
  if (cfg.interval < MIN_INTERVAL) cfg.interval = MIN_INTERVAL;
}

void settingsSave() {
  prefs.putString("ssid", cfg.wifiSsid);
  prefs.putString("pass", cfg.wifiPass);
  prefs.putString("host", cfg.hostname);
  prefs.putBool("showIp", cfg.showIp);
  prefs.putUChar("mode", cfg.mode);
  prefs.putUShort("interval", cfg.interval);
  prefs.putBool("playing", cfg.playing);
}

bool storeBegin() {
  if (!LittleFS.begin(true)) return false;
  if (!LittleFS.exists("/f")) LittleFS.mkdir("/f");
  return true;
}

static String framePath(int index) {
  char p[24];
  snprintf(p, sizeof(p), "/f/%03d.bin", index);
  return String(p);
}

int frameCount() {
  int n = 0;
  char probe[4];
  while (n < MAX_FRAMES && LittleFS.exists(framePath(n))) n++;
  (void)probe;
  return n;
}

bool frameRead(int index, uint8_t *buf) {
  File f = LittleFS.open(framePath(index), "r");
  if (!f) return false;
  size_t got = f.read(buf, FRAME_BYTES);
  f.close();
  return got == FRAME_BYTES;
}

bool frameWrite(int index, const uint8_t *buf) {
  if (index < 0 || index >= MAX_FRAMES) return false;
  File f = LittleFS.open(framePath(index), "w");
  if (!f) return false;
  size_t put = f.write(buf, FRAME_BYTES);
  f.close();
  return put == FRAME_BYTES;
}

bool frameDeleteAll() {
  File dir = LittleFS.open("/f");
  if (!dir) return true;
  File f = dir.openNextFile();
  while (f) {
    String p = f.path();
    f.close();
    LittleFS.remove(p);
    f = dir.openNextFile();
  }
  return true;
}

size_t storeUsed() {
  return LittleFS.usedBytes();
}

size_t storeTotal() {
  return LittleFS.totalBytes();
}
