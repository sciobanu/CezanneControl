// Tuya cloud link for Radiateur Salon1 (board only). A FreeRTOS task on core 0 sends queued panel
// commands and polls the heater (adaptive: 15 s while the panel is in use, 3 min otherwise), so the
// touchscreen loop on core 1 never waits on HTTPS. Never logs the secret, the token or response bodies
// (the device response carries local_key and location). Keep Core Debug Level at Info or lower:
// at Debug/Verbose HTTPClient prints request headers (access_token, sign) to serial.
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <sys/time.h>
#include "heater.h"
#include "tuya_sign.h"
#include "tuya_secrets.h"

namespace cloud {
const char *HOST = "https://openapi.tuyaeu.com";
const char *DEVICE = TUYA_DEVICE_ID;  // the one heater commanded (tuya_secrets.h)

SemaphoreHandle_t mtx = nullptr;
CmdQueue queue;                 // guarded by mtx
HeaterState snap; bool snapNew = false;  // guarded by mtx
volatile uint32_t touchAt = 0;
volatile bool hold = false;  // finger on the dial / ±
volatile CloudStatus status = CS_NONE;  // CS_STARTING once configured
volatile uint32_t calls = 0;
volatile bool pollNow = false;       // Settings: Test button / link moved
volatile uint32_t lastPollAt = 0;    // millis() of the last finished poll (token fetch included)
volatile int8_t lastPollOk = 0;      // its outcome: 1 ok, -1 failed
void notePoll(bool ok) { lastPollOk = ok ? 1 : -1; lastPollAt = millis() | 1; }  // | 1: never 0
bool readOnly = true;
std::string token;
uint32_t tokenUntil = 0;  // millis()
NetworkClientSecure tls;

bool configured() { return strncmp(TUYA_ACCESS_ID, "PASTE_", 6) && strncmp(TUYA_ACCESS_SECRET, "PASTE_", 6); }

std::string nowMs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  char b[24];
  snprintf(b, sizeof b, "%llu", (unsigned long long)tv.tv_sec * 1000ULL + tv.tv_usec / 1000);
  return b;
}

// Signed request; returns the HTTP code (<= 0 on transport errors) and the body in `out`.
int request(const char *method, const std::string &path, const std::string &body, bool withToken, String &out) {
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(tls, String(HOST) + path.c_str())) return -1;
  std::string t = nowMs(), tok = withToken ? token : "";
  http.addHeader("client_id", TUYA_ACCESS_ID);
  http.addHeader("t", t.c_str());
  http.addHeader("sign_method", "HMAC-SHA256");
  http.addHeader("sign", tuyaSign(TUYA_ACCESS_ID, TUYA_ACCESS_SECRET, tok, t, method, path, body).c_str());
  if (withToken) http.addHeader("access_token", tok.c_str());
  http.addHeader("Content-Type", "application/json");
  int code = !strcmp(method, "POST") ? http.POST((uint8_t *)body.data(), body.size()) : http.GET();
  calls = calls + 1;
  if (code > 0) out = http.getString();
  http.end();
  return code;
}

// Tuya result code of a response (0 when success), read without keeping anything else.
int tuyaCode(const String &body, bool *success = nullptr) {
  JsonDocument filter, d;
  filter["success"] = true;
  filter["code"] = true;
  if (deserializeJson(d, body, DeserializationOption::Filter(filter))) return -1;
  bool ok = d["success"] | false;
  if (success) *success = ok;
  return ok ? 0 : (d["code"] | -1);
}

void logCall(const char *what, int http, int code) {
  Serial.printf("[tuya] %s -> http %d code %d calls=%u\n", what, http, code, (unsigned)calls);
}

bool fetchToken() {
  String out;
  int http = request("GET", "/v1.0/token?grant_type=1", "", false, out);
  JsonDocument filter, d;
  filter["success"] = true;
  filter["code"] = true;
  filter["result"]["access_token"] = true;
  filter["result"]["expire_time"] = true;
  bool ok = http == 200 && !deserializeJson(d, out, DeserializationOption::Filter(filter)) && (d["success"] | false);
  logCall("GET /v1.0/token", http, ok ? 0 : (d["code"] | -1));
  if (!ok) return false;
  token = d["result"]["access_token"] | "";
  uint32_t exp = d["result"]["expire_time"] | 7200;
  tokenUntil = millis() + (exp > 120 ? exp - 60 : exp) * 1000;
  return !token.empty();
}

void publish(const HeaterState &s) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  snap = s; snapNew = true;
  xSemaphoreGive(mtx);
}

void dropTokenIfInvalid(int code) { if (code == 1010 || code == 1011) token.clear(); }

bool poll(uint32_t cmdDone, HeaterState &out) {
  String body;
  int http = request("GET", std::string("/v1.0/devices/") + DEVICE, "", true, body);
  HeaterState s;
  bool ok = http == 200 && parseDevice(body.c_str(), s);
  int code = ok ? 0 : tuyaCode(body);
  logCall("GET /v1.0/devices/{id}", http, code);
  dropTokenIfInvalid(code);
  if (!ok) return false;
  s.cmdDone = cmdDone;
  out = s;
  return true;
}

bool send(const Cmd &c) {
  String body;
  int http = request("POST", std::string("/v1.0/iot-03/devices/") + DEVICE + "/commands", commandBody(c), true, body);
  bool success = false;
  int code = http == 200 ? tuyaCode(body, &success) : -1;
  char what[48];
  snprintf(what, sizeof what, "POST commands %s", c.code);
  logCall(what, http, code);
  dropTokenIfInvalid(code);
  return http == 200 && success;
}

// Cloud unreachable: report OFFLINE and drop queued commands so they can't fire much later.
void markOffline(const HeaterState &last, uint32_t &done) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  uint32_t dropped = queue.clear();
  xSemaphoreGive(mtx);
  if (dropped > done) { done = dropped; Serial.println("[tuya] offline: queued commands dropped"); }
  HeaterState s = last; s.valid = true; s.online = false; s.cmdDone = done;
  publish(s);
}

void taskFn(void *) {
  uint32_t pollAt = 0, done = 0, wifiUpAt = 0, seenTouch = touchAt;
  int fails = 0;
  bool wifiWasUp = false, timeLate = false;
  HeaterState last;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    if (WiFi.status() != WL_CONNECTED) { wifiWasUp = false; continue; }  // the No Wi-Fi screen covers this
    if (!wifiWasUp) { wifiWasUp = true; wifiUpAt = millis(); }
    if (time(nullptr) < 1700000000) {  // signing needs real time: no NTP usually means no internet
      if (!timeLate && timeWaitExpired(wifiUpAt, millis())) { timeLate = true; status = CS_ERROR; markOffline(last, done); }
      continue;
    }
    timeLate = false;
    if (token.empty() || (int32_t)(millis() - tokenUntil) >= 0) {
      if (!fetchToken()) {
        notePoll(false);
        status = CS_ERROR;
        if (++fails >= OFFLINE_AFTER_FAILS) markOffline(last, done);
        vTaskDelay(pdMS_TO_TICKS(failBackoff(fails)));
        continue;
      }
    }
    uint32_t t = touchAt;
    if (t != seenTouch) { seenTouch = t; pollAt = wakePoll(pollAt, millis()); }
    if (pollNow) { pollNow = false; pollAt = millis(); }
    Cmd c;
    xSemaphoreTake(mtx, portMAX_DELAY);
    queue.setHold(hold);
    bool have = queue.pop(millis(), c);
    xSemaphoreGive(mtx);
    if (have) {
      if (readOnly) Serial.printf("[tuya] read-only: dropped %s\n", c.code);
      else send(c);
      done = c.id;  // sent or not, the next poll shows the heater's real state
      pollAt = millis() + POLL_AFTER_CMD_MS;
      continue;
    }
    if ((int32_t)(millis() - pollAt) < 0) continue;
    HeaterState s;
    bool ok = poll(done, s);
    notePoll(ok);
    if (ok) {
      fails = 0; status = CS_OK; last = s; publish(s);
      pollAt = millis() + pollInterval(millis(), touchAt);
    } else {
      status = CS_ERROR;
      if (++fails >= OFFLINE_AFTER_FAILS) markOffline(last, done);
      pollAt = millis() + (fails < OFFLINE_AFTER_FAILS ? failBackoff(fails) : pollInterval(millis(), touchAt));
    }
  }
}
}  // namespace cloud

// Starts the cloud task (core 0). Does nothing while tuya_secrets.h still holds the placeholders.
void cloudBegin(bool readOnly) {
  if (!cloud::configured()) { Serial.println("[tuya] not set up (tuya_secrets.h)"); return; }
  cloud::readOnly = readOnly;
  cloud::status = CS_STARTING;
  cloud::mtx = xSemaphoreCreateMutex();
  cloud::tls.useBuiltinCACertBundle();
  xTaskCreatePinnedToCore(cloud::taskFn, "tuya", 12288, nullptr, 1, nullptr, 0);
  Serial.printf("[tuya] started%s\n", readOnly ? " (read-only)" : "");
}
void cloudSubmit(const Cmd &c) {
  if (!cloud::mtx) return;
  xSemaphoreTake(cloud::mtx, portMAX_DELAY);
  cloud::queue.push(c, millis());
  xSemaphoreGive(cloud::mtx);
}
bool cloudTake(HeaterState &out) {
  if (!cloud::mtx) return false;
  xSemaphoreTake(cloud::mtx, portMAX_DELAY);
  bool fresh = cloud::snapNew;
  if (fresh) { out = cloud::snap; cloud::snapNew = false; }
  xSemaphoreGive(cloud::mtx);
  return fresh;
}
void cloudTouch(uint32_t lastTouch, bool holdTemp) { cloud::touchAt = lastTouch; cloud::hold = holdTemp; }
CloudStatus cloudState() { return cloud::status; }
uint32_t cloudCalls() { return cloud::calls; }
void cloudPollNow() { cloud::pollNow = true; }
// Outcome of the first poll that finished after `since` (millis): 0 none yet, 1 ok, -1 failed.
int cloudTestResult(uint32_t since) {
  uint32_t at = cloud::lastPollAt;
  if (!at || (int32_t)(at - since) < 0) return 0;
  return cloud::lastPollOk;
}
