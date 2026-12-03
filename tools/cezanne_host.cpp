// PC renderer for ui.h: writes PPM screenshots of each screen and heater state.
// Build: g++ -O2 -std=c++17 -I sketchbook/cezanne -I sketchbook/libraries/ArduinoJson/src tools/cezanne_host.cpp -o host
#include <stdlib.h>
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
static HeaterState heater(bool online, bool on, HMode mode, float target) {
  HeaterState s; s.valid = true; s.online = online; s.on = on; s.mode = mode; s.target = target;
  return s;
}
int main(int argc, char **argv) {
  const char *dir = argv[1];
  static uint16_t buf[480 * 480];
  char p[512];
  ui::env.offline = false; ui::env.timeValid = true; ui::env.ssid = "MyHomeWiFi"; ui::env.now = 1000;
  settingsDefaults(ui::cfg, "MyHomeWiFi", ""); ui::syncRooms();
  ui::env.t.tm_wday = 3; ui::env.t.tm_mday = 2; ui::env.t.tm_mon = 11; ui::env.t.tm_hour = 20; ui::env.t.tm_min = 53;
  struct { const char *name; HeaterState s; } states[] = {
    {"comfort", heater(true, true, HMode::Comfort, 21)}, {"eco", heater(true, true, HMode::Eco, 17.5f)},
    {"antifreeze", heater(true, true, HMode::AntiFreeze, 7)}, {"programme", heater(true, true, HMode::Programme, 19)},
    {"off", heater(true, false, HMode::Comfort, 21)}, {"offline", heater(false, true, HMode::Comfort, 21)},
  };
  for (int lang = 0; lang < 2; lang++) {
    ui::fr = lang; const char *l = lang ? "fr" : "en";
    for (auto &st : states) {
      ui::applyHeater(st.s); ui::screen = ui::MAIN; ui::draw(buf);
      snprintf(p, sizeof p, "%s/main_%s_%s.ppm", dir, st.name, l); save(p);
    }
    ui::applyHeater(states[0].s);
    ui::cloudStatus = CS_OK; ui::screen = ui::SETTINGS; ui::draw(buf);
    snprintf(p, sizeof p, "%s/settings_%s.ppm", dir, l); save(p);
  }
  // settings sub-screens, keyboard and a multi-room Main (EN + FR)
  addRoom(ui::cfg, "Kitchen"); addRoom(ui::cfg, "Guest bedroom upstairs"); ui::syncRooms();
  ui::applyHeater(states[0].s);
  for (int lang = 0; lang < 2; lang++) {
    ui::fr = lang; const char *l = lang ? "fr" : "en";
    struct { const char *name; ui::Screen sc; } subs[] = {
      {"settings_list", ui::SETTINGS}, {"rooms", ui::S_ROOMS}, {"heater", ui::S_HEATER}, {"presets", ui::S_PRESETS},
      {"about", ui::S_ABOUT}, {"main_rooms", ui::MAIN}};
    for (auto &sb : subs) {
      ui::screen = sb.sc; ui::pane = 0; ui::draw(buf);
      snprintf(p, sizeof p, "%s/%s_%s.ppm", dir, sb.name, l); save(p);
    }
    ui::screen = ui::S_ROOMS;
    ui::openKeyboard(ui::KB_ROOM, ui::S().roomNameT, roomLabel("Living room", ui::fr), NAME_CHARS);
    ui::draw(buf); snprintf(p, sizeof p, "%s/keyboard_%s.ppm", dir, l); save(p);
    ui::kb.setPage(KB_ACC); ui::draw(buf); snprintf(p, sizeof p, "%s/keyboard_acc_%s.ppm", dir, l); save(p);
    ui::kbOpen = false;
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
  // before the first heater state
  ui::env.offline = false; ui::rooms[0].valid = false; ui::draw(buf);
  snprintf(p, sizeof p, "%s/main_waiting_en.ppm", dir); save(p);
  return 0;
}
