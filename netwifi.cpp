#include "netwifi.h"
#include "store.h"
#include <WiFi.h>
#include <ESPmDNS.h>

static bool s_sta = false;
static bool s_ap = false;

static bool connectSta(uint32_t timeoutMs) {
  if (cfg.wifiSsid[0] == '\0') return false;
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // lower latency for HTTP uploads
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(cfg.hostname);
  Serial.printf("Wi-Fi: joining \"%s\"\n", cfg.wifiSsid);
  WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) {
    delay(100);
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("Wi-Fi: join failed (status %d)\n", (int)WiFi.status());
    return false;
  }
  Serial.printf("Wi-Fi: joined, IP %s\n", WiFi.localIP().toString().c_str());
  s_sta = true;
  s_ap = false;
  MDNS.end();
  MDNS.begin(cfg.hostname);
  MDNS.addService("http", "tcp", 80);
  return true;
}

static void startAp() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID_DEFAULT, AP_PASS_DEFAULT);
  s_sta = false;
  s_ap = true;
  MDNS.end();
  MDNS.begin(cfg.hostname);
  MDNS.addService("http", "tcp", 80);
}

void wifiStart() {
  s_sta = s_ap = false;
  if (cfg.mode == MODE_BLE) {
    WiFi.mode(WIFI_OFF);
    return;
  }
  if (!connectSta(20000)) startAp();
}

void wifiStartAp() {
  s_sta = false;
  s_ap = false;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID_DEFAULT, AP_PASS_DEFAULT);
  s_ap = true;
  MDNS.end();
  MDNS.begin(cfg.hostname);
  MDNS.addService("http", "tcp", 80);
}

void wifiStop() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  MDNS.end();
  s_sta = s_ap = false;
}


void wifiReconnect() {
  wifiStop();
  delay(100);
  if (!connectSta(20000)) startAp();
}

bool wifiIsSta() { return s_sta && WiFi.status() == WL_CONNECTED; }
bool wifiIsAp() { return s_ap; }

String wifiIp() {
  if (wifiIsSta()) return WiFi.localIP().toString();
  if (s_ap) return WiFi.softAPIP().toString();
  return String("");
}

int wifiRssi() { return wifiIsSta() ? WiFi.RSSI() : 0; }

bool wifiSetCredentials(const char *ssid, const char *pass) {
  if (!ssid || !ssid[0]) return false;
  strlcpy(cfg.wifiSsid, ssid, sizeof(cfg.wifiSsid));
  strlcpy(cfg.wifiPass, pass ? pass : "", sizeof(cfg.wifiPass));
  cfg.mode = MODE_WIFI;
  settingsSave();
  wifiReconnect();
  return wifiIsSta();
}
