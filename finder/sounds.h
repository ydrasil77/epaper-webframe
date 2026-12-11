// sounds.h - uploaded notification sounds in LittleFS, played on the I2S amp
#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <FS.h>
#include "audio.h"

#define SOUND_CLAP "/clap.pcm"
#define SOUND_LOWBAT "/lowbat.pcm"
#define SOUND_WAKE "/wake.pcm"

static File s_uploadFile;
static File s_pcmFile;

static inline bool soundBegin() { return LittleFS.begin(true); }

static inline bool soundExists(const char *path) { return LittleFS.exists(path); }
static inline size_t soundSize(const char *path) {
  File f = LittleFS.open(path, "r");
  if (!f) return 0;
  size_t n = f.size();
  f.close();
  return n;
}

// Write one buffer, scaled by the master volume.
static inline void pcmWrite(const int16_t *src, int count) {
  static int16_t out[256];
  int done = 0;
  while (done < count) {
    int n = (count - done) < 256 ? (count - done) : 256;
    for (int i = 0; i < n; i++) out[i] = (int16_t)audioScale(src[done + i]);
    size_t written = 0;
    i2s_channel_write(s_tx, out, n * sizeof(int16_t), &written, portMAX_DELAY);
    done += n;
  }
}

// Play a raw 16 kHz mono 16-bit PCM file once. Returns false when missing.
static inline bool playPcm(const char *path) {
  if (!s_audioOk) return false;
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  static int16_t buf[256];
  size_t n;
  while ((n = f.read((uint8_t *)buf, sizeof(buf))) > 0) {
    pcmWrite(buf, (int)(n / sizeof(int16_t)));
  }
  f.close();
  return true;
}

// ---- streaming player for long files (the wake alarm) ----
static inline bool pcmOpen(const char *path) {
  if (s_pcmFile) s_pcmFile.close();
  s_pcmFile = LittleFS.open(path, "r");
  return (bool)s_pcmFile;
}
static inline void pcmClose() {
  if (s_pcmFile) s_pcmFile.close();
}
// Read and play up to n samples; returns the number of samples played.
static inline int pcmPlayChunk(int n) {
  static int16_t buf[256];
  if (!s_pcmFile) return 0;
  if (n > 256) n = 256;
  size_t got = s_pcmFile.read((uint8_t *)buf, n * sizeof(int16_t));
  int count = (int)(got / sizeof(int16_t));
  if (count <= 0) return 0;
  pcmWrite(buf, count);
  return count;
}
static inline void pcmRewind() {
  if (s_pcmFile) s_pcmFile.seek(0);
}

// Play the uploaded clap sound, or the built-in melody, until the deadline.
static inline void playAnswerUntil(uint32_t deadline) {
  while ((int32_t)(deadline - millis()) > 0) {
    if (!soundExists(SOUND_CLAP) || !playPcm(SOUND_CLAP)) {
      beep(880, 180, 12000);
      silence(90);
      beep(1175, 180, 12000);
      silence(90);
      beep(1568, 320, 12000);
      silence(500);
    }
  }
}

// Play the uploaded low-battery sound, or a short double beep.
static inline void playLowBattery() {
  if (!soundExists(SOUND_LOWBAT) || !playPcm(SOUND_LOWBAT)) {
    beep(660, 200, 12000);
    silence(120);
    beep(660, 200, 12000);
  }
}
