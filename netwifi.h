// netwifi.h - Wi-Fi station with access-point fallback, or radio off
#pragma once
#include <Arduino.h>

void wifiStart();        // apply the saved settings (blocking, up to 20 s)
void wifiStop();         // radio off (Bluetooth-only mode)
void wifiReconnect();
void wifiStartAp();      // temporary setup access point    // retry station, fall back to AP
bool wifiIsSta();
bool wifiIsAp();
String wifiIp();
int wifiRssi();
bool wifiSetCredentials(const char *ssid, const char *pass);  // saves and reconnects
