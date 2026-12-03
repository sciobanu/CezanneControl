// Host tests for ui.h driven by the Salon1 heater model: commands issued, snapshots applied, Away, offline.
#include "check.h"
#include "ui.h"
#include <vector>
#include <fstream>
#include <sstream>

static std::vector<Cmd> sent;
static void record(const Cmd &c) { sent.push_back(c); }

static const char *H1 = "devfake00xxxxxxxxxxxxx", *H2 = "devfake01xxxxxxxxxxxxx", *H3 = "devfake02xxxxxxxxxxxxx";
// A heater's state as the cloud reports it.
static void setHeater(int k, bool on, HMode mode, float target, bool online = true) {
  HeaterState &h = ui::heaters[k].s;
  h = HeaterState{}; h.valid = true; h.online = online; h.on = on; h.mode = mode; h.target = target;
  strcpy(h.modeDp, dpFromMode(mode) ? dpFromMode(mode) : "");
  ui::heaters[k].targetKnown = true;
  ui::deriveRooms();
}
// One heater (Radiateur Salon1) in the living room.
static void reset(bool on, HMode mode, float target, bool online = true) {
  sent.clear();
  settingsDefaults(ui::cfg, "Home", "pw123456");
  addDevice(ui::cfg, H1, "Radiateur Salon1"); setDevRoom(ui::cfg, H1, 1);
  ui::nrooms = 0; ui::nheaters = 0; ui::sel = 0;
  ui::syncRooms();
  ui::pollRequested = false; ui::settingsChanged = false;
  ui::onCommand = record;
  ui::cmdIssued = 0;
  ui::away = false; ui::awayChanged = false;
  accountSet(ui::acct, "eu", "fakeaccessid0000000a", "fakesecret0000000000000000003f9c"); ui::accountChanged = false;
  ui::upd = ui::UpdUi{}; ui::updCheckRequested = ui::updInstallRequested = ui::updCancelRequested = false;
  setHeater(0, on, mode, target, online);
  ui::sel = 0;
}
// The cloud answers with the same state for every added heater.
static void applyHeater(const HeaterState &s) {
  DevPoll p[MAX_DEVS] = {};
  for (int k = 0; k < ui::cfg.nd; k++) { strcpy(p[k].id, ui::cfg.devs[k].id); p[k].s = s; }
  ui::applyDevices(p, ui::cfg.nd);
}
static HeaterState snap(bool on, HMode mode, float target, uint32_t cmdDone) {
  HeaterState s; s.valid = true; s.online = true; s.on = on; s.mode = mode; s.target = target; s.cmdDone = cmdDone;
  return s;
}
static bool isCmd(size_t k, const char *code, const char *str) {
  return k < sent.size() && !strcmp(sent[k].code, code) && sent[k].kind == Cmd::Str && !strcmp(sent[k].s, str);
}
static bool isTemp(size_t k, int v) {
  return k < sent.size() && !strcmp(sent[k].code, "temp_set") && sent[k].kind == Cmd::Int && sent[k].i == v;
}
static bool isCmd(size_t k, const char *code, bool b) {
  return k < sent.size() && !strcmp(sent[k].code, code) && sent[k].kind == Cmd::Bool && sent[k].b == b;
}

static uint16_t fbuf[480 * 480];
static void drawNow() { ui::draw(fbuf); }
static void tap(float x, float y) {
  static uint32_t t = 100000;
  t += 1000;
  ui::touch(true, (int)x, (int)y, t);
  ui::touch(false, (int)x, (int)y, t + 50);
}
// Draws the current screen, then taps the centre of the area registered for (act, arg).
static bool tapHit(int act, int arg = 0) {
  drawNow();
  const ui::Rect *r = ui::hitRect(act, arg);
  if (!r) return false;
  tap(r->x + r->w / 2, r->y + r->h / 2);
  return true;
}
static bool hasHit(int act, int arg = 0) { drawNow(); return ui::hitRect(act, arg) != nullptr; }

TEST(ui_preset_eco_when_off) {
  reset(false, HMode::Comfort, 21);
  ui::preset(HMode::Eco);
  CHECK(sent.size() == 3);
  CHECK(isCmd(0, "switch", true)); CHECK(sent[0].id == 1);
  CHECK(isCmd(1, "mode", "economics")); CHECK(sent[1].id == 2);
  CHECK(isTemp(2, 180)); CHECK(sent.size() > 2 && sent[2].id == 3);
  CHECK(ui::rooms[0].on); CHECK(ui::rooms[0].mode == HMode::Eco); CHECK(ui::rooms[0].target == 18.0f);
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
  ui::preset(HMode::Comfort);  // mode (1), then temp_set (2)
  CHECK(ui::cmdIssued == 2);
  applyHeater(snap(true, HMode::Eco, 17.5f, 0));
  CHECK(ui::rooms[0].mode == HMode::Comfort);
  applyHeater(snap(true, HMode::Comfort, 19, 1));  // only the mode done yet: still stale
  CHECK(ui::rooms[0].target == 21.0f);
  applyHeater(snap(true, HMode::Comfort, 21, 2));
  CHECK(ui::rooms[0].target == 21.0f);
}
TEST(ui_away_from_comfort) {
  reset(true, HMode::Comfort, 21);
  ui::toggleAway();
  CHECK(ui::away); CHECK(ui::awayChanged);
  CHECK(sent.size() == 2); CHECK(isCmd(0, "mode", "economics")); CHECK(isTemp(1, 160));
  CHECK(ui::heaters[0].awayT == 0);
  sent.clear();
  ui::toggleAway();
  CHECK(!ui::away);
  CHECK(sent.size() == 1); CHECK(isCmd(0, "mode", "comfor"));
}
TEST(ui_away_from_off) {
  reset(false, HMode::Comfort, 21);
  ui::toggleAway();
  CHECK(sent.size() == 3); CHECK(isCmd(0, "switch", true)); CHECK(isCmd(1, "mode", "economics")); CHECK(isTemp(2, 160));
  sent.clear();
  ui::toggleAway();
  CHECK(sent.size() == 2); CHECK(isCmd(0, "mode", "comfor")); CHECK(isCmd(1, "switch", false));
}
TEST(ui_away_cancelled_by_external_change) {
  reset(true, HMode::Comfort, 21);
  ui::toggleAway();
  ui::awayChanged = false;
  applyHeater(snap(true, HMode::Comfort, 21, ui::cmdIssued));  // someone switched it back in the app
  CHECK(!ui::away); CHECK(ui::awayChanged);
  sent.clear();
  ui::toggleAway();  // starts a new Away, no restore
  CHECK(ui::away);
  CHECK(sent.size() == 2); CHECK(isCmd(0, "mode", "economics")); CHECK(isTemp(1, 160));
}
TEST(ui_manual_change_cancels_away) {
  reset(true, HMode::Comfort, 21);
  ui::toggleAway();
  applyHeater(snap(true, HMode::Eco, 17.5f, ui::cmdIssued));  // heater reports Eco's own target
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
  ui::heaters[0].s.valid = false; ui::deriveRooms();  // no snapshot yet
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
  CHECK(ui::nrooms == 1);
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
  applyHeater(s);
  ui::toggleAway();
  CHECK(isCmd(0, "mode", "economics"));
  sent.clear();
  ui::toggleAway();
  CHECK(sent.size() == 1); CHECK(isCmd(0, "mode", "p2"));
}
TEST(ui_preset_then_plus_uses_preset) {  // the preset sets the target, so ± works at once
  reset(true, HMode::Comfort, 21);
  ui::preset(HMode::Eco);
  sent.clear();
  ui::step(+0.5f);
  CHECK(sent.size() == 1); CHECK(isTemp(0, 185));
}
TEST(ui_preset_comfort_sends_mode_then_temp) {
  reset(false, HMode::Eco, 18);
  ui::cfg.preset[P_COMFORT] = 215;
  ui::preset(HMode::Comfort);
  CHECK(sent.size() == 3);
  CHECK(isCmd(0, "switch", true)); CHECK(isCmd(1, "mode", "comfor")); CHECK(isTemp(2, 215));
  CHECK(ui::rooms[0].target == 21.5f); CHECK(ui::rooms[0].targetKnown);
}
TEST(ui_preset_antifreeze_mode_only) {
  reset(true, HMode::Comfort, 21);
  ui::preset(HMode::AntiFreeze);
  CHECK(sent.size() == 1); CHECK(isCmd(0, "mode", "antifreezing"));
}
TEST(ui_all_comfort_sends_preset) {
  reset(true, HMode::Eco, 18);
  ui::allPreset(HMode::Comfort);
  CHECK(sent.size() == 2); CHECK(isCmd(0, "mode", "comfor")); CHECK(isTemp(1, 210));
}
TEST(ui_away_from_eco_restores_target) {
  reset(true, HMode::Eco, 18.5f);
  ui::toggleAway();
  CHECK(sent.size() == 2); CHECK(isCmd(0, "mode", "economics")); CHECK(isTemp(1, 160));
  CHECK(ui::heaters[0].awayT == 18.5f);
  sent.clear();
  ui::toggleAway();
  CHECK(sent.size() == 1); CHECK(isTemp(0, 185));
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
TEST(ui_rooms_follow_settings) {
  reset(true, HMode::Comfort, 21);
  addRoom(ui::cfg, "Kitchen");
  ui::syncRooms();
  CHECK(ui::nrooms == 2);
  CHECK_EQ_STR(ui::roomName(ui::rooms[1]), "Kitchen");
  CHECK(ui::rooms[0].valid);  // the linked room keeps its heater state
  ui::fr = true; CHECK_EQ_STR(ui::roomName(ui::rooms[0]), "Salon"); CHECK_EQ_STR(ui::roomName(ui::rooms[1]), "Cuisine"); ui::fr = false;
  CHECK(!ui::pollRequested);  // heaters unchanged
}
TEST(ui_unlinked_room_inert) {
  reset(true, HMode::Comfort, 21);
  addRoom(ui::cfg, "Kitchen"); ui::syncRooms();
  ui::sel = 1;
  char b[16];
  CHECK_EQ_STR(ui::stateOf(ui::rooms[1]), "NO HEATER");
  CHECK_EQ_STR(ui::dialText(ui::rooms[1], b, sizeof b), "--");
  ui::togglePower(); ui::step(0.5f); ui::preset(HMode::Eco);
  CHECK(sent.empty());
  ui::allOff();  // only the room with a heater is commanded
  CHECK(sent.size() == 1); CHECK(isCmd(0, "switch", false));
}
TEST(ui_heater_moved_to_another_room) {  // its state goes with it, no poll needed
  reset(true, HMode::Comfort, 21);
  addRoom(ui::cfg, "Kitchen"); ui::syncRooms();
  setDevRoom(ui::cfg, H1, ui::cfg.rooms[1].id); ui::syncRooms();
  CHECK(!ui::rooms[0].linked); CHECK(ui::rooms[1].linked);
  CHECK(ui::rooms[1].valid); CHECK(ui::rooms[1].mode == HMode::Comfort);
  CHECK(!ui::pollRequested);
}
TEST(ui_remove_heater_room_while_away) {
  reset(true, HMode::Comfort, 21);
  addRoom(ui::cfg, "Kitchen"); ui::syncRooms();
  ui::toggleAway();
  sent.clear();
  ui::sel = 0;
  removeRoom(ui::cfg, ui::cfg.rooms[0].id);
  ui::syncRooms();
  CHECK(ui::nrooms == 1); CHECK(ui::sel == 0);
  CHECK(ui::cfg.devs[0].room == 0); CHECK(!ui::rooms[0].linked);
  CHECK(!ui::away); CHECK(ui::awayChanged);  // no heater left in a room
  CHECK(sent.empty());
  applyHeater(snap(true, HMode::Comfort, 21, ui::cmdIssued));  // a heater without room shows nowhere
  CHECK(!ui::rooms[0].valid);
}
TEST(ui_selection_kept_by_id) {
  reset(true, HMode::Comfort, 21);
  addRoom(ui::cfg, "A"); addRoom(ui::cfg, "B"); ui::syncRooms();
  ui::sel = 2;  // B
  removeRoom(ui::cfg, ui::cfg.rooms[1].id);  // remove A
  ui::syncRooms();
  CHECK(ui::sel == 1); CHECK_EQ_STR(ui::roomName(ui::rooms[ui::sel]), "B");
}
// Two heaters (Salon1, Salon2) in the living room.
static void resetTwo(bool on, HMode mode, float target) {
  reset(on, mode, target);
  addDevice(ui::cfg, H2, "Radiateur Salon2"); setDevRoom(ui::cfg, H2, 1); ui::syncRooms(); ui::pollRequested = false;
  setHeater(1, on, mode, target);
}
TEST(ui_room_preset_each_heater_in_turn) {  // all of Salon1's commands, then all of Salon2's
  resetTwo(false, HMode::Eco, 18);
  ui::preset(HMode::Comfort);
  CHECK(sent.size() == 6);
  for (int k = 0; k < 6; k++) CHECK_EQ_STR(sent[k].dev, k < 3 ? H1 : H2);
  CHECK(isCmd(0, "switch", true)); CHECK(isCmd(1, "mode", "comfor")); CHECK(sent[2].i == 210);
  CHECK(isCmd(3, "switch", true)); CHECK(isCmd(4, "mode", "comfor")); CHECK(sent[5].i == 210);
  CHECK(ui::rooms[0].mode == HMode::Comfort); CHECK(ui::heaters[1].s.on);
}
TEST(ui_room_dial_and_power_each_heater) {
  resetTwo(true, HMode::Comfort, 21);
  ui::step(+0.5f);
  CHECK(sent.size() == 2); CHECK_EQ_STR(sent[0].dev, H1); CHECK_EQ_STR(sent[1].dev, H2); CHECK(sent[1].i == 215);
  sent.clear();
  ui::togglePower();
  CHECK(sent.size() == 2); CHECK(isCmd(0, "switch", false)); CHECK_EQ_STR(sent[1].dev, H2);
  CHECK(!ui::rooms[0].on);
}
TEST(ui_room_skips_offline_heater) {
  resetTwo(true, HMode::Comfort, 21);
  setHeater(0, true, HMode::Comfort, 21, false);  // Salon1 offline
  CHECK(ui::rooms[0].online);                       // the room shows Salon2
  ui::preset(HMode::Eco);
  CHECK(!sent.empty()); for (auto &c : sent) CHECK_EQ_STR(c.dev, H2);
}
TEST(ui_room_shows_first_online_heater) {
  resetTwo(true, HMode::Comfort, 21);
  setHeater(1, true, HMode::Eco, 17);
  CHECK(ui::rooms[0].mode == HMode::Comfort);       // Salon1 leads
  setHeater(0, false, HMode::Comfort, 21, false);
  CHECK(ui::rooms[0].mode == HMode::Eco); CHECK(ui::rooms[0].target == 17.0f);
}
TEST(ui_away_each_heater_restored) {
  resetTwo(true, HMode::Comfort, 21);
  setHeater(1, false, HMode::Eco, 17);              // Salon2 off, in Eco at 17
  ui::toggleAway();
  CHECK(ui::away);
  CHECK(ui::heaters[0].s.mode == HMode::Eco); CHECK(ui::heaters[1].s.on); CHECK(ui::heaters[1].s.target == 16.0f);
  sent.clear();
  ui::toggleAway();
  CHECK(!ui::away);
  CHECK(sent.size() == 3);
  CHECK_EQ_STR(sent[0].dev, H1); CHECK(isCmd(0, "mode", "comfor"));
  CHECK_EQ_STR(sent[1].dev, H2); CHECK(sent[1].i == 170); CHECK(isCmd(2, "switch", false));
}
TEST(ui_away_memory_roundtrip) {
  resetTwo(true, HMode::Comfort, 21);
  setHeater(1, false, HMode::Eco, 17);
  ui::toggleAway();
  std::string v = ui::encodeAway();
  ui::heaters[0].awaySaved = ui::heaters[1].awaySaved = false;
  ui::decodeAway(v.c_str());
  CHECK(ui::heaters[0].awaySaved); CHECK(ui::heaters[0].awayOn); CHECK_EQ_STR(ui::heaters[0].awayDp, "comfor");
  CHECK(!ui::heaters[1].awayOn); CHECK(ui::heaters[1].awayT == 17.0f);
}
TEST(ui_apply_devices_by_id_and_name) {
  resetTwo(true, HMode::Comfort, 21);
  DevPoll p[1] = {};
  strcpy(p[0].id, H2); strcpy(p[0].name, "Radiateur Séjour");
  p[0].s.valid = p[0].s.online = true; p[0].s.on = true; p[0].s.mode = HMode::Eco; p[0].s.target = 18;
  ui::settingsChanged = false;
  ui::applyDevices(p, 1);
  CHECK(ui::heaters[1].s.mode == HMode::Eco); CHECK(ui::heaters[0].s.mode == HMode::Comfort);
  CHECK_EQ_STR(ui::cfg.devs[1].name, "Radiateur Séjour"); CHECK(ui::settingsChanged);
}
TEST(ui_settings_groups_order_and_scroll) {  // canvas "Settings": Home, Panel, Connection and system; 43 px rows; the list scrolls
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::SETTINGS; ui::pane = 0;
  drawNow();
  const ui::Screen order[9] = {ui::S_ROOMS, ui::S_HEATER, ui::S_PRESETS, ui::S_LANG, ui::S_TZ, ui::S_WEATHER, ui::S_WIFI, ui::S_TUYA, ui::S_ABOUT};
  ui::pane = 1000; drawNow(); drawNow();  // scrolled to the end (clamped on the first draw): About is fully visible
  const ui::Rect *about = ui::hitRect(ui::A_OPEN, ui::S_ABOUT);
  CHECK(about && about->h == 43 && about->y + about->h <= 480);
  ui::pane = 0; drawNow();
  float prev = 0;
  for (int i = 0; i < 7; i++) {
    const ui::Rect *r = ui::hitRect(ui::A_OPEN, order[i]);
    CHECK(r != nullptr);
    if (!r) continue;
    CHECK(r->y > prev); CHECK(r->h == 43);
    prev = r->y;
  }
  const ui::Rect *w = ui::hitRect(ui::A_OPEN, ui::S_WIFI), *t = ui::hitRect(ui::A_OPEN, ui::S_TUYA);
  CHECK(w && t && t->y > w->y);  // Tuya account between Wi-Fi and About
  CHECK(!ui::hitRect(ui::A_LANG, 0));  // language is a row now, not an inline switch
}
TEST(ui_tuya_account_screen) {
  reset(true, HMode::Comfort, 21);
  ui::fr = false;
  char b[64]; uint32_t dot;
  CHECK(!ui::settingsValue(ui::S_TUYA, b, sizeof b, dot)); CHECK_EQ_STR(b, "Central Europe");
  ui::screen = ui::SETTINGS; ui::pane = 0;
  CHECK(tapHit(ui::A_OPEN, ui::S_TUYA)); CHECK(ui::screen == ui::S_TUYA);
  // the secret: password keyboard, OK only for a valid key
  CHECK(tapHit(ui::A_TUYA_EDIT, 1)); CHECK(ui::kbOpen); CHECK(ui::kb.password);
  ui::kb.type("a"); ui::kb.type("b"); drawNow(); CHECK(!ui::hitRect(ui::A_KB_OK));
  for (const char *c = "cdef1234567890"; *c; c++) { char k[2] = {*c, 0}; ui::kb.type(k); }
  CHECK(tapHit(ui::A_KB_OK)); CHECK(!ui::kbOpen);
  CHECK_EQ_STR(ui::acct.secret, "abcdef1234567890"); CHECK(ui::accountChanged);
  ui::accountChanged = false;
  // the Access ID: plain keyboard
  CHECK(tapHit(ui::A_TUYA_EDIT, 0)); CHECK(ui::kbOpen); CHECK(!ui::kb.password);
  CHECK(tapHit(ui::A_KB_CANCEL)); CHECK_EQ_STR(ui::acct.id, "fakeaccessid0000000a"); CHECK(!ui::accountChanged);
  // data centre
  CHECK(tapHit(ui::A_TUYA_DC_OPEN)); CHECK(ui::screen == ui::S_TUYA_DC);
  CHECK(tapHit(ui::A_DC, dcIndex("us"))); CHECK(ui::acct.dc == dcIndex("us")); CHECK(ui::accountChanged);
  CHECK(ui::screen == ui::S_TUYA);
  CHECK(tapHit(ui::A_TUYA_DC_OPEN)); CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::S_TUYA);
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::SETTINGS);
  // not set: orange "Not set"
  ui::acct = TuyaAccount{}; ui::acct.dc = DC_DEFAULT;
  CHECK(ui::settingsValue(ui::S_TUYA, b, sizeof b, dot)); CHECK_EQ_STR(b, "Not set");
  CHECK(sent.empty());
}
TEST(ui_main_without_account) {  // a panel without Tuya keys: a card instead of the rooms
  reset(true, HMode::Comfort, 21);
  ui::acct = TuyaAccount{}; ui::acct.dc = DC_DEFAULT;
  ui::screen = ui::MAIN; ui::env.offline = false;
  drawNow();
  CHECK(ui::rSetup.w > 0);
  tap(ui::rSetup.x + ui::rSetup.w / 2, ui::rSetup.y + ui::rSetup.h / 2);
  CHECK(ui::screen == ui::S_TUYA);
  CHECK(sent.empty());
}
static Release rel12() {
  Release r = {};
  strcpy(r.version, "99.0"); strcpy(r.url, "https://x/cezanne.bin"); r.size = 1734512; strcpy(r.date, "2026-12-04");
  strcpy(r.notes[0], "Updates from Settings › About"); r.nnotes = 1;
  return r;
}
TEST(ui_about_update_flow) {
  reset(true, HMode::Comfort, 21);
  ui::fr = false;
  char b[64]; uint32_t dot;
  ui::settingsValue(ui::S_ABOUT, b, sizeof b, dot); CHECK_EQ_STR(b, ui::FW_VERSION);
  ui::screen = ui::S_ABOUT; ui::pane = 0;
  CHECK(tapHit(ui::A_UPD_CHECK)); CHECK(ui::updCheckRequested); CHECK(ui::upd.st == ui::U_CHECKING);
  Release r = rel12();
  ui::updateChecked(&r, 1796310000);
  CHECK(ui::upd.st == ui::U_AVAILABLE);
  CHECK(!ui::settingsValue(ui::S_ABOUT, b, sizeof b, dot)); CHECK_EQ_STR(b, "99.0 available"); CHECK(dot != 0);
  CHECK(tapHit(ui::A_UPD_INSTALL)); CHECK(ui::updInstallRequested); CHECK(ui::upd.st == ui::U_DOWNLOADING);
  CHECK(!hasHit(ui::A_BACK));  // no leaving About while installing
  ui::updateProgress(42, ui::UP_DOWNLOAD); CHECK(ui::upd.pct == 42);
  CHECK(tapHit(ui::A_UPD_CANCEL)); CHECK(ui::updCancelRequested); CHECK(ui::upd.st == ui::U_AVAILABLE);
  ui::updCancelRequested = false;
  CHECK(tapHit(ui::A_UPD_INSTALL));
  ui::updateFailed(ui::UF_CONNECTION, 63); CHECK(ui::upd.st == ui::U_FAILED);
  CHECK(hasHit(ui::A_BACK));
  ui::updInstallRequested = false;
  CHECK(tapHit(ui::A_UPD_RETRY)); CHECK(ui::updInstallRequested); CHECK(ui::upd.st == ui::U_DOWNLOADING);
  ui::updateFailed(ui::UF_CHECKSUM, 100);
  CHECK(tapHit(ui::A_UPD_CLOSE)); CHECK(ui::upd.st == ui::U_AVAILABLE);
  // download into memory, checksum, then write to flash: no Cancel and no Back while installing
  ui::upd.st = ui::U_DOWNLOADING;
  ui::updateProgress(100, ui::UP_VERIFY); CHECK(ui::upd.st == ui::U_VERIFYING);
  ui::updateProgress(30, ui::UP_INSTALL); CHECK(ui::upd.st == ui::U_INSTALLING); CHECK(ui::upd.pct == 30);
  CHECK(ui::updBusy());
  drawNow(); CHECK(!hasHit(ui::A_UPD_CANCEL)); CHECK(!hasHit(ui::A_BACK));
  ui::updateProgress(60, ui::UP_DOWNLOAD); CHECK(ui::upd.st == ui::U_INSTALLING);  // never goes back a phase
  ui::upd.st = ui::U_DOWNLOADING;
  ui::updateRestarting(); CHECK(ui::upd.st == ui::U_RESTARTING);
  drawNow(); CHECK(ui::nhits == 0);  // the restart page takes no touch
  // up to date
  ui::upd = ui::UpdUi{};
  Release same = rel12(); strcpy(same.version, ui::FW_VERSION);
  ui::upd.st = ui::U_CHECKING; ui::updateChecked(&same, 1796310000);
  CHECK(ui::upd.st == ui::U_IDLE); CHECK(ui::upd.checked); CHECK(!ui::upd.newer);
  ui::upd.st = ui::U_CHECKING; ui::updateChecked(nullptr, 1796310000);
  CHECK(ui::upd.st == ui::U_IDLE); CHECK(ui::upd.checkFailed);
  CHECK(sent.empty());
}
TEST(ui_update_boot_outcomes) {
  reset(true, HMode::Comfort, 21);
  Release r = rel12();
  ui::screen = ui::MAIN;
  ui::updateBoot(OB_UPDATED, r, 1796310000);
  CHECK(ui::screen == ui::S_ABOUT); CHECK(ui::upd.st == ui::U_CONFIRMING);
  ui::updateConfirmed(); CHECK(ui::upd.st == ui::U_DONE);
  CHECK(tapHit(ui::A_UPD_OK)); CHECK(ui::screen == ui::MAIN); CHECK(ui::upd.st == ui::U_IDLE);
  ui::updateBoot(OB_WENT_BACK, r, 1796310000);
  CHECK(ui::screen == ui::S_ABOUT); CHECK(ui::upd.st == ui::U_WENT_BACK);
  CHECK(tapHit(ui::A_UPD_OK)); CHECK(ui::upd.st == ui::U_IDLE); CHECK(ui::screen == ui::S_ABOUT);
  ui::screen = ui::MAIN;
  ui::updateBoot(OB_NONE, r, 0); CHECK(ui::screen == ui::MAIN);
}
TEST(ui_time_zone_screen) {
  reset(true, HMode::Comfort, 21);
  ui::tzSel = TZ_DEFAULT; ui::tzChanged = false; ui::fr = false;
  ui::env.utc = 1796310000;  // 2026-12-03, winter in Europe
  char b[64]; uint32_t dot;
  CHECK(!ui::settingsValue(ui::S_TZ, b, sizeof b, dot)); CHECK_EQ_STR(b, "Paris · UTC+1");
  ui::screen = ui::SETTINGS;
  CHECK(tapHit(ui::A_OPEN, ui::S_TZ)); CHECK(ui::screen == ui::S_TZ);
  int buc = zoneIndex("bucharest");
  CHECK(tapHit(ui::A_TZ, buc)); CHECK(ui::tzSel == buc); CHECK(ui::tzChanged);
  ui::tzChanged = false;
  CHECK(tapHit(ui::A_TZ, buc)); CHECK(!ui::tzChanged);  // already chosen
  ui::fr = true;
  ui::settingsValue(ui::S_TZ, b, sizeof b, dot); CHECK_EQ_STR(b, "Bucarest · UTC+2");
  ui::fr = false;
  ui::tzSel = zoneIndex("sydney"); ui::settingsValue(ui::S_TZ, b, sizeof b, dot); CHECK_EQ_STR(b, "Sydney · UTC+11");  // summer there
  ui::pane = 1000; drawNow();  // the list scrolls down to UTC
  CHECK(hasHit(ui::A_TZ, NZONES - 1));
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::SETTINGS);
  CHECK(sent.empty());
  ui::tzSel = TZ_DEFAULT;
}
TEST(ui_settings_language_subscreen) {
  reset(true, HMode::Comfort, 21);
  ui::fr = false; ui::langChanged = false;
  ui::screen = ui::SETTINGS;
  CHECK(tapHit(ui::A_OPEN, ui::S_LANG)); CHECK(ui::screen == ui::S_LANG);
  CHECK(tapHit(ui::A_LANG, 1)); CHECK(ui::fr); CHECK(ui::langChanged);
  CHECK(ui::screen == ui::S_LANG);
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::SETTINGS);
  ui::fr = false;
}
TEST(ui_settings_devices_row) {
  reset(true, HMode::Comfort, 21);
  CHECK_EQ_STR(ui::SEN.devices, "Devices"); CHECK_EQ_STR(ui::SFR.devices, "Appareils");
  char b[64]; uint32_t dot;
  ui::cloudStatus = CS_OK;
  CHECK(!ui::settingsValue(ui::S_HEATER, b, sizeof b, dot)); CHECK_EQ_STR(b, "1 heater"); CHECK(dot == ui::C_GREEN);
  addDevice(ui::cfg, H2, "S2"); ui::syncRooms();
  CHECK(ui::settingsValue(ui::S_HEATER, b, sizeof b, dot)); CHECK_EQ_STR(b, "2 heaters · 1 without room");
  removeDevice(ui::cfg, H2); removeDevice(ui::cfg, H1); ui::syncRooms();
  CHECK(ui::settingsValue(ui::S_HEATER, b, sizeof b, dot)); CHECK_EQ_STR(b, "No heater");
  ui::cloudStatus = CS_ERROR;
  CHECK(ui::settingsValue(ui::S_HEATER, b, sizeof b, dot)); CHECK_EQ_STR(b, ui::connText(CS_ERROR)); CHECK(dot == ui::C_ORANGE);
  ui::cloudStatus = CS_NONE;
}
TEST(ui_settings_wifi_and_lang_values) {
  reset(true, HMode::Comfort, 21);
  char b[64]; uint32_t dot;
  ui::env.ssid = "Home"; ui::env.wifiConnected = true;
  CHECK(!ui::settingsValue(ui::S_WIFI, b, sizeof b, dot)); CHECK_EQ_STR(b, "Home"); CHECK(dot == ui::C_GREEN);
  ui::env.wifiConnected = false;
  CHECK(ui::settingsValue(ui::S_WIFI, b, sizeof b, dot)); CHECK_EQ_STR(b, "Not connected"); CHECK(dot == ui::C_ORANGE);
  CHECK(!ui::settingsValue(ui::S_LANG, b, sizeof b, dot)); CHECK_EQ_STR(b, "English"); CHECK(dot == 0);
  CHECK(!ui::settingsValue(ui::S_PRESETS, b, sizeof b, dot)); CHECK_EQ_STR(b, "21.0° · 18.0°");
}
TEST(ui_settings_navigation) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::SETTINGS;
  CHECK(tapHit(ui::A_OPEN, ui::S_ROOMS)); CHECK(ui::screen == ui::S_ROOMS);
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::SETTINGS);
  CHECK(tapHit(ui::A_OPEN, ui::S_ABOUT)); CHECK(ui::screen == ui::S_ABOUT);
  CHECK(tapHit(ui::A_BACK)); CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::MAIN);
}
TEST(ui_rename_room_via_keyboard) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_ROOMS; ui::settingsChanged = false;
  CHECK(tapHit(ui::A_ROOM_EDIT, 0));
  CHECK(ui::kbOpen); CHECK_EQ_STR(ui::kb.buf, "Living room");
  for (int i = 0; i < 4; i++) CHECK(tapHit(ui::A_KB_BKSP));
  CHECK(tapHit(ui::A_KB_KEY, 0));  // first key of the first row: q
  CHECK_EQ_STR(ui::kb.buf, "Living q");
  CHECK(tapHit(ui::A_KB_OK));
  CHECK(!ui::kbOpen); CHECK(ui::screen == ui::S_ROOMS);
  CHECK_EQ_STR(ui::cfg.rooms[0].name, "Living q"); CHECK(ui::settingsChanged);
  CHECK_EQ_STR(ui::roomName(ui::rooms[0]), "Living q");
  CHECK(tapHit(ui::A_ROOM_EDIT, 0)); CHECK(tapHit(ui::A_KB_BKSP)); CHECK(tapHit(ui::A_KB_CANCEL));
  CHECK(!ui::kbOpen); CHECK_EQ_STR(ui::cfg.rooms[0].name, "Living q");
}
TEST(ui_rooms_add_remove) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_ROOMS;
  CHECK(!hasHit(ui::A_ROOM_DEL, 0));  // the last room can't be removed
  CHECK(tapHit(ui::A_ROOM_ADD));
  CHECK(ui::nrooms == 2); CHECK_EQ_STR(ui::cfg.rooms[1].name, "Room 2");
  CHECK(tapHit(ui::A_ROOM_DEL, 1));
  CHECK(ui::nrooms == 1);
}
TEST(ui_presets_screen_bump) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_PRESETS; ui::settingsChanged = false;
  CHECK(tapHit(ui::A_PRESET_PLUS, P_COMFORT));
  CHECK(ui::cfg.preset[P_COMFORT] == 215); CHECK(ui::settingsChanged);
  CHECK(sent.empty());
  CHECK(tapHit(ui::A_PRESET_MINUS, P_AWAY)); CHECK(ui::cfg.preset[P_AWAY] == 155);
}
TEST(ui_preset_uses_room_own_value) {
  reset(true, HMode::Eco, 18);
  setOwnPresets(ui::cfg, 1, true); bumpRoomPreset(ui::cfg, 1, P_COMFORT, 20);
  ui::preset(HMode::Comfort);
  CHECK(sent.size() == 2); CHECK(isCmd(0, "mode", "comfor")); CHECK(isTemp(1, 230));
}
TEST(ui_all_comfort_each_room_value) {
  reset(true, HMode::Eco, 18);
  addRoom(ui::cfg, "Bathroom");  // id 2, warmer
  addDevice(ui::cfg, H2, "Radiateur SdB"); setDevRoom(ui::cfg, H2, 2); ui::syncRooms(); ui::pollRequested = false;
  setHeater(1, true, HMode::Eco, 18);
  setOwnPresets(ui::cfg, 2, true); bumpRoomPreset(ui::cfg, 2, P_COMFORT, 20);
  ui::allPreset(HMode::Comfort);
  CHECK(sent.size() == 4);
  CHECK_EQ_STR(sent[1].dev, H1); CHECK(isTemp(1, 210));
  CHECK_EQ_STR(sent[3].dev, H2); CHECK(isTemp(3, 230));
}
TEST(ui_away_ignores_room_own) {
  reset(true, HMode::Comfort, 21);
  setOwnPresets(ui::cfg, 1, true); bumpRoomPreset(ui::cfg, 1, P_ECO, 20);
  ui::toggleAway();
  CHECK(isTemp(1, 160));  // Away preset, the same for every room
}
TEST(ui_room_presets_screen) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_PRESETS; ui::settingsChanged = false;
  CHECK(tapHit(ui::A_PRE_ROOM, 1));
  CHECK(ui::screen == ui::S_ROOMPRE); CHECK(ui::preRoom == 1);
  CHECK(!hasHit(ui::A_ROOM_PRE_PLUS, P_COMFORT));  // on the defaults: values shown, no steppers
  CHECK(tapHit(ui::A_PRE_SRC, 1));
  CHECK(hasOwnPresets(ui::cfg, 1)); CHECK(ui::settingsChanged);
  CHECK(tapHit(ui::A_ROOM_PRE_PLUS, P_COMFORT)); CHECK(roomPreset(ui::cfg, 1, P_COMFORT) == 215);
  CHECK(tapHit(ui::A_ROOM_PRE_MINUS, P_ECO)); CHECK(roomPreset(ui::cfg, 1, P_ECO) == 175);
  CHECK(ui::cfg.preset[P_COMFORT] == 210);  // the defaults stay
  CHECK(tapHit(ui::A_PRE_SRC, 0)); CHECK(!hasOwnPresets(ui::cfg, 1));
  CHECK(sent.empty());
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::S_PRESETS);
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::SETTINGS);
}
TEST(ui_fit_text_ellipsis) {
  char out[64];
  ui::fitText(F_R13, "A very long room name indeed", 100, out, sizeof out);
  CHECK(ui::textW(F_R13, out) <= 100);
  std::string o = out;
  CHECK(o.size() >= 3 && o.substr(o.size() - 3) == "…");
  ui::fitText(F_R13, "Salon", 100, out, sizeof out);
  CHECK_EQ_STR(out, "Salon");
}
TEST(ui_test_button_disabled_without_keys) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_HEATER; ui::testRequested = false;
  ui::cloudStatus = CS_NONE;
  CHECK(!hasHit(ui::A_TEST));
  ui::cloudStatus = CS_OK;
  CHECK(tapHit(ui::A_TEST)); CHECK(ui::testRequested);
}
TEST(ui_device_page_sets_room_and_removes) {
  reset(true, HMode::Comfort, 21);
  addRoom(ui::cfg, "Kitchen"); ui::syncRooms(); ui::pollRequested = false;
  ui::screen = ui::S_HEATER; ui::settingsChanged = false;
  CHECK(tapHit(ui::A_DEV_OPEN, 0)); CHECK(ui::screen == ui::S_DEVICE); CHECK(ui::devSel == 0);
  CHECK(tapHit(ui::A_DEV_ROOM, ui::cfg.rooms[1].id));
  CHECK(ui::cfg.devs[0].room == ui::cfg.rooms[1].id); CHECK(ui::rooms[1].linked); CHECK(ui::settingsChanged);
  CHECK(tapHit(ui::A_DEV_ROOM, 0)); CHECK(ui::cfg.devs[0].room == 0); CHECK(!ui::rooms[1].linked);
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::S_HEATER);
  CHECK(tapHit(ui::A_DEV_OPEN, 0)); CHECK(tapHit(ui::A_DEV_DEL));
  CHECK(ui::cfg.nd == 0); CHECK(ui::nheaters == 0); CHECK(ui::screen == ui::S_HEATER);
}
TEST(ui_add_heater_flow) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_HEATER; ui::addRequested = false;
  CHECK(tapHit(ui::A_DEV_ADD)); CHECK(ui::screen == ui::S_ADD); CHECK(ui::addRequested); CHECK(ui::addState == ui::AD_LOADING);
  CHECK(!hasHit(ui::A_ADD_PICK, 0));
  Found f[3] = {};
  strcpy(f[0].id, H1); strcpy(f[0].name, "Radiateur Salon1"); f[0].online = true;
  strcpy(f[1].id, H2); strcpy(f[1].name, "Radiateur Salon2"); f[1].online = true;
  strcpy(f[2].id, H3); strcpy(f[2].name, "Radiateur Chambre1");
  ui::accountList(f, 3);
  CHECK(!hasHit(ui::A_ADD_PICK, 0));  // already added
  ui::pollRequested = false; ui::settingsChanged = false;
  CHECK(tapHit(ui::A_ADD_PICK, 1));
  CHECK(ui::cfg.nd == 2); CHECK_EQ_STR(ui::cfg.devs[1].name, "Radiateur Salon2"); CHECK(ui::cfg.devs[1].room == 0);
  CHECK(ui::screen == ui::S_DEVICE); CHECK(ui::devSel == 1); CHECK(ui::pollRequested); CHECK(ui::settingsChanged);
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::S_HEATER);
  CHECK(tapHit(ui::A_DEV_ADD)); ui::accountList(nullptr, -1);
  CHECK(ui::addState == ui::AD_FAILED); CHECK(hasHit(ui::A_DEV_ADD));  // Try again
}
TEST(ui_nowifi_opens_wifi_screen) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::MAIN; ui::env.offline = true;
  drawNow();
  tap(ui::rWifiSet.x + ui::rWifiSet.w / 2, ui::rWifiSet.y + ui::rWifiSet.h / 2);
  CHECK(ui::screen == ui::S_WIFI);
  ui::env.offline = false; ui::screen = ui::MAIN;
}
TEST(ui_wifi_screen_flow) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_WIFI; ui::env.ssid = "Home"; ui::env.wifiConnected = true; ui::scanRequested = false; ui::connectRequested = false;
  CHECK(tapHit(ui::A_WIFI_SCAN)); CHECK(ui::scanRequested);
  ui::env.scan.n = 3;
  copyUtf8(ui::env.scan.nets[0].ssid, "Home", SSID_BYTES); ui::env.scan.nets[0].secure = true;
  copyUtf8(ui::env.scan.nets[1].ssid, "Neighbour", SSID_BYTES); ui::env.scan.nets[1].secure = true;
  copyUtf8(ui::env.scan.nets[2].ssid, "Cafe", SSID_BYTES); ui::env.scan.nets[2].secure = false;
  CHECK(!hasHit(ui::A_WIFI_NET, 0));  // the current network
  CHECK(tapHit(ui::A_WIFI_NET, 1));
  CHECK(ui::kbOpen); CHECK(ui::kbFor == ui::KB_PASS); CHECK(ui::kb.password);
  ui::kb.begin("pw123456", 63, true);
  CHECK(tapHit(ui::A_KB_OK));
  CHECK(!ui::kbOpen); CHECK(ui::connectRequested);
  CHECK_EQ_STR(ui::joinSsid, "Neighbour"); CHECK_EQ_STR(ui::joinPass, "pw123456");
  ui::connectRequested = false;
  CHECK(tapHit(ui::A_WIFI_NET, 2));  // open network: connects at once
  CHECK(!ui::kbOpen); CHECK(ui::connectRequested); CHECK_EQ_STR(ui::joinPass, "");
  ui::env.wifiPhase = WF_CONNECTING;
  CHECK(!hasHit(ui::A_WIFI_NET, 1)); CHECK(!hasHit(ui::A_WIFI_SCAN));  // busy
  ui::env.wifiPhase = WF_IDLE; ui::env.scan.n = 0; ui::screen = ui::MAIN;
}
TEST(ui_select_room_marks_settings) {
  reset(true, HMode::Comfort, 21);
  addRoom(ui::cfg, "Kitchen"); ui::syncRooms(); ui::settingsChanged = false;
  ui::screen = ui::MAIN; ui::listScroll = 0; drawNow();
  tap(ui::LIST_X + 40, ui::BODY_TOP + ui::CARD_H + ui::CARD_GAP + 20);  // second card
  CHECK(ui::sel == 1); CHECK(ui::settingsChanged);
}
TEST(ui_utf8_invalid_stops_at_nul) {
  const char *bad[] = {"Caf\xE9", "ab\xE2\x82", "\xF0\x9F", "\xC3"};
  for (const char *s : bad) {
    const char *p = s; int n = 0;
    while (*p && n < 20) { ui::utf8(p); n++; }
    CHECK(p == s + strlen(s));
  }
  const char *ok = "é€"; ui::utf8(ok); CHECK(*ok != 0);
}
TEST(ui_wifi_offline_saved_network_pickable) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_WIFI; ui::env.ssid = "Home"; ui::env.wifiConnected = false; ui::env.wifiPhase = WF_IDLE;
  ui::env.scan.n = 1; copyUtf8(ui::env.scan.nets[0].ssid, "Home", SSID_BYTES); ui::env.scan.nets[0].secure = true;
  CHECK(hasHit(ui::A_WIFI_NET, 0));
  CHECK(tapHit(ui::A_WIFI_NET, 0)); CHECK(ui::kbOpen);
  ui::kbOpen = false; ui::env.scan.n = 0; ui::env.wifiConnected = true; ui::screen = ui::MAIN;
}
TEST(ui_wifi_scan_failed_notice) {
  reset(true, HMode::Comfort, 21);
  char b[96];
  CHECK(ui::wifiNotice(b, sizeof b) == nullptr);
  ui::env.scan.failed = true;
  const char *r = ui::wifiNotice(b, sizeof b); CHECK(r && !strcmp(r, "Scan failed"));
  ui::env.scan.failed = false; ui::env.wifiPhase = WF_FAILED; copyUtf8(ui::joinSsid, "N", SSID_BYTES);
  r = ui::wifiNotice(b, sizeof b); CHECK(r && !strcmp(r, "Couldn't connect to N"));
  ui::env.wifiPhase = WF_IDLE;
}
TEST(ui_test_result_cleared_on_leave) {
  reset(true, HMode::Comfort, 21);
  ui::screen = ui::S_HEATER; ui::env.test = ui::T_FAIL;
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::env.test == ui::T_IDLE);
  ui::screen = ui::S_HEATER; ui::env.test = ui::T_RUNNING;
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::env.test == ui::T_RUNNING);  // a running test keeps going
  ui::env.test = ui::T_IDLE; ui::screen = ui::MAIN;
}
// ---- command feedback: tick when sent, double chime when the heater replies, spinner meanwhile ----
TEST(ui_preset_ticks_and_waits) {
  reset(true, HMode::Comfort, 21);
  ui::env.now = 5000; ui::soundReq = 0;
  ui::preset(HMode::AntiFreeze);
  CHECK(ui::soundReq == ui::SND_SENT);
  CHECK(ui::waitingShown());
  char b[16];
  CHECK_EQ_STR(ui::dialText(ui::rooms[0], b, sizeof b), "7.0°");  // the fixed Anti-freeze target, not the old 21
  CHECK_EQ_STR(ui::dialState(ui::rooms[0]), "UPDATING…");
}
TEST(ui_heater_reply_chimes) {
  reset(true, HMode::Comfort, 21);
  ui::env.now = 5000;
  ui::preset(HMode::Eco);
  ui::soundReq = 0;
  applyHeater(snap(true, HMode::Comfort, 21, ui::cmdIssued - 1));  // stale: commands still on their way
  CHECK(ui::soundReq == 0); CHECK(ui::waitingShown());
  applyHeater(snap(true, HMode::Eco, 18, ui::cmdIssued));
  CHECK(ui::soundReq == ui::SND_CONFIRMED);
  CHECK(!ui::waitingShown());
  CHECK_EQ_STR(ui::dialState(ui::rooms[0]), "ECO");
}
TEST(ui_offline_reply_is_silent) {
  reset(true, HMode::Comfort, 21);
  ui::env.now = 5000;
  ui::togglePower();
  ui::soundReq = 0;
  HeaterState s = snap(true, HMode::Comfort, 21, ui::cmdIssued); s.online = false;  // command dropped, cloud unreachable
  applyHeater(s);
  CHECK(ui::soundReq == 0); CHECK(!ui::waitingShown());
}
TEST(ui_dial_ticks_when_finger_stops) {
  reset(true, HMode::Comfort, 21);
  ui::soundReq = 0;
  ui::env.now = 1000; ui::holdTemp = true;
  ui::step(0.5f);
  CHECK(ui::soundReq == 0); CHECK(!ui::waitingShown());
  ui::update(1800);  // still holding
  CHECK(ui::soundReq == 0);
  ui::holdTemp = false;
  ui::update(1690);  // released, but under 0.7 s since the change... (time from the change, not the release)
  ui::update(1700);
  CHECK(ui::soundReq == ui::SND_SENT); CHECK(ui::waitingShown());
  ui::soundReq = 0; ui::update(1900);
  CHECK(ui::soundReq == 0);  // once
}
TEST(ui_wait_times_out_silently) {
  reset(true, HMode::Comfort, 21);
  ui::env.now = 5000;
  ui::preset(HMode::Comfort);
  ui::soundReq = 0;
  ui::update(5000 + 29000); CHECK(ui::waitingShown());
  ui::update(5000 + 30001); CHECK(!ui::waitingShown()); CHECK(ui::soundReq == 0);
}
TEST(ui_unlinked_room_no_sound) {
  reset(true, HMode::Comfort, 21);
  addRoom(ui::cfg, "Kitchen"); ui::syncRooms(); ui::sel = 1;
  ui::soundReq = 0;
  ui::preset(HMode::Eco); ui::togglePower(); ui::step(0.5f); ui::update(100000);
  CHECK(ui::soundReq == 0); CHECK(!ui::waitingShown());
}

// ---------------- weather ----------------
static Place mkPlace(const char *name, const char *region, const char *country, double lat, double lon) {
  Place p = {}; copyUtf8(p.name, name, PLACE_BYTES); copyUtf8(p.region, region, PLACE_BYTES); copyUtf8(p.country, country, PLACE_BYTES);
  p.lat = lat; p.lon = lon; return p;
}
static void wxReset() {
  ui::place = Place{}; ui::unitF = false; ui::weatherChanged = false; ui::wx = Weather{}; ui::wxState = ui::WXS_IDLE;
  ui::search = ui::SR_IDLE; ui::searchRequested = false; ui::nplaces = 0; ui::searchQuery[0] = 0; ui::kbOpen = false;
}
static Weather sampleWx() {
  std::ifstream f(std::string(FIXTURES) + "forecast_paris.json");
  std::stringstream ss; ss << f.rdbuf();
  Weather w; w.aqi = 53;
  parseForecast(ss.str().c_str(), w);
  return w;
}
TEST(ui_weather_settings_row) {
  reset(true, HMode::Comfort, 21); wxReset();
  ui::screen = ui::SETTINGS;
  CHECK(tapHit(ui::A_OPEN, ui::S_WEATHER)); CHECK(ui::screen == ui::S_WEATHER);
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::SETTINGS);
  CHECK(hasHit(ui::A_OPEN, ui::S_ABOUT));  // still reachable below Weather
  ui::screen = ui::MAIN;
}
TEST(ui_place_search_and_pick) {
  reset(true, HMode::Comfort, 21); wxReset();
  ui::screen = ui::S_WEATHER;
  CHECK(tapHit(ui::A_WX_CHANGE));
  CHECK(ui::kbOpen); CHECK(ui::kbFor == ui::KB_PLACE); CHECK(!ui::kb.password);
  ui::kb.begin("L", 40, false);
  CHECK(!hasHit(ui::A_KB_OK));  // at least 2 letters
  ui::kb.begin("Lyo", 40, false);
  CHECK(tapHit(ui::A_KB_OK));
  CHECK(!ui::kbOpen); CHECK(ui::searchRequested); CHECK(ui::search == ui::SR_RUNNING); CHECK_EQ_STR(ui::searchQuery, "Lyo");
  CHECK(!hasHit(ui::A_WX_CHANGE));  // busy while searching
  ui::places[0] = mkPlace("Lyon", "Auvergne-Rhône-Alpes", "France", 45.74906, 4.84789);
  ui::places[1] = mkPlace("Lyons", "Kansas", "United States", 38.34501, -98.20173);
  ui::nplaces = 2; ui::search = ui::SR_DONE;
  CHECK(hasHit(ui::A_WX_PICK, 1)); CHECK(!hasHit(ui::A_WX_PICK, 2));
  ui::wx = sampleWx();  // the previous place's forecast
  CHECK(tapHit(ui::A_WX_PICK, 0));
  CHECK_EQ_STR(ui::place.name, "Lyon"); CHECK_EQ_STR(ui::place.region, "Auvergne-Rhône-Alpes");
  CHECK(ui::place.lat == 45.74906 && ui::place.lon == 4.84789);
  CHECK(ui::weatherChanged); CHECK(ui::search == ui::SR_IDLE); CHECK(ui::nplaces == 0);
  CHECK(!ui::wx.valid); CHECK(ui::wxState == ui::WXS_LOADING);  // the old place's forecast is gone
  ui::screen = ui::MAIN;
}
TEST(ui_place_search_notices) {
  reset(true, HMode::Comfort, 21); wxReset();
  ui::screen = ui::S_WEATHER;
  char b[120];
  CHECK(ui::wxSearchNotice(b, sizeof b) == nullptr);
  ui::search = ui::SR_DONE; ui::nplaces = 0; strcpy(ui::searchQuery, "xqzzv");
  CHECK(ui::wxSearchNotice(b, sizeof b) != nullptr); CHECK_EQ_STR(b, "No place found for \"xqzzv\"");
  ui::search = ui::SR_FAILED;
  CHECK(ui::wxSearchNotice(b, sizeof b) != nullptr); CHECK_EQ_STR(b, "Couldn't reach Open-Meteo");
  CHECK(hasHit(ui::A_WX_CHANGE));  // can search again
  ui::fr = true; ui::search = ui::SR_DONE;
  ui::wxSearchNotice(b, sizeof b); CHECK_EQ_STR(b, "Aucun lieu trouvé pour \"xqzzv\"");
  ui::fr = false;
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::search == ui::SR_IDLE);  // leaving clears the search
  ui::screen = ui::MAIN;
}
TEST(ui_weather_unit_toggle) {
  reset(true, HMode::Comfort, 21); wxReset();
  ui::screen = ui::S_WEATHER;
  CHECK(tapHit(ui::A_WX_UNIT, 1)); CHECK(ui::unitF); CHECK(ui::weatherChanged);
  ui::weatherChanged = false;
  CHECK(tapHit(ui::A_WX_UNIT, 0)); CHECK(!ui::unitF); CHECK(ui::weatherChanged);
  ui::screen = ui::MAIN;
}
TEST(ui_main_weather_chip) {
  reset(true, HMode::Comfort, 21); wxReset();
  ui::screen = ui::MAIN; ui::env.offline = false;
  drawNow();
  CHECK(ui::rWx.w == 0);  // no place: no chip
  ui::place = mkPlace("Paris", "Île-de-France", "France", 48.85, 2.35);
  ui::wx = sampleWx();
  drawNow();
  CHECK(ui::rWx.w > 0);
  tap(ui::rWx.x + ui::rWx.w / 2, ui::rWx.y + ui::rWx.h / 2);
  CHECK(ui::screen == ui::WEATHER);
  CHECK(tapHit(ui::A_BACK)); CHECK(ui::screen == ui::MAIN);
  // the whole header between the logo and the Wi-Fi symbol opens Weather: far left of the symbol, over the date
  tap(190, 25); CHECK(ui::screen == ui::WEATHER); ui::screen = ui::MAIN;
  tap(420, 25); CHECK(ui::screen == ui::WEATHER); ui::screen = ui::MAIN;
  tap(458, 25); CHECK(ui::screen == ui::MAIN);   // Wi-Fi symbol: no
  tap(100, 25); CHECK(ui::screen == ui::SETTINGS); ui::screen = ui::MAIN;  // logo still opens Settings
  char b[16];
  ui::chipText(b, sizeof b); CHECK_EQ_STR(b, "9°");
  ui::unitF = true; ui::chipText(b, sizeof b); CHECK_EQ_STR(b, "48°");
  ui::wx.valid = false; ui::chipText(b, sizeof b); CHECK_EQ_STR(b, "--°");
  wxReset();
}
TEST(ui_weather_page_states) {
  reset(true, HMode::Comfort, 21); wxReset();
  ui::screen = ui::WEATHER;
  CHECK(hasHit(ui::A_OPEN, ui::S_WEATHER));  // no place yet: a way to Settings
  ui::place = mkPlace("Paris", "Île-de-France", "France", 48.85, 2.35);
  ui::wxState = ui::WXS_LOADING; CHECK(hasHit(ui::A_BACK));
  ui::wxState = ui::WXS_FAILED; CHECK(hasHit(ui::A_BACK));
  ui::wx = sampleWx(); ui::wxState = ui::WXS_IDLE; CHECK(hasHit(ui::A_BACK));
  ui::wx.aqi = -1; CHECK(hasHit(ui::A_BACK));
  ui::fr = true; ui::unitF = true; ui::wx.aqi = 140; CHECK(hasHit(ui::A_BACK));
  ui::fr = false;
  drawNow();
  const ui::Rect *t = ui::hitRect(ui::A_BACK);  // the "Weather" title is the way back (no arrow)
  CHECK(t && t->x == 12 && t->w >= 64 && t->h >= 44);
  tap(20, 25); CHECK(ui::screen == ui::MAIN);
  wxReset();
}
TEST(ui_weather_any_touch_returns) {
  reset(true, HMode::Comfort, 21); wxReset();
  ui::place = mkPlace("Paris", "Île-de-France", "France", 48.85, 2.35);
  ui::wx = sampleWx(); ui::wxState = ui::WXS_IDLE;
  const int pts[][2] = {{240, 240}, {400, 440}, {20, 25}, {470, 470}};
  for (auto &p : pts) { ui::screen = ui::WEATHER; tap(p[0], p[1]); CHECK(ui::screen == ui::MAIN); }
  wxReset(); ui::place = Place{};
  ui::screen = ui::WEATHER; tap(240, 250); CHECK(ui::screen == ui::MAIN);  // no place yet: back to Main too
  CHECK(sent.empty());  // the touch that leaves Weather commands nothing
}
TEST(ui_weather_labels) {
  ui::fr = false;
  CHECK_EQ_STR(ui::dayLabel(0, 2026, 12, 3), "Today"); CHECK_EQ_STR(ui::dayLabel(1, 2026, 12, 4), "Friday");
  ui::fr = true;
  CHECK_EQ_STR(ui::dayLabel(0, 2026, 12, 3), "Aujourd’hui"); CHECK_EQ_STR(ui::dayLabel(2, 2026, 12, 5), "Samedi");
  CHECK_EQ_STR(ui::aqiLabel(140), "Extrêmement mauvais");
  ui::fr = false;
  CHECK_EQ_STR(ui::aqiLabel(32), "Fair"); CHECK_EQ_STR(ui::aqiLabel(0), "Good");
}
int main() {
  RUN(ui_preset_eco_when_off); RUN(ui_dial_clamps_eco); RUN(ui_programme_dial_inert); RUN(ui_stale_snapshot_ignored);
  RUN(ui_away_from_comfort); RUN(ui_away_from_off); RUN(ui_away_cancelled_by_external_change); RUN(ui_manual_change_cancels_away);
  RUN(ui_offline_ignores_touch); RUN(ui_power_and_all_off); RUN(ui_listmax_single_room); RUN(ui_state_text);
  RUN(ui_away_restores_programme); RUN(ui_preset_then_plus_uses_preset); RUN(ui_preset_comfort_sends_mode_then_temp); RUN(ui_preset_antifreeze_mode_only);
  RUN(ui_all_comfort_sends_preset); RUN(ui_away_from_eco_restores_target); RUN(ui_hold_while_dragging_dial); RUN(ui_settings_connecting); RUN(ui_dial_shows_off);
  RUN(ui_rooms_follow_settings); RUN(ui_unlinked_room_inert); RUN(ui_heater_moved_to_another_room); RUN(ui_remove_heater_room_while_away);
  RUN(ui_selection_kept_by_id);
  RUN(ui_room_preset_each_heater_in_turn); RUN(ui_room_dial_and_power_each_heater); RUN(ui_room_skips_offline_heater);
  RUN(ui_room_shows_first_online_heater); RUN(ui_away_each_heater_restored); RUN(ui_away_memory_roundtrip); RUN(ui_apply_devices_by_id_and_name);
  RUN(ui_settings_groups_order_and_scroll); RUN(ui_tuya_account_screen); RUN(ui_main_without_account); RUN(ui_about_update_flow); RUN(ui_update_boot_outcomes); RUN(ui_time_zone_screen); RUN(ui_settings_language_subscreen); RUN(ui_settings_devices_row); RUN(ui_settings_wifi_and_lang_values);
  RUN(ui_settings_navigation); RUN(ui_rename_room_via_keyboard); RUN(ui_rooms_add_remove); RUN(ui_presets_screen_bump); RUN(ui_preset_uses_room_own_value); RUN(ui_all_comfort_each_room_value);
  RUN(ui_away_ignores_room_own); RUN(ui_room_presets_screen);
  RUN(ui_fit_text_ellipsis); RUN(ui_test_button_disabled_without_keys); RUN(ui_device_page_sets_room_and_removes); RUN(ui_add_heater_flow); RUN(ui_nowifi_opens_wifi_screen); RUN(ui_wifi_screen_flow); RUN(ui_select_room_marks_settings); RUN(ui_utf8_invalid_stops_at_nul); RUN(ui_wifi_offline_saved_network_pickable); RUN(ui_wifi_scan_failed_notice); RUN(ui_test_result_cleared_on_leave);
  RUN(ui_preset_ticks_and_waits); RUN(ui_heater_reply_chimes); RUN(ui_offline_reply_is_silent); RUN(ui_dial_ticks_when_finger_stops);
  RUN(ui_wait_times_out_silently); RUN(ui_unlinked_room_no_sound);
  RUN(ui_weather_settings_row); RUN(ui_place_search_and_pick); RUN(ui_place_search_notices); RUN(ui_weather_unit_toggle);
  RUN(ui_main_weather_chip); RUN(ui_weather_page_states); RUN(ui_weather_any_touch_returns); RUN(ui_weather_labels);
  return REPORT("test_ui");
}
