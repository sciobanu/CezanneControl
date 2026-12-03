// Host tests for heater.h: device parsing, ranges, poll schedule, command bodies and the debounced queue.
#include "check.h"
#include "heater.h"

#include <fstream>
#include <sstream>
static std::string fixture(const char *name) {
  std::ifstream f(std::string(FIXTURES) + name);
  std::stringstream ss; ss << f.rdbuf();
  return ss.str();
}
static const char *S1 = "devfake00xxxxxxxxxxxxx", *S2 = "devfake01xxxxxxxxxxxxx", *C1 = "devfake02xxxxxxxxxxxxx";
TEST(heater_devices_path) {
  const char *ids[] = {S1, S2};
  CHECK_EQ_STR(devicesPath(ids, 2), "/v1.0/devices?device_ids=devfake00xxxxxxxxxxxxx,devfake01xxxxxxxxxxxxx");
}
TEST(heater_parse_devices_by_id) {  // one batch answer -> each listed heater, matched by id
  std::string j = fixture("tuya_devices.json");
  DevPoll l[3] = {};
  strcpy(l[0].id, S2); strcpy(l[1].id, S1); strcpy(l[2].id, "notonaccount000000000x");
  char uid[32] = "";
  CHECK(parseDevices(j.c_str(), l, 3, uid, sizeof uid) == 2);
  CHECK_EQ_STR(uid, "eu0000000000fakeuid");
  CHECK_EQ_STR(l[0].name, "Radiateur Salon2"); CHECK(l[0].s.valid); CHECK(l[0].s.online); CHECK(l[0].s.on);
  CHECK(l[0].s.mode == HMode::AntiFreeze); CHECK(l[0].s.target == 7.0f); CHECK_EQ_STR(l[0].s.modeDp, "antifreezing");
  CHECK_EQ_STR(l[1].name, "Radiateur Salon1"); CHECK(l[1].s.valid);
  CHECK(!l[2].s.valid); CHECK_EQ_STR(l[2].name, "");
}
TEST(heater_parse_devices_failure) {
  DevPoll l[1] = {}; strcpy(l[0].id, S1); char uid[32] = "";
  CHECK(parseDevices("{\"success\":false,\"code\":1010}", l, 1, uid, sizeof uid) == -1);
  CHECK(parseDevices("<html>", l, 1, uid, sizeof uid) == -1);
  CHECK(!l[0].s.valid);
}
TEST(heater_account_heaters) {  // Add heater: the account's heaters (category qn) with name and online
  std::string j = fixture("tuya_account.json");
  Found f[8];
  CHECK(parseAccountHeaters(j.c_str(), f, 8) == 3);
  CHECK_EQ_STR(f[0].id, S1); CHECK_EQ_STR(f[0].name, "Radiateur Salon1"); CHECK(f[0].online);
  CHECK_EQ_STR(f[2].id, C1); CHECK_EQ_STR(f[2].name, "Radiateur Chambre1");
  CHECK(parseAccountHeaters(j.c_str(), f, 2) == 2);
  CHECK(parseAccountHeaters("{\"success\":true,\"result\":[{\"id\":\"x\",\"name\":\"Lamp\",\"category\":\"dj\"}]}", f, 8) == 0);
  CHECK(parseAccountHeaters("{\"success\":false}", f, 8) == -1);
}
TEST(heater_project_heaters) {  // Add heater without an account uid: the project's devices (result.devices)
  std::string j = fixture("tuya_project_devices.json");
  Found f[8];
  CHECK(parseAccountHeaters(j.c_str(), f, 8) == 2);  // the sensor is not a heater
  CHECK_EQ_STR(f[0].id, "devfake00aaaaaaaaaaaaa"); CHECK_EQ_STR(f[0].name, "Radiateur Salon1"); CHECK(f[0].online);
  CHECK_EQ_STR(f[1].name, "Radiateur Salon2"); CHECK(!f[1].online);
  CHECK_EQ_STR(PROJECT_DEVICES_PATH, "/v1.0/iot-01/associated-users/devices?size=20");
}
TEST(heater_queue_temp_per_heater) {  // a room drag sends one temp_set per heater, each merged with its own
  CmdQueue q; Cmd c;
  Cmd a = forDev(cmdInt("temp_set", 200), S1); a.id = 1; q.push(a, 0);
  Cmd b = forDev(cmdInt("temp_set", 200), S2); b.id = 2; q.push(b, 0);
  Cmd a2 = forDev(cmdInt("temp_set", 210), S1); a2.id = 3; q.push(a2, 0);
  CHECK(q.n == 2);
  CHECK(q.pop(10000, c)); CHECK_EQ_STR(c.dev, S2); CHECK(c.i == 200);
  CHECK(q.pop(10000, c)); CHECK_EQ_STR(c.dev, S1); CHECK(c.i == 210);
}
TEST(heater_queue_room_of_heaters_fits) {  // Away on 8 heaters: switch + mode + temp each
  CmdQueue q;
  char id[8][DEV_ID];
  for (int k = 0; k < 8; k++) {
    snprintf(id[k], DEV_ID, "dev%02d", k);
    q.push(forDev(cmdBool("switch", true), id[k]), 0); q.push(forDev(cmdStr("mode", "eco"), id[k]), 0);
    q.push(forDev(cmdInt("temp_set", 160), id[k]), 0);
  }
  CHECK(q.n == 24);
}
TEST(heater_parse_ok) {
  HeaterState s;
  CHECK(parseDevice("{\"success\":true,\"result\":{\"online\":true,\"local_key\":\"x\",\"status\":["
                    "{\"code\":\"switch\",\"value\":true},{\"code\":\"temp_set\",\"value\":210},"
                    "{\"code\":\"mode\",\"value\":\"comfor\"}]}}", s));
  CHECK(s.valid); CHECK(s.online); CHECK(s.on);
  CHECK(s.mode == HMode::Comfort);
  CHECK(s.target == 21.0f);
}
TEST(heater_parse_programme) {
  HeaterState s;
  CHECK(parseDevice("{\"success\":true,\"result\":{\"online\":true,\"status\":[{\"code\":\"mode\",\"value\":\"prog\"}]}}", s));
  CHECK(s.mode == HMode::Programme);
  CHECK(modeFromDp("p2") == HMode::Programme);
  CHECK(modeFromDp("economics") == HMode::Eco);
  CHECK(modeFromDp("antifreezing") == HMode::AntiFreeze);
  CHECK(modeFromDp("bogus") == HMode::Unknown);
  CHECK_EQ_STR(dpFromMode(HMode::Comfort), "comfor");
  CHECK_EQ_STR(dpFromMode(HMode::Eco), "economics");
  CHECK_EQ_STR(dpFromMode(HMode::AntiFreeze), "antifreezing");
  CHECK(dpFromMode(HMode::Programme) == nullptr);
}
TEST(heater_parse_failure) {
  HeaterState s;
  CHECK(!parseDevice("{\"success\":false,\"code\":1010,\"msg\":\"token invalid\"}", s));
  CHECK(!parseDevice("not json", s));
}
TEST(heater_ranges) {
  float lo, hi;
  CHECK(targetRange(HMode::Comfort, lo, hi)); CHECK(lo == 5.0f); CHECK(hi == 29.0f);
  CHECK(targetRange(HMode::Eco, lo, hi)); CHECK(lo == 5.0f); CHECK(hi == 25.5f);
  CHECK(!targetRange(HMode::AntiFreeze, lo, hi));
  CHECK(!targetRange(HMode::Programme, lo, hi));
}
TEST(heater_tempdp) {
  CHECK(tempDp(21.0f) == 210);
  CHECK(tempDp(17.26f) == 175);
  CHECK(tempDp(17.24f) == 170);
}
TEST(heater_poll) {
  CHECK(pollInterval(200000, 100000) == 15000);
  CHECK(pollInterval(400000, 100000) == 180000);
  CHECK(pollInterval(5000, 0) == 15000);
}
TEST(heater_body) {
  CHECK_EQ_STR(commandBody(cmdStr("mode", "economics")), "{\"commands\":[{\"code\":\"mode\",\"value\":\"economics\"}]}");
  CHECK_EQ_STR(commandBody(cmdBool("switch", false)), "{\"commands\":[{\"code\":\"switch\",\"value\":false}]}");
  CHECK_EQ_STR(commandBody(cmdInt("temp_set", 210)), "{\"commands\":[{\"code\":\"temp_set\",\"value\":210}]}");
}
TEST(heater_debounce_collapses) {
  CmdQueue q; Cmd c;
  Cmd a = cmdInt("temp_set", 200); a.id = 1; q.push(a, 0);
  Cmd b = cmdInt("temp_set", 205); b.id = 2; q.push(b, 100);
  Cmd d = cmdInt("temp_set", 210); d.id = 3; q.push(d, 300);
  CHECK(!q.pop(900, c));
  CHECK(q.pop(1000, c)); CHECK(c.i == 210); CHECK(c.id == 3);
  CHECK(!q.pop(2000, c));
}
TEST(heater_fifo) {
  CmdQueue q; Cmd c;
  Cmd a = cmdBool("switch", true); a.id = 1; q.push(a, 0);
  Cmd b = cmdStr("mode", "comfor"); b.id = 2; q.push(b, 0);
  CHECK(q.pop(0, c)); CHECK_EQ_STR(c.code, "switch");
  CHECK(q.pop(0, c)); CHECK_EQ_STR(c.code, "mode");
  CHECK(!q.pop(0, c));
}
TEST(heater_debounce_held_while_dragging) {  // review #3: no temp_set while the finger is on the dial
  CmdQueue q; Cmd c;
  q.setHold(true);
  Cmd a = cmdInt("temp_set", 215); a.id = 1; q.push(a, 0);
  CHECK(!q.pop(5000, c));
  q.setHold(false);
  CHECK(q.pop(5000, c)); CHECK(c.i == 215);
}
TEST(heater_debounce_now_before_push) {  // review #4: a stale `now` must not release a fresh temp_set
  CmdQueue q; Cmd c;
  Cmd a = cmdInt("temp_set", 210); a.id = 1; q.push(a, 1000);
  CHECK(!q.pop(500, c));
}
TEST(heater_clear_returns_last_id) {  // review #2: drop queued commands during an outage
  CmdQueue q;
  Cmd a = cmdBool("switch", false); a.id = 4; q.push(a, 0);
  Cmd b = cmdInt("temp_set", 200); b.id = 5; q.push(b, 0);
  CHECK(q.clear() == 5);
  Cmd c; CHECK(!q.pop(10000, c));
  CHECK(q.clear() == 0);
}
TEST(heater_fail_backoff) {  // review #8: persistent failures fall back to the idle poll rate
  CHECK(failBackoff(1) == 5000);
  CHECK(failBackoff(2) == 5000);
  CHECK(failBackoff(3) == POLL_IDLE_MS);
  CHECK(failBackoff(50) == POLL_IDLE_MS);
}
TEST(heater_touch_wakes_poll) {  // review #5: a touch brings a far-away idle poll forward
  CHECK(wakePoll(200000, 100000) == 100000);
  CHECK(wakePoll(110000, 100000) == 110000);
}
TEST(heater_time_wait) {  // review #1: no valid time 30 s after Wi-Fi came up -> report the cloud as unreachable
  CHECK(!timeWaitExpired(1000, 30999));
  CHECK(timeWaitExpired(1000, 31000));
}
TEST(heater_raw_mode_kept) {  // review #6
  HeaterState s;
  CHECK(parseDevice("{\"success\":true,\"result\":{\"online\":true,\"status\":[{\"code\":\"mode\",\"value\":\"p2\"}]}}", s));
  CHECK_EQ_STR(s.modeDp, "p2");
}
int main() {
  RUN(heater_parse_ok); RUN(heater_parse_programme); RUN(heater_parse_failure); RUN(heater_ranges);
  RUN(heater_tempdp); RUN(heater_poll); RUN(heater_body); RUN(heater_debounce_collapses); RUN(heater_fifo);
  RUN(heater_debounce_held_while_dragging); RUN(heater_debounce_now_before_push); RUN(heater_clear_returns_last_id);
  RUN(heater_fail_backoff); RUN(heater_touch_wakes_poll); RUN(heater_time_wait); RUN(heater_raw_mode_kept);
  RUN(heater_devices_path); RUN(heater_parse_devices_by_id); RUN(heater_parse_devices_failure); RUN(heater_account_heaters); RUN(heater_project_heaters);
  RUN(heater_queue_temp_per_heater); RUN(heater_queue_room_of_heaters_fits);
  return REPORT("test_heater");
}
