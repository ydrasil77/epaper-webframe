// store.h - settings (NVS), frames (LittleFS) and the game scoreboard
#pragma once
#include <Arduino.h>
#include "config.h"

enum TransportMode : uint8_t { MODE_WIFI = 0, MODE_BLE = 1 };

enum ScreenMode : uint8_t {
  SCREEN_PICTURE = 0,
  SCREEN_TABLE = 1,
  SCREEN_GAME = 2,
  SCREEN_SETTINGS = 3,
};

enum GameType : uint8_t {
  GAME_DIPLOMACY = 0,
  GAME_ECLIPSE = 1,
  GAME_SETTLERS = 2,
};

#define MAX_PLAYERS 7

struct Player {
  char name[20];
  int16_t score;
};

struct Settings {
  char wifiSsid[33];
  char wifiPass[65];
  char hostname[33];
  bool showIp;
  uint8_t mode;      // 0 = Wi-Fi (with AP fallback), 1 = Bluetooth only
  uint16_t interval;
  bool playing;

  uint8_t screen;    // ScreenMode
  uint8_t rotation;  // 0..3
  uint8_t rstPin;    // panel reset GPIO
  uint8_t sckPin, mosiPin, csPin, dcPin, busyPin;  // panel bus pins
  char place[33];
  float lat;
  float lon;
  char tz[48];

  char otaUrl[160];  // manifest URL (version.json)
  bool otaAuto;

  uint8_t game;      // GameType
  uint16_t round;
  uint8_t nplayers;
  Player players[MAX_PLAYERS];
};

extern Settings cfg;

void settingsLoad();
void settingsSave();

void gamePreset(uint8_t type);
void orderPlayers();
int orderIndex(int i);
const char *gameName(uint8_t type);

bool storeBegin();
int frameCount();
bool frameRead(int index, uint8_t *buf);
bool frameWrite(int index, const uint8_t *buf);
bool frameDeleteAll();

int frameCapacity();
size_t storeUsed();
size_t storeTotal();
