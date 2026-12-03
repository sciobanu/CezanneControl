// Host tests for ota.h: versions, the GitHub release answer, the boot outcome after an update, the check schedule.
#include "check.h"
#include "ota.h"
#include <fstream>
#include <sstream>

static std::string fixture(const char *name) {
  std::ifstream f(std::string(FIXTURES) + name);
  std::stringstream s; s << f.rdbuf(); return s.str();
}

TEST(ota_version_compare) {
  CHECK(versionNewer("1.2", "1.1"));
  CHECK(versionNewer("1.10", "1.9"));   // numbers, not text
  CHECK(versionNewer("2.0", "1.12"));
  CHECK(!versionNewer("1.1", "1.1"));
  CHECK(!versionNewer("1.0", "1.1"));
  CHECK(!versionNewer("", "1.1")); CHECK(!versionNewer("abc", "1.1")); CHECK(!versionNewer(nullptr, "1.1"));
}

TEST(ota_parse_release) {
  std::string j = fixture("github_release.json");
  Release r;
  CHECK(parseRelease(j.c_str(), r));
  CHECK_EQ_STR(r.version, "1.2");
  CHECK_EQ_STR(r.url, "https://github.com/sciobanu/CezanneControl/releases/download/v1.2/cezanne.bin");
  CHECK(r.size == 1734512);
  CHECK_EQ_STR(r.sha, "8f3a6b0c1d2e3f405162738495a6b7c8d9e0f1a2b3c4d5e6f708192a3b4c5d6e");
  CHECK_EQ_STR(r.shaUrl, "https://github.com/sciobanu/CezanneControl/releases/download/v1.2/cezanne.bin.sha256");
  CHECK_EQ_STR(r.date, "2026-12-04");
  CHECK(r.nnotes == 3);
  CHECK_EQ_STR(r.notes[0], "Settings › Tuya account: the Tuya keys are entered on the panel");
  CHECK_EQ_STR(r.notes[2], "Smaller fixes on the Weather page");
}

TEST(ota_parse_release_without_digest) {  // older GitHub answers: the checksum comes from cezanne.bin.sha256
  Release r;
  CHECK(parseRelease("{\"tag_name\":\"v1.3\",\"body\":\"\",\"assets\":[{\"name\":\"cezanne.bin\",\"size\":10,"
                     "\"browser_download_url\":\"https://x/cezanne.bin\"},{\"name\":\"cezanne.bin.sha256\",\"size\":77,"
                     "\"browser_download_url\":\"https://x/cezanne.bin.sha256\"}]}", r));
  CHECK_EQ_STR(r.version, "1.3"); CHECK_EQ_STR(r.sha, ""); CHECK_EQ_STR(r.shaUrl, "https://x/cezanne.bin.sha256");
  CHECK(r.nnotes == 0);
}

TEST(ota_parse_release_rejects) {
  Release r;
  CHECK(!parseRelease("{\"message\":\"Not Found\"}", r));
  CHECK(!parseRelease("{\"tag_name\":\"v1.2\",\"assets\":[]}", r));  // no firmware attached
  CHECK(!parseRelease("<html>", r));
  CHECK(!parseRelease("{\"tag_name\":\"v1.2\",\"assets\":[{\"name\":\"cezanne.bin\",\"size\":4000000,"
                      "\"browser_download_url\":\"https://x/cezanne.bin\"}]}", r));  // bigger than the program slot
}

TEST(ota_sha_file) {
  char h[65];
  CHECK(parseShaFile("8F3A6B0C1D2E3F405162738495A6B7C8D9E0F1A2B3C4D5E6F708192A3B4C5D6E  cezanne.bin\n", h));
  CHECK_EQ_STR(h, "8f3a6b0c1d2e3f405162738495a6b7c8d9e0f1a2b3c4d5e6f708192a3b4c5d6e");  // lower case
  CHECK(!parseShaFile("not a checksum", h));
  CHECK(!parseShaFile("", h));
}

TEST(ota_size_text) {
  char b[16];
  sizeText(1734512, false, b, sizeof b); CHECK_EQ_STR(b, "1.7 MB");
  sizeText(1734512, true, b, sizeof b); CHECK_EQ_STR(b, "1,7 Mo");
}

TEST(ota_boot_outcome) {
  CHECK(otaBootOutcome("1.2", "1.1", "1.2") == OB_UPDATED);
  CHECK(otaBootOutcome("1.1", "1.1", "1.2") == OB_WENT_BACK);
  CHECK(otaBootOutcome("1.2", "", "") == OB_NONE);
  CHECK(otaBootOutcome("1.3", "1.1", "1.2") == OB_NONE);  // flashed by USB since: nothing to report
}

TEST(ota_check_schedule) {
  const uint32_t MIN = 60000, DAY = 86400000;
  CHECK(!otaCheckDue(5 * MIN, 0, false, 4 * MIN));       // online only 1 min
  CHECK(otaCheckDue(7 * MIN, 0, false, 4 * MIN));        // 3 min online, never checked
  CHECK(!otaCheckDue(DAY, 10 * MIN, true, 4 * MIN));     // checked less than a day ago
  CHECK(otaCheckDue(DAY + 11 * MIN, 10 * MIN, true, 4 * MIN));
}

int main() {
  RUN(ota_version_compare); RUN(ota_parse_release); RUN(ota_parse_release_without_digest); RUN(ota_parse_release_rejects);
  RUN(ota_sha_file); RUN(ota_size_text); RUN(ota_boot_outcome); RUN(ota_check_schedule);
  return REPORT("test_ota");
}
