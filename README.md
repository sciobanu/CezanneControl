# Cezanne Control

A wall-mounted touch panel for Tuya-connected electric heaters, built on the
Waveshare ESP32-S3-Touch-LCD-4B (480×480 IPS, capacitive touch).

<img src="docs/panel.jpg" alt="Cezanne Control on the wall: Living room heater in Anti-freeze at 7.0°" width="400">
<img src="docs/weather.jpg" alt="Weather page in French: current conditions, air quality ring, next hours and next days" width="400">

## Features
- Pixel-accurate port of a Claude design canvas: Main, Weather, Settings (Devices included) and No Wi-Fi screens,
  English / French, anti-aliased shapes and Ubuntu font glyphs rendered from a generated atlas
- Real heater control through the Tuya Cloud OpenAPI: on/off, Comfort / Eco / Anti-freeze
  presets (the heater remembers a temperature for each mode), dial and ± target in 0.5 °C steps
- Several heaters per room: a room command goes to each of its heaters, one after another
- Preset temperatures per room: a room can have its own Comfort and Eco, or follow the defaults
- Away mode: switches every heater in a room to Eco and restores each one's previous state; survives
  reboots; any manual change cancels it
- Changes made in the Smart Life app or on the heater show up on the panel
- Adaptive polling (15 s while in use, 3 min idle), one call for every heater, to stay inside the free
  Tuya trial quota (30,000 API calls/month); adding heaters doesn't add calls, and the Weather page
  pauses Tuya requests
- The touchscreen never blocks: HTTPS runs in a FreeRTOS task on the second core, with
  optimistic UI updates and a debounced command queue
- Command feedback on the board's speaker: a short tick when a command is sent, a double chime when the
  heater replies; meanwhile the requested temperature shows in grey with a spinner and UPDATING…
- Weather page from Open-Meteo (no account or key): current conditions, European air quality,
  next hours and next days, for a place found by name in Settings
- Offline handling: Wi-Fi loss screen with auto-retry; unreachable heater shown as OFFLINE
- Rooms show their target temperature: the Tuya heaters don't report the room temperature (sensors are planned)
- Firmware updates from the panel (Settings › About): new versions are built by GitHub Actions and
  installed over Wi-Fi with a checksum check; a version that fails to start rolls back on its own.
  No key or password is in the firmware: they are settings, kept across updates

## Settings
All settings are stored in the ESP32's NVS, so they survive a restart or power loss. The list has three
groups (Home, Panel, Connection and system); each row shows its current value, and problems (Wi-Fi
down, Tuya cloud unreachable, heater in no room) show in orange.
- **Rooms**: up to 8 rooms; rename them with the on-screen keyboard (accents included), add or
  remove them. Default room names are shown translated in French.
- **Tuya account**: data centre and the Access ID / Access Secret of your Tuya cloud project, typed on
  the panel (the secret is shown masked). Until they are set, Main shows a card leading here. Saving
  them reconnects at once; the heaters on the account appear in Devices › Add heater.
- **Devices**: Tuya cloud status with a Test button and the added heaters (up to 8). **Add heater**
  lists the heaters on the Tuya account; open a heater to choose its room or remove it. A room can
  have several heaters; it shows its first online heater. Rooms without a heater show NO HEATER and
  send nothing.
- **Preset temperatures**: default Comfort (5–29 °C), Eco and Away (5–25.5 °C); Anti-freeze is fixed at
  7 °C by the heaters. A room can have its own Comfort and Eco (they start from the defaults); rooms
  without them follow the defaults. Choosing a preset sends the mode, then the room's preset
  temperature, to each of its heaters; Away uses Eco at the Away preset, the same for every room.
- **Language**: English or French.
- **Time zone**: the zone of the panel clock, from 24 zones grouped by region (Paris by default);
  summer time follows the zone's own rules. Applied at once. The weather place never changes it.
- **Weather**: search a place by name and pick it from up to 5 results; choose °C or °F (see below).
- **Wi-Fi**: scan, pick a network, type its password; if it can't connect within 15 s the panel goes
  back to the previous network. `wifi_secrets.h` is only the first-boot default.
- **About**: device, firmware version and a Restart button, plus **Firmware updates**: the panel looks for
  a newer GitHub Release 2 min after it is online and then once a day (or on **Check now**), shows its
  version, size, date and notes, and **Install** downloads it into memory with a progress bar (Cancel
  possible), checks its sha256, and only then writes it to the spare program slot (Installing: up to 10 seconds,
  the screen may flicker because flash writes pause the memory the screen is drawn from); the panel then restarts
  (a "do not power off" page) and confirms the new version once Wi-Fi is up. If the new version cannot
  start, the panel goes back to the previous one and says so. Settings are never touched by an update.

## Weather
Weather data comes from [Open-Meteo](https://open-meteo.com/): free for non-commercial use, no account
or API key, attribution required (CC BY 4.0). Air quality is the European AQI from Copernicus CAMS,
also served by Open-Meteo.
- **Choosing the place**: Settings › Weather › Change, type the name of a city or town (at least
  2 letters; accents are optional, abbreviations such as "St" are not found) and tap OK. The panel
  shows up to 5 matches with their region and country. The one you tap is stored in NVS with its
  name, region, country, latitude and longitude, so the forecast survives a restart.
- **Opening the page**: tap the top bar of the main screen anywhere between the logo and the Wi-Fi
  symbol (weather symbol, temperature, date). Any touch on the page goes back to the main screen.
  While the page is open the panel makes no Tuya requests, and reads the heaters again on return.
- **What it shows**: the current conditions (symbol, temperature, feels like, humidity, wind), the
  air quality index with a ring coloured from green (Good) to red (Extremely poor), the next 6 hours
  (temperature, chance of rain) and the next 4 days (min / max, chance of rain).
- **Updates**: fetched at once when a place is chosen, then every 30 minutes; after a failure the
  panel retries after 3 minutes and keeps showing the last forecast with its update time.
  That is about 100 calls a day, far below Open-Meteo's limit of 10,000.
- **Units**: °C or °F for the weather only; heater temperatures stay in °C.
- `tools/weather/probe_openmeteo.py "<place>" [fr]` shows what the three Open-Meteo services return
  for a place (fields, coordinates, response sizes).

## Architecture

```mermaid
flowchart LR
  touch["GT911 touch"] --> loop["Arduino loop · core 1<br/>touch → ui → draw → flush"]
  loop --> panel["480×480 panel"]
  loop <--> nvs[("NVS")]
  loop <-->|"commands / heater state"| tuya["tuya task · core 0"]
  loop <-->|"place / forecast, AQI"| wx["wx task · core 0"]
  loop --> snd["sound task · core 1"]
  tuya -->|"signed HTTPS"| tcloud["Tuya cloud (EU)"]
  wx -->|"HTTPS"| om["Open-Meteo"]
  snd -->|"I2S"| codec["ES8311 codec + speaker"]
```

**Threads.** The screen never waits for the network.
- **Arduino loop (core 1)**: reads touch, updates the UI state (`ui.h`), draws the whole frame into a
  480×480 RGB565 canvas in PSRAM and flushes it to the panel. It also runs the Wi-Fi join, NTP
  (zone from Settings › Time zone, `tz.h`), the NVS saves and the hand-over to the two network tasks.
- **`tuya` task (core 0)**: the only code that talks to the heaters. It sends queued commands and
  polls every added heater in one call: every 15 s while the panel is in use, every 3 min otherwise,
  and right after a command so the screen shows the heaters' real state. While the Weather page is
  open it makes no requests (a command already queued still goes out) and polls again on return.
- **`wx` task (core 0)**: place search, forecast and air quality. It refreshes every 30 min, retries
  3 min after a failure and starts only once Wi-Fi is up and the clock is set.
- **`sound` task (core 1)**: plays the queued sounds through I2S to the ES8311 codec.

The tasks share data only through small mutex-guarded hand-over functions (`cloudSetDevices`,
`cloudSubmit` / `cloudTake`, `cloudListNow` / `cloudTakeList`, `cloudPause`, `cloudSetAccount`, `wxSearch` /
`wxTakeSearch`, `wxSetPlace` / `wxTake`, `otaCheck` / `otaTakeCheck`, `otaInstall` / `otaTakeProgress` /
`otaTakeResult`).
- **`ota` task (core 0)**: reads the latest GitHub Release and, on request, downloads `cezanne.bin` into PSRAM
  while computing its sha256, then writes it to the spare program slot if it matches. Tuya requests pause while it downloads.

**Pure code and board code.** Everything that decides something is plain C++ with no Arduino
dependency, so it builds and is tested on a PC:
`ui.h`, `ui_weather.h`, `settings.h`, `keyboard.h`, `wifi_flow.h`, `heater.h`, `tuya_sign.h`,
`weather.h`, `chime.h`, `account.h`, `ota.h`.
Only `cezanne.ino`, `tuya_cloud.h`, `weather_net.h`, `ota_net.h`, `sound.h` and `es8311.*` touch the hardware
or the network. `tools/cezanne_host.cpp` renders any screen to a PPM image on the PC from the same `ui.h`.

**Settings in NVS** (namespace `cezanne`):

| Keys | What |
|---|---|
| `lang` | English / French |
| `tz` | time zone id (`paris`, `london`…; absent = Paris) |
| `rooms`, `devs`, `selId` | rooms (`id:name` per line), heaters (`room\|id\|name` per line), the selected room |
| `pCom`, `pEco`, `pAway`, `rPre` | default preset temperatures (°C × 10), rooms with their own Comfort / Eco (`id\|comfort\|eco` per line) |
| `wSsid`, `wPass` | Wi-Fi network (first-boot default from the optional `wifi_secrets.h`) |
| `tuDc`, `tuId`, `tuSec` | Tuya account: data centre (`eu`, `weu`, `us`…), Access ID, Access Secret |
| `otaFrom`, `otaTo`, `otaNote`, `otaAt` | the update in progress: versions before / after, its first note, when (checked at the next boot) |
| `away`, `awDev` | Away on/off, each heater's state to restore (`id\|on\|dp\|t10` per line) |
| `wxName`, `wxReg`, `wxCty`, `wxLat`, `wxLon`, `wxF` | weather place, its coordinates, °C/°F |

**Assets and design.** `tools/cezanne_gen.py` turns the fonts and icons into alpha masks in
`assets.h` (Latin-1 and Latin Extended-A for place names). The screens follow the design canvas
in `design/cezanne/*.dc.html`; `tools/cezanne_mkstatic.js` expands an artboard into static HTML
to compare it with a host render.

## How it's built
- `ui.h`: hardware-independent UI (480×480 RGB565 framebuffer), also builds on the PC for screenshots
- `settings.h`, `keyboard.h`, `wifi_flow.h`: settings model and NVS formats, on-screen keyboard, Wi-Fi join logic
- `heater.h`: Tuya data-point mapping, batch poll and account heater list parsing, command queue, poll schedule
- `tuya_sign.h`: self-contained SHA-256 / HMAC-SHA256 request signing
- `tuya_cloud.h`: board-only cloud task (TLS with the core's CA bundle)
- `account.h`: Tuya account (data centres, key checks, masking)
- `ota.h`, `ota_net.h`: GitHub Release parsing, version compare, boot outcome, check schedule; the board-only
  download task (`Update` + sha256, rollback enabled)
- `.github/workflows/release.yml`: on a `v*` tag, runs the host tests, builds the firmware with the same
  core and library versions, and publishes `cezanne.bin` + `cezanne.bin.sha256` as a GitHub Release whose
  notes are the tag's "- " lines (the panel shows the first 3)
- `weather.h`, `ui_weather.h`, `weather_net.h`: Open-Meteo answers (places, forecast, air quality),
  the Weather and Settings › Weather screens, and the board-only weather task
- `chime.h` / `sound.h`: feedback sounds synthesized at 16 kHz and streamed to the ES8311 codec
  (`es8311.c/.h`: Espressif's driver, Apache-2.0, as shipped in Waveshare's examples)
- Host tests with g++ (`tools/run_tests.sh`); a PC tool for test requests (`tuya/tuya_cli.py`)

## Stack
Arduino-ESP32 core 4.0, Arduino_GFX, ArduinoJson 7, FreeRTOS, arduino-cli.

## Setup
1. Create a Tuya IoT cloud project, link your Smart Life account (Devices → Link App Account),
   and authorize IoT Core + Authorization Token Management. For heaters whose standard
   instruction set has no `mode`, switch the product to **DP Instruction** mode.
2. After flashing (step 3), on the panel: Settings › Wi-Fi, then
   Settings › Tuya account (data centre, Access ID / Secret from the project Overview), then
   Settings › Devices › Add heater. No secrets file is needed. Optional, git-ignored first-boot
   defaults for your own builds:
   - `sketchbook/cezanne/wifi_secrets.h.example` → `wifi_secrets.h` (Wi-Fi network)
   - `sketchbook/cezanne/tuya_secrets.h.example` → `tuya_secrets.h` (moved into the settings at first
     boot when the panel has no Tuya account yet; a build with it must stay on your machine)
   - `tuya/tuya_secrets.json.example` → `tuya_secrets.json` (for the PC script)
   - `arduino/arduino-cli.yaml.example` → `arduino-cli.yaml` (set your paths)
3. Install the ESP32 core 4.0.0 and the libraries (GFX Library for Arduino 1.7.0, ArduinoJson 7.4.3,
   SensorLib 0.3.1, U8g2 2.36.19), then build and flash:
   ```
   FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
   arduino-cli compile --fqbn $FQBN --library <waveshare>/examples/arduino/libraries/SensorLib sketchbook/cezanne
   arduino-cli upload  --fqbn $FQBN -p /dev/ttyACM0 sketchbook/cezanne
   ```
4. Optional: `tools/run_tests.sh` runs the host tests; `python3 tuya/tuya_cli.py status` reads the heater named in `tuya_secrets.json`.

`CLOUD_READ_ONLY` at the top of `cezanne.ino` (1 = only read the heaters) is handy for a first run.

## Notes
- The free Tuya IoT Core trial must be extended periodically in the Tuya console, or API calls fail.
- Never raise Core Debug Level above Info: at Debug/Verbose, HTTPClient prints the request headers
  (access token, signature) to the serial port.
