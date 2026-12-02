# Cezanne Control — Phase 3: wire Radiateur Salon1 (design)

Date: 2026-12-02 · Firmware: `~/esp32/sketchbook/cezanne` (Waveshare ESP32-S3-Touch-LCD-4B)

## Intent

The wall panel stops being a demo and controls the real living-room heater, **Radiateur Salon1**
(Tuya device `<DEVICE_ID>`, product HT-PZCW, project CezanneControl, Central Europe data
center, API host `https://openapi.tuyaeu.com`). On/off, presets and the dial act on the heater; changes
made elsewhere (Smart Life app, the heater's own buttons) show up on the panel.

## Goals

- Panel shows Salon1's real state: on/off, mode, target temperature, online/offline.
- Touch actions command the real heater through the Tuya cloud.
- The touchscreen never freezes while the cloud is slow or down.
- External changes appear on the panel within ~15 s while someone is using it, within ~3 min otherwise.
- Stay well inside the Tuya plan's monthly API-call allowance (see Constraints).

## Non-goals

- Salon2 and Chambre1 (stay untouched, "Read" permission in Tuya). Added later as real rooms.
- Room temperature ("Now"): the heater doesn't report it (already hidden for sensor-less rooms).
- Local-network Tuya protocol (approach B) — possible later, same UI.
- Weekly programme (`P` raw DP) editing; Wi-Fi / Tuya setup from the touchscreen.

## Anti-goals (failure even if it "works")

- UI blocks or stutters during HTTPS calls.
- The panel shows a state the heater isn't in for longer than one poll after a failure.
- Command spam: one HTTPS call per dial pixel.
- Running out of the monthly API-call allowance (all calls fail until the next month).
- Secrets in logs, on screen, or anywhere but the secrets header.
- Commanding any device other than Salon1.

## Constraints (verified on the real heater / API, 2026-12-02)

- Signing: HMAC-SHA256, uppercase hex. stringToSign = `METHOD\nsha256(body)\n\nPATH?query`.
  Token: `sign = HMAC(secret, client_id + t + stringToSign)`; business calls add `access_token` after
  `client_id`. Headers: `client_id`, `t` (ms epoch), `sign_method: HMAC-SHA256`, `sign`, `access_token`.
  Reference implementation: `~/esp32/tuya/tuya_cli.py` (works).
- Endpoints: `GET /v1.0/token?grant_type=1` (token + `expire_time` s, ~2 h);
  `GET /v1.0/iot-03/devices/{id}/status`; `GET /v1.0/iot-03/devices/{id}` (has `online`);
  `POST /v1.0/iot-03/devices/{id}/commands` body `{"commands":[{"code":..,"value":..}]}`.
- DPs: `switch` bool; `temp_set` int ×10 (15–290, step 5); `mode` enum
  `comfor|economics|antifreezing|p1|p2|p3|prog`; `work_state` (read-only).
  Mode ranges: comfort 5–29 °C, eco 1.5–25.5 °C, anti-freeze fixed 7 °C.
- **Send `mode` and `temp_set` as separate commands** — together, the mode change resets the target.
- `t` needs real time: requests wait for NTP (already configured).
- **Quota (read on the console Usage page 2026-12-02):** plan "Cloud Develop Base Resource Trial",
  monthly allowance **30,000 API calls**, 140,000 message subscriptions, 50 devices. Unused calls don't
  carry over. 30,000/month ≈ 1 call per 90 s on average — a 15 s poll would use it up in ~3 days.
- IoT Core trial expires **2027-01-02** (extend in the console before then), or calls fail.
- **Each mode keeps its own stored target** (verified 2026-12-02: comfort 21 °C → eco shows 17.5 °C →
  back to comfort shows 21 °C). Switching mode alone is enough; no `temp_set` needed after a preset.
- User rule: no GPIO other than the two side buttons — none needed here.

## Approaches

- **A. Tuya cloud straight from the board — CHOSEN by the user.** Port of the verified PC script
  (HTTPS + HMAC on the ESP32), in a background task. Trade-off: ~0.5–1 s latency, needs internet and
  Tuya cloud, monthly trial renewal.
- B. Local LAN protocol (local key, AES): instant and offline-capable, but undocumented
  version-dependent protocol, more work, untested. Deferred.
- (Dropped) PC / Raspberry Pi bridge: the panel must work on its own.

## Decisions

User decisions:
- Approach A.
- Adaptive polling (15 s while in use, 3 min idle) to fit the 30,000-call quota.
- Board shows **only Salon1** (no simulated rooms). Room name stays "Living room" / "Salon".

Claude's calls (correct if wrong):
1. **Preset buttons = heater modes.** Comfort → `mode=comfor`, Eco → `mode=economics`,
   Anti-freeze → `mode=antifreezing`, also switching the heater on if off. The dial then shows that
   mode's stored target as reported by the heater (no `temp_set` sent with a preset).
   The nav-bar "All …" buttons do the same for every room (today: Salon1 only); All OFF → `switch=false`.
2. **Dial / ± = `temp_set`** in the current mode, clamped to the mode's range intersected with the
   dial's 5–30 scale (comfort 5–29, eco 5–25.5). In anti-freeze and in programme modes (p1/p2/p3/prog)
   the dial and ± are inert (shown as today, no command).
3. **State line under the dial** shows the mode instead of "ON": COMFORT / ECO / ANTI-FREEZE /
   PROGRAMME / OFF (FR: CONFORT / ÉCO / HORS-GEL / PROGRAMME / ARRÊT); the room card's small line
   uses the same text. Dial colour: orange when on, grey when off (heating vs idle is unknown).
4. **Away** → remember switch + mode, then `mode=economics` (switch on if off); Away again → restore
   the remembered switch and mode only (each mode keeps its own target, so no `temp_set`). Away and the
   remembered values are saved in `Preferences` and survive a reboot. Any manual change to the room while
   Away is on — on the panel, or seen by a poll (app / heater buttons: mode or switch differ from what
   Away set) — cancels Away without restoring.
5. **Unreachable:** if the device reports `online=false` or the last 3 polls failed, the card and
   dial show the state as "OFFLINE" / "HORS LIGNE" in grey and touches on the room do nothing.
   The existing No-Wi-Fi screen still covers Wi-Fi loss.
6. **Settings row "Heater connection"** shows "Tuya · OK" / "Tuya · error" / "Tuya · not set up"
   instead of the placeholder.
7. **Secrets:** `tuya_secrets.h` (TUYA_ACCESS_ID, TUYA_ACCESS_SECRET), chmod 600, filled by the user,
   same pattern as `wifi_secrets.h`. Device ID and host are constants in code.

## Architecture

- `tuya.h` (new, board-only): token fetch + cache (refresh 60 s before expiry, and on error code
  1010/1011 token invalid), signed GET/POST via `WiFiClientSecure` + `HTTPClient`, mbedtls HMAC/SHA-256,
  ArduinoJson (or a minimal parser) for responses. TLS: CA bundle from the ESP32 core if it works,
  otherwise `setInsecure()` noted as a known weakness.
- **Cloud task** (FreeRTOS, core 0, own stack ~12 KB): loop — take next queued command, else poll.
  **Adaptive polling (user decision):** every 15 s for 2 min after the last touch on the panel, otherwise
  every 3 min; plus one poll ~2 s after each command batch. One API call per poll — use a single endpoint
  that returns both the DPs and `online` if one exists (e.g. device detail), else status every poll and
  `online` only every 4th idle poll / after failures. Token refreshed only near expiry (~12/day).
  Budget target ≤ 20,000 calls/month, leaving room for the PC script and tests. Count calls since boot
  and log them on serial. Publishes a `HeaterState` snapshot
  under a mutex; UI loop (core 1) copies it into `rooms[0]` and sets `dirty`.
- **Commands from UI** go into a small queue. Dial/± changes are **debounced**: only the final value is
  sent 700 ms after the last change (or on finger lift). Preset/on-off are sent immediately. Mode and
  `temp_set` are never sent in the same command; switch + mode may be (to verify on the board, else
  sequential).
- **Optimistic UI:** the panel shows the user's change at once; a poll result that arrives while a
  command for that field is pending is ignored; after the command, the next poll is the truth (if the
  command failed, the panel snaps back to the heater's real state).
- `ui.h` stays hardware-independent: it gains a `Room.mode` field, a `Room.online` flag, and an
  `onCommand(room, code, value)` hook (function pointer) that the .ino wires to the queue; the PC host
  renderer leaves it null. Simulation code is removed.
- `listMax()` clamped at 0 so one room doesn't break scrolling / scrollbar (hide thumb when no scroll).

## Testing

- PC: host renderer screenshots for each state (comfort/eco/anti-freeze/programme/off/offline, EN/FR).
- PC: `tuya_cli.py status` as the reference to compare the panel against.
- Board, read-only first: flash with commands disabled, confirm the panel matches `tuya_cli.py status`
  and follows a change made in the Smart Life app.
- Board, commands (user watching the heater, with consent): on/off, each preset, dial to 21 °C,
  Away on/off. Serial log shows each command and its result (never the secret).

## Left to the builder

TLS validation approach, JSON library choice, exact task stack size, exact poll/debounce numbers
within the stated bounds, error-code handling details.
