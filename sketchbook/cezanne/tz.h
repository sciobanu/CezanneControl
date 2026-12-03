// Time zones for Settings › Time zone: the panel clock follows the chosen zone's POSIX rule (summer time
// included); the weather place never changes it. utcOffsetAt() reads the same rules as the C library, so the
// list can show each zone's current offset without switching the clock's own zone.
// Pure C++: builds on the PC for tests and on the ESP32.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum TzRegion : uint8_t { TZR_EUROPE, TZR_AMERICAS, TZR_AFRICA, TZR_ASIA, TZR_OTHER };
struct Zone { const char *id; TzRegion region; const char *en, *fr, *posix; };

const Zone ZONES[] = {
  {"london", TZR_EUROPE, "London · Dublin · Lisbon", "Londres · Dublin · Lisbonne", "GMT0BST,M3.5.0/1,M10.5.0"},
  {"paris", TZR_EUROPE, "Paris · Berlin · Madrid · Rome", "Paris · Berlin · Madrid · Rome", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"bucharest", TZR_EUROPE, "Bucharest · Athens · Helsinki · Kyiv", "Bucarest · Athènes · Helsinki · Kyiv", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {"istanbul", TZR_EUROPE, "Istanbul · Minsk", "Istanbul · Minsk", "<+03>-3"},
  {"moscow", TZR_EUROPE, "Moscow", "Moscou", "MSK-3"},
  {"newyork", TZR_AMERICAS, "New York · Toronto · Miami", "New York · Toronto · Miami", "EST5EDT,M3.2.0,M11.1.0"},
  {"chicago", TZR_AMERICAS, "Chicago · Houston", "Chicago · Houston", "CST6CDT,M3.2.0,M11.1.0"},
  {"denver", TZR_AMERICAS, "Denver · Calgary", "Denver · Calgary", "MST7MDT,M3.2.0,M11.1.0"},
  {"phoenix", TZR_AMERICAS, "Phoenix", "Phoenix", "MST7"},
  {"la", TZR_AMERICAS, "Los Angeles · Vancouver", "Los Angeles · Vancouver", "PST8PDT,M3.2.0,M11.1.0"},
  {"mexico", TZR_AMERICAS, "Mexico City", "Mexico", "CST6"},
  {"saopaulo", TZR_AMERICAS, "São Paulo · Buenos Aires", "São Paulo · Buenos Aires", "<-03>3"},
  {"lagos", TZR_AFRICA, "Lagos · Algiers · Tunis", "Lagos · Alger · Tunis", "WAT-1"},
  {"cairo", TZR_AFRICA, "Cairo", "Le Caire", "EET-2EEST,M4.5.5/0,M10.5.4/24"},
  {"joburg", TZR_AFRICA, "Johannesburg", "Johannesburg", "SAST-2"},
  {"nairobi", TZR_AFRICA, "Nairobi · Riyadh", "Nairobi · Riyad", "EAT-3"},
  {"dubai", TZR_AFRICA, "Dubai", "Dubaï", "<+04>-4"},
  {"india", TZR_ASIA, "Delhi · Mumbai", "Delhi · Bombay", "IST-5:30"},
  {"bangkok", TZR_ASIA, "Bangkok · Jakarta", "Bangkok · Jakarta", "<+07>-7"},
  {"singapore", TZR_ASIA, "Singapore · Beijing · Hong Kong", "Singapour · Pékin · Hong Kong", "<+08>-8"},
  {"tokyo", TZR_ASIA, "Tokyo · Seoul", "Tokyo · Séoul", "JST-9"},
  {"sydney", TZR_ASIA, "Sydney · Melbourne", "Sydney · Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
  {"auckland", TZR_ASIA, "Auckland · Wellington", "Auckland · Wellington", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
  {"utc", TZR_OTHER, "UTC (universal time)", "UTC (temps universel)", "UTC0"},
};
const int NZONES = sizeof ZONES / sizeof ZONES[0];
const int TZ_DEFAULT = 1;  // Paris: what the panel used before the setting existed

inline int zoneIndex(const char *id) {
  if (!id) return -1;
  for (int i = 0; i < NZONES; i++) if (!strcmp(ZONES[i].id, id)) return i;
  return -1;
}
inline bool zoneHasDst(int i) { return i >= 0 && i < NZONES && strchr(ZONES[i].posix, ','); }

namespace tzd {
// Days since 1970-01-01 of a civil date (H. Hinnant's algorithm).
inline long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + (long)(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
}
inline int yearOf(time_t t) {  // civil year of a UTC instant
  long z = (long)(t >= 0 ? t / 86400 : (t - 86399) / 86400) + 719468;
  long era = (z >= 0 ? z : z - 146096) / 146097;
  unsigned doe = (unsigned)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  int m = mp < 10 ? mp + 3 : mp - 9;
  return (int)(yoe + era * 400) + (m <= 2);
}
// "[+-]hh[:mm[:ss]]" -> seconds; advances p. False when no digit.
inline bool hms(const char *&p, long &out) {
  int sign = 1;
  if (*p == '+' || *p == '-') sign = *p++ == '-' ? -1 : 1;
  if (*p < '0' || *p > '9') return false;
  long v[3] = {0, 0, 0};
  for (int k = 0; k < 3; k++) {
    while (*p >= '0' && *p <= '9') v[k] = v[k] * 10 + (*p++ - '0');
    if (k < 2 && *p == ':' && p[1] >= '0' && p[1] <= '9') p++; else break;
  }
  out = sign * (v[0] * 3600 + v[1] * 60 + v[2]);
  return true;
}
inline bool name(const char *&p) {
  if (*p == '<') { const char *e = strchr(p, '>'); if (!e) return false; p = e + 1; return true; }
  const char *s = p;
  while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) p++;
  return p - s >= 3;
}
struct Rule { int m, w, d; long time; };
inline bool rule(const char *&p, Rule &r) {  // "Mm.w.d[/time]"
  if (*p++ != 'M') return false;
  if (sscanf(p, "%d.%d.%d", &r.m, &r.w, &r.d) != 3) return false;
  while (*p && *p != '/' && *p != ',') p++;
  r.time = 7200;
  if (*p == '/') { p++; if (!hms(p, r.time)) return false; }
  return true;
}
// Local seconds since the epoch at which a rule fires in year y.
inline long fire(const Rule &r, int y) {
  long first = daysFromCivil(y, r.m, 1);
  int wd = (int)((first + 4) % 7);  // 1970-01-01 was a Thursday
  long day = first + (r.d - wd + 7) % 7 + (r.w - 1) * 7;
  long next = r.m == 12 ? daysFromCivil(y + 1, 1, 1) : daysFromCivil(y, r.m + 1, 1);
  while (day >= next) day -= 7;  // week 5 = the last one
  return day * 86400 + r.time;
}
}  // namespace tzd

// UTC offset in seconds (east positive) of a POSIX TZ rule at a UTC instant; 0 when the rule can't be read.
inline int32_t utcOffsetAt(const char *posix, time_t t) {
  if (!posix) return 0;
  const char *p = posix;
  long stdW, dstW;
  if (!tzd::name(p) || !tzd::hms(p, stdW)) return 0;
  long stdOff = -stdW;
  if (!*p) return (int32_t)stdOff;
  if (!tzd::name(p)) return (int32_t)stdOff;
  long dstOff = stdOff + 3600;
  if (*p && *p != ',' && tzd::hms(p, dstW)) dstOff = -dstW;
  tzd::Rule a, b;
  if (*p++ != ',' || !tzd::rule(p, a) || *p++ != ',' || !tzd::rule(p, b)) return (int32_t)stdOff;
  int y = tzd::yearOf(t + stdOff);
  long start = tzd::fire(a, y) - stdOff, end = tzd::fire(b, y) - dstOff;  // start in standard time, end in summer time
  bool dst = start < end ? (t >= start && t < end) : !(t >= end && t < start);
  return (int32_t)(dst ? dstOff : stdOff);
}

// "UTC+1", "UTC+5:30", "UTC-5", "UTC+0".
inline void offsetText(int32_t sec, char *b, size_t n) {
  int a = sec < 0 ? -sec : sec, h = a / 3600, m = (a % 3600) / 60;
  if (m) snprintf(b, n, "UTC%c%d:%02d", sec < 0 ? '-' : '+', h, m);
  else snprintf(b, n, "UTC%c%d", sec < 0 ? '-' : '+', h);
}
