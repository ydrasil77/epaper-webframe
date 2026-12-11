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

// ---- streaming player: one short chunk per call, so the web page stays alive ----
static inline bool pcmOpen(const char *path) {
  if (s_pcmFile) s_pcmFile.close();
  s_pcmFile = LittleFS.open(path, "r");
  return (bool)s_pcmFile;
}
static inline void pcmClose() {
  if (s_pcmFile) s_pcmFile.close();
}
static inline bool pcmIsOpen() { return (bool)s_pcmFile; }

// Play up to n samples; returns the number of samples played (0 = end of file).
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
