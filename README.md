# ePaper WebFrame

Firmware for the ESP32-C3 e-paper picture frame (2.9", 296×128, black/white/red).
It keeps the original web interface and adds three ways to reach the frame:

| Interface | What it is for |
|---|---|
| Wi-Fi | Upload pictures and control the frame from any browser |
| Bluetooth LE | Change the home network, or run the frame with no Wi-Fi at all |
| USB-C | Upload pictures with no network, over a serial link |

The panel always shows the Wi-Fi address in a footer, in every mode.

---

## 1. Hardware

| Signal | GPIO | Note |
|---|---|---|
| SCK | 4 | panel clock |
| MOSI | 6 | panel data |
| CS | 7 | chip select |
| DC | 1 | command / data |
| RST | 10 | panel reset |
| BUSY | 3 | panel busy input |
| PWR | 8 | panel power switch, active HIGH |
| BAT | 0 | battery ADC (ADC1 channel 0) |

These values were recovered from the original firmware image by disassembly
(`SPI.begin(4, -1, 6, 7)` and the panel object constructor). They are defaults
only: every panel pin is a stored setting (`sck`, `mosi`, `cs`, `dc`, `rst`,
`busy`) that can be changed from USB without a rebuild.

Example that is verified on a WeAct 2.9" module on an ESP32-C3 expansion board:

```
sck 7   mosi 10   cs 4   dc 1   rst 2   busy 3
```

The frame uses `sck 4  mosi 6  cs 7  dc 1  rst 10  busy 3`.

Controller: SSD1680 class (GDEM029C90), driver `GxEPD2_290_C90c`.

Two properties of this module matter for the driver:

* **Native geometry is 128x296 portrait.** Pictures are kept at 296x128
  landscape everywhere; `epd.cpp` calls `setRotation(1)` and draws pixel by
  pixel, so GxEPD2 performs the rotation into the panel buffer.
* **The BUSY line never asserts** on this board (it reads low even during a
  refresh). The driver therefore cannot wait on it and holds the power rail for
  a fixed 20 s after starting a refresh. The USB link and the web server are
  serviced during that wait.

A full refresh takes about 20 s.

### ESP32-C3 limitation

The ESP32-C3 has **no USB-OTG** (`SOC_USB_SERIAL_JTAG_SUPPORTED` only). A USB
network adapter or a USB drive is therefore impossible on this chip. The USB-C
port provides a serial channel instead, which the uploader tools use.

---

## 1a. Screen modes

Choose the mode in the web interface (or over USB / Bluetooth). The choice is
stored and survives a reboot.

| Mode | Shows |
|---|---|
| Picture | the uploaded picture or animation |
| Table stand | clock, date, weather for the configured place |
| Board game | scoreboard for Diplomacy, Eclipse or Settlers |
| Setup | connection state, place, rotation, heap, address |

Every mode has a footer with the IP (or the access-point name and IP) and the
mode name.

### Table stand and weather

* Weather comes from [Open-Meteo](https://open-meteo.com) over plain HTTP, no
  API key. Enter a city in the menu; the device resolves it once and stores the
  coordinates.
* Time uses NTP and the time zone chosen in the menu.
* The screen redraws every 5 minutes, and the weather refreshes every 20
  minutes.

### Board-game scoreboard

* Games: Diplomacy (7 powers), Eclipse (6 players), Settlers (4 players).
* Each player has a name and one number (supply centres, victory points).
* The panel sorts by score and marks the leader; edit names, scores and the
  round in the menu.
* `Reset names` restores the preset player names.

### Rotation

0, 90, 180 and 270 degrees. 0 and 180 keep the landscape layout; 90 and 270
draw it in a portrait layout for a frame that stands upright.

---

## 1b. Firmware update over the air

The web menu has a **Firmware update** card: set the manifest URL, press
*Check for updates*, then *Install now*. The frame also checks automatically on
boot and every 6 hours when the URL is set.

### This repository

* Code: <https://github.com/ydrasil77/epaper-webframe>
* Manifest: <https://ydrasil77.github.io/epaper-webframe/version.json>
* Releases: <https://github.com/ydrasil77/epaper-webframe/releases>

Set the manifest URL in the frame menu once. Every later release is then one
command:

```bash
# bump FW_VERSION in config.h, then:
./tools/release.sh
```

It builds, checks the slot size, publishes the release with `firmware.bin`,
rewrites `version.json`, pushes, and the frame picks it up on its next check.

### Manifest

```json
{"version": "2.2.2",
 "url": "https://github.com/ydrasil77/epaper-webframe/releases/download/v2.2.2/firmware.bin"}
```

Place `version.json` and the compiled `.bin` where both are reachable from the
frame. With GitHub: create a release, attach the `.bin`, and use the raw URL of
`version.json` (for example a `gh-pages` branch or a release asset).

### How it works

1. Fetch the manifest over HTTPS (certificate not validated, see below).
2. Compare `version` with the running `FW_VERSION`.
3. Download the image in 8 KB ranges. Each range is a separate request, so a
   dropped link costs one range, not the whole transfer.
4. Write with `esp_ota_write`, then `esp_ota_set_boot_partition` and reboot.
5. The new image confirms itself after 10 s (`esp_ota_mark_app_valid_cancel_rollback`).
   A crash loop before that point makes the bootloader return to the old slot.

Manual alternative: *Upload .bin* in the same card, or
`curl -F f=@firmware.bin http://<frame>/api/ota/upload`. Both write the same way.

### Endpoints

| Method | Path | Purpose |
|---|---|---|
| GET | `/api/ota` | state: current, latest, available, progress, error |
| POST | `/api/ota/check` | check only; `?install=1` downloads and flashes |
| POST | `/api/ota/url` | form fields `url`, `auto` |
| POST | `/api/ota/upload` | multipart `.bin` upload |

### Security

HTTPS without certificate validation: a man-in-the-middle could serve a
different image. The link is fine for a hobby device on a trusted network, but
not a defence against a targeted attacker. A pinned certificate or signed
images (secure boot) would be the next step.

### Notes

* The frame needs internet (station mode). Access-point and Bluetooth-only modes
  cannot update.
* The download needs roughly 40 KB of heap for the TLS session; the ESP32-C3 has
  enough, but avoid running a screen refresh at the same time.

---

## 1b-bis. Finder build (no screen)

`finder/` is a separate sketch for a keychain finder: MAX98357A speaker +
INMP441 microphone, no e-paper. It answers a phone button or a clap. Wiring,
build and use: `finder/README.md`.

---

## 1c. Two builds: standard and expansion board

The firmware is published in two profiles. They differ only in the panel pin
defaults; everything else is identical.

| Profile | Panel pins (SCK / SDA / CS / DC / RES / BUSY) | Use |
|---|---|---|
| **standard** | 4 / 6 / 7 / 1 / 10 / 3 | plain wiring, the frame, the SuperMini |
| **expansion** | 7 / 10 / 4 / 1 / 2 / 3 | ESP32-C3 expansion board with a WeAct 2.9" module |

Build both (writes `dist/firmware-standard.bin` and `dist/firmware-expansion.bin`):

```bash
./tools/build.sh
```

Each release publishes both images and two manifests:

* standard:  `https://ydrasil77.github.io/epaper-webframe/version-standard.json`
* expansion: `https://ydrasil77.github.io/epaper-webframe/version-expansion.json`

Set the matching manifest URL once in the board's *Firmware update* card. The
profile is stored in NVS, so a board keeps its pin mapping, and a release updates
it in place.

Manual flash of one profile:

```bash
esptool --port /dev/ttyACM0 write-flash 0x10000 dist/firmware-expansion.bin
```

---

## 2. Build

Tools used: Arduino CLI 1.5 or newer, core `esp32:esp32` **3.3.12**.

```bash
arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install "GxEPD2" "Adafruit GFX Library" "Adafruit BusIO" "ArduinoJson"

arduino-cli compile --fqbn "esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=custom" .
arduino-cli upload  -p /dev/ttyACM0 \
  --fqbn "esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=custom" .
```

`PartitionScheme=custom` uses the sketch's `partitions.csv`:

| Partition | Offset | Size |
|---|---|---|
| app0 (ota_0) | 0x10000 | 1.625 MB |
| app1 (ota_1) | 0x1B0000 | 1.625 MB |
| spiffs | 0x350000 | 640 KB (~65 frames) |

Two application slots enable A/B updates: the new image is written to the idle
slot and the bootloader switches to it after a reboot. The application must stay
below 1,625 KB; the build is currently about 1.61 MB.

### Serial permissions

The device node is owned by `root:uucp`. Add yourself once, then log in again:

```bash
sudo usermod -aG uucp "$USER"
```

A udev rule with `MODE="0666"` for Espressif `303a` devices is also installed on
this machine (`/etc/udev/rules.d/99-esp32.rules`).

### Web pages

`web/*.html` are embedded into `webui.h` at build time. After you edit a page:

```bash
python3 tools/embed.py
```

---

## 3. Wi-Fi

On boot the frame joins the saved network. If there is no saved network, or the
join fails, it starts an access point:

* SSID `EPaper-Frame`, password `epaper123`
* address `http://192.168.4.1`

When it joins a network it is reachable at `http://epaper.local` and at its IP.

### HTTP API

All endpoints of the original firmware are unchanged.

| Method | Path | Purpose |
|---|---|---|
| GET | `/` | web interface |
| GET | `/ble`, `/usb` | Bluetooth and USB helper pages |
| GET | `/api/status` | JSON state |
| POST | `/api/frame/chunk?off=N` | frame piece, base64 body (see below) |
| POST | `/api/show` | show the assembled frame |
| POST | `/api/frames` | store the assembled frame in the animation |
| GET | `/api/frames/clear` | delete all frames |
| GET | `/api/play?interval=30` | start the animation |
| GET | `/api/stop` | stop the animation |
| GET | `/api/clear` | blank the panel |
| GET | `/api/info` | draw the status page |
| GET | `/api/settings?showIp=1` | draw the status page at boot |
| POST | `/api/screen?value=picture\|table\|game\|settings` | switch mode |
| POST | `/api/setup` | fields `rotation`, `tz`, `place`, `lat`, `lon` |
| POST | `/api/geocode?name=City` | resolve a city and store its coordinates |
| POST | `/api/weather` | refresh the weather now |
| POST | `/api/game` | JSON `{type, round, players:[{n,s}]}` |
| POST | `/api/wifi` | form fields `ssid`, `pass` |
| POST | `/api/mode` | query `ble=0\|1` |

Frames are uploaded in 1536-byte pieces with base64 bodies:

```
POST /api/frame/chunk?off=0      body: base64(frame[0..1535])
POST /api/frame/chunk?off=1536   body: base64(frame[1536..3071])
...
POST /api/show
```

Base64 is required because the web server passes POST bodies through a C string,
which truncates binary data at the first zero byte. The pieces also keep each
request below the 5 s body-read window of the web server.

### Frame format

9472 bytes, two planes of 4736 bytes:

* plane 1 (`0 .. 4735`) black pixels
* plane 2 (`4736 .. 9471`) red pixels
* row = 37 bytes, top row first, most significant bit = leftmost pixel

---

## 4. Bluetooth

The frame always advertises as `EPaper-Frame`.

| Role | UUID |
|---|---|
| Service | `9e5d0001-3c17-4a6b-9f2e-1a7c5b8d0000` |
| Status (notify) | `9e5d0002-3c17-4a6b-9f2e-1a7c5b8d0000` |
| Command (write) | `9e5d0003-3c17-4a6b-9f2e-1a7c5b8d0000` |
| Frame (write) | `9e5d0004-3c17-4a6b-9f2e-1a7c5b8d0000` |
| Info (read) | `9e5d0005-3c17-4a6b-9f2e-1a7c5b8d0000` |

### Commands

Write JSON to the command characteristic:

```json
{"cmd":"status"}
{"cmd":"scan"}
{"cmd":"wifi","ssid":"MyNet","pass":"secret"}
{"cmd":"mode","value":"wifi"}
{"cmd":"mode","value":"ble"}
{"cmd":"show"}
{"cmd":"add"}
{"cmd":"blank"}
{"cmd":"play","interval":30}
{"cmd":"stop"}
{"cmd":"info"}
```

Answers arrive as notifications. Each notification is
`0x4A, messageId, sequence, totalChunks, up to 15 bytes of JSON`.
Reassemble by `messageId`; the message is complete when
`sequence + 1 == totalChunks`. 15-byte pieces work at the minimum ATT MTU of 23.

`{"cmd":"scan"}` returns one message per network:

```json
{"scanCount":13}
{"scan":{"i":0,"n":13,"ssid":"MESH","rssi":-68,"enc":3}}
```

### Frame transfer over BLE

Each write to the frame characteristic is `uint32 offset (little endian)` plus
payload. Start at offset 0 to reset the buffer. When 9472 bytes have arrived,
send `{"cmd":"show"}` or `{"cmd":"add"}`.

### Pages

* `/ble` on the frame: Web Bluetooth remote (Chrome on Android or desktop).
  It needs Wi-Fi or USB to load the page once; bookmark it afterwards. iPhone
  and Safari do not support Web Bluetooth.
* `web/ble.html` in this repository is the same page.

Bluetooth-only mode stops the Wi-Fi radio. Pictures then go over BLE, and the
status page shows `OFFLINE` plus the Bluetooth name.

---

## 5. USB

The frame speaks a small framed protocol on `/dev/ttyACM0` (115200 baud):

```
request : 'E' 'F' type len_lo len_hi payload crc_lo crc_hi
response: same, with type | 0x80
crc     : CRC-16/CCITT-FALSE over type, len_lo, len_hi, payload
```

| Type | Meaning |
|---|---|
| 1 | info |
| 2 | show frame (payload = 9472 bytes) |
| 3 | add frame |
| 4 | blank |
| 5 | play (payload = interval, 2 bytes LE) |
| 6 | stop |
| 7 | status page |
| 8 | settings (JSON) |
| 9 | Wi-Fi (JSON `{"ssid":..,"pass":..}`) |
| 10 | mode (JSON `{"mode":"wifi"\|"ble"}`) |
| 11 | reboot |

### Command line tool

```bash
tools/epaper-usb info
tools/epaper-usb show photo.jpg
tools/epaper-usb show photo.jpg --fit contain --no-dither --rotate
tools/epaper-usb add frame1.png
tools/epaper-usb play --interval 30
tools/epaper-usb stop
tools/epaper-usb blank
tools/epaper-usb wifi --ssid MyNet --password-file /run/secrets/wifi
tools/epaper-usb mode ble
tools/epaper-usb status-screen
tools/epaper-usb reboot
```

Requirements: `python-pyserial`, `python-pillow`.

### Browser tool

`/usb` on the frame, or `web/usb.html`, uses Web Serial. Chrome or Edge on
desktop only; Android and Safari do not support Web Serial.

---

## 6. Status page

Shown at boot when `showIp` is set, and on demand (`/api/info`, `USB type 7`):

```
ePaper WebFrame              v2.0.0
192.168.68.61
Wi-Fi : MESH  (epaper.local)
USB   : connected - upload ready
BLE   : EPaper-Frame
Batt  : USB power
```

With no Wi-Fi it shows `AP MODE` and the access-point credentials. In
Bluetooth-only mode it shows `OFFLINE`.

---

## 7. Repository layout

```
config.h              pins, UUIDs, limits
epaper-webframe.ino   setup, HTTP routes, main loop
app.cpp/.h            state, animation, status page data
epd.cpp/.h            panel driver and status rendering
store.cpp/.h          settings (NVS) and frames (LittleFS)
netwifi.cpp/.h        station, access point, mDNS
ble_epaper.cpp/.h     GATT service, provisioning, scan
usb_link.cpp/.h       USB serial protocol
webui.h               generated from web/*.html
web/                  index.html, ble.html, usb.html
tools/embed.py        regenerate webui.h
tools/epaper-usb      command line uploader
```

---

## 8. Troubleshooting

**The panel stays white.** Check the pin table in `config.h`. If the image is
mirrored or shifted, adjust `setRotation()` in `epd.cpp`.

**No serial permission.** `sudo chmod 666 /dev/ttyACM0` for the current session,
or add your user to `uucp` and log in again.

**The frame falls back to the access point.** The join failed. Connect to
`EPaper-Frame` (password `epaper123`), open `http://192.168.4.1`, and set the
network again. The serial log prints the reason.

**The frame disappears from the network.** On a mesh network with several access
points the link can stall while the device still reports a connection. Reboot
it (`tools/epaper-usb reboot`, or unplug and replug); it rejoins automatically.

**The panel shows a stale picture.** Check `tools/epaper-usb info`: the `epd`
field reports the duration of the last refresh (about 20000 ms when the panel
was driven). A zero or very short value means the refresh did not run.

**No weather.** The device needs internet access over the joined network. Check
`/api/status` (`weather.ok`), and that a place is set (menu, "Find").

**Restore the original firmware.** The original image is stored outside this
repository, in `~/epaper-firmware-backup/` (it contains the old Wi-Fi
credentials, so it is not published):

```bash
esptool --port /dev/ttyACM0 write-flash 0x0 fw-original-2026-11-30.bin
```
