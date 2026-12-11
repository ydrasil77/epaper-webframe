// finder.ino - keychain finder: Wi-Fi web button or a clap, answered by the speaker.
//
// Hardware: ESP32-C3 + expansion board, MAX98357A amp + speaker, INMP441 mic.
// Wiring is in finder/README.md.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>

#include "config.h"
#include "audio.h"
#include "page.h"

WebServer server(80);
Preferences prefs;

static char s_ssid[33] = "";
static char s_pass[65] = "";
static uint8_t s_threshold = DEFAULT_THRESHOLD;
static uint32_t s_playUntil = 0;
static uint32_t s_lastTrigger = 0;
static int s_level = 0;
static bool s_triggered = false;

static void loadPrefs() {
  prefs.begin("finder", false);
  strlcpy(s_ssid, prefs.getString("ssid", "").c_str(), sizeof(s_ssid));
  strlcpy(s_pass, prefs.getString("pass", "").c_str(), sizeof(s_pass));
  s_threshold = prefs.getUChar("thr", DEFAULT_THRESHOLD);
  prefs.end();
}

static void saveWifi(const char *ssid, const char *pass) {
  prefs.begin("finder", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
  strlcpy(s_ssid, ssid, sizeof(s_ssid));
  strlcpy(s_pass, pass, sizeof(s_pass));
}

static void startWifi() {
  if (s_ssid[0]) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(s_ssid, s_pass);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100);
    if (WiFi.status() == WL_CONNECTED) return;
  }
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
}

static String statusJson() {
  String j = "{";
  j += "\"name\":\"" FINDER_NAME "\",\"version\":\"" FINDER_VERSION "\"";
  j += ",\"ip\":\"" + (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("")) + "\"";
  j += ",\"rssi\":" + String(WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
  j += ",\"level\":" + String(s_level);
  j += ",\"threshold\":" + String(s_threshold);
  j += ",\"playing\":" + String(s_playUntil > millis() ? "true" : "false");
  j += ",\"triggered\":" + String(s_triggered ? "true" : "false");
  j += ",\"audio\":" + String(audioOk() ? "true" : "false");
  j += "}";
  return j;
}

static void sendJson(const String &j) { server.send(200, "application/json", j); }

static void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", FINDER_PAGE);
}

static void handleFind() {
  uint16_t sec = server.hasArg("seconds") ? (uint16_t)server.arg("seconds").toInt() : DEFAULT_SECONDS;
  if (sec < 1) sec = 1;
  if (sec > 60) sec = 60;
  s_playUntil = millis() + (uint32_t)sec * 1000UL;
  sendJson("{\"ok\":true}");
}

static void handleThreshold() {
  if (server.hasArg("value")) {
    s_threshold = (uint8_t)constrain(server.arg("value").toInt(), 5, 99);
    prefs.begin("finder", false);
    prefs.putUChar("thr", s_threshold);
    prefs.end();
  }
  sendJson("{\"ok\":true,\"threshold\":" + String(s_threshold) + "}");
}

static void handleWifi() {
  if (!server.hasArg("ssid") || !server.arg("ssid").length()) {
    server.send(400, "application/json", "{\"error\":\"ssid missing\"}");
    return;
  }
  saveWifi(server.arg("ssid").c_str(), server.arg("pass").c_str());
  sendJson("{\"ok\":true}");
  delay(200);
  ESP.restart();
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n%s %s\n", FINDER_NAME, FINDER_VERSION);

  loadPrefs();
  if (!audioBegin()) Serial.println("audio: I2S init failed");

  startWifi();
  Serial.printf("Wi-Fi: %s\n", WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : AP_SSID);

  server.on("/", handleRoot);
  server.on("/api/status", HTTP_GET, []() { sendJson(statusJson()); });
  server.on("/api/find", HTTP_POST, handleFind);
  server.on("/api/threshold", HTTP_POST, handleThreshold);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.onNotFound([]() { server.send(404, "application/json", "{\"error\":\"not found\"}"); });
  server.begin();

  // A short chirp at boot tells you the speaker works.
  beep(1200, 120, 20000);
}

void loop() {
  server.handleClient();

  // USB test trigger: send 'f' on the serial port to start the melody.
  while (Serial.available()) {
    int c = Serial.read();
    if (c == 'f' || c == 'F') {
      s_playUntil = millis() + (uint32_t)DEFAULT_SECONDS * 1000UL;
      Serial.println("find: melody");
    } else if (c == 't' || c == 'T') {
      Serial.println("test: 1 kHz tone");
      beep(1000, 2000, 12000);
      Serial.println("test: done");
    }
  }

  if (s_playUntil > millis()) {
    s_triggered = false;
    playFind(1);  // one melody cycle per pass; the loop keeps serving the page
    return;
  }

  // Listen for a clap: a loud peak after a quiet moment.
  static int16_t buf[256];
  int peak = micPeak(buf, 256, 20);
  s_level = (int)((long)peak * 100 / 20000);
  if (s_level > 100) s_level = 100;

  uint32_t limit = (uint32_t)(20000L * s_threshold / 100);
  bool loud = peak > (int)limit;
  if (loud && millis() - s_lastTrigger > 3000) {
    s_lastTrigger = millis();
    s_triggered = true;
    s_playUntil = millis() + (uint32_t)DEFAULT_SECONDS * 1000UL;
    Serial.printf("clap: peak %d, threshold %u\n", peak, (unsigned)limit);
  }
}
