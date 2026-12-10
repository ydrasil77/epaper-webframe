// epd.cpp - 2.9" 296x128 black/white/red panel (GDEM029C90).
//
// GxEPD2 addresses this panel as 128x296 portrait. We keep every picture
// landscape (296x128) and let GxEPD2 rotate it: setRotation(1) makes the
// logical canvas 296x128, and drawPixel() maps each pixel into the panel's
// native buffer.

#include "epd.h"
#include "store.h"
#include <Adafruit_GFX.h>
#include <GxEPD2_3C.h>

// Built at runtime so the reset pin can come from settings (the frame uses
// GPIO 10, the ESP32-C3 SuperMini wiring uses GPIO 0).
static GxEPD2_3C<GxEPD2_290_C90c, GxEPD2_290_C90c::HEIGHT> *display = nullptr;

static bool s_inited = false;
static uint32_t s_until = 0;
char epdLog[192] = "";
void (*epdIdleHook)() = nullptr;

void epdPower(bool on) {
  pinMode(EPD_PWR, OUTPUT);
  digitalWrite(EPD_PWR, on ? LOW : HIGH);  // active low: LOW powers the panel
}

// A fresh GxEPD2 instance does not reset the panel on its first init, so a
// panel left in deep sleep would ignore every command. Pulse the reset line.
static void hwReset() {
  int rst = cfg.rstPin;
  pinMode(rst, OUTPUT);
  digitalWrite(rst, HIGH);
  delay(30);
  digitalWrite(rst, LOW);
  delay(30);
  digitalWrite(rst, HIGH);
  delay(60);
}

void epdBegin() {
  if (!display) {
    display = new GxEPD2_3C<GxEPD2_290_C90c, GxEPD2_290_C90c::HEIGHT>(
        GxEPD2_290_C90c(cfg.csPin, cfg.dcPin, cfg.rstPin, cfg.busyPin));
  }
  epdPower(true);
  delay(50);
  hwReset();
  SPI.begin(cfg.sckPin, -1, cfg.mosiPin, cfg.csPin);
  display->init(115200, true, 2, false);
  display->setRotation(1);          // logical 296x128
  display->setFullWindow();
  s_inited = true;
}

void epdSleep() {
  if (!s_inited) return;
  display->hibernate();
  s_inited = false;
}

static void drawPlanes(const uint8_t *black, const uint8_t *red) {
  if (!s_inited) {
    hwReset();
    display->init(115200, true, 2, false);
    display->setRotation(1);
    s_inited = true;
  }
  Serial.println("epd: fill");
  display->setFullWindow();
  display->fillScreen(GxEPD_WHITE);
  for (int y = 0; y < EPD_H; y++) {
    const uint8_t *brow = black + y * FRAME_ROW_BYTES;
    const uint8_t *rrow = red + y * FRAME_ROW_BYTES;
    for (int x = 0; x < EPD_W; x++) {
      uint8_t m = 0x80 >> (x & 7);
      if (rrow[x >> 3] & m) {
        display->drawPixel(x, y, GxEPD_RED);
      } else if (brow[x >> 3] & m) {
        display->drawPixel(x, y, GxEPD_BLACK);
      }
    }
  }
  uint32_t t0 = millis();
  Serial.println("epd: display");
  display->display(false);
  Serial.println("epd: display done");
  // The busy line of this module never asserts, so the driver returns at once.
  // Hold the power and the bus for the panel's own cycle (~20 s) and keep the
  // USB link and the web server serviced meanwhile.
  while (millis() - t0 < 20000) {
    delay(10);
    if (epdIdleHook) epdIdleHook();
  }
  display->hibernate();
  s_inited = false;
  snprintf(epdLog, sizeof(epdLog), "refresh %lu ms", (unsigned long)(millis() - t0));
}

// Rotation mapping for the 128x296 native panel:
//   0: landscape upright   1: portrait upright
//   2: landscape upside down   3: portrait upside down
void epdDrawPlanes(const uint8_t *black, const uint8_t *red, int w, int h, uint8_t rotation) {
  if (!s_inited) {
    hwReset();
    display->init(115200, true, 2, false);
    display->setRotation(0);
    s_inited = true;
  }
  Serial.println("epd: fill");
  display->setFullWindow();
  display->fillScreen(GxEPD_WHITE);
  int rowB = (w + 7) / 8;
  for (int y = 0; y < h; y++) {
    const uint8_t *b = black + y * rowB;
    const uint8_t *r = red + y * rowB;
    for (int x = 0; x < w; x++) {
      uint8_t m = 0x80 >> (x & 7);
      bool isRed = r[x >> 3] & m;
      bool isBlack = b[x >> 3] & m;
      if (!isRed && !isBlack) continue;
      int px, py;
      if (w == EPD_W) {  // landscape canvas
        px = EPD_H - 1 - y;
        py = x;
        if (rotation == 2) { px = EPD_H - 1 - px; py = EPD_W - 1 - py; }
      } else {  // portrait canvas
        px = x;
        py = y;
        if (rotation == 3) { px = EPD_H - 1 - px; py = EPD_W - 1 - py; }
      }
      display->drawPixel(px, py, isRed ? GxEPD_RED : GxEPD_BLACK);
    }
  }
  // The panel needs about 20 s, but its busy line is unusable. Do not block
  // the main loop: return at once and finish in epdService().
  Serial.println("epd: display");
  display->display(false);
  Serial.println("epd: display done");
  s_until = millis() + 20000;
}

bool epdBusy() { return s_inited; }
uint32_t epdUntil() { return s_until; }

uint32_t epdCalls = 0;
void epdService() {
  epdCalls++;
  if (!s_inited) return;
  if ((int32_t)(millis() - s_until) < 0) return;
  display->hibernate();
  s_inited = false;
  snprintf(epdLog, sizeof(epdLog), "refresh 20000 ms");
}

void epdShowFrame(const uint8_t *frame) {
  epdDrawPlanes(frame, frame + FRAME_PLANE_BYTES, EPD_W, EPD_H, cfg.rotation);
}

void epdClear() {
  static uint8_t zero[FRAME_BYTES];
  memset(zero, 0, sizeof(zero));
  epdShowFrame(zero);
}

void epdShowStatus(const StatusInfo &st) {
  GFXcanvas1 black(EPD_W, EPD_H);
  GFXcanvas1 red(EPD_W, EPD_H);
  black.fillScreen(0);
  red.fillScreen(0);

  black.setTextSize(2);
  black.setCursor(4, 4);
  black.print(FW_NAME);

  red.setTextSize(1);
  red.setCursor(EPD_W - 38, 8);
  red.print("v");
  red.print(FW_VERSION);

  black.setTextSize(3);
  black.setCursor(4, 26);
  if (st.wifiSta) {
    black.print(st.ip);
  } else if (st.apMode) {
    black.print("AP MODE");
  } else {
    black.print("OFFLINE");
  }

  black.setTextSize(1);
  int y = 56;

  black.setCursor(4, y);
  if (st.wifiSta) {
    black.print("Wi-Fi : ");
    black.print(st.ssid);
    black.print("  (");
    black.print(st.host);
    black.print(".local)");
  } else if (st.apMode) {
    black.print("Wi-Fi : join \"");
    black.print(st.ssid);
    black.print("\" pass ");
    black.print(AP_PASS_DEFAULT);
  } else {
    black.print("Wi-Fi : off (Bluetooth mode)");
  }
  y += 14;

  black.setCursor(4, y);
  black.print("USB   : ");
  black.print(st.usbOn ? "connected - upload ready" : "not connected");
  y += 14;

  black.setCursor(4, y);
  black.print("BLE   : ");
  black.print(st.bleOn ? st.bleName : "off");
  y += 14;

  black.setCursor(4, y);
  black.print("Batt  : ");
  if (st.pct < 0) {
    black.print("USB power");
  } else {
    black.print(st.vbat, 2);
    black.print(" V  ");
    black.print(st.pct);
    black.print("%");
  }

  static uint8_t fb[FRAME_BYTES];
  memcpy(fb, black.getBuffer(), FRAME_PLANE_BYTES);
  memcpy(fb + FRAME_PLANE_BYTES, red.getBuffer(), FRAME_PLANE_BYTES);
  epdShowFrame(fb);
}
