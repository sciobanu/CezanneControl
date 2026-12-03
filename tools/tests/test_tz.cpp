// Host tests for tz.h: the zone list and the UTC offset computed from each zone's POSIX rule, checked
// against the C library reading the same rule.
#include "check.h"
#include "tz.h"
#include <stdlib.h>
#include <time.h>

// The C library's offset for a POSIX rule at a UTC instant.
static int32_t libcOffset(const char *posix, time_t t) {
  setenv("TZ", posix, 1); tzset();
  struct tm lt; localtime_r(&t, &lt);
  return (int32_t)lt.tm_gmtoff;
}

TEST(tz_list) {
  CHECK(NZONES == 24);
  CHECK(zoneIndex("paris") == TZ_DEFAULT); CHECK_EQ_STR(ZONES[TZ_DEFAULT].posix, "CET-1CEST,M3.5.0,M10.5.0/3");
  CHECK(zoneIndex("bucharest") >= 0); CHECK(zoneIndex("utc") == NZONES - 1);
  CHECK(zoneIndex("atlantis") == -1); CHECK(zoneIndex("") == -1); CHECK(zoneIndex(nullptr) == -1);
  for (int i = 1; i < NZONES; i++) CHECK(ZONES[i].region >= ZONES[i - 1].region);  // grouped by region
}
TEST(tz_offsets_match_libc_all_year) {  // every zone, every 6 hours of 2026 and 2027
  int bad = 0;
  for (int i = 0; i < NZONES; i++)
    for (time_t t = 1767225600; t < 1767225600 + 2 * 365 * 86400; t += 6 * 3600)
      if (utcOffsetAt(ZONES[i].posix, t) != libcOffset(ZONES[i].posix, t)) { if (bad++ < 5) std::printf("  %s at %lld\n", ZONES[i].id, (long long)t); }
  CHECK(bad == 0);
  unsetenv("TZ"); tzset();
}
TEST(tz_offsets_around_switches) {  // minute by minute around the 2026 European and US switches
  const char *eu = ZONES[zoneIndex("paris")].posix, *ny = ZONES[zoneIndex("newyork")].posix, *syd = ZONES[zoneIndex("sydney")].posix;
  int bad = 0;
  const time_t at[] = {1774746000, 1792890000, 1772953200, 1793512800, 1775318400, 1791043200};  // EU Mar/Oct, US Mar/Nov, AU Apr/Oct (UTC)
  for (time_t c : at)
    for (time_t t = c - 7200; t <= c + 7200; t += 60)
      for (const char *z : {eu, ny, syd}) if (utcOffsetAt(z, t) != libcOffset(z, t)) bad++;
  CHECK(bad == 0);
  unsetenv("TZ"); tzset();
}
TEST(tz_offset_text) {
  char b[16];
  offsetText(3600, b, sizeof b); CHECK_EQ_STR(b, "UTC+1");
  offsetText(0, b, sizeof b); CHECK_EQ_STR(b, "UTC+0");
  offsetText(19800, b, sizeof b); CHECK_EQ_STR(b, "UTC+5:30");
  offsetText(-18000, b, sizeof b); CHECK_EQ_STR(b, "UTC-5");
  offsetText(-12600, b, sizeof b); CHECK_EQ_STR(b, "UTC-3:30");
  CHECK(zoneHasDst(zoneIndex("paris"))); CHECK(!zoneHasDst(zoneIndex("tokyo")));
}
TEST(tz_bad_rule_is_utc) {
  CHECK(utcOffsetAt("", 0) == 0); CHECK(utcOffsetAt("garbage", 0) == 0); CHECK(utcOffsetAt(nullptr, 0) == 0);
}

int main() {
  RUN(tz_list); RUN(tz_offsets_match_libc_all_year); RUN(tz_offsets_around_switches); RUN(tz_offset_text); RUN(tz_bad_rule_is_utc);
  return REPORT("test_tz");
}
