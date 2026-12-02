// Display + touch test for the Waveshare ESP32-S3-Touch-LCD-4B (480x480, ST7701, GT911).
#include <Arduino.h>
#include <Wire.h>
#include "Arduino_GFX_Library.h"
#include "TouchDrvGT911.hpp"
#include "pin_config.h"
#include "XPowersLib.h"

const int BOOT_BUTTON_GPIO = 0;  // BOOT side button (official pin audit)
XPowersPMU power;               // PWR side button is read from the AXP2101 power chip
bool pmuOk = false, bootWasDown = false;
int bootCount = 0, pwrShort = 0, pwrLong = 0;

Arduino_XCA9554SWSPI *expander;
Arduino_ESP32RGBPanel *rgbpanel;
Arduino_RGB_Display *gfx;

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
  BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT, rgbpanel, 0, true,
  expander, GFX_NOT_DEFINED, st7701_type1_init_operations, sizeof(st7701_type1_init_operations));
}

TouchDrvGT911 touch;
int16_t tx[5], ty[5];

const int BTN_X = 360, BTN_Y = 420, BTN_W = 110, BTN_H = 50;
const uint16_t BAR_COLOR[] = {RGB565_RED, RGB565_GREEN, RGB565_BLUE};
const int BAR_H = 70, DRAW_TOP = 115;
uint16_t pen = RGB565_WHITE;
int selected = -1;  // -1 = white pen, 0..2 = bar index
int touches = 0;

void drawSelection() {
  for (int b = 0; b < 3; b++) {
    uint16_t c = (b == selected) ? RGB565_WHITE : BAR_COLOR[b];
    for (int k = 0; k < 4; k++) gfx->drawRect(b * 160 + k, k, 160 - 2 * k, BAR_H - 2 * k, c);
  }
}

void drawLabel(int x, int y, const char *text, uint16_t fg) {
  gfx->setTextColor(fg);
  gfx->setTextSize(2);
  gfx->setCursor(x, y);
  gfx->print(text);
}

void drawButtons(bool bootDown) {
  gfx->fillRoundRect(10, 420, 150, 50, 8, bootDown ? RGB565_ORANGE : RGB565_DARKGREY);
  char t[32];
  snprintf(t, sizeof t, "BOOT %s %d", bootDown ? "DN" : "up", bootCount);
  drawLabel(20, 437, t, RGB565_WHITE);
  gfx->fillRoundRect(170, 420, 180, 50, 8, pmuOk ? RGB565_NAVY : RGB565_MAROON);
  if (pmuOk) snprintf(t, sizeof t, "PWR S%d L%d", pwrShort, pwrLong);
  else snprintf(t, sizeof t, "PWR: no PMU");
  drawLabel(180, 437, t, RGB565_WHITE);
}

void drawScreen() {
  gfx->fillScreen(RGB565_BLACK);
  // Colour check: these three bars must look red, green, blue from left to right.
  gfx->fillRect(0, 0, 160, 70, RGB565_RED);
  gfx->fillRect(160, 0, 160, 70, RGB565_GREEN);
  gfx->fillRect(320, 0, 160, 70, RGB565_BLUE);
  drawLabel(50, 28, "RED", RGB565_WHITE);
  drawLabel(196, 28, "GREEN", RGB565_BLACK);
  drawLabel(362, 28, "BLUE", RGB565_WHITE);
  drawLabel(10, 90, "Tap a colour, then draw below", RGB565_WHITE);
  drawSelection();
  gfx->drawRect(0, 0, 480, 480, RGB565_DARKGREY);  // frame: all 4 edges must be visible
  gfx->fillRoundRect(BTN_X, BTN_Y, BTN_W, BTN_H, 8, RGB565_DARKGREEN);
  drawLabel(BTN_X + 25, BTN_Y + 17, "CLEAR", RGB565_WHITE);
  drawButtons(digitalRead(BOOT_BUTTON_GPIO) == LOW);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("Booting touch test");
  createDisplay();
  Serial.println("Objects created");
  Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);

  // Reset the touch controller through the IO expander (same sequence as Waveshare's examples).
  expander->pinMode(BOARD_EXPANDER_TOUCH_RST, OUTPUT);
  expander->pinMode(BOARD_EXPANDER_TOUCH_INT, OUTPUT);
  expander->digitalWrite(BOARD_EXPANDER_TOUCH_INT, LOW);
  delay(200);
  expander->digitalWrite(BOARD_EXPANDER_TOUCH_RST, LOW);
  delay(200);
  expander->digitalWrite(BOARD_EXPANDER_TOUCH_RST, HIGH);
  delay(200);

  pinMode(BOOT_BUTTON_GPIO, INPUT);  // read only; the board has its own pull-up
  pmuOk = power.begin(Wire, AXP2101_SLAVE_ADDRESS, BOARD_I2C_SDA, BOARD_I2C_SCL);
  Serial.println(pmuOk ? "PMU init OK" : "PMU init FAILED");
  if (pmuOk) {
    power.disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
    power.clearIrqStatus();
    power.enableIRQ(XPOWERS_AXP2101_PKEY_SHORT_IRQ | XPOWERS_AXP2101_PKEY_LONG_IRQ);
  }

  if (!gfx->begin()) Serial.println("Display init FAILED");
  else Serial.println("Display init OK");
  drawScreen();

  touch.setPins(-1, -1);
  if (touch.begin(Wire, GT911_SLAVE_ADDRESS_L, BOARD_I2C_SDA, BOARD_I2C_SCL)) {
    touch.setMaxTouchPoint(5);
    Serial.println("Touch init OK");
  } else {
    Serial.println("Touch init FAILED");
    drawLabel(10, 120, "Touch controller not found!", RGB565_RED);
  }
}

void pollSideButtons() {
  static uint32_t last = 0;
  if (millis() - last < 30) return;
  last = millis();
  bool changed = false;
  bool bootDown = digitalRead(BOOT_BUTTON_GPIO) == LOW;
  if (bootDown != bootWasDown) {
    if (bootDown) bootCount++;
    bootWasDown = bootDown;
    Serial.printf("BOOT %s (presses: %d)\n", bootDown ? "pressed" : "released", bootCount);
    changed = true;
  }
  if (pmuOk) {
    power.getIrqStatus();
    if (power.isPekeyShortPressIrq()) { pwrShort++; Serial.printf("PWR short press (%d)\n", pwrShort); changed = true; }
    if (power.isPekeyLongPressIrq())  { pwrLong++;  Serial.printf("PWR long press (%d)\n", pwrLong);  changed = true; }
    power.clearIrqStatus();
  }
  if (changed) drawButtons(bootDown);
}

void loop() {
  pollSideButtons();
  uint8_t n = touch.getPoint(tx, ty, touch.getSupportTouchPoint());
  for (uint8_t i = 0; i < n; i++) {
    int x = tx[i], y = ty[i];
    if (x >= BTN_X && x < BTN_X + BTN_W && y >= BTN_Y && y < BTN_Y + BTN_H) {
      drawScreen();
      Serial.println("CLEAR pressed");
      delay(300);
      return;
    }
    if (y < BAR_H) {  // colour bar tapped: choose that pen colour
      selected = x / 160;
      pen = BAR_COLOR[selected];
      drawSelection();
      Serial.printf("pen colour: %d\n", selected);
      delay(200);
      return;
    }
    if (y < DRAW_TOP + 6) continue;
    if (y >= 410 && x < 356) continue;  // keep the button status boxes clean  // keep the drawing below the bars and the title
    gfx->fillCircle(x, y, 6, pen);
    if ((touches++ % 10) == 0) Serial.printf("touch %d: x=%d y=%d (fingers: %d)\n", i, x, y, n);
  }
  delay(10);
}
