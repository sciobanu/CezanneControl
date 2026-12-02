// Host tests for tuya_sign.h: digest vectors and Tuya signatures computed with tuya_cli.py's algorithm.
#include "check.h"
#include "tuya_sign.h"

TEST(sign_sha256) {
  CHECK_EQ_STR(sha256Hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK_EQ_STR(sha256Hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}
TEST(sign_hmac) {
  CHECK_EQ_STR(hmacSha256HexUpper("key", "The quick brown fox jumps over the lazy dog"),
               "F7BC83F430538424B13298E6AA6FB143EF4D59A14946175997479DBC2D1A3CD8");
}
TEST(sign_tuya) {  // fake credentials
  const std::string cid = "testclientid0001", sec = "testsecret0000000000000000000001", t = "1796244000000";
  CHECK_EQ_STR(tuyaSign(cid, sec, "", t, "GET", "/v1.0/token?grant_type=1", ""),
               "04FC95C02994D3C646BF051DB66096C655B117DA69B3CE6754225C0E851D48A3");
  CHECK_EQ_STR(tuyaSign(cid, sec, "testtoken123", t, "POST", "/v1.0/iot-03/devices/testdevice00000000000/commands",
                        "{\"commands\":[{\"code\":\"mode\",\"value\":\"economics\"}]}"),
               "6FDDC0857D6EBA184A4BD6F0280BA7273B9CF3950E5C95202EB2888F3DCDDAEB");
}
int main() { RUN(sign_sha256); RUN(sign_hmac); RUN(sign_tuya); return REPORT("test_sign"); }
