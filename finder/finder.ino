// finder.ino - keychain finder: Wi-Fi web button or a clap, answered by the speaker.
//
// Hardware: ESP32-C3 + expansion board, MAX98357A amp + speaker, INMP441 mic.
// Wiring is in finder/README.md.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <time.h>

#include "config.h"
#include "audio.h"
#include "sounds.h"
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

static int s_batPin = -1;        // -1 = disabled
static uint16_t s_batMv = 3400;  // play the low-battery sound below this
static uint32_t s_lastLowBat = 0;
static int s_batNow = 0;

// Wake alarm
static bool s_alarmOn = false;
static uint8_t s_alarmH = 7;
static uint8_t s_alarmM = 0;
static int8_t s_tz = 1;  // UTC offset in hours
static bool s_waking = false;
static bool s_wakeHasFile = false;
static uint32_t s_wakeStart = 0;
static uint32_t s_wakeUntil = 0;
static uint32_t s_alarmDay = 0xFFFFFFFF;  // day-of-year the alarm last rang

// Answer playback: one short slice per loop pass, so the web server stays
// responsive while a sound rings.
static bool s_forceMelody = false;  // the volume test plays tones, not the file
static bool s_onceOn = false;       // play one uploaded file once
static uint8_t s_seqIndex = 0;
static int16_t s_seqLeft = 0;
static float s_melPhase = 0;

struct MelodyStep {
  uint16_t freq;  // 0 = pause
  uint16_t ms;
};
static const MelodyStep MELODY[] = {{880, 180}, {0, 90}, {1175, 180}, {0, 90}, {1568, 320}, {0, 500}};
static const uint8_t MELODY_LEN = sizeof(MELODY) / sizeof(MELODY[0]);

static void startMelody() {
  s_seqIndex = 0;
  s_seqLeft = MELODY[0].ms;
  s_melPhase = 0;
}

// Write ms milliseconds of the current melody step, keeping the phase.
static void melodySlice(int ms) {
  const MelodyStep &t = MELODY[s_seqIndex];
  int total = SAMPLE_RATE * ms / 1000;
  int16_t buf[256];
  int done = 0;
  while (done < total) {
    int n = (total - done) < 256 ? (total - done) : 256;
    for (int i = 0; i < n; i++) {
      float v = 0;
      if (t.freq) {
        v = sinf(s_melPhase) * 12000.0f;
        s_melPhase += 2.0f * (float)M_PI * t.freq / SAMPLE_RATE;
        if (s_melPhase > 2.0f * (float)M_PI) s_melPhase -= 2.0f * (float)M_PI;
      }
      buf[i] = (int16_t)audioScale((int32_t)v);
    }
    size_t written = 0;
    i2s_channel_write(s_tx, buf, n * sizeof(int16_t), &written, portMAX_DELAY);
    done += n;
  }
  s_seqLeft -= ms;
  if (s_seqLeft <= 0) {
    s_seqIndex = (uint8_t)((s_seqIndex + 1) % MELODY_LEN);
    s_seqLeft = MELODY[s_seqIndex].ms;
  }
}

static void loadPrefs() {
  prefs.begin("finder", false);
  strlcpy(s_ssid, prefs.getString("ssid", "").c_str(), sizeof(s_ssid));
  strlcpy(s_pass, prefs.getString("pass", "").c_str(), sizeof(s_pass));
  s_threshold = prefs.getUChar("thr", DEFAULT_THRESHOLD);
  s_batPin = (int8_t)prefs.getChar("batpin", -1);
  s_batMv = prefs.getUShort("batmv", 3400);
  audioSetVolume(prefs.getUChar("vol", 60));
  s_alarmOn = prefs.getBool("alarmon", false);
  s_alarmH = prefs.getUChar("alarmh", 7);
  s_alarmM = prefs.getUChar("alarmm", 0);
  s_tz = (int8_t)prefs.getChar("tz", 1);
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

static void startClock() {
  configTime((long)s_tz * 3600L, 0, "pool.ntp.org", "time.google.com");
}

static void startWifi() {
  // The device keeps its own hotspot at all times, and joins your home network
  // at the same time. That way http://192.168.4.1 always answers, and the
  // finder is also reachable on your network (and as finder.local).
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.softAP(AP_SSID, AP_PASS);
  delay(100);

  if (s_ssid[0]) {
    WiFi.begin(s_ssid, s_pass);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100);
    if (WiFi.status() == WL_CONNECTED) {
      if (MDNS.begin("finder")) MDNS.addService("http", "tcp", 80);
    }
  }
}

static bool timeReady() { return time(nullptr) > 1600000000; }

static void stopSounds() {
  s_playUntil = 0;
  s_triggered = false;
  s_forceMelody = false;
  s_onceOn = false;
  pcmClose();
  if (s_waking) {
    s_waking = false;
    Serial.println("wake: stopped");
  }
}

// One 60 ms slice of the ringing answer: the uploaded clap sound, or the melody.
static void answerStep() {
  if (!s_forceMelody && soundExists(SOUND_CLAP)) {
    if (!pcmIsOpen() && !pcmOpen(SOUND_CLAP)) { startMelody(); return; }
    if (pcmPlayChunk(SAMPLE_RATE * 60 / 1000) <= 0) pcmRewind();
    return;
  }
  int ms = s_seqLeft < 60 ? s_seqLeft : 60;
  melodySlice(ms);
}

// One 60 ms slice of a single uploaded file (the Test buttons).
static void onceStep() {
  if (!pcmIsOpen()) { s_onceOn = false; return; }
  if (pcmPlayChunk(SAMPLE_RATE * 60 / 1000) <= 0) {
    pcmClose();
    s_onceOn = false;
  }
}

// Play one uploaded file once; fall back to the melody when it is missing.
static void playOnce(const char *path) {
  stopSounds();
  if (soundExists(path) && pcmOpen(path)) {
    s_onceOn = true;
  } else {
    s_forceMelody = true;
    startMelody();
    s_playUntil = millis() + 1500;
  }
}

// Ring the answer for the given number of seconds.
static void startAnswer(uint16_t seconds) {
  stopSounds();
  s_forceMelody = false;
  startMelody();
  s_playUntil = millis() + (uint32_t)seconds * 1000UL;
}

static void lowBatterySound() {
  stopSounds();
  if (soundExists(SOUND_LOWBAT) && pcmOpen(SOUND_LOWBAT)) {
    s_onceOn = true;
  } else {
    beep(660, 200, 12000);
    silence(120);
    beep(660, 200, 12000);
  }
}

// ---- wake alarm ----
static void wakeStart() {
  stopSounds();
  s_waking = true;
  s_wakeStart = millis();
  s_wakeUntil = millis() + 5UL * 60UL * 1000UL;  // give up after 5 minutes
  s_wakeHasFile = soundExists(SOUND_WAKE) && pcmOpen(SOUND_WAKE);
  Serial.printf("wake: alarm (%s)\n", s_wakeHasFile ? "wake sound" : "built-in melody");
}

static void wakeStep() {
  static int16_t mic[128];

  if (s_wakeHasFile) {
    if (pcmPlayChunk(SAMPLE_RATE * 60 / 1000) <= 0) {  // 60 ms per pass
      pcmRewind();
      pcmPlayChunk(SAMPLE_RATE * 60 / 1000);
    }
  } else {
    beep(1200, 160, 12000);
    silence(80);  // built-in fallback, ~240 ms per pass
  }

  // A clap stops the alarm, but not during the first 2 seconds.
  if (millis() - s_wakeStart > 2000) {
    int peak = micPeak(mic, 128, 10);
    s_level = (int)((long)peak * 100 / 20000);
    if (s_level > 100) s_level = 100;
    uint32_t limit = (uint32_t)(20000L * s_threshold / 100);
    if (peak > (int)limit && millis() - s_lastTrigger > 1000) {
      s_lastTrigger = millis();
      Serial.printf("wake: clap %d, stopped\n", peak);
      stopSounds();
      return;
    }
  }

  if ((int32_t)(millis() - s_wakeUntil) >= 0) {
    Serial.println("wake: timeout");
    stopSounds();
  }
}

static void checkAlarm() {
  if (!s_alarmOn || s_waking) return;
  time_t now = time(nullptr);
  if (now < 1600000000) return;
  struct tm t;
  localtime_r(&now, &t);
  uint32_t day = (uint32_t)t.tm_yday;
  if (t.tm_hour == s_alarmH && t.tm_min == s_alarmM && s_alarmDay != day) {
    s_alarmDay = day;
    wakeStart();
  }
}

static String statusJson() {
  String j = "{";
  j += "\"name\":\"" FINDER_NAME "\",\"version\":\"" FINDER_VERSION "\"";
  j += ",\"ip\":\"" + (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("")) + "\"";
  j += ",\"rssi\":" + String(WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
  j += ",\"home\":\"" + String(s_ssid) + "\"";
  j += ",\"ap\":\"" AP_SSID "\"";
  j += ",\"level\":" + String(s_level);
  j += ",\"threshold\":" + String(s_threshold);
  j += ",\"playing\":" + String((s_playUntil > millis() || s_waking) ? "true" : "false");
  j += ",\"waking\":" + String(s_waking ? "true" : "false");
  j += ",\"triggered\":" + String(s_triggered ? "true" : "false");
  j += ",\"audio\":" + String(audioOk() ? "true" : "false");
  j += ",\"volume\":" + String(audioVolume());
  j += ",\"clapSize\":" + String((unsigned)soundSize(SOUND_CLAP));
  j += ",\"lowbatSize\":" + String((unsigned)soundSize(SOUND_LOWBAT));
  j += ",\"wakeSize\":" + String((unsigned)soundSize(SOUND_WAKE));
  j += ",\"fsUsed\":" + String((unsigned)LittleFS.usedBytes());
  j += ",\"fsTotal\":" + String((unsigned)LittleFS.totalBytes());
  j += ",\"batPin\":" + String(s_batPin);
  j += ",\"batMv\":" + String(s_batMv);
  j += ",\"batNow\":" + String(s_batNow);
  j += ",\"alarmOn\":" + String(s_alarmOn ? "true" : "false");
  j += ",\"alarmH\":" + String(s_alarmH);
  j += ",\"alarmM\":" + String(s_alarmM);
  j += ",\"tz\":" + String(s_tz);
  char clk[8] = "--:--";
  time_t now = time(nullptr);
  if (now > 1600000000) {
    struct tm t;
    localtime_r(&now, &t);
    snprintf(clk, sizeof(clk), "%02d:%02d", t.tm_hour, t.tm_min);
  }
  j += ",\"clock\":\"" + String(clk) + "\"";
  j += ",\"timeOk\":" + String(timeReady() ? "true" : "false");
  j += ",\"up\":" + String((unsigned)(millis() / 1000));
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
  startAnswer(sec);
  sendJson("{\"ok\":true}");
}

static void handleStop() {
  stopSounds();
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

static void handleVolume() {
  if (server.hasArg("value")) {
    audioSetVolume((uint8_t)constrain(server.arg("value").toInt(), 5, 100));
    prefs.begin("finder", false);
    prefs.putUChar("vol", audioVolume());
    prefs.end();
  }
  sendJson("{\"ok\":true,\"volume\":" + String(audioVolume()) + "}");
}

// Hear the current volume: the melody for two seconds, non-blocking.
static void handleVolumeTest() {
  stopSounds();
  s_forceMelody = true;
  startMelody();
  s_playUntil = millis() + 2000;
  sendJson("{\"ok\":true,\"volume\":" + String(audioVolume()) + "}");
}

static void handleAlarm() {
  if (server.hasArg("on")) s_alarmOn = server.arg("on") == "1";
  if (server.hasArg("h")) s_alarmH = (uint8_t)constrain(server.arg("h").toInt(), 0, 23);
  if (server.hasArg("m")) s_alarmM = (uint8_t)constrain(server.arg("m").toInt(), 0, 59);
  if (server.hasArg("tz")) {
    s_tz = (int8_t)constrain(server.arg("tz").toInt(), -12, 14);
    startClock();
  }
  prefs.begin("finder", false);
  prefs.putBool("alarmon", s_alarmOn);
  prefs.putUChar("alarmh", s_alarmH);
  prefs.putUChar("alarmm", s_alarmM);
  prefs.putChar("tz", s_tz);
  prefs.end();
  s_alarmDay = 0xFFFFFFFF;
  // Enabling the alarm is also the moment to start the alarm sound now, if it
  // is already past that minute today.
  sendJson("{\"ok\":true,\"alarmOn\":" + String(s_alarmOn ? "true" : "false") + "}");
}

static void handleBattery() {
  if (server.hasArg("pin")) s_batPin = (int8_t)server.arg("pin").toInt();
  if (server.hasArg("mv")) s_batMv = (uint16_t)constrain(server.arg("mv").toInt(), 500, 5000);
  prefs.begin("finder", false);
  prefs.putChar("batpin", (int8_t)s_batPin);
  prefs.putUShort("batmv", s_batMv);
  prefs.end();
  sendJson("{\"ok\":true}");
}

static void handleWifi() {
  if (!server.hasArg("ssid") || !server.arg("ssid").length()) {
    server.send(400, "application/json", "{\"error\":\"ssid missing\"}");
    return;
  }
  saveWifi(server.arg("ssid").c_str(), server.arg("pass").c_str());
  sendJson("{\"ok\":true}");
  delay(300);
  ESP.restart();
}

// Wi-Fi scan: the phone shows the list, you tap a network, then type its password.
static void handleScan() {
  int n = WiFi.scanNetworks(false, true);
  String j = "[";
  int shown = 0;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (!ssid.length()) continue;  // hidden or duplicate entry
    bool dup = false;
    for (int k = 0; k < i; k++) {
      if (WiFi.SSID(k) == ssid) { dup = true; break; }
    }
    if (dup) continue;
    ssid.replace("\\", "\\\\");
    ssid.replace("\"", "\\\"");
    if (shown++) j += ",";
    j += "{\"ssid\":\"" + ssid + "\",\"rssi\":" + String(WiFi.RSSI(i)) +
         ",\"enc\":" + String(WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "false" : "true") + "}";
  }
  j += "]";
  WiFi.scanDelete();
  sendJson(j);
}

static void handleForget() {
  prefs.begin("finder", false);
  prefs.remove("ssid");
  prefs.remove("pass");
  prefs.end();
  sendJson("{\"ok\":true}");
  delay(300);
  ESP.restart();
}

// ---- sound upload (multipart, streamed to LittleFS) ----
static const char *s_uploadPath = SOUND_CLAP;

static const char *pathForUri() {
  if (server.uri().endsWith("/lowbat")) return SOUND_LOWBAT;
  if (server.uri().endsWith("/wake")) return SOUND_WAKE;
  return SOUND_CLAP;
}

static void uploadStart() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    s_uploadPath = pathForUri();
    if (s_uploadFile) s_uploadFile.close();
    s_uploadFile = LittleFS.open(s_uploadPath, "w");
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (s_uploadFile) s_uploadFile.write(up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END) {
    if (s_uploadFile) s_uploadFile.close();
  }
}

static void uploadDone() {
  bool ok = soundExists(s_uploadPath) && soundSize(s_uploadPath) > 0;
  sendJson(ok ? "{\"ok\":true,\"size\":" + String((unsigned)soundSize(s_uploadPath)) + "}"
              : String("{\"error\":\"upload failed\"}"));
}

static void handleSoundTest() {
  const char *path = pathForUri();
  if (!soundExists(path)) {
    sendJson("{\"error\":\"no sound uploaded\"}");
    return;
  }
  playOnce(path);
  sendJson("{\"ok\":true}");
}

static void handleSoundClear() {
  LittleFS.remove(pathForUri());
  sendJson("{\"ok\":true}");
}

static void handleSerial() {
  while (Serial.available()) {
    int c = Serial.read();
    switch (c) {
      case 'f': case 'F':
        startAnswer(DEFAULT_SECONDS);
        Serial.println("find: melody");
        break;
      case 't': case 'T':
        beep(1000, 2000, 12000);
        Serial.println("test: tone");
        break;
      case 'c': case 'C':
        Serial.println("test: clap sound");
        playOnce(SOUND_CLAP);
        break;
      case 'b': case 'B':
        Serial.println("test: low battery sound");
        lowBatterySound();
        break;
      case 'w': case 'W':
        wakeStart();
        break;
      case 's': case 'S':
        stopSounds();
        Serial.println("stop");
        break;
      case '+':
        audioSetVolume(audioVolume() + 10);
        Serial.printf("volume %u\n", audioVolume());
        break;
      case '-':
        audioSetVolume(audioVolume() - 10);
        Serial.printf("volume %u\n", audioVolume());
        break;
      default:
        break;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n%s %s\n", FINDER_NAME, FINDER_VERSION);

  loadPrefs();
  if (!soundBegin()) Serial.println("sounds: LittleFS mount failed");
  if (!audioBegin()) Serial.println("audio: I2S init failed");

  startWifi();
  if (WiFi.status() == WL_CONNECTED) startClock();
  Serial.printf("Wi-Fi: %s\n", WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : AP_SSID);

  server.on("/", handleRoot);
  server.on("/api/status", HTTP_GET, []() { sendJson(statusJson()); });
  server.on("/api/find", HTTP_POST, handleFind);
  server.on("/api/stop", HTTP_POST, handleStop);
  server.on("/api/threshold", HTTP_POST, handleThreshold);
  server.on("/api/volume", HTTP_POST, handleVolume);
  server.on("/api/test/volume", HTTP_POST, handleVolumeTest);
  server.on("/api/alarm", HTTP_POST, handleAlarm);
  server.on("/api/battery", HTTP_POST, handleBattery);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/forget", HTTP_POST, handleForget);
  server.on("/api/sound/clap", HTTP_POST, uploadDone, uploadStart);
  server.on("/api/sound/lowbat", HTTP_POST, uploadDone, uploadStart);
  server.on("/api/sound/wake", HTTP_POST, uploadDone, uploadStart);
  server.on("/api/test/clap", HTTP_POST, handleSoundTest);
  server.on("/api/test/lowbat", HTTP_POST, handleSoundTest);
  server.on("/api/test/wake", HTTP_POST, handleSoundTest);
  server.on("/api/clear/clap", HTTP_POST, handleSoundClear);
  server.on("/api/clear/lowbat", HTTP_POST, handleSoundClear);
  server.on("/api/clear/wake", HTTP_POST, handleSoundClear);
  server.onNotFound([]() { server.send(404, "application/json", "{\"error\":\"not found\"}"); });
  server.begin();

  beep(1200, 120, 12000);  // boot chirp confirms the speaker
}

void loop() {
  server.handleClient();
  handleSerial();

  if (s_waking) {
    wakeStep();
    return;
  }

  if (s_onceOn) {
    onceStep();
    return;
  }

  if (s_playUntil > millis()) {
    answerStep();
    return;
  }

  checkAlarm();

  // Battery check every 30 s
  static uint32_t lastBat = 0;
  if (s_batPin >= 0 && millis() - lastBat > 30000UL) {
    lastBat = millis();
    s_batNow = (int)analogReadMilliVolts((uint8_t)s_batPin);
    if (s_batNow > 0 && s_batNow < (int)s_batMv && millis() - s_lastLowBat > 30UL * 60UL * 1000UL) {
      s_lastLowBat = millis();
      Serial.printf("battery low: %d mV\n", s_batNow);
      lowBatterySound();
    }
  }

  // Listen for a clap
  static int16_t buf[256];
  int peak = micPeak(buf, 256, 20);
  s_level = (int)((long)peak * 100 / 20000);
  if (s_level > 100) s_level = 100;

  uint32_t limit = (uint32_t)(20000L * s_threshold / 100);
  if (peak > (int)limit && millis() - s_lastTrigger > 3000) {
    s_lastTrigger = millis();
    startAnswer(DEFAULT_SECONDS);
    s_triggered = true;
    Serial.printf("clap: peak %d, threshold %u\n", peak, (unsigned)limit);
  }
}
