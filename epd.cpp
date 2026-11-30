#include "epd.h"

#include <GxEPD2_3C.h>
#include <epd3c/GxEPD2_290_C90c.h>
#include <Adafruit_GFX.h>

// 2.9", 296x128, black/white/red, SSD1680 controller.
GxEPD2_3C<GxEPD2_290_C90c, GxEPD2_290_C90c::HEIGHT> display(
    GxEPD2_290_C90c(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

static bool s_inited = false;

void epdPower(bool on) {
  pinMode(EPD_PWR, OUTPUT);
  digitalWrite(EPD_PWR, on ? HIGH : LOW);
}

void epdBegin() {
  epdPower(true);
  delay(50);
  SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);
}

// Wake the panel on demand; refresh() hibernates and cuts power again.
static void ensureInit() {
  if (s_inited) return;
  display.init(115200, true, 2, false);
  display.setRotation(0);
  display.setFullWindow();
  s_inited = true;
}

void epdSleep() {
  s_inited = false;
  epdPower(false);
}

static void refresh(const uint8_t *black, const uint8_t *red) {
  ensureInit();
  display.setFullWindow();
  display.writeImage(black, red, 0, 0, EPD_W, EPD_H);
  display.display(false);  // blocking, ~15-20 s for this panel
  display.hibernate();
  s_inited = false;      // next refresh calls init() again (wakes the panel)
  epdPower(false);       // cut panel power between refreshes
}

void epdShowFrame(const uint8_t *frame) {
  epdPower(true);
  delay(30);
  refresh(frame, frame + FRAME_PLANE_BYTES);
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
  black.setTextWrap(false);
  red.setTextWrap(false);

  // Title
  black.setTextSize(2);
  black.setCursor(4, 4);
  black.print(FW_NAME);
  red.setTextSize(1);
  red.setCursor(EPD_W - 40, 8);
  red.print("v");
  red.print(FW_VERSION);

  // Big address / mode line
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

  refresh(black.getBuffer(), red.getBuffer());
}
