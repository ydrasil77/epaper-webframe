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
2. In **Wi-Fi**, press **Scan networks**, tap your network, type its password and
   press **Join network**. The finder restarts and joins it.
3. The finder keeps its own hotspot while it is joined, so `http://192.168.4.1`
   always answers and the page is also at `http://finder.local` (or its IP) on
   your home network.
4. Press **FIND ME** — it plays the melody for 10 s. **STOP** silences it.
5. **Clap sensitivity**: the slider sets the peak level that counts as a clap.
   Lower = more sensitive. Default 70.

## Volume

The **Volume** slider sets the level for every sound: melody, clap answer, low
battery and the alarm. It is stored, so it survives a restart. **Test volume**
plays the melody for two seconds at the current setting.

The tones are generated at 12000 of 32767. At full scale the MAX98357A clips on
USB power and sounds crackly; the volume control scales this further.

## Wake alarm

Set a time in **Wake alarm**, press **Set**, then **Alarm off / Alarm on**.
The clock comes from the internet (NTP), using the UTC offset you choose in the
drop-down. It needs the home network for the time; without internet the clock
shows `--:--` and the alarm does not ring.

* At the set time the wake sound plays in a loop. Upload any audio as the wake
  sound; without a file it plays the built-in melody.
* A clap stops the alarm, after a 2 second grace period so the alarm does not
  stop on its own first note.
* **STOP** on the page also stops it. The alarm gives up after 5 minutes.
* The same minute does not ring twice; the next day rings again.

## Responsiveness

Playback runs in 60 ms slices from the main loop, not in one blocking call. The
web page keeps answering in about 50 ms while a sound rings, so **STOP** and the
other buttons work at once. The page also skips a poll when the previous one is
still running, so requests cannot pile up.

## Sounds (upload)

Three slots, all stored in flash: **Clap answer**, **Low battery**, **Wake
sound**. Choose any audio file; the browser converts it to 16 kHz mono 16-bit
PCM before upload, so no format support is needed on the device. Each slot has
**Test** and **Clear**. Flash is about 1.4 MB, shown at the bottom of the card.

## Behaviour

* Boot: a short chirp confirms the speaker.
* Melody amplitude is 12000 of 32767. At full scale (24000) the MAX98357A
  clips on USB power, which sounds crackly; keep it near this level.
* USB test without the web page: send `f` on the serial port for the melody,
  `t` for a single 1 kHz tone (2 s), `c` for the clap sound, `b` for the low
  battery sound, `w` for the wake alarm, `s` to stop, `+` / `-` for volume.
  `python3 -c "import serial,time;s=serial.Serial('/dev/ttyACM0',115200);s.dtr=False;s.rts=False;s.write(b'f');time.sleep(1)"`
* Web **FIND ME**: melody until the timer ends; the page shows *ringing*.
* Clap: a peak above the threshold, at most every 3 s, starts a 10 s answer.
* While ringing the microphone is not analysed, so the device does not retrigger
  on its own sound.

## Limits

* No screen and no OTA yet; flash over USB.
* The melody is generated on the device (sine tones), not speech. A spoken
  "I am here" would need a recorded sample in flash or a TTS service.
* The alarm needs internet for the time. The microphone must be wired for the
  clap stop; without it use **STOP**.
