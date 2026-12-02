// Internet clock for the Waveshare ESP32-S3-Touch-LCD-4B (480x480).
// Time comes from NTP servers over Wi-Fi and is re-synced automatically.
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <time.h>
#include <esp_sntp.h>
#include <U8g2lib.h>
#include "Arduino_GFX_Library.h"
#include "pin_config.h"
#include "wifi_secrets.h"

// Time zone: Europe/Paris (CET, summer time CEST). POSIX TZ string.
const char *TIME_ZONE = "CET-1CEST,M3.5.0,M10.5.0/3";
const char *NTP_1 = "pool.ntp.org";
const char *NTP_2 = "time.google.com";

const uint16_t BG = RGB565_BLACK;
const uint16_t FG = RGB565_WHITE;
const uint16_t DIM = 0x8410;      // grey
const uint16_t ACCENT = 0x3D0C;   // soft green

Arduino_XCA9554SWSPI *expander;
Arduino_ESP32RGBPanel *rgbpanel;
Arduino_RGB_Display *gfx;
Arduino_Canvas *timeCanvas;  // off-screen buffer for the time, so it never flickers

const int W = 480, H = 480;
const int TIME_Y = 150, TIME_H = 120;

volatile bool synced = false;
volatile time_t lastSync = 0;

void onTimeSync(struct timeval *tv) {
  synced = true;
  lastSync = tv->tv_sec;
}

void createDisplay() {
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
    W, H, rgbpanel, 0, true,
    expander, GFX_NOT_DEFINED, st7701_type1_init_operations, sizeof(st7701_type1_init_operations));
  timeCanvas = new Arduino_Canvas(W, TIME_H, gfx, 0, TIME_Y);
}

// Draw text horizontally centred, with its baseline at y.
void centred(Arduino_GFX *g, const char *text, int y, const uint8_t *font, uint16_t color) {
  int16_t x1, y1;
  uint16_t w, h;
  g->setFont(font);
  g->setTextColor(color);
  g->getTextBounds(text, 0, y, &x1, &y1, &w, &h);
  g->setCursor((W - (int)w) / 2 - x1, y);
  g->print(text);
}

void drawStatic(const char *line) {
  gfx->fillRect(0, 400, W, 80, BG);
  centred(gfx, line, 450, u8g2_font_fur14_tf, DIM);
}

void drawTime(const struct tm &t) {
  char buf[16];
  strftime(buf, sizeof buf, "%H:%M:%S", &t);
  timeCanvas->fillScreen(BG);
  centred(timeCanvas, buf, 100, u8g2_font_logisoso78_tn, FG);
  timeCanvas->flush();
}

void drawDate(const struct tm &t) {
  char day[16], date[40];
  strftime(day, sizeof day, "%A", &t);
  strftime(date, sizeof date, "%e %B %Y", &t);
  gfx->fillRect(0, 60, W, 80, BG);
  centred(gfx, day, 120, u8g2_font_fur20_tf, ACCENT);
  gfx->fillRect(0, 290, W, 90, BG);
  centred(gfx, date + (date[0] == ' '), 345, u8g2_font_fur30_tf, FG);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
  createDisplay();
  if (!gfx->begin()) Serial.println("Display init FAILED");
  timeCanvas->begin(GFX_SKIP_OUTPUT_BEGIN);
  gfx->fillScreen(BG);
  centred(gfx, "Connecting to Wi-Fi...", 250, u8g2_font_fur20_tf, FG);
  drawStatic(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  sntp_set_time_sync_notification_cb(onTimeSync);
  configTzTime(TIME_ZONE, NTP_1, NTP_2);  // the SNTP client re-syncs every hour by default
}

void loop() {
  static int lastSecond = -1, lastDay = -1;
  static bool shownWaiting = false;
  static wl_status_t lastWifi = WL_IDLE_STATUS;
  static time_t shownSync = 0;

  wl_status_t ws = WiFi.status();
  if (ws != lastWifi) {
    lastWifi = ws;
    Serial.printf("Wi-Fi status: %d\n", ws);
    if (ws == WL_CONNECTED) Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());
  }

  if (!synced) {
    if (!shownWaiting && ws == WL_CONNECTED) {
      gfx->fillRect(0, 200, W, 80, BG);
      centred(gfx, "Getting the time...", 250, u8g2_font_fur20_tf, FG);
      shownWaiting = true;
    }
    delay(50);
    return;
  }

  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  if (t.tm_sec == lastSecond) {
    delay(20);
    return;
  }
  if (lastSecond == -1) gfx->fillScreen(BG);  // first valid time: clear the start-up text
  lastSecond = t.tm_sec;

  drawTime(t);
  if (t.tm_mday != lastDay) {
    lastDay = t.tm_mday;
    drawDate(t);
  }
  if (lastSync != shownSync || ws != WL_CONNECTED || t.tm_sec == 0) {
    shownSync = lastSync;
    char line[80], at[16];
    struct tm s;
    time_t ls = lastSync;
    localtime_r(&ls, &s);
    strftime(at, sizeof at, "%H:%M", &s);
    if (ws == WL_CONNECTED)
      snprintf(line, sizeof line, "%s  -  time synced at %s", WIFI_SSID, at);
    else
      snprintf(line, sizeof line, "Wi-Fi lost - last sync %s", at);
    drawStatic(line);
    Serial.println(line);
  }
}
