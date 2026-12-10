#include "store.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <ArduinoJson.h>

Settings cfg;

static Preferences prefs;

const char *gameName(uint8_t type) {
  switch (type) {
    case GAME_DIPLOMACY: return "Diplomacy";
    case GAME_ECLIPSE: return "Eclipse";
    default: return "Settlers";
  }
}

static int s_order[MAX_PLAYERS];

void orderPlayers() {
  for (int i = 0; i < cfg.nplayers; i++) s_order[i] = i;
  for (int i = 0; i < cfg.nplayers; i++) {
    for (int j = i + 1; j < cfg.nplayers; j++) {
      if (cfg.players[s_order[j]].score > cfg.players[s_order[i]].score) {
        int t = s_order[i];
        s_order[i] = s_order[j];
        s_order[j] = t;
      }
    }
  }
}

int orderIndex(int i) {
  if (i < 0 || i >= cfg.nplayers) return 0;
  return s_order[i];
}

void gamePreset(uint8_t type) {
  static const char *dip[MAX_PLAYERS] = {"Austria", "England", "France", "Germany",
                                         "Italy", "Russia", "Turkey"};
  static const char *set[MAX_PLAYERS] = {"Red", "Blue", "White", "Orange", "", "", ""};
  static const char *ecl[MAX_PLAYERS] = {"Terran", "Mechanema", "Hydran", "Planta",
                                         "Descendants", "Orion", ""};
  const char **names = (type == GAME_DIPLOMACY) ? dip : (type == GAME_SETTLERS ? set : ecl);
  const int counts[3] = {7, 6, 4};
  cfg.game = type;
  cfg.round = 1;
  cfg.nplayers = counts[type];
  for (int i = 0; i < MAX_PLAYERS; i++) {
    strlcpy(cfg.players[i].name, names[i], sizeof(cfg.players[i].name));
    cfg.players[i].score = 0;
  }
}

void settingsLoad() {
  prefs.begin("epaper", false);
  strlcpy(cfg.wifiSsid, prefs.getString("ssid", "").c_str(), sizeof(cfg.wifiSsid));
  strlcpy(cfg.wifiPass, prefs.getString("pass", "").c_str(), sizeof(cfg.wifiPass));
  strlcpy(cfg.hostname, prefs.getString("host", HOSTNAME_DEFAULT).c_str(), sizeof(cfg.hostname));
  cfg.showIp = prefs.getBool("showIp", true);
  cfg.mode = prefs.getUChar("mode", 0);
  cfg.interval = prefs.getUShort("interval", 30);
  cfg.playing = prefs.getBool("playing", false);

  cfg.screen = prefs.getUChar("screen", SCREEN_PICTURE);
  cfg.rotation = prefs.getUChar("rot", 0) & 3;
  cfg.rstPin = prefs.getUChar("rst", EPD_RST);
  cfg.sckPin = prefs.getUChar("sck", EPD_SCK);
  cfg.mosiPin = prefs.getUChar("mosi", EPD_MOSI);
  cfg.csPin = prefs.getUChar("cs", EPD_CS);
  cfg.dcPin = prefs.getUChar("dc", EPD_DC);
  cfg.busyPin = prefs.getUChar("busy", EPD_BUSY);

  // A build with a different panel profile adopts that profile's pins once.
  uint8_t prof = prefs.getUChar("profile", 255);
  if (prof != PANEL_PROFILE) {
    cfg.sckPin = EPD_SCK;
    cfg.mosiPin = EPD_MOSI;
    cfg.csPin = EPD_CS;
    cfg.dcPin = EPD_DC;
    cfg.rstPin = EPD_RST;
    cfg.busyPin = EPD_BUSY;
    prefs.putUChar("profile", PANEL_PROFILE);
  }
  strlcpy(cfg.place, prefs.getString("place", "").c_str(), sizeof(cfg.place));
  cfg.lat = prefs.getFloat("lat", 0.0f);
  cfg.lon = prefs.getFloat("lon", 0.0f);
  strlcpy(cfg.tz, prefs.getString("tz", "CET-1CEST,M3.5.0,M10.5.0/3").c_str(), sizeof(cfg.tz));

  strlcpy(cfg.otaUrl, prefs.getString("otaUrl", "").c_str(), sizeof(cfg.otaUrl));
  cfg.otaAuto = prefs.getBool("otaAuto", true);

  cfg.game = prefs.getUChar("game", GAME_SETTLERS);
  cfg.round = prefs.getUShort("round", 1);
  cfg.nplayers = prefs.getUChar("np", 0);

  String pj = prefs.getString("players", "");
  bool loaded = false;
  if (cfg.nplayers > 0 && cfg.nplayers <= MAX_PLAYERS && pj.length()) {
    JsonDocument doc;
    if (deserializeJson(doc, pj) == DeserializationError::Ok) {
      JsonArray arr = doc.as<JsonArray>();
      int i = 0;
      for (JsonObject o : arr) {
        if (i >= MAX_PLAYERS) break;
        strlcpy(cfg.players[i].name, (const char *)(o["n"] | ""), sizeof(cfg.players[i].name));
        cfg.players[i].score = o["s"] | 0;
        i++;
      }
      loaded = (i > 0);
    }
  }
  if (!loaded) gamePreset(cfg.game);

  if (cfg.interval < MIN_INTERVAL) cfg.interval = MIN_INTERVAL;
  if (cfg.rotation > 3) cfg.rotation = 0;
}

void settingsSave() {
  prefs.putString("ssid", cfg.wifiSsid);
  prefs.putString("pass", cfg.wifiPass);
  prefs.putString("host", cfg.hostname);
  prefs.putBool("showIp", cfg.showIp);
  prefs.putUChar("mode", cfg.mode);
  prefs.putUShort("interval", cfg.interval);
  prefs.putBool("playing", cfg.playing);

  prefs.putUChar("screen", cfg.screen);
  prefs.putUChar("rot", cfg.rotation);
  prefs.putUChar("rst", cfg.rstPin);
  prefs.putUChar("profile", PANEL_PROFILE);
  prefs.putUChar("sck", cfg.sckPin);
  prefs.putUChar("mosi", cfg.mosiPin);
  prefs.putUChar("cs", cfg.csPin);
  prefs.putUChar("dc", cfg.dcPin);
  prefs.putUChar("busy", cfg.busyPin);
  prefs.putString("place", cfg.place);
  prefs.putFloat("lat", cfg.lat);
  prefs.putFloat("lon", cfg.lon);
  prefs.putString("tz", cfg.tz);

  prefs.putString("otaUrl", cfg.otaUrl);
  prefs.putBool("otaAuto", cfg.otaAuto);

  prefs.putUChar("game", cfg.game);
  prefs.putUShort("round", cfg.round);
  prefs.putUChar("np", cfg.nplayers);
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < cfg.nplayers; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["n"] = cfg.players[i].name;
    o["s"] = cfg.players[i].score;
  }
  String out;
  serializeJson(doc, out);
  prefs.putString("players", out);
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
  while (n < MAX_FRAMES && LittleFS.exists(framePath(n))) n++;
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
  if (index < 0 || index >= frameCapacity()) return false;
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

int frameCapacity() {
  size_t total = LittleFS.totalBytes();
  if (total < 65536) return 8;
  int cap = (int)((total - 32768) / FRAME_BYTES);
  if (cap > MAX_FRAMES) cap = MAX_FRAMES;
  return cap < 4 ? 4 : cap;
}

size_t storeUsed() { return LittleFS.usedBytes(); }
size_t storeTotal() { return LittleFS.totalBytes(); }
