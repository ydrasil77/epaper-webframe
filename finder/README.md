# Finder — keychain finder build

No screen. A MAX98357A amplifier with a small speaker answers with a loud melody
when you press **FIND ME** on your phone, or when you clap near it (INMP441
microphone). Same ESP32-C3 + expansion board as the frame.

## Wiring

### MAX98357A (amplifier, speaker on its screw terminals)

| MAX98357A | ESP32-C3 pad | Note |
|---|---|---|
| VIN | 5V (or 3V3) | 5V = loudest; 3V3 = guaranteed 3.3 V logic |
| GND | GND | |
| BCLK | 4 | shared with the mic |
| LRC | 5 | shared with the mic |
| DIN | 6 | data to the amp |
| SD | 10 | high = enabled; tie to 3V3 if you prefer |
| + / − | speaker | 4 Ω or 8 Ω, 3 W |

### INMP441 (microphone)

| INMP441 | ESP32-C3 pad | Note |
|---|---|---|
| VDD | 3V3 | never 5 V |
| GND | GND | |
| L/R | GND | selects the left channel |
| SCK | 4 | same clock as the amp |
| WS | 5 | same word select as the amp |
| SD | 7 | mic data into the ESP32 |

```
ESP32-C3            MAX98357A              INMP441
GPIO4  ──────────── BCLK ──────────────── SCK
GPIO5  ──────────── LRC  ──────────────── WS
GPIO6  ──────────── DIN
GPIO7  ────────────────────────────────── SD
GPIO10 ──────────── SD (enable)
5V     ──────────── VIN
3V3    ────────────────────────────────── VDD
GND    ──────────── GND  ──────────────── GND
                    +/− → speaker         L/R → GND
```

The amp and the mic share one I2S bus (BCLK + WS). That is why they are on the
same two pins.

**Power note:** the MAX98357A works from 5 V and gives more volume, but its logic
threshold is then 0.7 × 5 V = 3.5 V, slightly above the ESP32's 3.3 V. Most
modules accept it; if you hear distortion or nothing, move VIN to 3V3 (quieter,
but correct levels).

## Build and flash

```bash
arduino-cli compile --fqbn "esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=default" finder
arduino-cli upload  -p /dev/ttyACM0 \
  --fqbn "esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=default" finder
```

The finder uses the default partition table (two 1.2 MB slots). The frame build
uses `PartitionScheme=custom`; flashing one replaces the other's partition table,
so go back with the frame's command if you swap.

## Use

1. On first boot it starts the access point `Finder-Setup` / `epaper123`
   (`http://192.168.4.1`).
2. Enter your Wi-Fi there; the board restarts and joins it.
3. Open its address (or `http://finder.local` if you add mDNS) and press
   **FIND ME** — it plays the melody for 10 s.
4. **Clap sensitivity**: the slider sets the peak level that counts as a clap.
   Lower = more sensitive. Default 70.

## Behaviour

* Boot: a short chirp confirms the speaker.
* Melody amplitude is 12000 of 32767. At full scale (24000) the MAX98357A
  clips on USB power, which sounds crackly; keep it near this level.
* USB test without the web page: send `f` on the serial port for the melody,
  `t` for a single 1 kHz tone (2 s).
  `python3 -c "import serial,time;s=serial.Serial('/dev/ttyACM0',115200);s.dtr=False;s.rts=False;s.write(b'f');time.sleep(1)"`
* Web **FIND ME**: melody until the timer ends; the page shows *ringing*.
* Clap: a peak above the threshold, at most every 3 s, starts a 10 s answer.
* While ringing the microphone is not analysed, so the device does not retrigger
  on its own sound.

## Limits

* No screen and no OTA yet; flash over USB.
* The melody is generated on the device (sine tones), not speech. A spoken
  "I am here" would need a recorded sample in flash or a TTS service.
