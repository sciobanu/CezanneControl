# Cezanne Control

A wall-mounted touch panel for Tuya-connected electric heaters, built on the
Waveshare ESP32-S3-Touch-LCD-4B (480×480 IPS, capacitive touch).

<img src="docs/panel.jpg" alt="Cezanne Control on the wall: Living room heater in Anti-freeze at 7.0°" width="400">

## Features
- Pixel-accurate: Main, Settings and No Wi-Fi screens,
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
1. Create a Tuya IoT cloud project, link your Smart Life account (Devices → Link App Account),
   and authorize IoT Core + Authorization Token Management. For heaters whose standard
   instruction set has no `mode`, switch the product to **DP Instruction** mode.
2. Copy the templates and fill them in (the copies are git-ignored):
   - `sketchbook/cezanne/wifi_secrets.h.example` → `wifi_secrets.h`
   - `sketchbook/cezanne/tuya_secrets.h.example` → `tuya_secrets.h` (Access ID / Secret from the
     project Overview, device ID from the Devices tab)
   - `tuya/tuya_secrets.json.example` → `tuya_secrets.json` (for the PC script)
   - `arduino/arduino-cli.yaml.example` → `arduino-cli.yaml` (set your paths)
3. Install the ESP32 core 4.0 and the libraries (GFX Library for Arduino 1.7, ArduinoJson 7;
   SensorLib from the Waveshare board repo), then build and flash:
   ```
   FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
   arduino-cli compile --fqbn $FQBN --library <waveshare>/examples/arduino/libraries/SensorLib sketchbook/cezanne
   arduino-cli upload  --fqbn $FQBN -p /dev/ttyACM0 sketchbook/cezanne
   ```
4. Optional: `tools/run_tests.sh` runs the host tests; `python3 tuya/tuya_cli.py status` reads the heater.

`CLOUD_READ_ONLY` at the top of `cezanne.ino` (1 = only read the heater) is handy for a first run.

## Notes
- The free Tuya IoT Core trial must be extended periodically in the Tuya console, or API calls fail.
- Never raise Core Debug Level above Info: at Debug/Verbose, HTTPClient prints the request headers
  (access token, signature) to the serial port.
