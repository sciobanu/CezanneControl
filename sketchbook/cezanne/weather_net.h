// Open-Meteo link (board only): a FreeRTOS task on core 0 runs the place search and fetches the forecast
// and air quality for the saved place, so the touchscreen loop never waits on HTTPS. No key, no account.
// Forecast: at once after a place is chosen, then every 30 min (3 min after a failure). Calls/day: ~100,
// far below Open-Meteo's 10 000 for non-commercial use.
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include "weather.h"

namespace wxnet {
const uint32_t REFRESH_MS = 30 * 60 * 1000UL, RETRY_MS = 3 * 60 * 1000UL;
SemaphoreHandle_t mtx = nullptr;
// requests (guarded by mtx)
char query[64]; bool queryFr = false, wantSearch = false;
Place target = {}; bool haveTarget = false, refetch = false;
// results (guarded by mtx)
Place found[MAX_PLACES]; int nfound = 0; bool searchDone = false;
Weather data; bool dataNew = false, failNew = false;
NetworkClientSecure tls;

// GET url; the body in `out` when the answer is 200. Returns the HTTP code (<= 0: transport error).
int get(const std::string &url, String &out) {
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(tls, url.c_str())) return -1;
  int code = http.GET();
  if (code == 200) out = http.getString();
  http.end();
  return code;
}

void doSearch() {
  char q[64]; bool fr;
  xSemaphoreTake(mtx, portMAX_DELAY);
  memcpy(q, query, sizeof q); fr = queryFr; wantSearch = false;
  xSemaphoreGive(mtx);
  String body;
  int code = get(searchUrl(q, fr), body);
  Place p[MAX_PLACES];
  int n = code == 200 ? parsePlaces(body.c_str(), p, MAX_PLACES) : -1;
  Serial.printf("[wx] search \"%s\" -> http %d, %d places\n", q, code, n);
  for (int i = 0; i < n; i++) Serial.printf("[wx]   %s | %s | %s | %.5f, %.5f\n", p[i].name, p[i].region, p[i].country, p[i].lat, p[i].lon);
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (!wantSearch) {  // a newer search replaces this answer
    nfound = n; if (n > 0) memcpy(found, p, sizeof(Place) * n);
    searchDone = true;
  }
  xSemaphoreGive(mtx);
}

bool doForecast(const Place &pl) {
  String body;
  Weather w;
  int code = get(forecastUrl(pl.lat, pl.lon), body);
  bool ok = code == 200 && parseForecast(body.c_str(), w);
  int acode = 0;
  if (ok) {
    body = "";
    acode = get(airUrl(pl.lat, pl.lon), body);
    if (acode != 200 || !parseAir(body.c_str(), w.aqi)) w.aqi = -1;  // forecast without air quality
  }
  Serial.printf("[wx] %s (%.4f, %.4f): forecast http %d %s, air http %d aqi %d\n", pl.name, pl.lat, pl.lon, code,
                ok ? "ok" : "FAILED", acode, ok ? w.aqi : -1);
  xSemaphoreTake(mtx, portMAX_DELAY);
  bool same = haveTarget && target.lat == pl.lat && target.lon == pl.lon;  // the place may have changed meanwhile
  if (same) { if (ok) { data = w; dataNew = true; } else failNew = true; }
  xSemaphoreGive(mtx);
  return ok;
}

void taskFn(void *) {
  uint32_t lastTry = 0; bool lastOk = false, tried = false;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(200));
    if (WiFi.status() != WL_CONNECTED || time(nullptr) < 1700000000) continue;  // TLS checks dates
    xSemaphoreTake(mtx, portMAX_DELAY);
    bool s = wantSearch, h = haveTarget, r = refetch;
    Place pl = target;
    refetch = false;
    xSemaphoreGive(mtx);
    if (s) { doSearch(); continue; }
    if (!h) continue;
    uint32_t wait = lastOk ? REFRESH_MS : RETRY_MS;
    if (!r && tried && millis() - lastTry < wait) continue;
    lastTry = millis(); tried = true;
    lastOk = doForecast(pl);
  }
}
}  // namespace wxnet

void wxBegin() {
  wxnet::mtx = xSemaphoreCreateMutex();
  wxnet::tls.useBuiltinCACertBundle();
  xTaskCreatePinnedToCore(wxnet::taskFn, "wx", 12288, nullptr, 1, nullptr, 0);
  Serial.println("[wx] started");
}
void wxSearch(const char *q, bool fr) {
  xSemaphoreTake(wxnet::mtx, portMAX_DELAY);
  copyUtf8(wxnet::query, q, sizeof wxnet::query); wxnet::queryFr = fr; wxnet::wantSearch = true; wxnet::searchDone = false;
  xSemaphoreGive(wxnet::mtx);
}
// The search answer once it is in: n = number of places, -1 when Open-Meteo could not be reached.
bool wxTakeSearch(Place *out, int &n) {
  xSemaphoreTake(wxnet::mtx, portMAX_DELAY);
  bool done = wxnet::searchDone;
  if (done) { n = wxnet::nfound; if (n > 0) memcpy(out, wxnet::found, sizeof(Place) * n); wxnet::searchDone = false; }
  xSemaphoreGive(wxnet::mtx);
  return done;
}
// The place to forecast (name "" = none); a new place is fetched at once.
void wxSetPlace(const Place &p) {
  xSemaphoreTake(wxnet::mtx, portMAX_DELAY);
  wxnet::target = p; wxnet::haveTarget = p.name[0] != 0; wxnet::refetch = true;
  wxnet::dataNew = wxnet::failNew = false;
  xSemaphoreGive(wxnet::mtx);
}
// A finished forecast fetch: true with ok = false when it failed.
bool wxTake(Weather &out, bool &ok) {
  xSemaphoreTake(wxnet::mtx, portMAX_DELAY);
  bool any = wxnet::dataNew || wxnet::failNew;
  ok = wxnet::dataNew;
  if (wxnet::dataNew) out = wxnet::data;
  wxnet::dataNew = wxnet::failNew = false;
  xSemaphoreGive(wxnet::mtx);
  return any;
}
