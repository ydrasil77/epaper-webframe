// ble_epaper.h - BLE provisioning and picture transfer
#pragma once
#include <Arduino.h>

void bleBegin();
void bleSendJson(const String &json);
void bleScanAndReport();
bool bleIsConnected();
