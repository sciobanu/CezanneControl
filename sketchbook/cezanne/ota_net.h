// Firmware updates from GitHub (board only). A FreeRTOS task on core 0 reads the latest release and, on
// request, downloads cezanne.bin into PSRAM while computing its sha256, then writes it to the spare program
// slot only when the checksum matches. Flash writes pause PSRAM reads, which makes the RGB panel (its frame is
// in PSRAM) flicker: writing after the download keeps that to the few seconds of the Installing step.
// The touchscreen loop never waits on it.
// Logs carry no response body. Settings are in NVS, which an update never touches.
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <SHA2Builder.h>
#include <esp_heap_caps.h>
#include "ota.h"

namespace ota {
enum Res : uint8_t { OR_NONE, OR_OK, OR_CONNECTION, OR_CHECKSUM, OR_WRITE };
SemaphoreHandle_t mtx = nullptr;
volatile bool checkNow = false, installNow = false, cancel = false;
volatile bool busy = false;  // downloading or verifying
Release want = {};           // what to install, guarded by mtx
Release found = {}; bool foundOk = false, foundNew = false;  // the check answer, guarded by mtx
volatile int pct = 0; volatile uint8_t phase = 0; volatile bool progressNew = false;  // phase: 0 download, 1 checksum, 2 write
volatile Res result = OR_NONE; volatile int resultPct = 0;

void begin(HTTPClient &http, NetworkClientSecure &tls, const char *url) {
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);  // release files are served from another host
  http.setTimeout(15000);
  http.begin(tls, url);
  http.setUserAgent("CezanneControl");  // GitHub refuses requests without one
}

bool readLatest(Release &r) {
  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();
  HTTPClient http;
  begin(http, tls, OTA_LATEST_URL);
  http.addHeader("Accept", "application/vnd.github+json");
  int code = http.GET();
  bool ok = code == 200 && parseRelease(http.getString().c_str(), r);
  http.end();
  Serial.printf("[ota] GET releases/latest -> http %d%s\n", code, ok ? "" : " (no usable release)");
  if (!ok || r.sha[0]) return ok;
  begin(http, tls, r.shaUrl);  // no digest in the answer: the .sha256 file attached by the build
  code = http.GET();
  ok = code == 200 && parseShaFile(http.getString().c_str(), r.sha);
  http.end();
  Serial.printf("[ota] GET cezanne.bin.sha256 -> http %d\n", code);
  return ok;
}

void progress(uint8_t ph, int p) {
  if (ph != phase || p != pct) { phase = ph; pct = p; progressNew = true; }
}

Res download(const Release &r) {
  uint8_t *img = (uint8_t *)heap_caps_malloc(r.size, MALLOC_CAP_SPIRAM);
  if (!img) { Serial.printf("[ota] no memory for %u bytes\n", (unsigned)r.size); return OR_WRITE; }
  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();
  HTTPClient http;
  begin(http, tls, r.url);
  int code = http.GET();
  int len = http.getSize();
  Serial.printf("[ota] GET %s -> http %d, %d bytes\n", r.version, code, len);
  if (code != 200 || (len > 0 && (uint32_t)len != r.size)) { http.end(); free(img); return OR_CONNECTION; }
  SHA256Builder sha;
  sha.begin();
  NetworkClient *s = http.getStreamPtr();
  uint32_t got = 0, lastData = millis();
  Res res = OR_OK;
  while (got < r.size) {
    if (cancel) { res = OR_NONE; break; }
    size_t avail = s->available();
    if (!avail) {
      if (!http.connected() || millis() - lastData > 15000) { res = OR_CONNECTION; break; }
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    size_t want = r.size - got;
    if (avail < want) want = avail;
    if (want > 4096) want = 4096;
    int n = s->readBytes(img + got, want);
    if (n <= 0) continue;
    lastData = millis();
    sha.add(img + got, n);
    got += n;
    progress(0, (int)((uint64_t)got * 100 / r.size));
  }
  http.end();
  resultPct = pct;
  if (res != OR_OK) { free(img); return res; }
  progress(1, 100);
  uint8_t d[32];
  sha.calculate();
  sha.getBytes(d);
  char hex[65];
  for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", d[i]);
  if (strcmp(hex, r.sha)) { Serial.println("[ota] checksum mismatch: not installed"); free(img); return OR_CHECKSUM; }
  // only now is flash touched
  uint32_t t0 = millis();
  progress(2, 0);
  if (!Update.begin(r.size, U_FLASH)) { Serial.printf("[ota] begin failed: %s\n", Update.errorString()); free(img); return OR_WRITE; }
  for (uint32_t off = 0; off < r.size;) {
    size_t n = r.size - off > 16384 ? 16384 : r.size - off;
    if (Update.write(img + off, n) != n) { res = OR_WRITE; break; }
    off += n;
    progress(2, (int)((uint64_t)off * 100 / r.size));
  }
  free(img);
  if (res != OR_OK) { Serial.printf("[ota] write failed: %s\n", Update.errorString()); Update.abort(); return res; }
  if (!Update.end()) { Serial.printf("[ota] end failed: %s\n", Update.errorString()); return OR_WRITE; }
  Serial.printf("[ota] %s checked and written in %u ms; boots next\n", r.version, (unsigned)(millis() - t0));
  return OR_OK;
}

void taskFn(void *) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(100));
    if (WiFi.status() != WL_CONNECTED) {
      if (checkNow) { checkNow = false; xSemaphoreTake(mtx, portMAX_DELAY); foundOk = false; foundNew = true; xSemaphoreGive(mtx); }
      if (installNow) { installNow = false; resultPct = 0; result = OR_CONNECTION; }
      continue;
    }
    if (checkNow) {
      checkNow = false;
      static Release r;
      bool ok = readLatest(r);
      xSemaphoreTake(mtx, portMAX_DELAY);
      found = r; foundOk = ok; foundNew = true;
      xSemaphoreGive(mtx);
    }
    if (installNow) {
      installNow = false;
      static Release r;
      xSemaphoreTake(mtx, portMAX_DELAY);
      r = want;
      xSemaphoreGive(mtx);
      cancel = false; pct = 0; phase = 0; busy = true;
      Res res = download(r);
      busy = false;
      if (res != OR_NONE) result = res;  // a cancel answers nothing: the screen is already back
      else Serial.println("[ota] cancelled");
    }
  }
}
}  // namespace ota

void otaBegin() {
  ota::mtx = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(ota::taskFn, "ota", 10240, nullptr, 1, nullptr, 0);
}
void otaCheck() { ota::checkNow = true; }
void otaInstall(const Release &r) {
  xSemaphoreTake(ota::mtx, portMAX_DELAY);
  ota::want = r;
  xSemaphoreGive(ota::mtx);
  ota::result = ota::OR_NONE; ota::installNow = true;
}
void otaCancel() { ota::cancel = true; }
bool otaBusy() { return ota::busy || ota::installNow; }
// The latest release (ok false: GitHub could not be read). False while no new answer.
bool otaTakeCheck(Release &r, bool &ok) {
  xSemaphoreTake(ota::mtx, portMAX_DELAY);
  bool fresh = ota::foundNew;
  if (fresh) { r = ota::found; ok = ota::foundOk; ota::foundNew = false; }
  xSemaphoreGive(ota::mtx);
  return fresh;
}
// phase: 0 downloading, 1 checking the checksum, 2 writing to flash.
bool otaTakeProgress(int &pct, int &phase) {
  if (!ota::progressNew) return false;
  ota::progressNew = false; pct = ota::pct; phase = ota::phase;
  return true;
}
// Outcome of an install: 1 written (restart to run it), -1 failed (fail = 1 connection, 2 checksum, 3 write).
int otaTakeResult(int &fail, int &pct) {
  ota::Res r = ota::result;
  if (r == ota::OR_NONE) return 0;
  ota::result = ota::OR_NONE;
  pct = ota::resultPct;
  if (r == ota::OR_OK) return 1;
  fail = r == ota::OR_CHECKSUM ? 2 : r == ota::OR_WRITE ? 3 : 1;
  return -1;
}
