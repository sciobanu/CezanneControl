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
  ui::fr = 0; ui::screen = ui::MAIN; ui::env.offline = true; ui::draw(buf);
  snprintf(p, sizeof p, "%s/nowifi_en.ppm", dir); save(p);
  // before the first heater state
  ui::env.offline = false; ui::rooms[0].valid = false; ui::draw(buf);
  snprintf(p, sizeof p, "%s/main_waiting_en.ppm", dir); save(p);
  return 0;
}
