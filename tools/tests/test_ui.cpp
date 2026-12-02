// Host tests for ui.h driven by the Salon1 heater model: commands issued, snapshots applied, Away, offline.
#include "check.h"
#include "ui.h"
#include <vector>

static std::vector<Cmd> sent;
static void record(const Cmd &c) { sent.push_back(c); }

static void reset(bool on, HMode mode, float target, bool online = true) {
  sent.clear();
  ui::onCommand = record;
  ui::cmdIssued = 0;
  ui::away = false; ui::awayChanged = false;
  ui::Room &r = ui::rooms[0];
  r.valid = true; r.online = online; r.on = on; r.mode = mode; r.target = target;
  r.targetKnown = true; strcpy(r.modeDp, dpFromMode(mode) ? dpFromMode(mode) : "");
  ui::sel = 0;
}
static HeaterState snap(bool on, HMode mode, float target, uint32_t cmdDone) {
  HeaterState s; s.valid = true; s.online = true; s.on = on; s.mode = mode; s.target = target; s.cmdDone = cmdDone;
  return s;
}
static bool isCmd(size_t k, const char *code, const char *str) {
  return k < sent.size() && !strcmp(sent[k].code, code) && sent[k].kind == Cmd::Str && !strcmp(sent[k].s, str);
}
static bool isCmd(size_t k, const char *code, bool b) {
  return k < sent.size() && !strcmp(sent[k].code, code) && sent[k].kind == Cmd::Bool && sent[k].b == b;
}

TEST(ui_preset_eco_when_off) {
  reset(false, HMode::Comfort, 21);
  ui::preset(HMode::Eco);
  CHECK(sent.size() == 2);
  CHECK(isCmd(0, "switch", true)); CHECK(sent[0].id == 1);
  CHECK(isCmd(1, "mode", "economics")); CHECK(sent[1].id == 2);
  CHECK(ui::rooms[0].on); CHECK(ui::rooms[0].mode == HMode::Eco);
}
TEST(ui_dial_clamps_eco) {
  reset(true, HMode::Eco, 20);
  for (int i = 0; i < 20; i++) ui::step(+0.5f);
  CHECK(!sent.empty());
  CHECK(!strcmp(sent.back().code, "temp_set")); CHECK(sent.back().i == 255);
  CHECK(ui::rooms[0].target == 25.5f);
}
TEST(ui_programme_dial_inert) {
  reset(true, HMode::Programme, 19);
  ui::step(+0.5f);
  ui::setFromAngle((int)(ui::ARC_CX + ui::ARC_R), (int)ui::ARC_CY);
  CHECK(sent.empty());
  CHECK(ui::rooms[0].target == 19.0f);
}
TEST(ui_stale_snapshot_ignored) {
  reset(true, HMode::Eco, 17.5f);
  ui::preset(HMode::Comfort);  // cmdIssued = 1
  CHECK(ui::cmdIssued == 1);
  ui::applyHeater(snap(true, HMode::Eco, 17.5f, 0));
  CHECK(ui::rooms[0].mode == HMode::Comfort);
  ui::applyHeater(snap(true, HMode::Comfort, 21, 1));
  CHECK(ui::rooms[0].target == 21.0f);
}
TEST(ui_away_roundtrip) {
  reset(true, HMode::Comfort, 21);
  ui::toggleAway();
  CHECK(ui::away); CHECK(ui::awayChanged);
  CHECK(sent.size() == 1); CHECK(isCmd(0, "mode", "economics"));
  sent.clear();
  ui::toggleAway();
  CHECK(!ui::away);
  CHECK(sent.size() == 1); CHECK(isCmd(0, "mode", "comfor"));
}
TEST(ui_away_from_off) {
  reset(false, HMode::Comfort, 21);
  ui::toggleAway();
  CHECK(sent.size() == 2); CHECK(isCmd(0, "switch", true)); CHECK(isCmd(1, "mode", "economics"));
  sent.clear();
  ui::toggleAway();
  CHECK(sent.size() == 2); CHECK(isCmd(0, "mode", "comfor")); CHECK(isCmd(1, "switch", false));
}
TEST(ui_away_cancelled_by_external_change) {
  reset(true, HMode::Comfort, 21);
  ui::toggleAway();
  ui::awayChanged = false;
  ui::applyHeater(snap(true, HMode::Comfort, 21, ui::cmdIssued));  // someone switched it back in the app
  CHECK(!ui::away); CHECK(ui::awayChanged);
  sent.clear();
  ui::toggleAway();  // starts a new Away, no restore
  CHECK(ui::away);
  CHECK(sent.size() == 1); CHECK(isCmd(0, "mode", "economics"));
}
TEST(ui_manual_change_cancels_away) {
  reset(true, HMode::Comfort, 21);
  ui::toggleAway();
  ui::applyHeater(snap(true, HMode::Eco, 17.5f, ui::cmdIssued));  // heater reports Eco's own target
  CHECK(ui::away);
  ui::awayChanged = false; sent.clear();
  ui::step(+0.5f);  // Eco 17.5 -> 18.0 is a manual change
  CHECK(!ui::away); CHECK(ui::awayChanged);
  CHECK(sent.size() == 1); CHECK(!sent.empty() && !strcmp(sent[0].code, "temp_set"));
}
TEST(ui_offline_ignores_touch) {
  reset(true, HMode::Comfort, 21, false);
  ui::togglePower(); ui::preset(HMode::Eco); ui::step(+0.5f); ui::allOff(); ui::toggleAway();
  CHECK(sent.empty());
  reset(true, HMode::Comfort, 21);
  ui::rooms[0].valid = false;  // no snapshot yet
  ui::togglePower();
  CHECK(sent.empty());
}
TEST(ui_power_and_all_off) {
  reset(true, HMode::Comfort, 21);
  ui::togglePower();
  CHECK(isCmd(0, "switch", false)); CHECK(!ui::rooms[0].on);
  reset(true, HMode::Comfort, 21);
  ui::allOff();
  CHECK(sent.size() == 1); CHECK(isCmd(0, "switch", false));
}
TEST(ui_listmax_single_room) {
  CHECK(ui::NROOMS == 1);
  CHECK(ui::listMax() == 0);
}
TEST(ui_state_text) {
  reset(true, HMode::Eco, 17.5f);
  CHECK_EQ_STR(ui::stateOf(ui::rooms[0]), "ECO");
  ui::rooms[0].mode = HMode::AntiFreeze; CHECK_EQ_STR(ui::stateOf(ui::rooms[0]), "ANTI-FREEZE");
  ui::rooms[0].mode = HMode::Programme; CHECK_EQ_STR(ui::stateOf(ui::rooms[0]), "PROGRAMME");
  ui::rooms[0].on = false; CHECK_EQ_STR(ui::stateOf(ui::rooms[0]), "OFF");
  ui::rooms[0].online = false; CHECK_EQ_STR(ui::stateOf(ui::rooms[0]), "OFFLINE");
  ui::fr = true; CHECK_EQ_STR(ui::stateOf(ui::rooms[0]), "HORS LIGNE");
  ui::rooms[0].online = true; ui::rooms[0].on = true; ui::rooms[0].mode = HMode::Comfort;
  CHECK_EQ_STR(ui::stateOf(ui::rooms[0]), "CONFORT");
  ui::fr = false;
}
TEST(ui_away_restores_programme) {  // review #6
  reset(true, HMode::Programme, 19);
  HeaterState s = snap(true, HMode::Programme, 19, 0); strcpy(s.modeDp, "p2");
  ui::applyHeater(s);
  ui::toggleAway();
  CHECK(isCmd(0, "mode", "economics"));
  sent.clear();
  ui::toggleAway();
  CHECK(sent.size() == 1); CHECK(isCmd(0, "mode", "p2"));
}
TEST(ui_preset_then_plus_inert) {  // review #7: target unknown until the heater reports the new mode's target
  reset(true, HMode::Comfort, 21);
  ui::preset(HMode::Eco);
  sent.clear();
  ui::step(+0.5f);
  CHECK(sent.empty());
  ui::applyHeater(snap(true, HMode::Eco, 17.5f, ui::cmdIssued));
  ui::step(+0.5f);
  CHECK(sent.size() == 1); CHECK(sent[0].i == 180);
}
TEST(ui_hold_while_dragging_dial) {  // review #3
  reset(true, HMode::Comfort, 21);
  int x = (int)(ui::DIAL_X + (125 - 40) * ui::DIAL_K), y = (int)(ui::DIAL_Y + (73.98f - 78 + 12) * ui::DIAL_K);
  ui::touch(true, x, y, 1000);
  CHECK(ui::holdTemp);
  ui::touch(false, x, y, 1500);
  CHECK(!ui::holdTemp);
}
TEST(ui_settings_connecting) {  // review #1: "not set up" only when not configured
  CHECK_EQ_STR(ui::connText(CS_NONE), "Tuya · not set up");
  CHECK_EQ_STR(ui::connText(CS_STARTING), "Tuya · connecting…");
  CHECK_EQ_STR(ui::connText(CS_ERROR), "Tuya · error");
}
TEST(ui_dial_shows_off) {  // dial centre: OFF instead of the target when the heater is off
  char b[16];
  reset(true, HMode::Comfort, 21);
  CHECK_EQ_STR(ui::dialText(ui::rooms[0], b, sizeof b), "21.0°");
  CHECK_EQ_STR(ui::dialState(ui::rooms[0]), "COMFORT");
  ui::rooms[0].on = false;
  CHECK_EQ_STR(ui::dialText(ui::rooms[0], b, sizeof b), "OFF");
  CHECK_EQ_STR(ui::dialState(ui::rooms[0]), "");
  ui::fr = true; CHECK_EQ_STR(ui::dialText(ui::rooms[0], b, sizeof b), "ARRÊT"); ui::fr = false;
  ui::rooms[0].online = false;  // unreachable: keep the last target, state line says OFFLINE
  CHECK_EQ_STR(ui::dialText(ui::rooms[0], b, sizeof b), "21.0°");
  CHECK_EQ_STR(ui::dialState(ui::rooms[0]), "OFFLINE");
}
int main() {
  RUN(ui_preset_eco_when_off); RUN(ui_dial_clamps_eco); RUN(ui_programme_dial_inert); RUN(ui_stale_snapshot_ignored);
  RUN(ui_away_roundtrip); RUN(ui_away_from_off); RUN(ui_away_cancelled_by_external_change); RUN(ui_manual_change_cancels_away);
  RUN(ui_offline_ignores_touch); RUN(ui_power_and_all_off); RUN(ui_listmax_single_room); RUN(ui_state_text);
  RUN(ui_away_restores_programme); RUN(ui_preset_then_plus_inert); RUN(ui_hold_while_dragging_dial); RUN(ui_settings_connecting); RUN(ui_dial_shows_off);
  return REPORT("test_ui");
}
