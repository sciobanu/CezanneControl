// Host tests for heater.h: device parsing, ranges, poll schedule, command bodies and the debounced queue.
#include "check.h"
#include "heater.h"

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
  return REPORT("test_heater");
}
