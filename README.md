# Cezanne Control

A wall-mounted touch panel for Tuya-connected electric heaters, built on the
Waveshare ESP32-S3-Touch-LCD-4B (480×480 IPS, capacitive touch).

## Features
- Pixel-accurate port of a Claude design canvas: Main, Settings and No Wi-Fi screens,
  English / French, anti-aliased shapes and Ubuntu font glyphs rendered from a generated atlas
- Real heater control through the Tuya Cloud OpenAPI: on/off, Comfort / Eco / Anti-freeze
  presets (the heater remembers a temperature for each mode), dial and ± target in 0.5 °C steps
- Away mode: switches to Eco and restores the previous state; survives reboots; any manual change cancels it
- Changes made in the Smart Life app or on the heater show up on the panel
- Adaptive polling (15 s while in use, 3 min idle) to stay inside the free Tuya trial quota
  (30,000 API calls/month)
- The touchscreen never blocks: HTTPS runs in a FreeRTOS task on the second core, with
  optimistic UI updates and a debounced command queue
- Offline handling: Wi-Fi loss screen with auto-retry; unreachable heater shown as OFFLINE
- Room temperature shown only when a sensor is configured (Tuya heaters don't report one)

## How it's built
- `ui.h`: hardware-independent UI (480×480 RGB565 framebuffer), also builds on the PC for screenshots
- `heater.h`: Tuya data-point mapping, device parsing, command queue, poll schedule
- `tuya_sign.h`: self-contained SHA-256 / HMAC-SHA256 request signing
- `tuya_cloud.h`: board-only cloud task (TLS with the core's CA bundle)
- Host tests with g++ (`tools/run_tests.sh`); a PC tool for test requests (`tuya/tuya_cli.py`)

## Stack
Arduino-ESP32 core 4.0, Arduino_GFX, ArduinoJson 7, FreeRTOS, arduino-cli.

## Setup
1. Create a Tuya IoT cloud project, link your Smart Life account, authorize IoT Core.
2. Copy your Access ID / Secret into `tuya_secrets.h` and your Wi-Fi into `wifi_secrets.h`
   (both git-ignored).
3. Build and flash with arduino-cli (FQBN in `docs/`).

