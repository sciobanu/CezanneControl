// Cezanne Control for the Waveshare ESP32-S3-Touch-LCD-4B (480x480).
// Port of the Claude design canvas: Main, Settings and No Wi-Fi screens, English / French.
// The UI lives in ui.h (hardware independent); this file wires display, touch, Wi-Fi, NTP and storage.
// Living room = Radiateur Salon1 through the Tuya cloud (tuya_cloud.h); CLOUD_READ_ONLY blocks commands.
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <time.h>
#include <Preferences.h>
#include "Arduino_GFX_Library.h"
#include "TouchDrvGT911.hpp"
#include "pin_config.h"
#include "wifi_secrets.h"
#include "ui.h"
#include "tuya_cloud.h"

#define CLOUD_READ_ONLY 0  // 1: read the heater only; 0: panel actions command it

const char *TIME_ZONE = "CET-1CEST,M3.5.0,M10.5.0/3";  // Europe/Paris
const uint32_t OFFLINE_AFTER_MS = 8000;  // grace period before the No Wi-Fi screen
const uint32_t AUTO_RETRY_MS = 30000;    // "Retrying automatically every 30 s."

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

void wifiStart() {
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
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

  prefs.begin("cezanne", false);
  ui::fr = prefs.getString("lang", "en") == "fr";
  ui::away = prefs.getBool("away", false);
  ui::awayOn = prefs.getBool("awOn", false);
  strncpy(ui::awayDp, prefs.getString("awDp", "").c_str(), sizeof ui::awayDp - 1);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.google.com");

  ui::env.ssid = WIFI_SSID;
  ui::onCommand = cloudSubmit;
  cloudBegin(CLOUD_READ_ONLY);
  Serial.println("Cezanne Control ready");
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
  if (offline && now - lastAutoRetry > AUTO_RETRY_MS) { lastAutoRetry = now; wifiStart(); Serial.println("Wi-Fi retry (auto)"); }
  bool retrying = (int32_t)(ui::retryUntil - now) > 0;
  if (lastRetrying && !retrying) { ui::retryAttempts++; ui::dirty = true; }
  lastRetrying = retrying;

  // clock
  time_t t = time(nullptr);
  ui::env.timeValid = t > 1700000000;
  localtime_r(&t, &ui::env.t);
  if (ui::env.t.tm_min != lastMinute) { lastMinute = ui::env.t.tm_min; ui::dirty = true; }
  ui::env.offline = offline;
  ui::env.now = now;

  // touch
  int16_t x[5], y[5];
  bool down = touch.getPoint(x, y, 1) > 0;
  static int lx = 0, ly = 0;
  if (down) { lx = x[0]; ly = y[0]; }
  ui::touch(down, lx, ly, now);

  if (ui::langChanged) { ui::langChanged = false; prefs.putString("lang", ui::fr ? "fr" : "en"); }
  if (ui::awayChanged) {
    ui::awayChanged = false;
    prefs.putBool("away", ui::away); prefs.putBool("awOn", ui::awayOn); prefs.putString("awDp", ui::awayDp);
  }

  // heater link
  HeaterState hs;
  if (cloudTake(hs)) ui::applyHeater(hs);
  CloudStatus cs = cloudState();
  if (cs != ui::cloudStatus) { ui::cloudStatus = cs; ui::dirty = true; }
  cloudTouch(ui::lastTouch, ui::holdTemp);

  if (ui::dirty) {
    ui::draw(cv->getFramebuffer());
    cv->flush();
  }
  delay(10);
}
