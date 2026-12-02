// Salon1 heater model: Tuya DP mapping, device parsing, target ranges, poll schedule and the command queue.
// Pure C++ (plus ArduinoJson): builds on the PC for tests and on the ESP32.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <string>
#include <ArduinoJson.h>

enum class HMode : uint8_t { Comfort, Eco, AntiFreeze, Programme, Unknown };
// drives the Settings "Heater connection" row; CS_NONE = not configured (no keys)
enum CloudStatus : uint8_t { CS_NONE, CS_STARTING, CS_OK, CS_ERROR };

inline HMode modeFromDp(const char *v) {
  if (!v) return HMode::Unknown;
  if (!strcmp(v, "comfor")) return HMode::Comfort;
  if (!strcmp(v, "economics")) return HMode::Eco;
  if (!strcmp(v, "antifreezing")) return HMode::AntiFreeze;
  if (!strcmp(v, "p1") || !strcmp(v, "p2") || !strcmp(v, "p3") || !strcmp(v, "prog")) return HMode::Programme;
  return HMode::Unknown;
}
inline const char *dpFromMode(HMode m) {
  switch (m) {
    case HMode::Comfort: return "comfor";
    case HMode::Eco: return "economics";
    case HMode::AntiFreeze: return "antifreezing";
    default: return nullptr;
  }
}

struct HeaterState {
  bool valid = false, online = false, on = false;
  HMode mode = HMode::Unknown;
  float target = 0;
  char modeDp[14] = "";  // raw mode DP (keeps p1/p2/p3/prog apart for Away restore)
  uint32_t cmdDone = 0;  // highest command id finished before this state was read
};

// Parses a GET /v1.0/devices/{id} response. Reads only success, online, switch, mode, temp_set
// (the response also carries local_key, ip, location: never kept).
inline bool parseDevice(const char *json, HeaterState &out) {
  JsonDocument filter;
  filter["success"] = true;
  filter["result"]["online"] = true;
  filter["result"]["status"][0]["code"] = true;
  filter["result"]["status"][0]["value"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) return false;
  if (!(doc["success"] | false)) return false;
  out.online = doc["result"]["online"] | false;
  for (JsonObject d : doc["result"]["status"].as<JsonArray>()) {
    const char *code = d["code"] | "";
    if (!strcmp(code, "switch")) out.on = d["value"] | false;
    else if (!strcmp(code, "mode")) {
      const char *m = d["value"] | "";
      out.mode = modeFromDp(m);
      strncpy(out.modeDp, m, sizeof out.modeDp - 1);
      out.modeDp[sizeof out.modeDp - 1] = 0;
    }
    else if (!strcmp(code, "temp_set")) out.target = (d["value"] | 0) / 10.0f;
  }
  out.valid = true;
  return true;
}

// Panel target range per mode; false when the target can't be changed (anti-freeze fixed 7 °C, programme).
inline bool targetRange(HMode m, float &lo, float &hi) {
  if (m == HMode::Comfort) { lo = 5.0f; hi = 29.0f; return true; }
  if (m == HMode::Eco) { lo = 5.0f; hi = 25.5f; return true; }
  return false;
}

inline int tempDp(float c) { return (int)lroundf(c * 2) * 5; }  // round to 0.5 °C, then x10

const uint32_t POLL_ACTIVE_MS = 15000, POLL_IDLE_MS = 180000, ACTIVE_WINDOW_MS = 120000;
const uint32_t POLL_AFTER_CMD_MS = 2000, TEMP_DEBOUNCE_MS = 700;
inline uint32_t pollInterval(uint32_t now, uint32_t lastTouch) {
  return now - lastTouch < ACTIVE_WINDOW_MS ? POLL_ACTIVE_MS : POLL_IDLE_MS;
}
// A touch brings an idle poll that is further away than the active interval forward to now.
inline uint32_t wakePoll(uint32_t pollAt, uint32_t now) {
  return (int32_t)(pollAt - now) > (int32_t)POLL_ACTIVE_MS ? now : pollAt;
}
// Retry delay after consecutive failures: quick at first, then the idle rate (protects the call quota).
const int OFFLINE_AFTER_FAILS = 3;
inline uint32_t failBackoff(int fails) { return fails < OFFLINE_AFTER_FAILS ? 5000 : POLL_IDLE_MS; }
// Wi-Fi up but no valid clock (no internet, NTP unreachable) for this long -> cloud unreachable.
const uint32_t TIME_WAIT_MS = 30000;
inline bool timeWaitExpired(uint32_t wifiUpAt, uint32_t now) { return now - wifiUpAt >= TIME_WAIT_MS; }

struct Cmd {
  uint32_t id;
  char code[12];
  enum Kind : uint8_t { Bool, Int, Str } kind;
  bool b;
  int i;
  char s[16];
};
inline Cmd cmdBase(const char *code, Cmd::Kind k) {
  Cmd c{};
  strncpy(c.code, code, sizeof c.code - 1);
  c.kind = k;
  return c;
}
inline Cmd cmdBool(const char *code, bool v) { Cmd c = cmdBase(code, Cmd::Bool); c.b = v; return c; }
inline Cmd cmdInt(const char *code, int v) { Cmd c = cmdBase(code, Cmd::Int); c.i = v; return c; }
inline Cmd cmdStr(const char *code, const char *v) { Cmd c = cmdBase(code, Cmd::Str); strncpy(c.s, v, sizeof c.s - 1); return c; }

// One command per request: mode and temp_set must never travel together (the mode change resets the target).
inline std::string commandBody(const Cmd &c) {
  std::string v = c.kind == Cmd::Bool ? (c.b ? "true" : "false")
                : c.kind == Cmd::Int  ? std::to_string(c.i)
                                      : "\"" + std::string(c.s) + "\"";
  return "{\"commands\":[{\"code\":\"" + std::string(c.code) + "\",\"value\":" + v + "}]}";
}

// FIFO of panel commands. A temp_set replaces any queued temp_set and is released only once the finger
// is off the dial / ± (hold) and TEMP_DEBOUNCE_MS after its last push, so a drag sends one command.
struct CmdQueue {
  static const int CAP = 8;
  Cmd items[CAP];
  int n = 0;
  uint32_t tempPushedAt = 0;
  bool held = false;

  void setHold(bool h) { held = h; }
  // Drops every queued command (cloud unreachable); returns the highest id dropped, 0 if none.
  uint32_t clear() {
    uint32_t last = 0;
    for (int k = 0; k < n; k++) if (items[k].id > last) last = items[k].id;
    n = 0;
    return last;
  }

  static bool isTemp(const Cmd &c) { return !strcmp(c.code, "temp_set"); }
  void removeAt(int k) { for (int j = k; j < n - 1; j++) items[j] = items[j + 1]; n--; }

  void push(const Cmd &c, uint32_t now) {
    if (isTemp(c)) {
      tempPushedAt = now;
      for (int k = 0; k < n; k++) if (isTemp(items[k])) { removeAt(k); break; }
    }
    if (n == CAP) {
      int k = 0;
      while (k < n && isTemp(items[k])) k++;
      removeAt(k < n ? k : 0);
    }
    items[n++] = c;
  }
  bool pop(uint32_t now, Cmd &out) {
    if (!n) return false;
    if (isTemp(items[0]) && (held || (int32_t)(now - tempPushedAt) < (int32_t)TEMP_DEBOUNCE_MS)) return false;
    out = items[0];
    removeAt(0);
    return true;
  }
};
