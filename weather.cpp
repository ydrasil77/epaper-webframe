#include "weather.h"
#include "store.h"

#include <WiFi.h>
#include <WiFiClient.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

WeatherData weather;
static bool s_force = false;

const char *weatherText(int code) {
  if (code == 0) return "Clear";
  if (code <= 2) return "Partly cloudy";
  if (code == 3) return "Overcast";
  if (code == 45 || code == 48) return "Fog";
  if (code >= 51 && code <= 57) return "Drizzle";
  if (code >= 61 && code <= 67) return "Rain";
  if (code >= 71 && code <= 77) return "Snow";
  if (code >= 80 && code <= 82) return "Showers";
  if (code == 85 || code == 86) return "Snow showers";
  if (code >= 95) return "Thunderstorm";
  return "Unknown";
}

static bool httpsGet(const String &url, String &body) {
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(10000);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  bool ok = (code == HTTP_CODE_OK);
  if (ok) body = http.getString();
  http.end();
  return ok;
}

void weatherInvalidate() {
  weather.valid = false;
  weather.updated = 0;
  s_force = true;
}

bool weatherWanted() { return s_force; }

bool weatherFetch() {
  if (WiFi.status() != WL_CONNECTED) return false;
  if (cfg.lat == 0.0f && cfg.lon == 0.0f) return false;

  char url[320];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,wind_speed_10m"
           "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max"
           "&timezone=auto&forecast_days=1",
           cfg.lat, cfg.lon);

  String body;
  if (!httpsGet(url, body)) return false;

  JsonDocument doc;
  if (deserializeJson(doc, body) != DeserializationError::Ok) return false;

  JsonObject cur = doc["current"];
  JsonObject daily = doc["daily"];
  if (cur.isNull() || daily.isNull()) return false;

  weather.temp = cur["temperature_2m"] | 0.0f;
  weather.code = cur["weather_code"] | -1;
  weather.wind = cur["wind_speed_10m"] | 0.0f;
  weather.tmax = daily["temperature_2m_max"][0] | 0.0f;
  weather.tmin = daily["temperature_2m_min"][0] | 0.0f;
  weather.precip = daily["precipitation_probability_max"][0] | 0;
  weather.updated = millis();
  weather.valid = true;
  s_force = false;
  return true;
}

bool geoLookup(const char *name, float *lat, float *lon, char *label, size_t labelLen) {
  if (WiFi.status() != WL_CONNECTED) return false;
  String q;
  for (const char *p = name; *p; p++) {
    char c = *p;
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.') q += c;
    else if (c == ' ') q += "%20";
    else {
      char b[4];
      snprintf(b, sizeof(b), "%%%02X", (unsigned char)c);
      q += b;
    }
  }
  String url = "http://geocoding-api.open-meteo.com/v1/search?name=" + q +
               "&count=1&language=en&format=json";
  String body;
  if (!httpsGet(url, body)) return false;

  JsonDocument doc;
  if (deserializeJson(doc, body) != DeserializationError::Ok) return false;
  JsonObject r = doc["results"][0];
  if (r.isNull()) return false;

  *lat = r["latitude"] | 0.0f;
  *lon = r["longitude"] | 0.0f;
  const char *nm = r["name"] | "";
  const char *cc = r["country_code"] | "";
  snprintf(label, labelLen, "%s%s%s", nm, cc[0] ? ", " : "", cc);
  return true;
}
