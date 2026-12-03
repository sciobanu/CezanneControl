// Firmware updates from GitHub (Settings › About): the latest release, which version is newer, what happened at
// boot after an update, when to check. Releases are built by GitHub Actions from the public code (no secret in
// them) and carry cezanne.bin with its sha256. Pure C++: builds on the PC for tests and on the ESP32.
#pragma once
#include <ArduinoJson.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const OTA_LATEST_URL = "https://api.github.com/repos/sciobanu/CezanneControl/releases/latest";
const uint32_t OTA_SLOT_BYTES = 0x300000;  // app0 / app1 in app3M_fat9M_16MB
const int OTA_NOTES = 3, OTA_NOTE_BYTES = 120;

struct Release {
  char version[16];
  char url[200], shaUrl[200];
  uint32_t size;
  char sha[65];   // lower-case hex; empty until read from shaUrl
  char date[11];  // YYYY-MM-DD
  char notes[OTA_NOTES][OTA_NOTE_BYTES];
  int nnotes;
};

// "1.10" > "1.9": compared number by number.
inline bool versionNewer(const char *a, const char *b) {
  if (!a || !b || !isdigit((unsigned char)*a)) return false;
  while (*a || *b) {
    long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
    if (x != y) return x > y;
    if (*a == '.') a++;
    if (*b == '.') b++;
    if (!*a && !*b) break;
  }
  return false;
}

inline bool hex64(const char *s, char out[65]) {
  for (int i = 0; i < 64; i++) {
    if (!isxdigit((unsigned char)s[i])) return false;
    out[i] = (char)tolower((unsigned char)s[i]);
  }
  out[64] = 0;
  return true;
}

// The firmware's sha256 from a "cezanne.bin.sha256" file ("<64 hex>  cezanne.bin").
inline bool parseShaFile(const char *txt, char out[65]) {
  if (!txt) return false;
  while (*txt == ' ' || *txt == '\n') txt++;
  return strlen(txt) >= 64 && hex64(txt, out) && (!txt[64] || isspace((unsigned char)txt[64]));
}

// GET OTA_LATEST_URL -> Release. False when there is no usable firmware in it.
inline bool parseRelease(const char *json, Release &r) {
  memset(&r, 0, sizeof r);
  JsonDocument filter, d;
  filter["tag_name"] = filter["body"] = filter["published_at"] = true;
  JsonObject a = filter["assets"].add<JsonObject>();
  a["name"] = a["size"] = a["digest"] = a["browser_download_url"] = true;
  if (deserializeJson(d, json, DeserializationOption::Filter(filter))) return false;
  const char *tag = d["tag_name"] | "";
  if (*tag == 'v') tag++;
  if (!isdigit((unsigned char)*tag)) return false;
  snprintf(r.version, sizeof r.version, "%s", tag);
  snprintf(r.date, sizeof r.date, "%.10s", d["published_at"] | "");
  for (JsonObjectConst x : d["assets"].as<JsonArrayConst>()) {
    const char *name = x["name"] | "";
    if (!strcmp(name, "cezanne.bin")) {
      snprintf(r.url, sizeof r.url, "%s", x["browser_download_url"] | "");
      r.size = x["size"] | 0u;
      const char *dg = x["digest"] | "";
      if (!strncmp(dg, "sha256:", 7) && strlen(dg) == 71) hex64(dg + 7, r.sha);
    } else if (!strcmp(name, "cezanne.bin.sha256")) {
      snprintf(r.shaUrl, sizeof r.shaUrl, "%s", x["browser_download_url"] | "");
    }
  }
  if (!r.url[0] || !r.size || r.size > OTA_SLOT_BYTES || (!r.sha[0] && !r.shaUrl[0])) return false;
  // release notes: the first "- " / "* " lines of the body
  const char *p = d["body"] | "";
  while (*p && r.nnotes < OTA_NOTES) {
    const char *e = p;
    while (*e && *e != '\n' && *e != '\r') e++;
    if ((p[0] == '-' || p[0] == '*') && p[1] == ' ') {
      int len = (int)(e - p - 2);
      if (len >= OTA_NOTE_BYTES) len = OTA_NOTE_BYTES - 1;
      memcpy(r.notes[r.nnotes], p + 2, len); r.notes[r.nnotes][len] = 0;
      r.nnotes++;
    }
    p = e;
    while (*p == '\n' || *p == '\r') p++;
  }
  return true;
}

// "1.7 MB" / "1,7 Mo".
inline void sizeText(uint32_t bytes, bool fr, char *b, size_t n) {
  int tenths = (int)((bytes + 52428) / 104858);  // MB with one decimal, rounded
  snprintf(b, n, fr ? "%d,%d Mo" : "%d.%d MB", tenths / 10, tenths % 10);
}

// What the boot after an install means: the new version runs, or the panel went back to the one it left.
enum OtaBoot { OB_NONE, OB_UPDATED, OB_WENT_BACK };
inline OtaBoot otaBootOutcome(const char *running, const char *from, const char *to) {
  if (!to || !*to) return OB_NONE;
  if (!strcmp(running, to)) return OB_UPDATED;
  if (from && !strcmp(running, from)) return OB_WENT_BACK;
  return OB_NONE;
}

// Automatic check: 2 min after Wi-Fi and clock are up, then once a day.
const uint32_t OTA_FIRST_CHECK_MS = 120000, OTA_CHECK_EVERY_MS = 86400000;
inline bool otaCheckDue(uint32_t now, uint32_t lastCheck, bool checked, uint32_t onlineSince) {
  if (!checked) return now - onlineSince >= OTA_FIRST_CHECK_MS;
  return now - lastCheck >= OTA_CHECK_EVERY_MS;
}
