// Host tests for account.h: Tuya data centres, when an account is usable, how the keys are shown.
#include "check.h"
#include "account.h"

TEST(account_data_centres) {
  CHECK(NDCS == 7);
  CHECK(dcIndex("eu") == DC_DEFAULT); CHECK_EQ_STR(DCS[DC_DEFAULT].host, "https://openapi.tuyaeu.com");
  CHECK_EQ_STR(DCS[dcIndex("weu")].host, "https://openapi-weaz.tuyaeu.com");
  CHECK_EQ_STR(DCS[dcIndex("us")].host, "https://openapi.tuyaus.com");
  CHECK_EQ_STR(DCS[dcIndex("ueaz")].host, "https://openapi-ueaz.tuyaus.com");
  CHECK_EQ_STR(DCS[dcIndex("in")].host, "https://openapi.tuyain.com");
  CHECK_EQ_STR(DCS[dcIndex("sg")].host, "https://openapi-sg.iotbing.com");
  CHECK_EQ_STR(DCS[dcIndex("cn")].host, "https://openapi.tuyacn.com");
  CHECK(dcIndex("mars") == -1); CHECK(dcIndex("") == -1); CHECK(dcIndex(nullptr) == -1);
  CHECK_EQ_STR(DCS[0].en, "Central Europe"); CHECK_EQ_STR(DCS[0].fr, "Europe centrale");
}

TEST(account_ready) {
  TuyaAccount a = {};
  CHECK(!accountReady(a));
  accountSet(a, "eu", "abcd1234efgh5678ijkl", "0123456789abcdef0123456789abcdef");
  CHECK(accountReady(a));
  TuyaAccount b = a; b.id[0] = 0; CHECK(!accountReady(b));
  b = a; b.secret[0] = 0; CHECK(!accountReady(b));
  b = a; b.dc = -1; CHECK(!accountReady(b));
  b = a; copyStr(b.id, "PASTE_ACCESS_ID_HERE", sizeof b.id); CHECK(!accountReady(b));  // the .example placeholders
  b = a; copyStr(b.secret, "PASTE_ACCESS_SECRET_HERE", sizeof b.secret); CHECK(!accountReady(b));
}

TEST(account_set_trims_and_rejects) {
  TuyaAccount a = {};
  accountSet(a, "zz", "  id with spaces  ", "sec");  // unknown dc -> default; spaces trimmed at the ends
  CHECK(a.dc == DC_DEFAULT);
  CHECK_EQ_STR(a.id, "id with spaces");
  CHECK(!keyValid("id with spaces")); CHECK(!keyValid("short")); CHECK(keyValid("abcd1234efgh5678ijkl"));
  CHECK(!keyValid("")); CHECK(!keyValid("abcdéfgh12345678"));  // ASCII letters and digits only
}

TEST(account_masked) {
  char b[64];
  maskKey("0123456789abcdef0123456789ab3f9c", b, sizeof b);
  CHECK_EQ_STR(b, "••••••••••••3f9c");
  maskKey("abcd", b, sizeof b);
  CHECK_EQ_STR(b, "••••");  // too short to show a tail
  maskKey("", b, sizeof b);
  CHECK_EQ_STR(b, "");
}

int main() {
  RUN(account_data_centres);
  RUN(account_ready);
  RUN(account_set_trims_and_rejects);
  RUN(account_masked);
  return REPORT("test_account");
}
