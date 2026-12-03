// Salon1 heater model: Tuya DP mapping, device parsing, target ranges, poll schedule and the command queue.
// Pure C++ (plus ArduinoJson): builds on the PC for tests and on the ESP32.
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <string>
#include <ArduinoJson.h>
#include "settings.h"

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

// Reads switch, mode and temp_set from a device's "status" list.
inline void readStatus(JsonArrayConst st, HeaterState &out) {
  for (JsonObjectConst d : st) {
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
}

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
  readStatus(doc["result"]["status"], out);
  out.valid = true;
  return true;
}

// ---- several heaters ----
struct DevPoll { char id[DEV_ID]; char name[DEV_NAME]; HeaterState s; };
struct Found { char id[DEV_ID]; char name[DEV_NAME]; bool online; };

inline void copyStr(char *dst, const char *src, size_t n) { strncpy(dst, src ? src : "", n - 1); dst[n - 1] = 0; }

// One request for every added heater: GET /v1.0/devices?device_ids=a,b,c
inline std::string devicesPath(const char *const *ids, int n) {
  std::string p = "/v1.0/devices?device_ids=";
  for (int k = 0; k < n; k++) { if (k) p += ','; p += ids[k]; }
  return p;
}

// The batch answer -> each heater of `list`, matched by id (state, name); a heater missing from the
// answer keeps valid = false. uid: the account (for the Add heater list). -1 when not a success.
inline int parseDevices(const char *json, DevPoll *list, int n, char *uid, size_t un) {
  JsonDocument filter, doc;
  filter["success"] = true;
  JsonObject f = filter["result"]["devices"].add<JsonObject>();
  f["id"] = f["name"] = f["online"] = f["uid"] = true;
  f["status"][0]["code"] = true;
  f["status"][0]["value"] = true;
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter)) || !(doc["success"] | false)) return -1;
  int found = 0;
  for (JsonObjectConst d : doc["result"]["devices"].as<JsonArrayConst>()) {
    const char *id = d["id"] | "";
    if (uid && un && d["uid"].is<const char *>()) copyStr(uid, d["uid"], un);
    for (int k = 0; k < n; k++) {
      if (strcmp(list[k].id, id)) continue;
      HeaterState s;
      s.online = d["online"] | false;
      readStatus(d["status"], s);
      s.valid = true;
      s.cmdDone = list[k].s.cmdDone;
      list[k].s = s;
      copyStr(list[k].name, d["name"] | "", DEV_NAME);
      found++;
    }
  }
  return found;
}

// Add heater: the heaters (category qn) of the Tuya cloud project, from
// GET PROJECT_DEVICES_PATH (result.devices) or GET /v1.0/users/{uid}/devices (result = the list); -1 when not a success.
const char *const PROJECT_DEVICES_PATH = "/v1.0/iot-01/associated-users/devices?size=20";
inline int parseAccountHeaters(const char *json, Found *out, int max) {
  JsonDocument filter, doc;
  filter["success"] = true;
  JsonObject f = filter["result"]["devices"].add<JsonObject>();
  f["id"] = f["name"] = f["online"] = f["category"] = true;
  JsonArrayConst list;
  if (!deserializeJson(doc, json, DeserializationOption::Filter(filter)) && doc["result"]["devices"].is<JsonArrayConst>()) {
    list = doc["result"]["devices"].as<JsonArrayConst>();
  } else {
    JsonDocument flat;
    flat["success"] = true;
    JsonObject g = flat["result"].add<JsonObject>();
    g["id"] = g["name"] = g["online"] = g["category"] = true;
    if (deserializeJson(doc, json, DeserializationOption::Filter(flat))) return -1;
    list = doc["result"].as<JsonArrayConst>();
  }
  if (!(doc["success"] | false)) return -1;
  int n = 0;
  for (JsonObjectConst d : list) {
    if (n == max) break;
    if (strcmp(d["category"] | "", "qn")) continue;
    Found &x = out[n++];
    copyStr(x.id, d["id"] | "", DEV_ID);
    copyStr(x.name, d["name"] | "", DEV_NAME);
    x.online = d["online"] | false;
  }
  return n;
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
  char dev[DEV_ID];  // the heater it goes to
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
inline Cmd forDev(Cmd c, const char *dev) { copyStr(c.dev, dev, DEV_ID); return c; }

// One command per request: mode and temp_set must never travel together (the mode change resets the target).
inline std::string commandBody(const Cmd &c) {
  std::string v = c.kind == Cmd::Bool ? (c.b ? "true" : "false")
                : c.kind == Cmd::Int  ? std::to_string(c.i)
                                      : "\"" + std::string(c.s) + "\"";
  return "{\"commands\":[{\"code\":\"" + std::string(c.code) + "\",\"value\":" + v + "}]}";
}

// FIFO of panel commands. A temp_set replaces any queued temp_set for the same heater and is released only once the finger
// is off the dial / ± (hold) and TEMP_DEBOUNCE_MS after its last push, so a drag sends one command.
struct CmdQueue {
  static const int CAP = 3 * MAX_DEVS;  // Away on every heater: switch, mode, temp_set each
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
      for (int k = 0; k < n; k++) if (isTemp(items[k]) && !strcmp(items[k].dev, c.dev)) { removeAt(k); break; }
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
