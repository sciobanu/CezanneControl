// Cezanne Control UI: pixel port of the Claude design canvas (Main, Settings, NoWifi artboards).
// Hardware independent: draws into a 480x480 RGB565 buffer and takes touch points, so it also
// builds on the PC (see ~/esp32/tools/cezanne_host.cpp) for screenshots.
// Geometry follows the canvas CSS; Ubuntu text metrics: ascent 0.932 em, descent 0.189 em, gap 0.028 em.
// Living room = the real Tuya heater Radiateur Salon1: panel actions leave through onCommand, the heater's
// state comes back through applyHeater (see heater.h / tuya_cloud.h).
#pragma once
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "assets.h"
#include "heater.h"

namespace ui {

const int W = 480, H = 480;

// ---------------- colours (0xRRGGBB, from the design) ----------------
const uint32_t C_BG = 0x1c1d22, C_CARD = 0x25262b, C_CARDSEL = 0x343a4d, C_LINE = 0x363941, C_BORDER = 0x4a4c55;
const uint32_t C_ORANGE = 0xfb923c, C_BLUE = 0x60a5fa, C_OFF = 0x52525b, C_LABEL = 0xa1a1aa, C_TEXT = 0xededed;
const uint32_t C_WHITE = 0xffffff, C_GREEN = 0x22c55e, C_CONTROL = 0xc4c4cc;

// ---------------- state ----------------
// valid: a heater state has been received; online: the heater is reachable.
// sensor: a room temperature source is configured. Without one, "Now" is hidden (the Tuya heaters
// report no room temperature) and the card shows the target.
// targetKnown: false after a mode change until the heater reports that mode's stored target.
struct Room {
  const char *en, *fr; float target; bool on; HMode mode; bool online, valid, sensor; float current;
  bool targetKnown; char modeDp[14];
};
Room rooms[] = {
  {"Living room", "Salon", 21.0f, false, HMode::Unknown, false, false, false, 0},
};
const int NROOMS = sizeof(rooms) / sizeof(rooms[0]);

enum Screen { MAIN, SETTINGS };
Screen screen = MAIN;
bool fr = false;          // language
int sel = 0;              // selected room
bool away = false;        // Away mode active (heater in Eco); platform persists away/awayOn/awayDp
bool awayOn = false;      // switch before Away
char awayDp[14] = "";     // raw mode DP before Away (keeps programme modes p1/p2/p3/prog)
bool awayChanged = false; // platform persists the Away state when set
float listScroll = 0;     // room list scroll offset (px)
bool dirty = true;
bool langChanged = false; // platform persists the language when set
bool retryRequested = false;
uint32_t retryUntil = 0;  // "Reconnecting…" shown until this millis()
int retryAttempts = 0;

// heater link (wired by the platform)
void (*onCommand)(const Cmd &) = nullptr;  // each panel action becomes one command
uint32_t cmdIssued = 0;                    // id of the last command issued
CloudStatus cloudStatus = CS_NONE;         // Settings "Heater connection"
uint32_t lastTouch = 0;                    // millis() of the last touch-down, for adaptive polling
bool holdTemp = false;                     // finger on the dial / ±: hold temp_set until it lifts

// environment from the platform, set before draw()
struct Env { bool offline; bool timeValid; struct tm t; const char *ssid; uint32_t now; };
Env env;

// ---------------- strings ----------------
struct Lang {
  const char *target, *comfort, *eco, *antiFreeze, *allOff, *allComfort, *allEco, *allAntiFreeze;
  const char *heating, *idle, *off, *now, *on, *away, *awayOn;
  const char *settings, *language, *roomsS, *heater, *presets, *wifi, *display, *about;
  const char *phRooms, *phHeater, *phPresets, *phWifi, *phDisplay, *phAbout;
  const char *nwTitle, *cantReach, *nwBody, *wifiSettings, *retry, *reconnecting, *trying, *autoRetry, *still;
  const char *mComfort, *mEco, *mAntiFreeze, *mProg, *offline, *tuyaOk, *tuyaErr, *tuyaNone, *tuyaStarting;
};
const Lang EN = {"Target", "Comfort", "Eco", "Anti-freeze", "All OFF", "All Comfort", "All Eco", "All Anti-freeze",
  "HEATING", "IDLE", "OFF", "Now", "ON", "Away", "Away · on",
  "Settings", "Language", "Rooms", "Heater connection", "Preset temperatures", "Wi-Fi", "Display", "About",
  "[ROOM NAMES]", "[NOT SET UP]", "[4 PRESETS]", "[NETWORK NAME]", "[BRIGHTNESS / SLEEP]", "[DEVICE / VERSION]",
  "No Wi-Fi connection", "Can't reach", "Heater commands can't be sent until the connection is back.", "Wi-Fi settings",
  "Retry now", "Reconnecting…", "Trying to connect…", "Retrying automatically every 30 s.", "Still offline. Retrying automatically every 30 s.",
  "COMFORT", "ECO", "ANTI-FREEZE", "PROGRAMME", "OFFLINE", "Tuya · OK", "Tuya · error", "Tuya · not set up", "Tuya · connecting…"};
const Lang FR = {"Consigne", "Confort", "Éco", "Hors-gel", "Tout ARRÊT", "Tout Confort", "Tout Éco", "Tout Hors-gel",
  "CHAUFFE", "EN ATTENTE", "ARRÊT", "Actuel", "MARCHE", "Absent", "Absent · actif",
  "Paramètres", "Langue", "Pièces", "Connexion chauffage", "Températures préréglées", "Wi-Fi", "Écran", "À propos",
  "[NOMS DES PIÈCES]", "[NON CONFIGURÉ]", "[4 PRÉRÉGLAGES]", "[NOM DU RÉSEAU]", "[LUMINOSITÉ / VEILLE]", "[APPAREIL / VERSION]",
  "Pas de connexion Wi-Fi", "Impossible de joindre", "Les commandes de chauffage ne peuvent pas être envoyées tant que la connexion n’est pas rétablie.",
  "Paramètres Wi-Fi", "Réessayer", "Reconnexion…", "Tentative de connexion…", "Nouvel essai automatique toutes les 30 s.",
  "Toujours hors ligne. Nouvel essai automatique toutes les 30 s.",
  "CONFORT", "ÉCO", "HORS-GEL", "PROGRAMME", "HORS LIGNE", "Tuya · OK", "Tuya · erreur", "Tuya · non configuré", "Tuya · connexion…"};
inline const Lang &L() { return fr ? FR : EN; }
inline const char *roomName(const Room &r) { return fr ? r.fr : r.en; }

// ---------------- pixel engine ----------------
uint16_t *fb;
int clipY0 = 0, clipY1 = H;

inline uint16_t to565(uint32_t c) { return ((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x1F); }
inline float cl(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

inline void blend(int x, int y, uint32_t c, int a) {
  if ((unsigned)x >= (unsigned)W || y < clipY0 || y >= clipY1 || a <= 0) return;
  uint16_t &d = fb[y * W + x];
  if (a >= 255) { d = to565(c); return; }
  int R = ((d >> 11) & 31) * 255 / 31, G = ((d >> 5) & 63) * 255 / 63, B = (d & 31) * 255 / 31;
  R += ((int)((c >> 16) & 255) - R) * a / 255;
  G += ((int)((c >> 8) & 255) - G) * a / 255;
  B += ((int)(c & 255) - B) * a / 255;
  d = ((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3);
}

void clear(uint32_t c) { uint16_t v = to565(c); for (int i = 0; i < W * H; i++) fb[i] = v; }

inline float sdRR(float px, float py, float cx, float cy, float hw, float hh, float r) {
  float qx = fabsf(px - cx) - hw + r, qy = fabsf(py - cy) - hh + r;
  float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  float in = qx > qy ? qx : qy;
  return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

// Rounded rectangle, anti-aliased. Border (bw > 0) is drawn inside the box, like CSS border-box.
void rrect(float x, float y, float w, float h, float r, bool doFill, uint32_t fill, float bw = 0, uint32_t bc = 0) {
  int x0 = (int)floorf(x) - 1, y0 = (int)floorf(y) - 1, x1 = (int)ceilf(x + w) + 1, y1 = (int)ceilf(y + h) + 1;
  if (y0 < clipY0) y0 = clipY0;
  if (y1 > clipY1) y1 = clipY1;
  float cx = x + w / 2, cy = y + h / 2;
  for (int j = y0; j < y1; j++)
    for (int i = x0 < 0 ? 0 : x0; i < (x1 > W ? W : x1); i++) {
      float d = sdRR(i + .5f, j + .5f, cx, cy, w / 2, h / 2, r);
      if (d > 0.5f) continue;
      float co = cl(0.5f - d);
      if (bw > 0) {
        float ci = cl(0.5f - (d + bw));
        if (doFill && ci > 0) blend(i, j, fill, (int)(ci * 255 + .5f));
        if (co - ci > 0) blend(i, j, bc, (int)((co - ci) * 255 + .5f));
      } else if (doFill) blend(i, j, fill, (int)(co * 255 + .5f));
    }
}
inline void circle(float cx, float cy, float r, bool doFill, uint32_t fill, float bw = 0, uint32_t bc = 0) {
  rrect(cx - r, cy - r, 2 * r, 2 * r, r, doFill, fill, bw, bc);
}
void hline(int x0, int x1, int y, uint32_t c) { for (int x = x0; x < x1; x++) blend(x, y, c, 255); }

// Stroked arc with round caps; angles in degrees, 0 = 3 o'clock, clockwise (screen y down).
void arc(float cx, float cy, float r, float hw, float a0, float sweep, uint32_t c) {
  const float D2R = 3.14159265f / 180;
  float e0x = cx + r * cosf(a0 * D2R), e0y = cy + r * sinf(a0 * D2R);
  float e1x = cx + r * cosf((a0 + sweep) * D2R), e1y = cy + r * sinf((a0 + sweep) * D2R);
  int R = (int)ceilf(r + hw + 1);
  for (int j = (int)cy - R; j <= (int)cy + R; j++)
    for (int i = (int)cx - R; i <= (int)cx + R; i++) {
      float px = i + .5f, py = j + .5f, dx = px - cx, dy = py - cy;
      float dist = sqrtf(dx * dx + dy * dy);
      float d0 = sqrtf((px - e0x) * (px - e0x) + (py - e0y) * (py - e0y));
      float d1 = sqrtf((px - e1x) * (px - e1x) + (py - e1y) * (py - e1y));
      float d = (d0 < d1 ? d0 : d1) - hw;
      if (fabsf(dist - r) < hw + 1) {
        float t = atan2f(dy, dx) / D2R - a0;
        while (t < 0) t += 360;
        while (t >= 360) t -= 360;
        if (t <= sweep) { float dr = fabsf(dist - r) - hw; if (dr < d) d = dr; }
      }
      if (d < 0.5f) blend(i, j, c, (int)(cl(0.5f - d) * 255 + .5f));
    }
}

void icon(const Icon &ic, float x, float y, uint32_t c) {
  int x0 = (int)lroundf(x), y0 = (int)lroundf(y);
  const uint8_t *a = ic.a;
  for (int j = 0; j < ic.h; j++)
    for (int i = 0; i < ic.w; i++, a++)
      if (*a) blend(x0 + i, y0 + j, c, *a);
}

// ---------------- text ----------------
uint32_t utf8(const char *&s) {
  uint8_t c = *s++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0) { uint32_t v = (c & 0x1F) << 6; v |= (*s++ & 0x3F); return v; }
  if ((c & 0xF0) == 0xE0) { uint32_t v = (c & 0x0F) << 12; v |= (*s++ & 0x3F) << 6; v |= (*s++ & 0x3F); return v; }
  s += 3; return '?';
}
const Glyph *glyph(const Font &f, uint32_t cp) {
  int lo = 0, hi = f.n - 1;
  while (lo <= hi) {
    int m = (lo + hi) / 2;
    if (f.g[m].cp == cp) return &f.g[m];
    if (f.g[m].cp < cp) lo = m + 1; else hi = m - 1;
  }
  return glyph(f, '?') ;
}
// CSS letter-spacing is added after every character, the last one included.
float textW(const Font &f, const char *s, float ls = 0) {
  float w = 0;
  while (*s) w += glyph(f, utf8(s))->adv16 / 16.0f + ls;
  return w;
}
float text(const Font &f, float x, float baseline, const char *s, uint32_t c, float ls = 0) {
  int by = (int)lroundf(baseline);
  while (*s) {
    const Glyph *g = glyph(f, utf8(s));
    int gx = (int)lroundf(x) + g->xo, gy = by + g->yo;
    const uint8_t *a = f.bmp + g->off;
    for (int j = 0; j < g->h; j++)
      for (int i = 0; i < g->w; i++, a++)
        if (*a) blend(gx + i, gy + j, c, *a);
    x += g->adv16 / 16.0f + ls;
  }
  return x;
}
// baseline of a single line vertically centred on cy (line-height normal or explicit, centring is the same)
inline float midBase(float cy, float size) { return cy + (0.932f - 0.189f) / 2 * size; }
// baseline of a line box (line-height normal) starting at top
inline float topBase(float top, float size) { return top + 0.946f * size; }
inline float lineH(float size) { return 1.149f * size; }
void textC(const Font &f, float size, float cx, float cy, const char *s, uint32_t c, float ls = 0) {
  text(f, cx - textW(f, s, ls) / 2, midBase(cy, size), s, c, ls);
}

// ---------------- helpers ----------------
void deg(char *b, float v) {  // "22.0°" / "22,0°"
  sprintf(b, "%.1f°", v);
  if (fr) { char *p = strchr(b, '.'); if (p) *p = ','; }
}
inline bool live(const Room &r) { return r.valid && r.online; }
uint32_t colourOf(const Room &r) { return live(r) && r.on ? C_ORANGE : C_OFF; }
const char *stateOf(const Room &r) {
  if (!r.valid) return "…";
  if (!r.online) return L().offline;
  if (!r.on) return L().off;
  switch (r.mode) {
    case HMode::Comfort: return L().mComfort;
    case HMode::Eco: return L().mEco;
    case HMode::AntiFreeze: return L().mAntiFreeze;
    case HMode::Programme: return L().mProg;
    default: return L().on;
  }
}
// Dial centre: OFF instead of the target while the heater is reachable and off (state line then blank).
inline bool dialOff(const Room &r) { return live(r) && !r.on; }
const char *dialText(const Room &r, char *b, size_t n) {
  if (dialOff(r)) snprintf(b, n, "%s", L().off);
  else { char t[16]; deg(t, r.target); snprintf(b, n, "%s", t); }
  return b;
}
const char *dialState(const Room &r) { return dialOff(r) ? "" : stateOf(r); }

// ---------------- actions (optimistic: the panel shows the change at once) ----------------
void issue(Cmd c) { c.id = ++cmdIssued; if (onCommand) onCommand(c); }
void manual() { if (away) { away = false; awayChanged = true; } dirty = true; }  // any manual change ends Away
void setOn(Room &r, bool on) { issue(cmdBool("switch", on)); r.on = on; }
void setMode(Room &r, const char *dp) {  // the new mode's target is unknown until the heater reports it
  issue(cmdStr("mode", dp));
  r.mode = modeFromDp(dp);
  strncpy(r.modeDp, dp, sizeof r.modeDp - 1);
  r.targetKnown = false;
}
const char *connText(CloudStatus c) {
  return c == CS_OK ? L().tuyaOk : c == CS_ERROR ? L().tuyaErr : c == CS_STARTING ? L().tuyaStarting : L().tuyaNone;
}
void presetRoom(Room &r, HMode m) {
  if (!live(r)) return;
  manual();
  if (!r.on) setOn(r, true);
  setMode(r, dpFromMode(m));  // the target follows with the next heater state (each mode keeps its own)
}
void preset(HMode m) { presetRoom(rooms[sel], m); }
void allPreset(HMode m) { for (int i = 0; i < NROOMS; i++) presetRoom(rooms[i], m); }
void togglePower() { Room &r = rooms[sel]; if (!live(r)) return; manual(); setOn(r, !r.on); }
void allOff() { for (int i = 0; i < NROOMS; i++) if (live(rooms[i])) { manual(); setOn(rooms[i], false); } }
void setTarget(float t) {
  Room &r = rooms[sel];
  float lo, hi;
  if (!live(r) || !r.targetKnown || !targetRange(r.mode, lo, hi)) return;
  t = roundf(t * 2) / 2;
  t = t < lo ? lo : t > hi ? hi : t;
  if (t == r.target) return;
  manual();
  r.target = t;
  issue(cmdInt("temp_set", tempDp(t)));
}
void step(float d) { setTarget(rooms[sel].target + d); }
// Away: heater to Eco (switched on if needed); Away again restores the switch and mode from before.
void toggleAway() {
  Room &r = rooms[0];
  if (!live(r)) return;
  if (!away) {
    awayOn = r.on;
    const char *cur = r.modeDp[0] ? r.modeDp : dpFromMode(r.mode);
    strncpy(awayDp, cur ? cur : "", sizeof awayDp - 1);
    if (!r.on) setOn(r, true);
    setMode(r, dpFromMode(HMode::Eco));
  } else {
    if (awayDp[0]) setMode(r, awayDp);
    if (!awayOn) setOn(r, false);
  }
  away = !away;
  awayChanged = true;
  dirty = true;
}
// A heater state from the cloud. Ignored while a panel command is still on its way (it would show the
// old value); a change made elsewhere (app, heater buttons) while Away is on ends Away.
void applyHeater(const HeaterState &s) {
  if (s.cmdDone < cmdIssued) return;
  Room &r = rooms[0];
  r.valid = s.valid; r.online = s.online;
  if (s.valid) {
    r.on = s.on; r.mode = s.mode; r.target = s.target; r.targetKnown = true;
    strncpy(r.modeDp, s.modeDp, sizeof r.modeDp - 1);
  }
  if (away && s.valid && s.online && (!s.on || s.mode != HMode::Eco)) { away = false; awayChanged = true; }
  dirty = true;
}

void dateTime(char *b) {
  static const char *wdEn[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *wdFr[] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
  static const char *moEn[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sept", "Oct", "Nov", "Dec"};
  static const char *moFr[] = {"Janv", "Févr", "Mars", "Avr", "Mai", "Juin", "Juil", "Août", "Sept", "Oct", "Nov", "Déc"};
  if (!env.timeValid) { b[0] = 0; return; }
  const struct tm &t = env.t;
  sprintf(b, "%s, %d %s %02d:%02d", (fr ? wdFr : wdEn)[t.tm_wday], t.tm_mday, (fr ? moFr : moEn)[t.tm_mon], t.tm_hour, t.tm_min);
}

struct Rect { float x, y, w, h; bool in(int px, int py, float m = 0) const { return px >= x - m && px < x + w + m && py >= y - m && py < y + h + m; } };

// ---------------- layout constants (from the canvas CSS) ----------------
// header: 0..50 content, border line at y 50, items centred on y 25, side margins 12
const float HDR_CY = 25;
// main body: y 51..421, padding 10 8 6 -> content 61..415
const float BODY_TOP = 61, BODY_BOT = 415;
const float LIST_X = 8, CARD_W = 179, CARD_H = 84, CARD_GAP = 6, THUMB_X = 192;
const float SEC_CX = 337;  // right section 202..472
const float DIAL_X = 217, DIAL_Y = 96, DIAL_K = 240.0f / 170;  // svg box 240x205, viewBox 40 -12 170 145
const float DIAL_OY = DIAL_Y + (205 - 145 * DIAL_K) / 2;
const float ARC_CX = DIAL_X + (125 - 40) * DIAL_K, ARC_CY = DIAL_OY + (73.98f + 12) * DIAL_K, ARC_R = 78 * DIAL_K;
const float A0 = 139.15f, SWEEP = 261.7f;
const float CTRL_CY = 331.5f;
const float PRESET_Y = 369, PRESET_H = 44;
const float NAV_Y = 426, NAV_H = 50;  // nav 421..480, border at 421

Rect rPill, rPreset[3], rRetry, rWifiSet, rLang[2];
float minusCX, plusCX;
const Rect rLogo = {12, 3, 160, 44};
const Rect rBack = {12, 3, 44, 44};

float listMax() { float m = NROOMS * CARD_H + (NROOMS - 1) * CARD_GAP - (BODY_BOT - BODY_TOP); return m > 0 ? m : 0; }

// ---------------- header ----------------
void header(bool wifiOk) {
  icon(I_logoArc26, 12, 12, C_ORANGE);
  icon(I_logoFlame26, 12, 12, C_TEXT);
  float x = text(F_B16, 46, midBase(HDR_CY, 16), "Cezanne", C_TEXT, 0.32f);
  text(F_R16, x + 5, midBase(HDR_CY, 16), "Control", C_CONTROL, 0.32f);
  char dt[40];
  dateTime(dt);
  text(F_R15, 438 - textW(F_R15, dt), midBase(HDR_CY, 15), dt, C_TEXT);
  if (wifiOk) icon(I_wifi20, 448, 15, C_GREEN);
  else { icon(I_wifiArcs20, 448, 15, C_LABEL); icon(I_slash20, 448, 15, C_ORANGE); }
  hline(12, 468, 50, C_LINE);
}

// ---------------- main screen ----------------
void drawMain() {
  header(true);
  char b[64], b2[16];
  // room list (clipped to the list viewport)
  clipY0 = (int)BODY_TOP; clipY1 = (int)BODY_BOT;
  for (int i = 0; i < NROOMS; i++) {
    const Room &r = rooms[i];
    float y = BODY_TOP + i * (CARD_H + CARD_GAP) - listScroll;
    if (y > BODY_BOT || y + CARD_H < BODY_TOP) continue;
    rrect(LIST_X, y, CARD_W, CARD_H, 10, true, i == sel ? C_CARDSEL : C_CARD);
    float x = LIST_X + 12;
    text(F_R13, x, y + 16.5f + 0.3715f * 13, roomName(r), C_TEXT);
    if (!live(r) || !r.on) icon(I_pow15, LIST_X + CARD_W - 12 - 15, y + 9, C_LABEL);
    else icon(I_flame15, LIST_X + CARD_W - 12 - 15, y + 9, C_ORANGE);
    deg(b, r.sensor ? r.current : r.target);
    text(F_B22, x, y + 30.54f + 0.946f * 22, b, live(r) && r.on ? C_TEXT : C_LABEL);
    deg(b2, r.target);
    if (r.sensor) snprintf(b, sizeof b, "%s %sC", L().target, b2);
    else snprintf(b, sizeof b, "%s", stateOf(r));
    text(F_R11, x, y + 62.36f + 0.946f * 11, b, C_LABEL);
  }
  // discreet scrollbar thumb
  if (listMax() > 0) {  // discreet scrollbar thumb, only when the list scrolls
    float view = BODY_BOT - BODY_TOP, total = view + listMax();
    float th = view * view / total, ty = BODY_TOP + (view - th) * (listScroll / listMax());
    rrect(THUMB_X, ty, 2, th, 1, true, C_BORDER);
  }
  clipY0 = 0; clipY1 = H;

  // right section
  const Room &r = rooms[sel];
  textC(F_M20, 20, SEC_CX, BODY_TOP + lineH(20) / 2, roomName(r), C_TEXT);
  uint32_t col = colourOf(r);
  float frac = (r.target - 5) / 25;
  float hw = 4.5f * DIAL_K;
  arc(ARC_CX, ARC_CY, ARC_R, hw, A0, SWEEP, C_LINE);
  arc(ARC_CX, ARC_CY, ARC_R, hw, A0, SWEEP * frac, col);
  float ka = (A0 + SWEEP * frac) * 3.14159265f / 180;
  float kx = ARC_CX + ARC_R * cosf(ka), ky = ARC_CY + ARC_R * sinf(ka);
  circle(kx, ky, (9 + 1) * DIAL_K, true, C_BG);
  circle(kx, ky, (9 - 1) * DIAL_K, true, col);
  // centre overlay: column centred on dial top + 123
  float top = DIAL_Y + 123 - (50 + 2 + 4 + lineH(14) + (r.sensor ? 2 + 6 + lineH(17) : 0)) / 2;
  dialText(r, b, sizeof b);
  text(F_M50, SEC_CX - textW(F_M50, b) / 2, top + (1.0f - 1.121f) / 2 * 50 + 0.932f * 50, b, live(r) && r.on && r.targetKnown ? C_WHITE : C_LABEL);
  float t2 = top + 50 + 2 + 4;
  const char *st = dialState(r);
  text(F_R14, SEC_CX - textW(F_R14, st, 1.4f) / 2, topBase(t2, 14), st, C_LABEL, 1.4f);
  if (r.sensor) {  // "Now" only when a room temperature source is configured
    float t3 = t2 + lineH(14) + 2 + 6;
    deg(b2, r.current);
    snprintf(b, sizeof b, "%s %s", L().now, b2);
    text(F_R17, SEC_CX - textW(F_R17, b) / 2, topBase(t3, 17), b, C_TEXT);
  }

  // controls: − pill +
  const char *pl = r.on ? L().off : L().on;
  float pw = 36 + 16 + 8 + textW(F_M15, pl) + (r.on ? 3 : 0);
  if (pw < 92) pw = 92;
  float rowW = 53 + 22 + pw + 22 + 53, rx = SEC_CX - rowW / 2;
  minusCX = rx + 26.5f; plusCX = rx + rowW - 26.5f;
  circle(minusCX, CTRL_CY, 26.5f, false, 0, 1.5f, C_BORDER);
  circle(plusCX, CTRL_CY, 26.5f, false, 0, 1.5f, C_BORDER);
  float symBase = CTRL_CY - 13 + (1.0f - 1.121f) / 2 * 26 + 0.932f * 26;
  text(F_R26, minusCX - textW(F_R26, "−") / 2, symBase, "−", C_TEXT);
  text(F_R26, plusCX - textW(F_R26, "+") / 2, symBase, "+", C_TEXT);
  rPill = {rx + 53 + 22, CTRL_CY - 22, pw, 44};
  uint32_t fg = r.on ? C_TEXT : C_BG;
  if (r.on) rrect(rPill.x, rPill.y, pw, 44, 22, false, 0, 1.5f, C_BORDER);
  else rrect(rPill.x, rPill.y, pw, 44, 22, true, C_TEXT);
  float cw = 16 + 8 + textW(F_M15, pl), cx0 = rPill.x + pw / 2 - cw / 2;
  icon(I_pow16, cx0, CTRL_CY - 8, fg);
  text(F_M15, cx0 + 24, midBase(CTRL_CY, 15), pl, fg);

  // room presets (selected room)
  const char *pn[3] = {L().comfort, L().eco, L().antiFreeze};
  const Icon *pi[3] = {&I_home15, &I_leaf15, &I_snow15};
  float base[3], sum = 0;
  for (int i = 0; i < 3; i++) { base[i] = 10 + 3 + 15 + 4 + textW(F_R13, pn[i]); sum += base[i]; }
  float extra = (270 - 12 - sum) / 3, x = 202;
  for (int i = 0; i < 3; i++) {
    float w = base[i] + extra;
    rPreset[i] = {x, PRESET_Y, w, PRESET_H};
    rrect(x, PRESET_Y, w, PRESET_H, 22, false, 0, 1.5f, C_BORDER);
    float c = 15 + 4 + textW(F_R13, pn[i]), c0 = x + w / 2 - c / 2, cy = PRESET_Y + 22;
    icon(*pi[i], c0, cy - 7.5f, C_TEXT);
    text(F_R13, c0 + 19, midBase(cy, 13), pn[i], C_TEXT);
    x += w + 6;
  }

  // whole-house nav
  hline(12, 468, 421, C_LINE);
  const char *nl[5] = {L().allOff, L().allComfort, L().allEco, L().allAntiFreeze, away ? L().awayOn : L().away};
  const Icon *ni[5] = {&I_pow18, &I_home18, &I_leaf18, &I_snow18, &I_away18};
  for (int i = 0; i < 5; i++) {
    float x0 = 12 + i * 92, cx = x0 + 44;
    uint32_t c = C_TEXT;
    if (i == 4 && away) { rrect(x0, NAV_Y, 88, NAV_H, 10, true, C_ORANGE); c = C_BG; }
    float ctop = NAV_Y + (NAV_H - (18 + 3 + lineH(11))) / 2;
    icon(*ni[i], cx - 9, ctop, c);
    text(F_R11, cx - textW(F_R11, nl[i]) / 2, topBase(ctop + 21, 11), nl[i], c);
  }
}

// ---------------- settings screen ----------------
void drawSettings() {
  circle(34, HDR_CY, 22, false, 0, 1.5f, C_BORDER);
  icon(I_back20, 24, 15, C_ORANGE);  // the design's link colour (currentColor of <a>)
  text(F_B16, 66, midBase(HDR_CY, 16), L().settings, C_TEXT, 0.32f);
  hline(12, 468, 50, C_LINE);
  const Icon *ic[7] = {&I_setGlobe20, &I_setRooms20, &I_setFlame20, &I_setSliders20, &I_setWifi20, &I_setSun20, &I_setInfo20};
  const char *lab[7] = {L().language, L().roomsS, L().heater, L().presets, L().wifi, L().display, L().about};
  const char *ph[7] = {nullptr, L().phRooms, connText(cloudStatus), L().phPresets, L().phWifi, L().phDisplay, L().phAbout};
  for (int i = 0; i < 7; i++) {
    float top = 59 + 58 * i, cy = top + 26;
    rrect(12, top, 456, 52, 10, true, C_CARD);
    icon(*ic[i], 26, cy - 10, C_LABEL);
    text(F_R15, 58, midBase(cy, 15), lab[i], C_TEXT);
    if (ph[i]) { text(F_R13, 454 - textW(F_R13, ph[i]), midBase(cy, 13), ph[i], C_LABEL); continue; }
    // language segmented control
    const char *opt[2] = {"English", "Français"};
    float bw[2] = {28 + textW(F_M14, opt[0]), 28 + textW(F_M14, opt[1])};
    float cw = 6 + bw[0] + 4 + bw[1], cx = 462 - cw;
    rrect(cx, cy - 23, cw, 46, 22, true, C_BG);
    float bx = cx + 3;
    for (int k = 0; k < 2; k++) {
      bool on = (k == 1) == fr;
      rLang[k] = {bx, cy - 20, bw[k], 40};
      if (on) rrect(bx, cy - 20, bw[k], 40, 20, true, C_TEXT);
      text(F_M14, bx + 14, midBase(cy, 14), opt[k], on ? C_BG : C_LABEL);
      bx += bw[k] + 4;
    }
  }
}

// ---------------- no Wi-Fi screen ----------------
struct Word { const char *s; int n; uint32_t c; };
// true when b follows a with no space between them (only colour markers), e.g. the SSID and its full stop
inline bool glued(const Word &a, const Word &b) {
  const char *e = a.s + a.n;
  while (*e == '\x01' || *e == '\x02') e++;
  return e == b.s;
}
void drawNoWifi() {
  header(false);
  // paragraph words: "Can't reach <SSID>. <body>"
  static char para[400];
  snprintf(para, sizeof para, "%s \x01%s\x02. %s", L().cantReach, env.ssid, L().nwBody);
  Word words[80]; int nw = 0;
  uint32_t c = C_LABEL;
  for (const char *p = para; *p && nw < 80;) {
    if (*p == ' ') { p++; continue; }
    if (*p == '\x01') { c = C_TEXT; p++; continue; }
    if (*p == '\x02') { c = C_LABEL; p++; continue; }
    const char *s = p;
    while (*p && *p != ' ' && *p != '\x01' && *p != '\x02') p++;
    words[nw++] = {s, (int)(p - s), c};
  }
  auto ww = [](const Word &w) { char t[80]; int n = w.n < 79 ? w.n : 79; memcpy(t, w.s, n); t[n] = 0; return textW(F_R15, t); };
  float space = textW(F_R15, " ");
  int lineStart[12], nl = 0; float lineW[12];
  for (int i = 0; i < nw;) {  // greedy wrap in 400 px; a word glued to the next (SSID + ".") stays together
    lineStart[nl] = i; float w = 0;
    while (i < nw) {
      float add = ww(words[i]) + (w > 0 ? space : 0);
      bool glued = i + 1 < nw && ui::glued(words[i], words[i + 1]);
      float addG = glued ? ww(words[i + 1]) : 0;
      if (w > 0 && w + add + addG > 400) break;
      w += add; i++;
      if (glued) { w += addG; i++; }
    }
    lineW[nl++] = w;
  }
  float pH = nl * 15 * 1.45f;
  float total = 72 + 14 + lineH(24) + 14 + pH + 14 + lineH(13) + 14 + 8 + 44;
  float y = 51 + (429 - total) / 2;
  icon(I_wifiBig72, 204, y, C_LABEL);
  icon(I_slashBig72, 204, y, C_ORANGE);
  y += 72 + 14;
  textC(F_M24, 24, 240, y + lineH(24) / 2, L().nwTitle, C_TEXT);
  y += lineH(24) + 14;
  for (int l = 0; l < nl; l++) {
    float x = 240 - lineW[l] / 2, base = y + l * 21.75f + (21.75f - 1.121f * 15) / 2 + 0.932f * 15;
    int end = l + 1 < nl ? lineStart[l + 1] : nw;
    for (int i = lineStart[l]; i < end; i++) {
      char t[80]; int n = words[i].n < 79 ? words[i].n : 79; memcpy(t, words[i].s, n); t[n] = 0;
      bool gluedPrev = i > lineStart[l] && ui::glued(words[i - 1], words[i]);
      if (i > lineStart[l] && !gluedPrev) x += space;
      x = text(F_R15, x, base, t, words[i].c);
    }
  }
  y += pH + 14;
  bool retrying = (int32_t)(retryUntil - env.now) > 0;
  const char *status = retrying ? L().trying : retryAttempts > 0 ? L().still : L().autoRetry;
  textC(F_R13, 13, 240, y + lineH(13) / 2, status, retrying ? C_BLUE : C_LABEL);
  y += lineH(13) + 14 + 8;
  const char *rl = retrying ? L().reconnecting : L().retry;
  float w1 = 40 + 16 + 8 + textW(F_M15, rl); if (w1 < 140) w1 = 140;
  float w2 = 40 + textW(F_M15, L().wifiSettings) + 3; if (w2 < 140) w2 = 140;
  float x = 240 - (w1 + 12 + w2) / 2, cy = y + 22;
  rRetry = {x, y, w1, 44};
  rrect(x, y, w1, 44, 22, true, C_TEXT);
  float cw = 24 + textW(F_M15, rl), c0 = x + w1 / 2 - cw / 2;
  icon(I_retry16, c0, cy - 8, C_BG);
  text(F_M15, c0 + 24, midBase(cy, 15), rl, C_BG);
  x += w1 + 12;
  rWifiSet = {x, y, w2, 44};
  rrect(x, y, w2, 44, 22, false, 0, 1.5f, C_BORDER);
  textC(F_M15, 15, x + w2 / 2, cy, L().wifiSettings, C_TEXT);
}

bool showingNoWifi() { return screen == MAIN && env.offline; }

void draw(uint16_t *buffer) {
  fb = buffer;
  clear(C_BG);
  if (screen == SETTINGS) drawSettings();
  else if (env.offline) drawNoWifi();
  else drawMain();
  dirty = false;
}

// ---------------- touch ----------------
enum Drag { D_NONE, D_LIST, D_DIAL, D_MINUS, D_PLUS, D_OTHER };
Drag drag = D_NONE;
int downX, downY;
float scrollStart;
bool moved, repeated;
uint32_t downAt, lastRep;

void setFromAngle(int x, int y) {
  float vx = 40 + (x - DIAL_X) / DIAL_K, vy = -12 + (y - DIAL_Y) / DIAL_K;
  float t = atan2f(vy - 73.98f, vx - 125) * 180 / 3.14159265f - A0;
  while (t < 0) t += 360;
  if (t > SWEEP) t = t > SWEEP + (360 - SWEEP) / 2 ? 0 : SWEEP;
  float target = roundf((5 + 25 * (t / SWEEP)) * 2) / 2;
  setTarget(target);
}

void pressMain(int x, int y) {
  if (rLogo.in(x, y)) { screen = SETTINGS; dirty = true; return; }
  if (x >= LIST_X && x < 194 && y >= BODY_TOP && y < BODY_BOT) { drag = D_LIST; scrollStart = listScroll; moved = false; return; }
  float vx = 40 + (x - DIAL_X) / DIAL_K, vy = -12 + (y - DIAL_Y) / DIAL_K;
  float dist = sqrtf((vx - 125) * (vx - 125) + (vy - 73.98f) * (vy - 73.98f));
  if (x >= DIAL_X && x < DIAL_X + 240 && y >= DIAL_Y && y < DIAL_Y + 205 && dist >= 58 && dist <= 100) {
    drag = D_DIAL; setFromAngle(x, y); return;
  }
  float dm = hypotf(x - minusCX, y - CTRL_CY), dp = hypotf(x - plusCX, y - CTRL_CY);
  if (dm <= 30) { drag = D_MINUS; repeated = false; return; }
  if (dp <= 30) { drag = D_PLUS; repeated = false; return; }
  drag = D_OTHER;
  if (rPill.in(x, y, 3)) { togglePower(); return; }
  const HMode pm[3] = {HMode::Comfort, HMode::Eco, HMode::AntiFreeze};
  for (int i = 0; i < 3; i++) if (rPreset[i].in(x, y)) { preset(pm[i]); return; }
  if (y >= NAV_Y - 4 && x >= 12 && x < 468) {
    int i = (int)((x - 12) / 92);
    if (i == 0) allOff();
    else if (i == 1) allPreset(HMode::Comfort);
    else if (i == 2) allPreset(HMode::Eco);
    else if (i == 3) allPreset(HMode::AntiFreeze);
    else toggleAway();
  }
}

void pressSettings(int x, int y) {
  drag = D_OTHER;
  if (rBack.in(x, y, 4)) { screen = MAIN; dirty = true; return; }
  for (int k = 0; k < 2; k++)
    if (rLang[k].in(x, y, 3) && fr != (k == 1)) { fr = k == 1; langChanged = true; dirty = true; }
}

void pressNoWifi(int x, int y) {
  drag = D_OTHER;
  if (rLogo.in(x, y) || rWifiSet.in(x, y, 3)) { screen = SETTINGS; dirty = true; return; }
  if (rRetry.in(x, y, 3) && (int32_t)(retryUntil - env.now) <= 0) {
    retryUntil = env.now + 3000; retryRequested = true; dirty = true;
  }
}

// Feed every touch poll: down = finger on screen, (x, y) its position.
void touch(bool down, int x, int y, uint32_t now) {
  static bool was = false;
  if (down && !was) {
    lastTouch = now;
    downX = x; downY = y; downAt = lastRep = now;
    if (screen == SETTINGS) pressSettings(x, y);
    else if (env.offline) pressNoWifi(x, y);
    else pressMain(x, y);
  } else if (down) {
    if (drag == D_LIST) {
      int dy = y - downY;
      if (dy > 5 || dy < -5) moved = true;
      if (moved) {
        float s = scrollStart - dy;
        s = s < 0 ? 0 : s > listMax() ? listMax() : s;
        if (s != listScroll) { listScroll = s; dirty = true; }
      }
    } else if (drag == D_DIAL) setFromAngle(x, y);
    else if ((drag == D_MINUS || drag == D_PLUS) && now - downAt > 600 && now - lastRep >= 150) {
      lastRep = now; repeated = true; step(drag == D_MINUS ? -0.5f : 0.5f);
    }
  } else if (was) {
    if (drag == D_LIST && !moved) {
      int i = (int)((downY - BODY_TOP + listScroll) / (CARD_H + CARD_GAP));
      float within = downY - BODY_TOP + listScroll - i * (CARD_H + CARD_GAP);
      if (i >= 0 && i < NROOMS && within < CARD_H && i != sel) { sel = i; dirty = true; }
    } else if ((drag == D_MINUS || drag == D_PLUS) && !repeated) step(drag == D_MINUS ? -0.5f : 0.5f);
    drag = D_NONE;
  }
  holdTemp = down && (drag == D_DIAL || drag == D_MINUS || drag == D_PLUS);
  was = down;
}

}  // namespace ui
