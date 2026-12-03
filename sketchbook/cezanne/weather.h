// Weather from Open-Meteo (no key, CC BY 4.0; air quality from Copernicus CAMS): the place found by the
// geocoding search, the forecast and the European air quality index, read from the API responses.
// Pure C++ (ArduinoJson): builds on the PC for tests and on the ESP32. The network side is weather_net.h.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <string>
#include <ArduinoJson.h>
#include "settings.h"

const int PLACE_BYTES = 48, MAX_PLACES = 5;
struct Place { char name[PLACE_BYTES], region[PLACE_BYTES], country[PLACE_BYTES]; double lat, lon; };  // name "" = none

// The five symbols of the design.
enum WxKind : uint8_t { WX_CLEAR, WX_PARTLY, WX_CLOUDY, WX_RAIN, WX_SNOW };
struct WxHour { uint8_t hour; float temp; int8_t rain; uint8_t kind; };
struct WxDay { int16_t y; uint8_t m, d; float tmin, tmax; int8_t rain; uint8_t kind; };
struct Weather {
  bool valid = false;
  float temp = 0, feels = 0, wind = 0; int hum = 0; uint8_t kind = WX_CLOUDY;
  uint8_t hh = 0, mm = 0;          // local time of the current conditions
  WxHour hours[6] = {}; int nh = 0;
  WxDay days[4] = {}; int nd = 0;
  int aqi = -1;                    // European AQI, -1 unknown
};

// WMO weather code -> symbol (fog counts as cloudy, drizzle / showers / thunder as rain).
inline WxKind wxKind(int c) {
  if (c == 0) return WX_CLEAR;
  if (c <= 2) return WX_PARTLY;
  if (c <= 48) return WX_CLOUDY;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WX_SNOW;
  return WX_RAIN;
}

// European AQI levels 0-20-40-60-80-100-: Good, Fair, Moderate, Poor, Very poor, Extremely poor.
inline int aqiBand(int aqi) {
  if (aqi < 0) aqi = 0;
  int b = aqi / 20 - (aqi > 0 && aqi % 20 == 0 ? 1 : 0);
  return b > 5 ? 5 : b;
}

inline int toUnit(float c, bool fahrenheit) { return (int)lroundf(fahrenheit ? c * 9 / 5 + 32 : c); }

// 0 = Sunday (Sakamoto).
inline int weekday(int y, int m, int d) {
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y -= 1;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

// "region, country", skipping the missing parts.
inline void placeSub(const Place &p, char *b, size_t n) {
  snprintf(b, n, "%s%s%s", p.region, p.region[0] && p.country[0] ? ", " : "", p.country);
}

inline std::string urlEncode(const char *s) {
  while (*s == ' ') s++;
  std::string t(s);
  while (!t.empty() && t.back() == ' ') t.pop_back();
  std::string o;
  char h[8];
  for (unsigned char c : t) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else { snprintf(h, sizeof h, "%%%02X", c); o += h; }
  }
  return o;
}
inline std::string searchUrl(const char *q, bool fr) {
  return "https://geocoding-api.open-meteo.com/v1/search?name=" + urlEncode(q) + "&count=5&language=" + (fr ? "fr" : "en") +
         "&format=json";
}
inline std::string coords(double lat, double lon) {
  char b[64];
  snprintf(b, sizeof b, "latitude=%.4f&longitude=%.4f", lat, lon);
  return b;
}
inline std::string forecastUrl(double lat, double lon) {
  return "https://api.open-meteo.com/v1/forecast?" + coords(lat, lon) +
         "&timezone=auto&forecast_days=4&forecast_hours=6"
         "&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code"
         "&hourly=temperature_2m,precipitation_probability,weather_code"
         "&daily=weather_code,temperature_2m_min,temperature_2m_max,precipitation_probability_max";
}
inline std::string airUrl(double lat, double lon) {
  return "https://air-quality-api.open-meteo.com/v1/air-quality?" + coords(lat, lon) + "&current=european_aqi&timezone=auto";
}

// Geocoding answer -> up to max places; -1 when it is not JSON. Entries without coordinates are skipped.
inline int parsePlaces(const char *json, Place *out, int max) {
  JsonDocument filter, d;
  JsonObject f = filter["results"].add<JsonObject>();
  f["name"] = f["admin1"] = f["country"] = f["latitude"] = f["longitude"] = true;
  if (deserializeJson(d, json, DeserializationOption::Filter(filter)) || !d.is<JsonObject>()) return -1;
  int n = 0;
  for (JsonObject r : d["results"].as<JsonArray>()) {
    if (n == max) break;
    const char *name = r["name"] | "";
    if (!*name || !r["latitude"].is<double>() || !r["longitude"].is<double>()) continue;
    Place &p = out[n++];
    copyUtf8(p.name, name, PLACE_BYTES);
    copyUtf8(p.region, r["admin1"] | "", PLACE_BYTES);
    copyUtf8(p.country, r["country"] | "", PLACE_BYTES);
    p.lat = r["latitude"]; p.lon = r["longitude"];
  }
  return n;
}

// Forecast answer -> w (its aqi is kept). False, w untouched, when the answer has no current conditions.
inline bool parseForecast(const char *json, Weather &w) {
  JsonDocument d;
  if (deserializeJson(d, json)) return false;
  JsonObject c = d["current"];
  if (!c["temperature_2m"].is<float>()) return false;
  Weather t;
  t.aqi = w.aqi;
  t.temp = c["temperature_2m"]; t.feels = c["apparent_temperature"] | t.temp;
  t.hum = c["relative_humidity_2m"] | 0; t.wind = c["wind_speed_10m"] | 0.0f;
  t.kind = wxKind(c["weather_code"] | 3);
  int Y, M, D, hh = 0, mm = 0;
  sscanf(c["time"] | "", "%d-%d-%dT%d:%d", &Y, &M, &D, &hh, &mm);
  t.hh = hh; t.mm = mm;
  JsonObject h = d["hourly"];
  JsonArray ht = h["time"];
  for (size_t i = 0; i < ht.size() && t.nh < 6; i++) {
    WxHour &x = t.hours[t.nh++];
    int hY, hM, hD, hH = 0, hm = 0;
    sscanf(ht[i] | "", "%d-%d-%dT%d:%d", &hY, &hM, &hD, &hH, &hm);
    x.hour = hH; x.temp = h["temperature_2m"][i] | 0.0f;
    x.rain = h["precipitation_probability"][i] | 0; x.kind = wxKind(h["weather_code"][i] | 3);
  }
  JsonObject dy = d["daily"];
  JsonArray dt = dy["time"];
  for (size_t i = 0; i < dt.size() && t.nd < 4; i++) {
    WxDay &x = t.days[t.nd++];
    int y = 0, m = 1, dd = 1;
    sscanf(dt[i] | "", "%d-%d-%d", &y, &m, &dd);
    x.y = y; x.m = m; x.d = dd;
    x.tmin = dy["temperature_2m_min"][i] | 0.0f; x.tmax = dy["temperature_2m_max"][i] | 0.0f;
    x.rain = dy["precipitation_probability_max"][i] | 0; x.kind = wxKind(dy["weather_code"][i] | 3);
  }
  t.valid = true;
  w = t;
  return true;
}

// Air quality answer -> European AQI; false (aqi untouched) when it is missing.
inline bool parseAir(const char *json, int &aqi) {
  JsonDocument d;
  if (deserializeJson(d, json)) return false;
  JsonVariant v = d["current"]["european_aqi"];
  if (!v.is<int>()) return false;
  aqi = v.as<int>();
  return true;
}
