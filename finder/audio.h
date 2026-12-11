// audio.h - I2S full duplex: MAX98357A playback and INMP441 clap detection
#pragma once
#include <Arduino.h>
#include <driver/i2s_std.h>
#include <math.h>
#include "config.h"

static i2s_chan_handle_t s_tx = nullptr;
static i2s_chan_handle_t s_rx = nullptr;
static bool s_audioOk = false;

static inline bool audioBegin() {
  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan_cfg.auto_clear = true;
  if (i2s_new_channel(&chan_cfg, &s_tx, &s_rx) != ESP_OK) return false;

  i2s_std_config_t tx_cfg = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
      .gpio_cfg = {.mclk = I2S_GPIO_UNUSED,
                   .bclk = (gpio_num_t)PIN_BCLK,
                   .ws = (gpio_num_t)PIN_WS,
                   .dout = (gpio_num_t)PIN_DOUT,
                   .din = I2S_GPIO_UNUSED,
                   .invert_flags = {false, false, false}},
  };
  if (i2s_channel_init_std_mode(s_tx, &tx_cfg) != ESP_OK) return false;

  i2s_std_config_t rx_cfg = tx_cfg;
  rx_cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
  rx_cfg.gpio_cfg.din = (gpio_num_t)PIN_DIN;
  if (i2s_channel_init_std_mode(s_rx, &rx_cfg) != ESP_OK) return false;

  if (i2s_channel_enable(s_tx) != ESP_OK) return false;
  if (i2s_channel_enable(s_rx) != ESP_OK) return false;

  pinMode(PIN_AMP_SD, OUTPUT);
  digitalWrite(PIN_AMP_SD, HIGH);  // amplifier enabled
  s_audioOk = true;
  return true;
}

static inline bool audioOk() { return s_audioOk; }

// Master volume, 5..100 %. It scales every sound: tones and uploaded files.
// Default 60 keeps the MAX98357A below clipping on USB power.
static uint8_t s_volume = 60;

static inline void audioSetVolume(uint8_t v) { s_volume = v < 5 ? 5 : (v > 100 ? 100 : v); }
static inline uint8_t audioVolume() { return s_volume; }
static inline int audioScale(int32_t sample) { return (int)((sample * (int32_t)s_volume) / 100); }

// One sine tone. amp is the peak amplitude (0..32000) before the volume.
static inline void beep(uint16_t freq, uint16_t ms, int16_t amp) {
  if (!s_audioOk) return;
  const int N = 256;
  int16_t buf[N];
  float phase = 0;
  float step = 2.0f * (float)M_PI * freq / SAMPLE_RATE;
  uint32_t total = (uint32_t)SAMPLE_RATE * ms / 1000;
  uint32_t fade = SAMPLE_RATE / 200;  // 5 ms fade in/out, avoids clicks
  if (fade > total / 2) fade = total / 2;
  uint32_t done = 0;
  while (done < total) {
    int n = (total - done) < N ? (total - done) : N;
    for (int i = 0; i < n; i++) {
      uint32_t pos = done + i;
      float g = 1.0f;
      if (pos < fade) g = (float)pos / (float)fade;
      else if (pos > total - fade) g = (float)(total - pos) / (float)fade;
      buf[i] = (int16_t)audioScale((int32_t)(sinf(phase) * amp * g));
      phase += step;
      if (phase > 2.0f * (float)M_PI) phase -= 2.0f * (float)M_PI;
    }
    size_t written = 0;
    i2s_channel_write(s_tx, buf, n * sizeof(int16_t), &written, portMAX_DELAY);
    done += n;
  }
}

static inline void silence(uint16_t ms) {
  if (!s_audioOk) return;
  const int N = 256;
  int16_t buf[N] = {0};
  uint32_t total = (uint32_t)SAMPLE_RATE * ms / 1000;
  for (uint32_t done = 0; done < total; done += N) {
    int n = (total - done) < N ? (total - done) : N;
    size_t written = 0;
    i2s_channel_write(s_tx, buf, n * sizeof(int16_t), &written, portMAX_DELAY);
  }
}

// Loud "here I am" melody, repeated for the requested number of seconds.
static inline void playFind(uint16_t seconds) {
  uint32_t until = millis() + (uint32_t)seconds * 1000UL;
  while (millis() < until) {
    beep(880, 180, 12000);
    silence(90);
    beep(1175, 180, 12000);
    silence(90);
    beep(1568, 320, 12000);
    silence(500);
  }
}

// Read one block from the microphone and return the peak amplitude.
static inline int micPeak(int16_t *buf, int n, uint32_t timeoutMs) {
  if (!s_audioOk) return 0;
  size_t got = 0;
  if (i2s_channel_read(s_rx, buf, n * sizeof(int16_t), &got, pdMS_TO_TICKS(timeoutMs)) != ESP_OK) return 0;
  int peak = 0;
  int count = got / sizeof(int16_t);
  for (int i = 0; i < count; i++) {
    int v = abs(buf[i]);
    if (v > peak) peak = v;
  }
  return peak;
}
