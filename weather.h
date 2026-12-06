// weather.h - current weather from Open-Meteo (no API key)
#pragma once
#include <Arduino.h>

struct WeatherData {
  bool valid;
  uint32_t updated;
  float temp;
  float tmin;
  float tmax;
  float wind;
  int code;
  int precip;
};

extern WeatherData weather;

bool weatherFetch();                                    // blocking, ~1-3 s
void weatherInvalidate();                               // fetch again on the next tick
bool weatherWanted();                                   // true when a fetch is pending
const char *weatherText(int code);
bool geoLookup(const char *name, float *lat, float *lon, char *label, size_t labelLen);
