// Host tests for wifi_flow.h: scan list clean-up and the connect / fall-back state machine.
#include "check.h"
#include "wifi_flow.h"

static Net net(const char *s, int rssi, bool sec = true) { Net n{}; copyUtf8(n.ssid, s, sizeof n.ssid); n.rssi = (int8_t)rssi; n.secure = sec; return n; }

TEST(wifi_pick_networks) {
  Net in[] = {net("A", -70), net("B", -40), net("A", -50), net("", -30), net("C", -90)};
  Net out[6];
  int n = pickNetworks(in, 5, out, 6);
  CHECK(n == 3);
  CHECK_EQ_STR(out[0].ssid, "B"); CHECK_EQ_STR(out[1].ssid, "A"); CHECK(out[1].rssi == -50); CHECK_EQ_STR(out[2].ssid, "C");
}
TEST(wifi_pick_networks_max) {
  Net in[8];
  char s[4];
  for (int i = 0; i < 8; i++) { snprintf(s, sizeof s, "N%d", i); in[i] = net(s, -90 + i); }
  Net out[6];
  CHECK(pickNetworks(in, 8, out, 6) == 6);
  CHECK_EQ_STR(out[0].ssid, "N7");
}
TEST(wifi_connect_success) {
  WifiFlow f;
  f.startConnect("N", "pw123456", 0);
  CHECK(f.phase == WF_CONNECTING);
  CHECK(f.step(false, 5000) == 0);
  CHECK(f.step(true, 6000) == 1);
  CHECK(f.phase == WF_IDLE);
  CHECK_EQ_STR(f.trySsid, "N"); CHECK_EQ_STR(f.tryPass, "pw123456");  // still there for the caller to save
  f.forget(); CHECK_EQ_STR(f.tryPass, "");
  CHECK(f.step(true, 7000) == 0);  // reported once
}
TEST(wifi_connect_failure_restores_previous) {
  WifiFlow f;
  f.startConnect("N", "wrong", 0);
  CHECK(f.step(false, 15000) == 0);
  CHECK(f.step(false, 15001) == -1);
  CHECK(f.phase == WF_FAILED);
  CHECK(f.step(false, 20000) == 0);
}
int main() {
  RUN(wifi_pick_networks); RUN(wifi_pick_networks_max); RUN(wifi_connect_success); RUN(wifi_connect_failure_restores_previous);
  return REPORT("test_wifi");
}
