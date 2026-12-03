# Cezanne Control — Phase 4: working Settings page (design)

Date: 2026-12-03 · Firmware: `~/esp32/sketchbook/cezanne` (Waveshare ESP32-S3-Touch-LCD-4B)
Design source: Claude design canvas https://claude.ai/artifact/KQUJHzgNfQgzN9VNfrWFM8
(`Settings.dc.html` and `Main.dc.html`, local copies in `~/esp32/design/cezanne/`, commit `6a86948`).

## Intent

The board's Settings page is still a list of placeholders (only the language switch works). The
user wants it to work the way the design canvas now does: Rooms, Heater connection, Preset
temperatures, Wi-Fi and About each open a working sub-screen, Main follows what is set there, and
**every setting is stored on the board so it survives a restart or power cut**.

## Goals

- Settings list: Language (inline switch, as today) plus five rows — Rooms, Heater connection,
  Preset temperatures, Wi-Fi, About — each showing its current value and a chevron, each opening a
  sub-screen with a back button (back returns to the list; the list's back returns to Main).
- Rooms: rename, add (up to 8), remove (at least 1 stays). Main's room list shows these rooms.
- Heater connection: real Tuya cloud status, a Test button, and which room Salon1 is linked to.
- Preset temperatures: Comfort, Eco, Away adjustable with −/+ in 0.5 °C steps, Anti-freeze shown
  fixed at 7.0 °C, "Reset to defaults". Main's preset buttons and Away use them.
- Wi-Fi: current network and status, Scan (real scan), pick a network, type its password on an
  on-screen keyboard, connect; the new network is remembered.
- About: device, screen, firmware version, heater cloud, source URL, Restart panel.
- Everything persisted in NVS (`Preferences`, namespace `cezanne`).
- Look matches the canvas (same pixel-port approach as the existing screens).

## Non-goals

- **Display (brightness / screen sleep): removed** — user decision. The backlight is on GPIO4 and the
  user's rule is no GPIO except the two side buttons; the row was also removed from the canvas.
- More than one real heater. Only Radiateur Salon1 is controllable; other rooms have no heater.
- Linking rooms to the other two Tuya heaters (later phase).
- Room temperature sensors ("Now") — unchanged, hidden while no sensor exists.
- Changing the Tuya keys or device from the panel (stay in `tuya_secrets.h`).
- Weekly programme editing.

## Anti-goals

- A setting that looks saved but is lost after a restart.
- Losing Wi-Fi for good: a wrong password or an unreachable new network must not strand the panel
  without a way back to a network that works.
- Wi-Fi password shown on screen after entry, written to serial, or committed anywhere.
- A preset change that sends `mode` and `temp_set` in the same command (the mode change resets the
  target — verified in Phase 3).
- Command spam or extra API calls: Settings must not add polling (quota 30,000 calls/month).
- A room without a heater that looks controllable (shows a target / reacts to touches).
- UI freezing during a Wi-Fi scan or connect.

## Constraints

- No GPIO other than the two side buttons (user rule). No backlight control.
- Fonts: glyphs exist only for printable ASCII plus `°·…’éèêëàâîïôûùçÉÈÊÀÂÔÇ−`
  (`tools/cezanne_gen.py` EXTRA). The keyboard may only produce characters the fonts have; any new
  glyph must be added to the generator.
- Heater ranges: Comfort 5–29 °C, Eco 5–25.5 °C, Anti-freeze fixed 7 °C (`heater.h targetRange`).
  The canvas allows 5–30; the board clamps to the heater's ranges.
- One API call per command; mode and `temp_set` always separate commands.
- `ui.h` stays hardware-independent (host tests + PC screenshot renderer keep working).
- Wi-Fi password stored only in NVS (the ESP32 Wi-Fi stack stores it there too); `wifi_secrets.h`
  remains the first-boot default.

## Approaches

- **A. Extend the existing hand-drawn UI — CHOSEN (only sensible way).** New sub-screens and an
  on-screen keyboard drawn with the existing pixel engine in `ui.h`; a small pure-C++ settings model
  (`settings.h`) with host tests; the `.ino` loads/saves it through `Preferences`.
- B. Rewrite the UI on LVGL (has a keyboard widget). Rejected: throws away the pixel-exact port and
  the host renderer/tests, large rewrite for one feature.
- C. Keep most settings compile-time (`*_secrets.h`, constants). Rejected: contradicts "stored so they
  remain after restart" and the canvas behaviour.

## Decisions

User decisions (2026-12-03):
1. **On-screen keyboard** for room names and the Wi-Fi password.
2. **Rooms are local; Salon1 only.** Rooms can be added/renamed/removed. Salon1 is linked to exactly
   one room (or none); every other room is "Not linked": on Main its card and dial show
   NOT LINKED / NON RELIÉ in grey, controls are inert, and the All … buttons skip it.
3. **A preset sets the temperature.** Comfort → `mode=comfor`, then `temp_set=<Comfort preset>`;
   Eco → `mode=economics`, then `temp_set=<Eco preset>`; Anti-freeze → `mode=antifreezing` only
   (fixed 7 °C). Switch on first if off. Same for All Comfort / All Eco / All Anti-freeze.
   **Away** → Eco mode, then `temp_set=<Away preset>`; Away again restores the remembered switch and
   mode. Only when the mode before Away was Eco is its target known, so `awT` is stored only then and
   restore sends `temp_set=<awT>` (already in Eco, no mode change). From Comfort/Anti-freeze/programme,
   restore sends the mode only: Eco's overwritten stored target doesn't matter, because the next Eco
   press sends the Eco preset anyway.
4. **Display removed** from the canvas and not implemented.

Claude's calls (correct if wrong):
5. **Keyboard:** full-screen overlay over the Settings screen: the text field on top, then QWERTY
   rows, a shift key, a `123` page (digits + common symbols) and an `àé` page with the accented
   letters the fonts have; Space, Backspace, Cancel, OK. Password mode shows dots with a "Show"
   toggle. Max 20 characters for a room name, 63 for a password. Same layout in English and French
   (labels translated).
6. **Room linking UI:** Heater connection lists the rooms; the linked room's button reads "Linked",
   others "Not linked". Tapping another room moves Salon1 to it (one link at a time); tapping the
   linked room unlinks it. Default: Salon1 linked to the first room.
7. **Persistence keys** (NVS namespace `cezanne`): `lang` (exists), `away`/`awOn`/`awDp` (exist) plus
   `awT` (target before Away); `rooms` (room names, `\n`-separated, ≤ 8), `rid` (room ids so links and
   selection survive renames/removals), `link` (id of the room linked to Salon1, 0 = none),
   `pCom`/`pEco`/`pAway` (presets ×10, int), `wSsid`/`wPass` (Wi-Fi). Written only when changed, not on
   every keystroke (room names saved on OK).
8. **Defaults (fresh board / NVS empty):** one room "Living room" (FR "Salon" — the default name is
   translated until renamed; a renamed room keeps the typed name in both languages), linked to
   Salon1; presets Comfort 21.0, Eco 18.0, Away 16.0; Wi-Fi from `wifi_secrets.h`.
   Existing installs migrate cleanly (no keys → defaults; language/Away kept).
9. **Wi-Fi connect:** scan is asynchronous (`WiFi.scanNetworks(true)`), list sorted by signal,
   strongest 6 shown, duplicates removed, hidden networks skipped. Open networks connect on tap;
   secured ones open the keyboard. Connecting shows "Connecting…" up to 15 s; on success the SSID and
   password are saved; on failure the panel reconnects to the previous network and shows
   "Couldn't connect to <SSID>" on the Wi-Fi screen. The No-Wi-Fi screen's "Wi-Fi settings" button
   opens this Wi-Fi sub-screen.
10. **Heater connection Test:** wakes the cloud task for an immediate poll (one API call); the status
    line shows "Testing…" until the next snapshot arrives, then "Connected · 1 of N rooms linked" or
    the error. No new endpoints.
11. **About:** Device "Waveshare ESP32-S3-Touch-LCD-4B", Screen "4″ IPS · 480×480 · touch", Firmware
    "Cezanne Control <FW_VERSION>" (a constant, starting at `1.0`), Heaters "Tuya Cloud · Central
    Europe", Source "github.com/sciobanu/CezanneControl" (plain text). Restart panel → saves pending
    settings, then `ESP.restart()`.
12. **Main follows settings:** room list from the stored rooms (scrolls when more than 4); the
    selected room survives restarts only by id (falls back to the first room). Heater state goes to
    the linked room; with no linked room nothing is commanded. Preset button labels unchanged.
13. **Room summary strings** follow the canvas: "N rooms", "Tuya · OK", "21.0° · 18.0° · 7.0°",
    the SSID.
15. **Wi-Fi drop during a connect / from the No-Wi-Fi screen:** the No-Wi-Fi screen only ever covers
    Main (as today); while any Settings screen or the keyboard is open it is not shown, so a connect
    attempt is never interrupted. Back from the Wi-Fi sub-screen always goes to the Settings list.
    If the new network fails, the previous credentials are restored and the normal auto-retry
    (every 30 s) continues with them, even if that network is also down.
16. **Linked room removed or link moved:** removing the linked room sets the link to none (nothing
    commanded until the user links a room). When the link leaves a room, that room's heater state is
    cleared (shows NOT LINKED) and Away is cancelled without restoring; the newly linked room shows
    "…" until the next poll (a link change wakes one poll). Removing a room keeps the selection on the
    same room, or the first room if the selected one was removed; renames never move the selection.
17. **Test result:** `tuya_cloud.h` gains a test counter: the task records the outcome of the woken
    poll (success or failure) and the UI shows "Connected · …" or "Tuya · error" from it, so a failed
    test resolves too. With no keys (`CS_NONE`) the Test button is disabled and the status reads
    "Tuya · not set up".
18. **Away preset range:** 5–25.5 °C (Away uses Eco mode).
19. **Changing a preset in Settings sends nothing:** presets apply at the next preset / All … / Away
    press. The Presets screen says so in a hint line ("Applied the next time you choose a preset").
14. Anti-freeze on the Presets screen is a row without −/+ showing "7.0°" and "fixed" / "fixe".

## Architecture

- `settings.h` (new, pure C++, host-tested): `Settings` struct (rooms with ids and names, link id,
  presets, Wi-Fi credentials), defaults, clamping, add/rename/remove/link rules,
  serialise/deserialise to the NVS value formats, preset temperature → `temp_set` value.
- `ui.h`: rooms become a fixed array of 8 slots driven by `Settings`; `Room` gets `id` and `linked`;
  new `Screen` values for each sub-screen plus a keyboard overlay; settings sub-screen draw + touch
  handlers; preset/Away actions send mode then `temp_set` (separate commands); `applyHeater` writes
  to the linked room; flags (`settingsChanged`, `wifiRequest`, `testRequested`, `restartRequested`)
  for the platform, like today's `langChanged`. Wi-Fi scan results and connect status come in
  through `Env`.
- `cezanne.ino`: load/save `Settings` via `Preferences`; Wi-Fi from NVS with `wifi_secrets.h`
  fallback; async scan; connect with fallback to the previous network; `ESP.restart()`.
- `tuya_cloud.h`: `cloudPollNow()` for the Test button (reuses the touch-wake path).
- `tools/cezanne_gen.py`: icons for chevron, trash, plus, keyboard keys (backspace, shift) and any
  missing glyphs; regenerate `assets.h`.
- `tools/cezanne_host.cpp`: screenshots of every sub-screen and the keyboard (EN/FR) for comparison
  with the canvas.

## Testing

- Host tests (`tools/run_tests.sh`): settings defaults, round-trip serialisation, add/remove/rename
  limits, link moves/unlinks, preset clamping, preset and Away command sequences (mode then
  `temp_set`, never together), Away restore of the old target, unlinked room inert, keyboard editing
  (insert, backspace, shift, max length, only font characters).
- PC screenshots vs canvas for each sub-screen.
- Board: change each setting, power-cycle, confirm it stayed; join another network and back
  (user enters the password); Test button; Restart. Heater commands only with the user watching.

## Left to the builder

Exact pixel layout where the canvas is silent (keyboard key sizes, error line placement), NVS value
encoding details, scan timeout, icon drawing, how sub-screen state is laid out in `ui.h`.
