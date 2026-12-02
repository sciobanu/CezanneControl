// Heater control UI for the Waveshare ESP32-S3-Touch-LCD-4B (480x480).
// Layout adapted from the user's HOME HEATING design: room cards left, set-temperature dial right,
// presets at the bottom. Dial fill = set temperature on a 5..30 C scale.
// Heaters are SIMULATED for now: no real heater is commanded yet.
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <time.h>
#include <U8g2lib.h>
#include "Arduino_GFX_Library.h"
#include "TouchDrvGT911.hpp"
#include "pin_config.h"
#include "wifi_secrets.h"

const char *TIME_ZONE = "CET-1CEST,M3.5.0,M10.5.0/3";  // Europe/Paris

// Colours from the design (RGB565)
const uint16_t BG      = 0x18E3;  // #1c1d22 screen
const uint16_t CARD    = 0x2124;  // #25262b room card
const uint16_t CARDSEL = 0x31C9;  // #343a4d selected card
const uint16_t TRACK   = 0x39E8;  // #3c3d44 dial track / dividers
const uint16_t ORANGE  = 0xFC87;  // #fb923c heating
const uint16_t BLUE    = 0x653F;  // #60a5fa target reached
const uint16_t OFFGREY = 0x52AA;  // #52525b off
const uint16_t LABEL   = 0xA515;  // #a1a1aa secondary text
const uint16_t GREEN   = 0x2E2B;  // #22c55e Wi-Fi ok
const uint16_t WHITE   = 0xFFFF;
const uint16_t DARK    = 0x18E3;

const float T_MIN = 5.0, T_MAX = 30.0, T_STEP = 0.5;
const float COMFORT = 21.0, ECO = 18.0;

struct Room {
  const char *name;
  float target;
  float current;  // simulated room temperature
  bool on;
  bool heating;
};
Room rooms[] = {
  {"Living room", 22.0, 20.5, true, true},
  {"Bedroom 1", 20.0, 19.0, true, true},
  {"Bedroom 2", 19.0, 18.5, false, false},
  {"Office", 21.0, 21.0, true, true},
};
const int ROOMS = sizeof(rooms) / sizeof(rooms[0]);
int roomIdx = 0;

Arduino_XCA9554SWSPI *expander;
Arduino_ESP32RGBPanel *rgbpanel;
Arduino_RGB_Display *gfx;
Arduino_Canvas *cv;  // whole-screen off-screen buffer (no flicker)
TouchDrvGT911 touch;
bool dirty = true;

const int W = 480, H = 480;
// left column: room cards
const int CARD_X = 8, CARD_W = 180, CARD_Y0 = 54, CARD_H = 84, CARD_GAP = 6;
// right side: dial
const int CX = 338, CY = 214, R_OUT = 118, R_IN = 104;
const int BTN_Y = 372, MINUS_X = 262, PLUS_X = 414, BTN_R = 21;
const int PILL_X = 293, PILL_W = 90, PILL_H = 40;
// bottom bar
const int BAR_Y = 424;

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
  cv = new Arduino_Canvas(W, H, gfx, 0, 0);
}

int textWidth(const char *s, const uint8_t *font) {
  int16_t x1, y1;
  uint16_t w, h;
  cv->setFont(font);
  cv->getTextBounds(s, 0, 100, &x1, &y1, &w, &h);
  return w;
}

void text(const char *s, int x, int y, const uint8_t *font, uint16_t color, int align /*0 left,1 centre,2 right*/) {
  int16_t x1, y1;
  uint16_t w, h;
  cv->setFont(font);
  cv->setTextColor(color);
  cv->getTextBounds(s, 0, y, &x1, &y1, &w, &h);
  int px = align == 0 ? x : align == 1 ? x - (int)w / 2 - x1 : x - (int)w - x1;
  cv->setCursor(px, y);
  cv->print(s);
}

// ---- icons (drawn with primitives) ----
void arcAt(int cx, int cy, int ro, int ri, float a0, float a1, uint16_t c) {  // degrees, 0 = 3 o'clock, clockwise
  if (a1 <= a0) return;
  if (a1 > 360) {
    if (a0 < 360) cv->fillArc(cx, cy, ro, ri, a0, 360, c);
    cv->fillArc(cx, cy, ro, ri, fmaxf(a0, 360) - 360, a1 - 360, c);
  } else cv->fillArc(cx, cy, ro, ri, a0, a1, c);
}

void iconPower(int cx, int cy, int r, uint16_t c) {
  arcAt(cx, cy, r, r - 2, 300, 600, c);
  cv->fillRect(cx - 1, cy - r - 1, 2, r, c);
}

void iconFlame(int cx, int cy, uint16_t c, uint16_t bg) {
  cv->fillCircle(cx, cy + 3, 6, c);
  cv->fillTriangle(cx - 6, cy + 2, cx + 6, cy + 2, cx + 1, cy - 11, c);
  cv->fillCircle(cx, cy + 5, 2, bg);
}

void iconWifi(int cx, int cy, uint16_t c) {
  arcAt(cx, cy, 14, 12, 225, 315, c);
  arcAt(cx, cy, 9, 7, 225, 315, c);
  cv->fillCircle(cx, cy - 1, 2, c);
}

void iconHome(int cx, int cy, uint16_t c) {
  cv->drawLine(cx - 9, cy - 1, cx, cy - 9, c);
  cv->drawLine(cx, cy - 9, cx + 9, cy - 1, c);
  cv->drawRect(cx - 6, cy - 2, 13, 10, c);
  cv->drawRect(cx - 2, cy + 3, 5, 5, c);
}

void iconLeaf(int cx, int cy, uint16_t c) {
  arcAt(cx + 6, cy + 6, 13, 11, 180, 270, c);
  arcAt(cx - 6, cy - 6, 13, 11, 0, 90, c);
  cv->drawLine(cx - 8, cy + 8, cx + 2, cy - 2, c);
}

uint16_t stateColour(const Room &r) {
  if (!r.on) return OFFGREY;
  return r.heating ? ORANGE : BLUE;
}

int cardY(int i) { return CARD_Y0 + i * (CARD_H + CARD_GAP); }

void drawCard(int i) {
  const Room &r = rooms[i];
  int y = cardY(i);
  cv->fillRoundRect(CARD_X, y, CARD_W, CARD_H, 10, i == roomIdx ? CARDSEL : CARD);
  text(r.name, CARD_X + 12, y + 22, u8g2_font_fur11_tf, WHITE, 0);
  int ix = CARD_X + CARD_W - 18, iy = y + 16;
  if (!r.on) iconPower(ix, iy + 1, 7, LABEL);
  else iconFlame(ix, iy, r.heating ? ORANGE : BLUE, i == roomIdx ? CARDSEL : CARD);
  char buf[24];
  snprintf(buf, sizeof buf, "%.1f\xC2\xB0", r.current);
  text(buf, CARD_X + 12, y + 55, u8g2_font_fur20_tf, r.on ? WHITE : LABEL, 0);
  snprintf(buf, sizeof buf, "Target %.1f\xC2\xB0" "C", r.target);
  text(buf, CARD_X + 12, y + 75, u8g2_font_fur11_tf, LABEL, 0);
}

void drawHeader() {
  text("HOME HEATING", 12, 30, u8g2_font_helvB14_tf, WHITE, 0);
  text("demo", 12 + textWidth("HOME HEATING", u8g2_font_helvB14_tf) + 10, 30, u8g2_font_fur11_tf, OFFGREY, 0);
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  char buf[16];
  if (t.tm_year > 120) strftime(buf, sizeof buf, "%H:%M", &t);
  else strcpy(buf, "--:--");
  text(buf, 468, 30, u8g2_font_fur14_tf, WHITE, 2);
  int tw = textWidth(buf, u8g2_font_fur14_tf);
  iconWifi(468 - tw - 22, 32, WiFi.status() == WL_CONNECTED ? GREEN : OFFGREY);
  cv->drawFastHLine(12, 44, W - 24, TRACK);
}

void drawDial() {
  const Room &r = rooms[roomIdx];
  char buf[48];
  snprintf(buf, sizeof buf, "%s \xC2\xB7 Set temperature", r.name);
  text(buf, CX, 72, u8g2_font_fur11_tf, LABEL, 1);

  const float A0 = 135, SWEEP = 270;
  float frac = (r.target - T_MIN) / (T_MAX - T_MIN);
  float aEnd = A0 + SWEEP * frac;
  uint16_t c = stateColour(r);
  float mid = (R_OUT + R_IN) / 2.0, capR = (R_OUT - R_IN) / 2.0;
  auto capAt = [&](float a, uint16_t col) {
    float rad = a * PI / 180.0;
    cv->fillCircle(CX + mid * cosf(rad), CY + mid * sinf(rad), capR, col);
  };
  arcAt(CX, CY, R_OUT, R_IN, A0, A0 + SWEEP, TRACK);
  capAt(A0, TRACK);
  capAt(A0 + SWEEP, TRACK);
  if (frac > 0.001) {
    arcAt(CX, CY, R_OUT, R_IN, A0, aEnd, c);
    capAt(A0, c);
    capAt(aEnd, c);
  }
  snprintf(buf, sizeof buf, "%.1f\xC2\xB0", r.target);
  text(buf, CX, CY + 22, u8g2_font_logisoso50_tf, r.on ? WHITE : LABEL, 1);
  const char *state = !r.on ? "OFF" : r.heating ? "HEATING" : "IDLE";
  text(state, CX, CY + 58, u8g2_font_fur14_tf, LABEL, 1);

  // - [ON] +
  cv->drawCircle(MINUS_X, BTN_Y, BTN_R, TRACK);
  cv->drawCircle(MINUS_X, BTN_Y, BTN_R - 1, TRACK);
  cv->fillRect(MINUS_X - 7, BTN_Y - 1, 14, 3, WHITE);
  cv->drawCircle(PLUS_X, BTN_Y, BTN_R, TRACK);
  cv->drawCircle(PLUS_X, BTN_Y, BTN_R - 1, TRACK);
  cv->fillRect(PLUS_X - 7, BTN_Y - 1, 14, 3, WHITE);
  cv->fillRect(PLUS_X - 1, BTN_Y - 7, 3, 14, WHITE);
  int py = BTN_Y - PILL_H / 2;
  uint16_t pillBg = r.on ? 0xEF7D : CARD, pillFg = r.on ? DARK : LABEL;
  cv->fillRoundRect(PILL_X, py, PILL_W, PILL_H, PILL_H / 2, pillBg);
  if (!r.on) cv->drawRoundRect(PILL_X, py, PILL_W, PILL_H, PILL_H / 2, TRACK);
  iconPower(PILL_X + 30, BTN_Y + 1, 7, pillFg);
  text(r.on ? "ON" : "OFF", PILL_X + 44, BTN_Y + 6, u8g2_font_fur14_tf, pillFg, 0);
}

void drawBar() {
  cv->drawFastHLine(12, BAR_Y, W - 24, TRACK);
  int y = BAR_Y + 34;
  iconPower(96, y - 6, 7, WHITE);
  text("All OFF", 110, y, u8g2_font_fur14_tf, WHITE, 0);
  iconHome(222, y - 6, WHITE);
  text("Comfort", 238, y, u8g2_font_fur14_tf, WHITE, 0);
  iconLeaf(356, y - 6, WHITE);
  text("Eco", 372, y, u8g2_font_fur14_tf, WHITE, 0);
}

void render() {
  cv->fillScreen(BG);
  drawHeader();
  for (int i = 0; i < ROOMS; i++) drawCard(i);
  drawDial();
  drawBar();
  cv->flush();
  dirty = false;
}

void reevaluate(Room &r) {
  if (!r.on) r.heating = false;
  else if (r.current < r.target - 0.3) r.heating = true;
  else if (r.current >= r.target) r.heating = false;
}

// --- simulation: rooms warm while heating, cool towards 16 C otherwise ---
void simulate() {
  static uint32_t last = 0;
  if (millis() - last < 5000) return;
  last = millis();
  for (int i = 0; i < ROOMS; i++) {
    Room &r = rooms[i];
    reevaluate(r);
    if (r.heating) r.current += 0.1;
    else if (r.current > 16.0) r.current -= 0.05;
  }
  dirty = true;
}

void changeTarget(float d) {
  Room &r = rooms[roomIdx];
  float t = constrain(r.target + d, T_MIN, T_MAX);
  if (t == r.target) return;
  r.target = t;
  reevaluate(r);
  dirty = true;
  Serial.printf("%s target %.1f\n", r.name, r.target);
}

void preset(bool on, float target) {
  for (int i = 0; i < ROOMS; i++) {
    rooms[i].on = on;
    if (on) rooms[i].target = target;
    reevaluate(rooms[i]);
  }
  dirty = true;
  Serial.printf("preset %s %.1f\n", on ? "ON" : "ALL OFF", target);
}

bool inCircle(int x, int y, int cx, int cy, int rad) {
  return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= rad * rad;
}

void handleTouch() {
  static bool wasDown = false;
  static uint32_t downAt = 0, lastRepeat = 0;
  static int heldButton = 0;
  int16_t x[5], y[5];
  bool down = touch.getPoint(x, y, 1) > 0;
  uint32_t now = millis();

  if (down && !wasDown) {
    int tx = x[0], ty = y[0];
    downAt = lastRepeat = now;
    heldButton = 0;
    if (tx < CARD_X + CARD_W + 4 && ty >= CARD_Y0 && ty < BAR_Y) {
      int i = (ty - CARD_Y0) / (CARD_H + CARD_GAP);
      if (i >= 0 && i < ROOMS && i != roomIdx) { roomIdx = i; dirty = true; }
    } else if (inCircle(tx, ty, MINUS_X, BTN_Y, BTN_R + 12)) { heldButton = -1; changeTarget(-T_STEP); }
    else if (inCircle(tx, ty, PLUS_X, BTN_Y, BTN_R + 12)) { heldButton = 1; changeTarget(T_STEP); }
    else if (tx >= PILL_X - 4 && tx < PILL_X + PILL_W + 4 && ty >= BTN_Y - 26 && ty < BTN_Y + 26) {
      Room &r = rooms[roomIdx];
      r.on = !r.on;
      reevaluate(r);
      dirty = true;
      Serial.printf("%s %s\n", r.name, r.on ? "ON" : "OFF");
    } else if (ty >= BAR_Y) {
      if (tx < 190) preset(false, 0);
      else if (tx < 330) preset(true, COMFORT);
      else preset(true, ECO);
    }
  } else if (down && heldButton != 0 && now - downAt > 600 && now - lastRepeat > 150) {
    lastRepeat = now;
    changeTarget(heldButton * T_STEP);
  }
  if (!down) heldButton = 0;
  wasDown = down;
}

void setup() {
  Serial.begin(115200);
  Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
  createDisplay();

  // touch controller reset via the IO expander (Waveshare sequence)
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
  cv->setUTF8Print(true);

  touch.setPins(-1, -1);
  if (!touch.begin(Wire, GT911_SLAVE_ADDRESS_L, BOARD_I2C_SDA, BOARD_I2C_SCL)) Serial.println("Touch init FAILED");
  touch.setMaxTouchPoint(1);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.google.com");

  render();
  Serial.println("Heater UI ready");
}

void loop() {
  static int lastMinute = -1;
  static wl_status_t lastWifi = WL_IDLE_STATUS;
  handleTouch();
  simulate();
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  wl_status_t ws = WiFi.status();
  if (t.tm_min != lastMinute || ws != lastWifi) {
    lastMinute = t.tm_min;
    lastWifi = ws;
    dirty = true;
  }
  if (dirty) render();
  delay(15);
}
