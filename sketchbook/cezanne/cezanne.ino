// Cezanne Control for the Waveshare ESP32-S3-Touch-LCD-4B (480x480).
// Port of the Claude design canvas: Main, Settings and No Wi-Fi screens, English / French.
// The UI lives in ui.h (hardware independent); this file wires display, touch, Wi-Fi, NTP and storage.
// Rooms drive the heaters added in Settings › Devices through the Tuya cloud (tuya_cloud.h); CLOUD_READ_ONLY blocks commands.
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <time.h>
#include <Preferences.h>
#include <nvs.h>
#include "Arduino_GFX_Library.h"
#include "TouchDrvGT911.hpp"
#include "pin_config.h"
#include <esp_ota_ops.h>
#include "ui.h"
#include "tuya_cloud.h"
#include "ota_net.h"
// Secrets are not part of the published firmware: Wi-Fi and the Tuya keys are settings (NVS). A local build may
// still have wifi_secrets.h / tuya_secrets.h: the first-boot Wi-Fi default, and Tuya keys moved into NVS once.
#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#else
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#endif
#if __has_include("tuya_secrets.h")
#include "tuya_secrets.h"
#define HAVE_TUYA_SECRETS 1
#else
#define TUYA_DEVICE_ID ""
#define HAVE_TUYA_SECRETS 0
#endif
#include "sound.h"
#include "weather_net.h"

#define CLOUD_READ_ONLY 0  // 1: read the heater only; 0: panel actions command it

// A new firmware is kept only once it has started and reached Wi-Fi (otaConfirm in loop); restarting before
// that makes the bootloader go back to the previous one.
extern "C" bool verifyRollbackLater() { return true; }

const uint32_t OFFLINE_AFTER_MS = 8000;  // grace period before the No Wi-Fi screen
const uint32_t AUTO_RETRY_MS = 30000;    // "Retrying automatically every 30 s."
const uint32_t TEST_TIMEOUT_MS = 20000;
const uint32_t SEARCH_TIMEOUT_MS = 20000;  // place search: no answer (no Wi-Fi / time) = "Couldn't reach Open-Meteo"  // Heater connection Test: no poll result (no Wi-Fi / time) = failed

Arduino_XCA9554SWSPI *expander;
Arduino_ESP32RGBPanel *rgbpanel;
Arduino_RGB_Display *gfx;
Arduino_Canvas *cv;  // full-screen PSRAM frame, flushed in one go (no flicker)
TouchDrvGT911 touch;
Preferences prefs;

void createDisplay() {  // must run in setup(): global `new` crashes at boot on core 4.0.0
  expander = new Arduino_XCA9554SWSPI(
    BOARD_EXPANDER_LCD_RST, BOARD_EXPANDER_LCD_CS, BOARD_EXPANDER_LCD_SCL, BOARD_EXPANDER_LCD_SDA,
    &Wire, BOARD_EXPANDER_ADDRESS);
  rgbpanel = new Arduino_ESP32RGBPanel(
    BOARD_LCD_DE, BOARD_LCD_VSYNC, BOARD_LCD_HSYNC, BOARD_LCD_PCLK,
    BOARD_LCD_R0, BOARD_LCD_R1, BOARD_LCD_R2, BOARD_LCD_R3, BOARD_LCD_R4,
    BOARD_LCD_G0, BOARD_LCD_G1, BOARD_LCD_G2, BOARD_LCD_G3, BOARD_LCD_G4, BOARD_LCD_G5,
    BOARD_LCD_B0, BOARD_LCD_B1, BOARD_LCD_B2, BOARD_LCD_B3, BOARD_LCD_B4,
    1, 10, 8, 50,
    1, 10, 8, 20);
  gfx = new Arduino_RGB_Display(
    ui::W, ui::H, rgbpanel, 0, true,
    expander, GFX_NOT_DEFINED, st7701_type1_init_operations, sizeof(st7701_type1_init_operations));
  cv = new Arduino_Canvas(ui::W, ui::H, gfx, 0, 0);
}

WifiFlow wifiFlow;  // joining a network picked on the Wi-Fi screen
bool wifiDropped = false;  // the old association has gone since the join started

void wifiJoin(const char *ssid, const char *pass) {
  WiFi.disconnect();
  WiFi.begin(ssid, pass);
}
void wifiStart() { wifiJoin(ui::cfg.ssid, ui::cfg.pass); }

// ---------------- settings in NVS ("cezanne") ----------------
const char *const PRESET_KEYS[3] = {"pCom", "pEco", "pAway"};

// Away memory per heater ("awDev"); before Devices it was one heater's awOn / awDp / awT.
void loadAway() {
  ui::away = prefs.getBool("away", false);
  if (prefs.isKey("awDev")) { ui::decodeAway(prefs.getString("awDev", "").c_str()); return; }
  int k = devIndex(ui::cfg, TUYA_DEVICE_ID);  // "" when built without tuya_secrets.h: nothing to migrate
  if (!prefs.isKey("awDp") || k < 0 || k >= ui::nheaters) return;
  ui::Heater &h = ui::heaters[k];
  h.awaySaved = ui::away; h.awayOn = prefs.getBool("awOn", false);
  copyStr(h.awayDp, prefs.getString("awDp", "").c_str(), sizeof h.awayDp);
  h.awayT = prefs.getFloat("awT", 0);
  prefs.putString("awDev", ui::encodeAway().c_str());
  prefs.remove("awOn"); prefs.remove("awDp"); prefs.remove("awT");
}

// Free resources, for planning further features.
void logMemory() {
  nvs_stats_t st;
  bool nvsOk = nvs_get_stats(NULL, &st) == ESP_OK;
  Serial.printf("[mem] heap free %u / %u (min %u, largest block %u), PSRAM free %u / %u, NVS entries used %u / %u\n",
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getHeapSize(), (unsigned)ESP.getMinFreeHeap(), (unsigned)ESP.getMaxAllocHeap(),
                (unsigned)ESP.getFreePsram(), (unsigned)ESP.getPsramSize(), nvsOk ? (unsigned)st.used_entries : 0, nvsOk ? (unsigned)st.total_entries : 0);
}

void saveWifi();
void loadSettings() {
  settingsDefaults(ui::cfg, WIFI_SSID, WIFI_PASSWORD);
  decodeRooms(ui::cfg, prefs.getString("rooms", "").c_str());  // absent or malformed: the default room
  decodeRoomPresets(ui::cfg, prefs.getString("rPre", "").c_str());  // rooms with their own Comfort / Eco
  if (prefs.isKey("link")) ui::cfg.link = prefs.getUChar("link", 1);
  bool migrate = !prefs.isKey("devs");  // first start with Devices: the built-in heater, in its old room
  if (migrate) migrateLink(ui::cfg, TUYA_DEVICE_ID);
  else decodeDevices(ui::cfg, prefs.getString("devs", "").c_str());
  settingsSanitize(ui::cfg);
  if (migrate) prefs.putString("devs", encodeDevices(ui::cfg).c_str());
  for (int k = 0; k < 3; k++) {
    ui::cfg.preset[k] = prefs.getShort(PRESET_KEYS[k], ui::cfg.preset[k]);
    bumpPreset(ui::cfg, (PresetKind)k, 0);  // clamp
  }
  if (prefs.isKey("wSsid")) {  // a network joined from the Wi-Fi screen; else wifi_secrets.h
    copyUtf8(ui::cfg.ssid, prefs.getString("wSsid", "").c_str(), SSID_BYTES);
    copyUtf8(ui::cfg.pass, prefs.getString("wPass", "").c_str(), PASS_BYTES);
  } else if (ui::cfg.ssid[0]) {  // keep the wifi_secrets.h network as a setting: release builds don't have the file
    saveWifi();
    Serial.println("[wifi] network moved from wifi_secrets.h into the settings");
  }
  ui::syncRooms();
  loadAway();
  uint8_t selId = prefs.getUChar("selId", 0);
  for (int i = 0; i < ui::nrooms; i++) if (ui::rooms[i].id == selId) ui::sel = i;
  ui::pollRequested = false;
  ui::settingsChanged = false;
}

void saveSettings() {
  prefs.putString("rooms", encodeRooms(ui::cfg).c_str());
  prefs.putString("devs", encodeDevices(ui::cfg).c_str());
  prefs.putString("rPre", encodeRoomPresets(ui::cfg).c_str());
  for (int k = 0; k < 3; k++) prefs.putShort(PRESET_KEYS[k], ui::cfg.preset[k]);
  prefs.putUChar("selId", ui::rooms[ui::sel].id);
}

void saveWifi() {
  prefs.putString("wSsid", ui::cfg.ssid);
  prefs.putString("wPass", ui::cfg.pass);
}

void saveAway();
// Settings › Tuya account: NVS tuDc / tuId / tuSec. Never logged.
void loadAccount() {
  if (prefs.isKey("tuId")) {
    accountSet(ui::acct, prefs.getString("tuDc", "eu").c_str(), prefs.getString("tuId", "").c_str(), prefs.getString("tuSec", "").c_str());
    return;
  }
  accountSet(ui::acct, "eu", "", "");
#if HAVE_TUYA_SECRETS
  TuyaAccount built;
  accountSet(built, "eu", TUYA_ACCESS_ID, TUYA_ACCESS_SECRET);
  if (accountReady(built)) {  // the keys this firmware was built with move into the settings, once
    ui::acct = built;
    prefs.putString("tuDc", DCS[built.dc].id); prefs.putString("tuId", built.id); prefs.putString("tuSec", built.secret);
    Serial.println("[tuya] keys moved from tuya_secrets.h into the settings");
  }
#endif
}
void saveAccount() {
  prefs.putString("tuDc", DCS[ui::acct.dc].id); prefs.putString("tuId", ui::acct.id); prefs.putString("tuSec", ui::acct.secret);
  Serial.printf("[tuya] account saved (%s)\n", DCS[ui::acct.dc].id);
}

// Firmware updates: what the last install left in NVS (otaFrom, otaTo, otaNote, otaAt), read once at boot.
bool otaConfirmPending = false;
void otaForget() { prefs.remove("otaFrom"); prefs.remove("otaTo"); prefs.remove("otaNote"); prefs.remove("otaAt"); }
void otaBootCheck() {
  String from = prefs.getString("otaFrom", ""), to = prefs.getString("otaTo", "");
  OtaBoot o = otaBootOutcome(ui::FW_VERSION, from.c_str(), to.c_str());
  if (o == OB_NONE) { if (to.length()) otaForget(); return; }
  Release r = {};
  copyStr(r.version, to.c_str(), sizeof r.version);
  String notes = prefs.getString("otaNote", "");
  for (int a = 0; a < (int)notes.length() && r.nnotes < OTA_NOTES;) {
    int e = notes.indexOf('\n', a);
    if (e < 0) e = notes.length();
    copyStr(r.notes[r.nnotes++], notes.substring(a, e).c_str(), OTA_NOTE_BYTES);
    a = e + 1;
  }
  ui::updateBoot(o, r, (time_t)prefs.getULong64("otaAt", 0));
  if (o == OB_UPDATED) { otaConfirmPending = true; Serial.printf("[ota] running %s: confirming once Wi-Fi is up\n", ui::FW_VERSION); }
  else { otaForget(); Serial.printf("[ota] %s did not start correctly: back on %s\n", to.c_str(), ui::FW_VERSION); }
}
void otaSaveInstall() {  // before the restart into the new firmware
  String notes;
  for (int i = 0; i < ui::upd.rel.nnotes; i++) { if (i) notes += '\n'; notes += ui::upd.rel.notes[i]; }
  prefs.putString("otaFrom", ui::FW_VERSION); prefs.putString("otaTo", ui::upd.rel.version);
  prefs.putString("otaNote", notes); prefs.putULong64("otaAt", (uint64_t)time(nullptr));
}
// Check, install, progress and restart between the About screen and the update task.
void updatesLink(uint32_t now, bool connected) {
  static uint32_t onlineSince = 0, lastCheck = 0, restartAt = 0;
  static bool checked = false, manual = false;
  if (!connected || !ui::env.timeValid) onlineSince = now;
  if (otaConfirmPending && connected) {
    esp_ota_mark_app_valid_cancel_rollback();
    otaConfirmPending = false; otaForget();
    ui::updateConfirmed();
    Serial.printf("[ota] %s confirmed\n", ui::FW_VERSION);
  }
  if (ui::updCheckRequested) { ui::updCheckRequested = false; manual = true; otaCheck(); }
  else if (connected && ui::env.timeValid && !otaBusy() && otaCheckDue(now, lastCheck, checked, onlineSince)) { checked = true; lastCheck = now; otaCheck(); }
  Release r; bool ok;
  if (otaTakeCheck(r, ok)) {
    checked = true; lastCheck = now;
    if (ok || manual) ui::updateChecked(ok ? &r : nullptr, time(nullptr));  // a silent daily check failing shows nothing
    if (ok) Serial.printf("[ota] latest %s (running %s)\n", r.version, ui::FW_VERSION);
    manual = false;
  }
  if (ui::updInstallRequested) { ui::updInstallRequested = false; otaInstall(ui::upd.rel); Serial.printf("[ota] installing %s\n", ui::upd.rel.version); }
  if (ui::updCancelRequested) { ui::updCancelRequested = false; otaCancel(); }
  int pct, phase;
  if (otaTakeProgress(pct, phase)) ui::updateProgress(pct, (ui::UpdPhase)phase);
  int fail = 0, at = 0, res = otaTakeResult(fail, at);
  if (res > 0) { otaSaveInstall(); ui::updateRestarting(); restartAt = now | 1; }
  else if (res < 0) ui::updateFailed(fail == 2 ? ui::UF_CHECKSUM : fail == 3 ? ui::UF_WRITE : ui::UF_CONNECTION, at);
  if (restartAt && now - restartAt > 2500) {  // the restart page has been on screen
    if (ui::settingsChanged) saveSettings();
    if (ui::awayChanged) saveAway();
    prefs.end();
    delay(100);
    ESP.restart();
  }
}

void saveAway() {
  prefs.putBool("away", ui::away);
  prefs.putString("awDev", ui::encodeAway().c_str());
}

// Weather place (Settings › Weather) and unit: name, region, country and coordinates from Open-Meteo.
Place wxApplied = {};  // the place the weather task is fetching
void loadWeather() {
  ui::unitF = prefs.getBool("wxF", false);
  if (prefs.isKey("wxName")) {
    copyUtf8(ui::place.name, prefs.getString("wxName", "").c_str(), PLACE_BYTES);
    copyUtf8(ui::place.region, prefs.getString("wxReg", "").c_str(), PLACE_BYTES);
    copyUtf8(ui::place.country, prefs.getString("wxCty", "").c_str(), PLACE_BYTES);
    ui::place.lat = prefs.getDouble("wxLat", 0);
    ui::place.lon = prefs.getDouble("wxLon", 0);
  }
  if (ui::place.name[0]) {
    Serial.printf("[wx] place %s (%.5f, %.5f)%s\n", ui::place.name, ui::place.lat, ui::place.lon, ui::unitF ? " °F" : "");
    ui::wxState = ui::WXS_LOADING;
  } else Serial.println("[wx] no place yet");
  wxApplied = ui::place;
  wxSetPlace(ui::place);
  ui::weatherChanged = false;
}
void saveWeather() {
  prefs.putBool("wxF", ui::unitF);
  if (ui::place.name[0]) {
    prefs.putString("wxName", ui::place.name); prefs.putString("wxReg", ui::place.region); prefs.putString("wxCty", ui::place.country);
    prefs.putDouble("wxLat", ui::place.lat); prefs.putDouble("wxLon", ui::place.lon);
  }
  Serial.printf("[wx] saved: %s (%.5f, %.5f), %s\n", ui::place.name, ui::place.lat, ui::place.lon, ui::unitF ? "°F" : "°C");
}
// Search, place change and forecast between the UI and the weather task.
void weatherLink(uint32_t now) {
  static uint32_t searchSince = 0;
  if (ui::searchRequested) { ui::searchRequested = false; searchSince = now; wxSearch(ui::searchQuery, ui::fr); }
  int n;
  if (wxTakeSearch(ui::places, n) && ui::search == ui::SR_RUNNING) {
    ui::nplaces = n > 0 ? n : 0;
    ui::search = n < 0 ? ui::SR_FAILED : ui::SR_DONE;
    ui::dirty = true;
  }
  if (ui::search == ui::SR_RUNNING && now - searchSince > SEARCH_TIMEOUT_MS) { ui::search = ui::SR_FAILED; ui::dirty = true; }
  if (ui::weatherChanged) {
    ui::weatherChanged = false;
    saveWeather();
    if (strcmp(ui::place.name, wxApplied.name) || ui::place.lat != wxApplied.lat || ui::place.lon != wxApplied.lon) {
      wxApplied = ui::place;
      wxSetPlace(ui::place);
    }
    ui::dirty = true;
  }
  Weather w;
  bool ok;
  if (wxTake(w, ok)) {
    if (ok) { ui::wx = w; ui::wxState = ui::WXS_IDLE; } else ui::wxState = ui::WXS_FAILED;
    ui::dirty = true;
  }
}

// Wi-Fi screen: async scan, then joining the picked network (back to the previous one on failure).
void wifiScreen(uint32_t now) {
  if (ui::scanRequested) {
    ui::scanRequested = false;
    if (WiFi.status() != WL_CONNECTED) WiFi.disconnect();  // a station still reconnecting rejects scans
    ui::env.scan.n = 0;
    ui::env.scan.failed = WiFi.scanNetworks(true) == WIFI_SCAN_FAILED;
    ui::env.scan.scanning = !ui::env.scan.failed;
    if (ui::env.scan.failed) Serial.println("Wi-Fi scan failed to start");
    if (ui::env.wifiPhase == WF_FAILED) ui::env.wifiPhase = WF_IDLE;
    ui::dirty = true;
  }
  if (ui::env.scan.scanning) {
    int n = WiFi.scanComplete();
    if (n != WIFI_SCAN_RUNNING) {
      static Net found[32];
      int m = 0;
      for (int i = 0; i < n && m < 32; i++, m++) {
        copyUtf8(found[m].ssid, WiFi.SSID(i).c_str(), SSID_BYTES);
        found[m].rssi = (int8_t)WiFi.RSSI(i);
        found[m].secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
      }
      WiFi.scanDelete();
      ui::env.scan.n = pickNetworks(found, m, ui::env.scan.nets, 6);
      ui::env.scan.scanning = false;
      ui::env.scan.failed = n == WIFI_SCAN_FAILED;
      Serial.printf("Wi-Fi scan: %d networks\n", ui::env.scan.n);
      ui::dirty = true;
    }
  }
  if (ui::connectRequested) {
    ui::connectRequested = false;
    wifiFlow.startConnect(ui::joinSsid, ui::joinPass, now);
    wifiDropped = false;
    memset(ui::joinPass, 0, sizeof ui::joinPass);
    ui::env.wifiPhase = WF_CONNECTING;
    wifiJoin(wifiFlow.trySsid, wifiFlow.tryPass);
    Serial.printf("Wi-Fi joining %s\n", wifiFlow.trySsid);
    ui::dirty = true;
  }
  // Success only after the old association dropped: re-joining the same SSID with a new password must
  // not count the old connection.
  bool up = WiFi.status() == WL_CONNECTED;
  if (!up) wifiDropped = true;
  bool onTry = wifiDropped && up && WiFi.SSID() == wifiFlow.trySsid;
  int r = wifiFlow.step(onTry, now);
  if (r > 0) {
    copyUtf8(ui::cfg.ssid, wifiFlow.trySsid, SSID_BYTES);
    copyUtf8(ui::cfg.pass, wifiFlow.tryPass, PASS_BYTES);
    saveWifi();
    Serial.printf("Wi-Fi joined %s (saved)\n", ui::cfg.ssid);
  } else if (r < 0) {
    Serial.printf("Wi-Fi could not join %s: back to %s\n", wifiFlow.trySsid, ui::cfg.ssid);
    wifiStart();
  }
  if (r) { wifiFlow.forget(); ui::env.wifiPhase = wifiFlow.phase; ui::dirty = true; }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
  createDisplay();

  // touch controller reset through the IO expander (Waveshare sequence)
  expander->pinMode(BOARD_EXPANDER_TOUCH_RST, OUTPUT);
  expander->pinMode(BOARD_EXPANDER_TOUCH_INT, OUTPUT);
  expander->digitalWrite(BOARD_EXPANDER_TOUCH_INT, LOW);
  delay(200);
  expander->digitalWrite(BOARD_EXPANDER_TOUCH_RST, LOW);
  delay(200);
  expander->digitalWrite(BOARD_EXPANDER_TOUCH_RST, HIGH);
  delay(200);

  if (!gfx->begin()) Serial.println("Display init FAILED");
  cv->begin(GFX_SKIP_OUTPUT_BEGIN);

  touch.setPins(-1, -1);
  if (!touch.begin(Wire, GT911_SLAVE_ADDRESS_L, BOARD_I2C_SDA, BOARD_I2C_SCL)) Serial.println("Touch init FAILED");
  touch.setMaxTouchPoint(1);

  // speaker: amplifier on (TCA9554 EXIO3), then the ES8311 codec and the sound task
  expander->pinMode(BOARD_EXPANDER_AMP_CTRL, OUTPUT);
  expander->digitalWrite(BOARD_EXPANDER_AMP_CTRL, HIGH);
  Serial.println(soundBegin() ? "Sound ready" : "Sound init FAILED");

  prefs.begin("cezanne", false);
  ui::fr = prefs.getString("lang", "en") == "fr";
  int tz = zoneIndex(prefs.getString("tz", "").c_str());  // Settings › Time zone; Paris until one is chosen
  ui::tzSel = tz >= 0 ? tz : TZ_DEFAULT;
  if (prefs.isKey("wxTz")) prefs.remove("wxTz");  // left by a test build that took the zone from the weather place
  loadSettings();
  loadAccount();
  otaBootCheck();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ui::cfg.ssid, ui::cfg.pass);
  configTzTime(ZONES[ui::tzSel].posix, "pool.ntp.org", "time.google.com");
  Serial.printf("[time] zone %s (%s)\n", ZONES[ui::tzSel].id, ZONES[ui::tzSel].posix);

  ui::env.ssid = ui::cfg.ssid;
  ui::onCommand = cloudSubmit;
  cloudBegin(CLOUD_READ_ONLY, ui::acct);
  otaBegin();
  cloudSetDevices(ui::cfg);
  wxBegin();
  loadWeather();
  Serial.printf("Cezanne Control %s ready\n", ui::FW_VERSION);
}

void loop() {
  static uint32_t lastOnline = millis(), lastAutoRetry = millis();  // grace period starts with the loop
  static int lastMinute = -1;
  static bool lastOffline = false, lastRetrying = false;
  uint32_t now = millis();

  // Wi-Fi state -> No Wi-Fi screen after a grace period
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected) { lastOnline = now; ui::retryAttempts = 0; }
  bool offline = !connected && now - lastOnline > OFFLINE_AFTER_MS;
  if (offline != lastOffline) { lastOffline = offline; ui::dirty = true; Serial.println(offline ? "Wi-Fi offline" : "Wi-Fi online"); }
  if (ui::retryRequested) { ui::retryRequested = false; lastAutoRetry = now; wifiStart(); Serial.println("Wi-Fi retry (button)"); }
  if (wifiFlow.phase == WF_CONNECTING) lastAutoRetry = now;  // a join attempt owns the radio
  if (offline && now - lastAutoRetry > AUTO_RETRY_MS) { lastAutoRetry = now; wifiStart(); Serial.println("Wi-Fi retry (auto)"); }
  bool retrying = (int32_t)(ui::retryUntil - now) > 0;
  if (lastRetrying && !retrying) { ui::retryAttempts++; ui::dirty = true; }
  lastRetrying = retrying;

  // clock
  time_t t = time(nullptr);
  ui::env.timeValid = t > 1700000000;
  ui::env.utc = t;
  localtime_r(&t, &ui::env.t);
  if (ui::env.t.tm_min != lastMinute) { lastMinute = ui::env.t.tm_min; ui::dirty = true; }
  ui::env.offline = offline;
  if (connected != ui::env.wifiConnected) { ui::env.wifiConnected = connected; ui::dirty = true; }
  ui::env.now = now;

  // touch
  int16_t x[5], y[5];
  bool down = touch.getPoint(x, y, 1) > 0;
  static int lx = 0, ly = 0;
  if (down) { lx = x[0]; ly = y[0]; }
  ui::touch(down, lx, ly, now);

  // command feedback: tick when sent, double chime when the heater replies; spinner frames while waiting
  ui::update(now);
  if (ui::soundReq) {
    if (ui::soundReq & ui::SND_SENT) soundPlay(SND_TICK);
    if (ui::soundReq & ui::SND_CONFIRMED) soundPlay(SND_CHIME);
    ui::soundReq = 0;
  }
  static uint32_t lastSpin = 0;
  bool updSpin = ui::upd.st == ui::U_CHECKING || ui::upd.st == ui::U_DOWNLOADING || ui::upd.st == ui::U_VERIFYING || ui::upd.st == ui::U_INSTALLING ||
                 ui::upd.st == ui::U_RESTARTING || ui::upd.st == ui::U_CONFIRMING;
  bool spinning = updSpin || ui::waitingShown() || (ui::screen == ui::S_WEATHER && ui::search == ui::SR_RUNNING) ||
                  (ui::screen == ui::WEATHER && !ui::wx.valid && ui::wxState == ui::WXS_LOADING);
  if (spinning && now - lastSpin >= 60) { lastSpin = now; ui::dirty = true; }

  if (ui::langChanged) { ui::langChanged = false; prefs.putString("lang", ui::fr ? "fr" : "en"); }
  if (ui::tzChanged) {  // the clock follows the new zone at once
    ui::tzChanged = false;
    setenv("TZ", ZONES[ui::tzSel].posix, 1);
    tzset();
    prefs.putString("tz", ZONES[ui::tzSel].id);
    Serial.printf("[time] zone %s (%s)\n", ZONES[ui::tzSel].id, ZONES[ui::tzSel].posix);
    ui::dirty = true;
  }
  static uint32_t memAt = 0;
  if (!memAt || (now - memAt > 60000 && memAt < 60000)) { memAt = now | 1; logMemory(); }  // at start and after a minute
  if (ui::awayChanged) { ui::awayChanged = false; saveAway(); }
  if (ui::settingsChanged) { ui::settingsChanged = false; saveSettings(); cloudSetDevices(ui::cfg); }
  if (ui::accountChanged) { ui::accountChanged = false; saveAccount(); cloudSetAccount(ui::acct); }
  updatesLink(now, connected);
  wifiScreen(now);
  weatherLink(now);

  // Devices: Test button and a poll after a heater was added
  static uint32_t testSince = 0;
  if (ui::testRequested) {
    ui::testRequested = false; testSince = now; ui::env.test = ui::T_RUNNING; ui::dirty = true;
    cloudPollNow();
  }
  if (ui::env.test == ui::T_RUNNING) {
    int r = cloudTestResult(testSince);
    if (r || now - testSince > TEST_TIMEOUT_MS) { ui::env.test = r > 0 ? ui::T_OK : ui::T_FAIL; ui::dirty = true; }
  }
  if (ui::pollRequested) { ui::pollRequested = false; cloudPollNow(); }

  // heaters: states from the cloud, and the account's heaters for Add heater
  static DevPoll dp[MAX_DEVS];
  int ndp = 0;
  if (cloudTake(dp, ndp)) ui::applyDevices(dp, ndp);
  if (ui::addRequested) { ui::addRequested = false; if (!cloudListNow()) ui::accountList(nullptr, -1); }
  static Found found[MAX_DEVS * 2];
  int nf = 0;
  if (cloudTakeList(found, nf)) ui::accountList(found, nf);
  CloudStatus cs = cloudState();
  if (cs != ui::cloudStatus) { ui::cloudStatus = cs; ui::dirty = true; }
  cloudTouch(ui::lastTouch, ui::holdTemp);
  cloudPause(ui::screen == ui::WEATHER || otaBusy());

  if (ui::dirty) {
    ui::draw(cv->getFramebuffer());
    cv->flush();
  }
  if (ui::restartRequested) {  // "Restarting…" is on screen now
    if (ui::settingsChanged) saveSettings();
    if (ui::awayChanged) saveAway();
    prefs.end();
    delay(100);
    ESP.restart();
  }
  delay(10);
}
