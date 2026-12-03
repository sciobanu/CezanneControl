// Settings › Tuya account: the keys of the user's Tuya cloud project, kept in NVS like every other setting
// (tuDc, tuId, tuSec) and never part of the firmware. The secret is never drawn: only its last 4 characters.
// Pure C++: builds on the PC for tests and on the ESP32.
#pragma once
#include <ctype.h>
#include <string.h>
#include "heater.h"  // copyStr

struct DataCentre { const char *id, *en, *fr, *host; };
const DataCentre DCS[] = {
  {"eu", "Central Europe", "Europe centrale", "https://openapi.tuyaeu.com"},
  {"weu", "Western Europe", "Europe de l’Ouest", "https://openapi-weaz.tuyaeu.com"},
  {"us", "Western America", "Amérique de l’Ouest", "https://openapi.tuyaus.com"},
  {"ueaz", "Eastern America", "Amérique de l’Est", "https://openapi-ueaz.tuyaus.com"},
  {"in", "India", "Inde", "https://openapi.tuyain.com"},
  {"sg", "Singapore", "Singapour", "https://openapi-sg.iotbing.com"},
  {"cn", "China", "Chine", "https://openapi.tuyacn.com"},
};
const int NDCS = sizeof DCS / sizeof DCS[0];
const int DC_DEFAULT = 0;
const size_t KEY_BYTES = 64;

inline int dcIndex(const char *id) {
  if (!id) return -1;
  for (int i = 0; i < NDCS; i++) if (!strcmp(DCS[i].id, id)) return i;
  return -1;
}

struct TuyaAccount { int dc; char id[KEY_BYTES]; char secret[KEY_BYTES]; };

// A Tuya Access ID / Secret: 8 or more ASCII letters and digits.
inline bool keyValid(const char *k) {
  if (!k || strlen(k) < 8) return false;
  for (const char *p = k; *p; p++) if (!isalnum((unsigned char)*p) || (unsigned char)*p > 127) return false;
  return true;
}

// Copies with the spaces at both ends removed (typed keys often carry one).
inline void copyTrim(char *dst, const char *src, size_t n) {
  if (!src) src = "";
  while (*src == ' ') src++;
  size_t len = strlen(src);
  while (len && src[len - 1] == ' ') len--;
  if (len >= n) len = n - 1;
  memcpy(dst, src, len); dst[len] = 0;
}

inline void accountSet(TuyaAccount &a, const char *dc, const char *id, const char *secret) {
  int k = dcIndex(dc);
  a.dc = k >= 0 ? k : DC_DEFAULT;
  copyTrim(a.id, id, sizeof a.id);
  copyTrim(a.secret, secret, sizeof a.secret);
}

// Usable: a known data centre and both keys (the .example placeholders don't count).
inline bool accountReady(const TuyaAccount &a) {
  return a.dc >= 0 && a.dc < NDCS && keyValid(a.id) && keyValid(a.secret);
}

// "••••••••••••3f9c": 12 dots and the last 4 characters; only dots when the key is short.
inline void maskKey(const char *k, char *b, size_t n) {
  static const char *DOT = "•";
  size_t len = k ? strlen(k) : 0, dots = len > 8 ? 12 : len;
  b[0] = 0;
  for (size_t i = 0; i < dots && strlen(b) + 4 < n; i++) strcat(b, DOT);
  if (len > 8 && strlen(b) + 5 < n) strcat(b, k + len - 4);
}
