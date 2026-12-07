#include "screens.h"
#include "config.h"
#include "store.h"
#include "epd.h"
#include "app.h"
#include "netwifi.h"
#include "weather.h"

#include <Adafruit_GFX.h>
#include <time.h>

static bool s_dirty = true;
// Canvases are allocated once at boot, before Wi-Fi and Bluetooth take the
// heap. Allocating them inside a draw fails on the C3 (~7 KB free later) and
// a null buffer would crash the firmware.
static GFXcanvas1 *s_landB = nullptr;
static GFXcanvas1 *s_landR = nullptr;
static GFXcanvas1 *s_portB = nullptr;
static GFXcanvas1 *s_portR = nullptr;
static uint32_t s_lastDraw = 0;
static uint32_t s_lastWeather = 0;

#define FOOTER_H 12

bool screensDirty() { return s_dirty; }

void screensBegin() {
  s_dirty = true;
  s_lastDraw = 0;
  s_lastWeather = 0;
  if (!s_landB) s_landB = new GFXcanvas1(EPD_W, EPD_H);
  if (!s_landR) s_landR = new GFXcanvas1(EPD_W, EPD_H);
  if (!s_portB) s_portB = new GFXcanvas1(EPD_H, EPD_W);
  if (!s_portR) s_portR = new GFXcanvas1(EPD_H, EPD_W);
  Serial.printf("screens: canvases %p %p %p %p heap=%u\n", s_landB, s_landR, s_portB, s_portR,
                (unsigned)ESP.getFreeHeap());
}

void screensRequest() { s_dirty = true; }

uint32_t screensLastDraw() { return s_lastDraw; }

static bool landscape() { return (cfg.rotation & 1) == 0; }

static int canvasW() { return landscape() ? EPD_W : EPD_H; }
static int canvasH() { return landscape() ? EPD_H : EPD_W; }

static String footerText() {
  String s;
  if (wifiIsSta()) {
    s = "IP " + wifiIp();
  } else if (wifiIsAp()) {
    s = "AP " + wifiIp() + "  " + AP_SSID_DEFAULT;
  } else {
    s = "no network";
  }
  return s;
}

static void drawFooter(GFXcanvas1 &c, int w, int h) {
  int y = h - FOOTER_H;
  c.fillRect(0, y, w, FOOTER_H, 0);
  c.drawFastHLine(0, y, w, 1);
  c.setTextSize(1);
  c.setTextColor(1);
  c.setCursor(2, y + 3);
  c.print(footerText());
  const char *right = "";
  switch (cfg.screen) {
    case SCREEN_TABLE: right = "TABLE"; break;
    case SCREEN_GAME: right = gameName(cfg.game); break;
    case SCREEN_SETTINGS: right = "SETUP"; break;
    default: right = "PICTURE"; break;
  }
  int rw = strlen(right) * 6;
  c.setCursor(w - rw - 2, y + 3);
  c.print(right);
}

static const char *weekday(int d) {
  static const char *n[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  return (d >= 0 && d < 7) ? n[d] : "---";
}

static const char *monthName(int m) {
  static const char *n[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  return (m >= 0 && m < 12) ? n[m] : "---";
}

// ---------------------------------------------------------------- picture
static void drawPicture(GFXcanvas1 &black, GFXcanvas1 &red) {
  int w = canvasW(), h = canvasH();
  black.fillScreen(0);
  red.fillScreen(0);
  if (!app.frame) return;

  if (landscape()) {
    memcpy(black.getBuffer(), app.frame, FRAME_PLANE_BYTES);
    memcpy(red.getBuffer(), app.frame + FRAME_PLANE_BYTES, FRAME_PLANE_BYTES);
  } else {
    // rotate 296x128 into 128x296
    uint8_t *bb = black.getBuffer();
    uint8_t *rb = red.getBuffer();
    int rowB = (w + 7) / 8;
    for (int y = 0; y < EPD_H; y++) {
      for (int x = 0; x < EPD_W; x++) {
        int m = 0x80 >> (x & 7);
        int px = EPD_H - 1 - y;
        int py = x;
        if (cfg.rotation == 3) { px = EPD_H - 1 - px; py = EPD_W - 1 - py; }
        int idx = py * rowB + (px >> 3);
        int bit = 0x80 >> (px & 7);
        if (app.frame[y * FRAME_ROW_BYTES + (x >> 3)] & m) bb[idx] |= bit;
        if (app.frame[FRAME_PLANE_BYTES + y * FRAME_ROW_BYTES + (x >> 3)] & m) rb[idx] |= bit;
      }
    }
  }
  drawFooter(black, w, h);
}

// ---------------------------------------------------------------- table
static void drawTable(GFXcanvas1 &black, GFXcanvas1 &red) {
  int w = canvasW(), h = canvasH();
  black.fillScreen(0);
  red.fillScreen(0);
  black.setTextColor(1);

  time_t now = time(nullptr);
  struct tm tm;
  localtime_r(&now, &tm);
  char buf[64];

  if (landscape()) {
    black.setTextSize(3);
    black.setCursor(4, 2);
    snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
    black.print(buf);

    black.setTextSize(1);
    black.setCursor(96, 6);
    snprintf(buf, sizeof(buf), "%s %02d %s", weekday(tm.tm_wday), tm.tm_mday, monthName(tm.tm_mon));
    black.print(buf);
    black.setCursor(96, 18);
    black.print(cfg.place[0] ? cfg.place : "set location");

    if (weather.valid) {
      black.setTextSize(2);
      black.setCursor(4, 34);
      snprintf(buf, sizeof(buf), "%.1f C  %s", weather.temp, weatherText(weather.code));
      black.print(buf);
      black.setTextSize(1);
      black.setCursor(4, 56);
      snprintf(buf, sizeof(buf), "min %.0f  max %.0f", weather.tmin, weather.tmax);
      black.print(buf);
      black.setCursor(4, 68);
      snprintf(buf, sizeof(buf), "wind %.0f km/h  rain %d%%", weather.wind, weather.precip);
      black.print(buf);
    } else {
      black.setTextSize(2);
      black.setCursor(4, 34);
      black.print("no weather");
      black.setTextSize(1);
      black.setCursor(4, 56);
      black.print("set a location in the web menu");
    }

    red.setTextSize(1);
    red.setCursor(w - 80, 40);
    red.print("TABLE STAND");
  } else {
    black.setTextSize(3);
    snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
    int tw = strlen(buf) * 18;
    black.setCursor((w - tw) / 2, 8);
    black.print(buf);

    black.setTextSize(1);
    snprintf(buf, sizeof(buf), "%s %02d %s", weekday(tm.tm_wday), tm.tm_mday, monthName(tm.tm_mon));
    tw = strlen(buf) * 6;
    black.setCursor((w - tw) / 2, 42);
    black.print(buf);

    if (weather.valid) {
      black.setTextSize(3);
      snprintf(buf, sizeof(buf), "%.1fC", weather.temp);
      tw = strlen(buf) * 18;
      black.setCursor((w - tw) / 2, 66);
      black.print(buf);
      black.setTextSize(1);
      tw = strlen(weatherText(weather.code)) * 6;
      black.setCursor((w - tw) / 2, 98);
      black.print(weatherText(weather.code));
      snprintf(buf, sizeof(buf), "min %.0f  max %.0f", weather.tmin, weather.tmax);
      tw = strlen(buf) * 6;
      black.setCursor((w - tw) / 2, 112);
      black.print(buf);
      snprintf(buf, sizeof(buf), "wind %.0f km/h", weather.wind);
      tw = strlen(buf) * 6;
      black.setCursor((w - tw) / 2, 124);
      black.print(buf);
      snprintf(buf, sizeof(buf), "rain %d%%", weather.precip);
      tw = strlen(buf) * 6;
      black.setCursor((w - tw) / 2, 136);
      black.print(buf);
    } else {
      black.setTextSize(2);
      black.setCursor(10, 80);
      black.print("no weather");
    }

    black.setTextSize(1);
    const char *place = cfg.place[0] ? cfg.place : "set location";
    tw = strlen(place) * 6;
    black.setCursor((w - tw) / 2, 170);
    black.print(place);
  }
  drawFooter(black, w, h);
}

// ---------------------------------------------------------------- game
static void drawGame(GFXcanvas1 &black, GFXcanvas1 &red) {
  int w = canvasW(), h = canvasH();
  black.fillScreen(0);
  red.fillScreen(0);
  black.setTextColor(1);

  orderPlayers();

  int n = cfg.nplayers;
  char buf[48];

  if (landscape()) {
    black.setTextSize(2);
    black.setCursor(4, 2);
    snprintf(buf, sizeof(buf), "%s", gameName(cfg.game));
    black.print(buf);
    black.setTextSize(1);
    black.setCursor(w - 70, 6);
    snprintf(buf, sizeof(buf), "round %u", cfg.round);
    black.print(buf);

    int rows = n > 6 ? 6 : n;
    int y0 = 22;
    int step = 15;
    for (int i = 0; i < rows; i++) {
      Player &p = cfg.players[orderIndex(i)];
      int y = y0 + i * step;
      black.setTextSize(1);
      black.setCursor(4, y + 3);
      black.print(p.name);
      snprintf(buf, sizeof(buf), "%d", (int)p.score);
      black.setTextSize(2);
      black.setCursor(w - 8 - (int)strlen(buf) * 12, y);
      black.print(buf);
      if (i == 0) {  // leader
        red.setTextSize(1);
        red.setCursor(4, y + 11);
        red.print("leader");
      }
    }
  } else {
    black.setTextSize(2);
    black.setCursor(4, 4);
    black.print(gameName(cfg.game));
    black.setTextSize(1);
    black.setCursor(4, 26);
    snprintf(buf, sizeof(buf), "round %u", cfg.round);
    black.print(buf);

    int rows = n > 7 ? 7 : n;
    int y0 = 44;
    int step = 18;
    for (int i = 0; i < rows; i++) {
      Player &p = cfg.players[orderIndex(i)];
      int y = y0 + i * step;
      black.setTextSize(1);
      black.setCursor(4, y + 4);
      black.print(p.name);
      snprintf(buf, sizeof(buf), "%d", (int)p.score);
      black.setTextSize(2);
      black.setCursor(w - 6 - (int)strlen(buf) * 12, y);
      black.print(buf);
      black.drawFastHLine(4, y + 14, w - 8, 1);
    }
  }
  drawFooter(black, w, h);
}

// ---------------------------------------------------------------- settings
static void drawSettings(GFXcanvas1 &black, GFXcanvas1 &red) {
  int w = canvasW(), h = canvasH();
  black.fillScreen(0);
  red.fillScreen(0);
  black.setTextColor(1);
  char buf[64];

  black.setTextSize(2);
  black.setCursor(4, 4);
  black.print("Setup");

  red.setTextSize(1);
  red.setCursor(w - 40, 8);
  red.print("v");
  red.print(FW_VERSION);

  black.setTextSize(1);
  int y = 28;
  black.setCursor(4, y);
  black.printf("Wi-Fi %s", wifiIsSta() ? "connected" : (wifiIsAp() ? "access point" : "off"));
  y += 12;
  black.setCursor(4, y);
  black.print(footerText());
  y += 12;
  black.setCursor(4, y);
  black.printf("Room %s", cfg.place[0] ? cfg.place : "-");
  y += 12;
  black.setCursor(4, y);
  black.printf("Rotation %u  Mode %s", cfg.rotation, gameName(cfg.game));
  y += 12;
  black.setCursor(4, y);
  black.printf("Frames %d  Heap %u", frameCount(), (unsigned)ESP.getFreeHeap());
  y += 12;
  black.setCursor(4, y);
  black.printf("Open http://%s.local", cfg.hostname);

  drawFooter(black, w, h);
}

// ---------------------------------------------------------------- public
void screensDraw() {
  int w = canvasW(), h = canvasH();
  Serial.printf("draw: heap=%u w=%d h=%d\n", (unsigned)ESP.getFreeHeap(), w, h);
  if (!s_landB || !s_landR || !s_portB || !s_portR || !s_landB->getBuffer() ||
      !s_landR->getBuffer() || !s_portB->getBuffer() || !s_portR->getBuffer()) {
    Serial.println("draw: no canvas, skipped");
    s_dirty = false;
    return;
  }
  GFXcanvas1 &black = landscape() ? *s_landB : *s_portB;
  GFXcanvas1 &red = landscape() ? *s_landR : *s_portR;

  switch (cfg.screen) {
    case SCREEN_TABLE: drawTable(black, red); break;
    case SCREEN_GAME: drawGame(black, red); break;
    case SCREEN_SETTINGS: drawSettings(black, red); break;
    default: drawPicture(black, red); break;
  }

  epdDrawPlanes(black.getBuffer(), red.getBuffer(), w, h, cfg.rotation);
  s_lastDraw = millis();
  s_dirty = false;
}

void screensTick() {
  // weather every 20 minutes, table clock every 5 minutes
  if (cfg.screen == SCREEN_TABLE) {
    if (weatherWanted()) {
      s_lastWeather = millis();
      if (weatherFetch()) s_dirty = true;
    } else if (weather.valid && millis() - s_lastWeather > 20UL * 60UL * 1000UL) {
      s_lastWeather = millis();
      if (weatherFetch()) s_dirty = true;
    } else if (!weather.valid && millis() - s_lastWeather > 60UL * 1000UL) {
      s_lastWeather = millis();
      if (weatherFetch()) s_dirty = true;
    }
    if (millis() - s_lastDraw > 5UL * 60UL * 1000UL) s_dirty = true;
  }
}
