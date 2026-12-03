// PC renderer for ui.h: writes PPM screenshots of each screen and heater state.
// Build: g++ -O2 -std=c++17 -I sketchbook/cezanne -I sketchbook/libraries/ArduinoJson/src tools/cezanne_host.cpp -o host
#include <stdlib.h>
#include <fstream>
#include <sstream>
#include "ui.h"
static void save(const char *path) {
  FILE *f = fopen(path, "wb");
  fprintf(f, "P6\n480 480\n255\n");
  for (int i = 0; i < 480 * 480; i++) {
    uint16_t v = ui::fb[i];
    unsigned char p[3] = {(unsigned char)(((v >> 11) & 31) * 255 / 31), (unsigned char)(((v >> 5) & 63) * 255 / 63), (unsigned char)((v & 31) * 255 / 31)};
    fwrite(p, 1, 3, f);
  }
  fclose(f);
}
static std::string fixture(const char *name) {  // real Open-Meteo answers (run from ~/esp32)
  std::ifstream f(std::string("tools/tests/fixtures/") + name);
  std::stringstream s; s << f.rdbuf();
  return s.str();
}
static HeaterState heater(bool online, bool on, HMode mode, float target) {
  HeaterState s; s.valid = true; s.online = online; s.on = on; s.mode = mode; s.target = target;
  return s;
}
static void applyHeater(const HeaterState &s) {  // same answer for every added heater
  DevPoll p[MAX_DEVS] = {};
  for (int k = 0; k < ui::cfg.nd; k++) { strcpy(p[k].id, ui::cfg.devs[k].id); strcpy(p[k].name, ui::cfg.devs[k].name); p[k].s = s; }
  ui::applyDevices(p, ui::cfg.nd);
}
int main(int argc, char **argv) {
  const char *dir = argv[1];
  static uint16_t buf[480 * 480];
  char p[512];
  ui::env.utc = 1796419980;  // 2026-12-04 19:53 UTC, matches the fixed local time below
  ui::env.offline = false; ui::env.timeValid = true; ui::env.ssid = "MyHomeWiFi"; ui::env.now = 1000;
  settingsDefaults(ui::cfg, "MyHomeWiFi", "");
  accountSet(ui::acct, "eu", "fakeaccessid00007k2p", "fakesecret0000000000000000003f9c");
  addDevice(ui::cfg, "devfake00xxxxxxxxxxxxx", "Radiateur Salon1"); setDevRoom(ui::cfg, "devfake00xxxxxxxxxxxxx", 1);
  ui::syncRooms();
  ui::env.t.tm_wday = 3; ui::env.t.tm_mday = 2; ui::env.t.tm_mon = 11; ui::env.t.tm_hour = 20; ui::env.t.tm_min = 53;
  struct { const char *name; HeaterState s; } states[] = {
    {"comfort", heater(true, true, HMode::Comfort, 21)}, {"eco", heater(true, true, HMode::Eco, 17.5f)},
    {"antifreeze", heater(true, true, HMode::AntiFreeze, 7)}, {"programme", heater(true, true, HMode::Programme, 19)},
    {"off", heater(true, false, HMode::Comfort, 21)}, {"offline", heater(false, true, HMode::Comfort, 21)},
  };
  for (int lang = 0; lang < 2; lang++) {
    ui::fr = lang; const char *l = lang ? "fr" : "en";
    for (auto &st : states) {
      applyHeater(st.s); ui::screen = ui::MAIN; ui::draw(buf);
      snprintf(p, sizeof p, "%s/main_%s_%s.ppm", dir, st.name, l); save(p);
    }
    applyHeater(states[0].s);
    ui::cloudStatus = CS_OK; ui::screen = ui::SETTINGS; ui::draw(buf);
    snprintf(p, sizeof p, "%s/settings_%s.ppm", dir, l); save(p);
  }
  // settings sub-screens, keyboard and a multi-room Main (EN + FR)
  addRoom(ui::cfg, "Kitchen"); addRoom(ui::cfg, "Guest bedroom upstairs");
  setOwnPresets(ui::cfg, 2, true); bumpRoomPreset(ui::cfg, 2, P_COMFORT, 20); ui::preRoom = 2;
  addDevice(ui::cfg, "devfake01xxxxxxxxxxxxx", "Radiateur Salon2"); setDevRoom(ui::cfg, "devfake01xxxxxxxxxxxxx", 1);
  addDevice(ui::cfg, "devfake02xxxxxxxxxxxxx", "Radiateur Chambre1");
  ui::syncRooms();
  applyHeater(states[0].s);
  ui::heaters[2].s.online = false;
  for (int lang = 0; lang < 2; lang++) {
    ui::fr = lang; const char *l = lang ? "fr" : "en";
    struct { const char *name; ui::Screen sc; } subs[] = {
      {"settings_list", ui::SETTINGS}, {"rooms", ui::S_ROOMS}, {"heater", ui::S_HEATER}, {"presets", ui::S_PRESETS}, {"room_presets", ui::S_ROOMPRE},
      {"device", ui::S_DEVICE}, {"about", ui::S_ABOUT}, {"language", ui::S_LANG}, {"timezone", ui::S_TZ}, {"main_rooms", ui::MAIN}};
    for (auto &sb : subs) {
      ui::screen = sb.sc; ui::pane = 0; ui::draw(buf);
      snprintf(p, sizeof p, "%s/%s_%s.ppm", dir, sb.name, l); save(p);
    }
    ui::screen = ui::S_ROOMPRE; ui::preRoom = 1; ui::draw(buf);  // a room on the default presets
    snprintf(p, sizeof p, "%s/room_presets_default_%s.ppm", dir, l); save(p);
    ui::preRoom = 2;
    ui::screen = ui::S_ROOMS;
    ui::openKeyboard(ui::KB_ROOM, ui::S().roomNameT, roomLabel("Living room", ui::fr), NAME_CHARS);
    ui::draw(buf); snprintf(p, sizeof p, "%s/keyboard_%s.ppm", dir, l); save(p);
    ui::kb.setPage(KB_ACC); ui::draw(buf); snprintf(p, sizeof p, "%s/keyboard_acc_%s.ppm", dir, l); save(p);
    ui::kbOpen = false;
    // Add heater: looking, the account list, failed
    ui::screen = ui::S_ADD; ui::addState = ui::AD_LOADING; ui::draw(buf);
    snprintf(p, sizeof p, "%s/add_loading_%s.ppm", dir, l); save(p);
    {
      Found f[4] = {};
      const char *ids[] = {"devfake00xxxxxxxxxxxxx", "devfake01xxxxxxxxxxxxx", "devfake02xxxxxxxxxxxxx", "devfake03xxxxxxxxxxxxx"};
      const char *nm[] = {"Radiateur Salon1", "Radiateur Salon2", "Radiateur Chambre1", "Radiateur Bureau"};
      for (int i = 0; i < 4; i++) { strcpy(f[i].id, ids[i]); strcpy(f[i].name, nm[i]); f[i].online = i != 2; }
      ui::accountList(f, 4);
    }
    ui::draw(buf); snprintf(p, sizeof p, "%s/add_list_%s.ppm", dir, l); save(p);
    ui::accountList(nullptr, -1); ui::draw(buf); snprintf(p, sizeof p, "%s/add_failed_%s.ppm", dir, l); save(p);
    // Wi-Fi: scanned list, then a failed join
    ui::screen = ui::S_WIFI; ui::pane = 0;
    const char *ns[] = {"MyHomeWiFi", "MyHomeWiFi-5G", "Guest"};
    ui::env.scan.n = 3;
    for (int i = 0; i < 3; i++) { copyUtf8(ui::env.scan.nets[i].ssid, ns[i], SSID_BYTES); ui::env.scan.nets[i].secure = i < 2; }
    ui::env.wifiConnected = true;
    ui::draw(buf); snprintf(p, sizeof p, "%s/wifi_%s.ppm", dir, l); save(p);
    ui::env.wifiConnected = false; ui::env.scan.failed = true;
    ui::draw(buf); snprintf(p, sizeof p, "%s/wifi_offline_%s.ppm", dir, l); save(p);
    ui::env.wifiConnected = true; ui::env.scan.failed = false;
    copyUtf8(ui::joinSsid, "MyHomeWiFi-5G", SSID_BYTES); ui::env.wifiPhase = WF_FAILED;
    ui::draw(buf); snprintf(p, sizeof p, "%s/wifi_failed_%s.ppm", dir, l); save(p);
    ui::env.wifiPhase = WF_IDLE; ui::env.scan.n = 0;
  }
  ui::screen = ui::MAIN;
  removeRoom(ui::cfg, 3); removeRoom(ui::cfg, 2); ui::syncRooms();
  ui::fr = 0; ui::screen = ui::MAIN; ui::env.offline = true; ui::draw(buf);
  snprintf(p, sizeof p, "%s/nowifi_en.ppm", dir); save(p);
  // waiting for the heater after Anti-freeze (spinner, grey 7.0°, UPDATING…), EN + FR
  for (int lang = 0; lang < 2; lang++) {
    ui::fr = lang;
    ui::env.offline = false; ui::screen = ui::MAIN; applyHeater(states[0].s); ui::env.now = 300;
    ui::preset(HMode::AntiFreeze); ui::draw(buf);
    snprintf(p, sizeof p, "%s/main_updating_%s.ppm", dir, lang ? "fr" : "en"); save(p);
    HeaterState done = states[2].s; done.cmdDone = ui::cmdIssued; applyHeater(done);
  }
  ui::fr = 0;
  // before the first heater state
  ui::env.offline = false; ui::rooms[0].valid = false; ui::draw(buf);
  snprintf(p, sizeof p, "%s/main_waiting_en.ppm", dir); save(p);
  // weather: Settings › Weather (search states), Weather page (states, EN / FR °F), Main chip
  {
    auto shot = [&](const char *name) { ui::draw(buf); snprintf(p, sizeof p, "%s/%s.ppm", dir, name); save(p); };
    ui::env.offline = false; ui::rooms[0].valid = true; ui::fr = 0;
    ui::screen = ui::WEATHER; shot("weather_none_en");
    ui::screen = ui::S_WEATHER; ui::pane = 0; shot("wxset_empty_en");
    strcpy(ui::searchQuery, "Lyo"); ui::search = ui::SR_RUNNING; shot("wxset_searching_en");
    ui::search = ui::SR_DONE; ui::nplaces = parsePlaces(fixture("geo_lyo_fr.json").c_str(), ui::places, MAX_PLACES);
    ui::fr = 1; shot("wxset_results_fr"); ui::fr = 0;
    strcpy(ui::searchQuery, "xqzzv"); ui::nplaces = 0; shot("wxset_noresult_en");
    ui::search = ui::SR_FAILED; shot("wxset_failed_en");
    Place pl[MAX_PLACES];
    parsePlaces(fixture("geo_paris.json").c_str(), pl, MAX_PLACES);
    ui::search = ui::SR_IDLE; ui::place = pl[0]; ui::unitF = true; shot("wxset_place_en"); ui::unitF = false;
    ui::screen = ui::WEATHER; ui::wxState = ui::WXS_LOADING; shot("weather_loading_en");
    ui::wxState = ui::WXS_FAILED; shot("weather_failed_en");
    ui::wxState = ui::WXS_IDLE;
    parseForecast(fixture("forecast_paris.json").c_str(), ui::wx);
    parseAir(fixture("air_paris.json").c_str(), ui::wx.aqi);
    shot("weather_en");
    ui::fr = 1; ui::unitF = true; ui::wx.aqi = 140; shot("weather_fr_f");
    ui::fr = 0; ui::unitF = false; ui::wx.aqi = -1; shot("weather_noaqi_en"); ui::wx.aqi = 53;
    ui::screen = ui::MAIN; applyHeater(states[0].s); shot("main_chip_en");
    ui::fr = 1; ui::screen = ui::SETTINGS; shot("settings_wx_fr"); ui::fr = 0;
  }
  // Tuya account, firmware updates (every state of the About card), the restart page, Main without an account
  {
    auto shot = [&](const char *name, bool fr) { ui::fr = fr; ui::pane = 0; ui::draw(buf); snprintf(p, sizeof p, "%s/%s_%s.ppm", dir, name, fr ? "fr" : "en"); save(p); };
    ui::env.offline = false; ui::cloudStatus = CS_OK; ui::screen = ui::S_TUYA;
    for (int l = 0; l < 2; l++) shot("tuya", l);
    ui::screen = ui::S_TUYA_DC; shot("tuya_dc", 0);
    TuyaAccount keep = ui::acct;
    ui::acct = TuyaAccount{}; ui::acct.dc = DC_DEFAULT;
    ui::screen = ui::S_TUYA; shot("tuya_empty", 1);
    ui::screen = ui::MAIN; for (int l = 0; l < 2; l++) shot("main_noaccount", l);
    ui::acct = keep;
    Release r = {};
    parseRelease(fixture("github_release.json").c_str(), r);
    ui::screen = ui::S_ABOUT;
    ui::upd = ui::UpdUi{}; shot("upd_idle", 0);
    ui::upd.st = ui::U_CHECKING; shot("upd_checking", 0);
    ui::upd.st = ui::U_IDLE; ui::updateChecked(&r, 1796419000);
    for (int l = 0; l < 2; l++) shot("upd_available", l);
    ui::upd.st = ui::U_DOWNLOADING; ui::upd.pct = 42; for (int l = 0; l < 2; l++) shot("upd_downloading", l);
    ui::upd.st = ui::U_VERIFYING; ui::upd.pct = 100; shot("upd_verifying", 0);
    ui::upd.st = ui::U_INSTALLING; ui::upd.pct = 35; for (int l = 0; l < 2; l++) shot("upd_installing", l);
    ui::updateFailed(ui::UF_CONNECTION, 63); for (int l = 0; l < 2; l++) shot("upd_failed", l);
    ui::upd.st = ui::U_RESTARTING; for (int l = 0; l < 2; l++) shot("upd_restart", l);
    ui::updateBoot(OB_WENT_BACK, r, 1796419000); shot("upd_wentback", 0);
    ui::updateBoot(OB_UPDATED, r, 1796419000); shot("upd_confirming", 0);
    ui::updateConfirmed(); for (int l = 0; l < 2; l++) shot("upd_done", l);
    Release same = r; strcpy(same.version, ui::FW_VERSION);
    ui::upd = ui::UpdUi{}; ui::updateChecked(&same, 1796419000); shot("upd_latest", 1);
    ui::upd = ui::UpdUi{}; ui::updateChecked(&r, 1796419000);
    ui::screen = ui::SETTINGS; shot("settings_updavail", 0);
    ui::pane = 1000; ui::draw(buf); ui::draw(buf); snprintf(p, sizeof p, "%s/settings_scrolled_en.ppm", dir); save(p);
    ui::upd = ui::UpdUi{};
  }
  return 0;
}
