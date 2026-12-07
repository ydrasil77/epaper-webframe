// ota.h - firmware update over the air (manifest + HTTPS download, or web upload)
#pragma once
#include <Arduino.h>

struct OtaState {
  bool busy;
  bool available;      // a newer version exists
  String latest;
  String error;
  String message;
  uint32_t lastCheck;  // millis of the last attempt
  int progress;        // bytes written in the current download
  String target;       // OTA partition label
  int targetSize;      // OTA partition size
};

extern OtaState ota;

void otaBegin();               // mark the running image valid (rollback support)
void otaLoop();                // auto check + queued work
void otaRequestCheck(bool install);
void otaSetUrl(const String &url);
bool otaInstall(const String &url);   // blocking; reboots on success
bool otaWriteBegin();                 // for the web upload path
bool otaWriteChunk(const uint8_t *d, size_t n);
bool otaWriteEnd();
String otaVersion();
