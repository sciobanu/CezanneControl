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
#include "settings.h"
#include "keyboard.h"
#include "wifi_flow.h"
#include "weather.h"
#include "tz.h"
#include "account.h"
#include "ota.h"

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
// linked: at least one heater (Settings › Devices) is in this room; a room without heater sends nothing.
// The room shows its lead heater: the first online one in Settings order, else the first (deriveRoom).
struct Room {
  uint8_t id; bool linked; float target; bool on; HMode mode; bool online, valid, sensor; float current;
  bool targetKnown; char modeDp[14];
};
Settings cfg;                 // rooms, link, presets, Wi-Fi; the platform loads it, then calls syncRooms()
bool settingsChanged = false; // platform persists cfg when set
bool pollRequested = false;   // the link moved: platform asks the cloud for an immediate poll
Room rooms[MAX_ROOMS];
int nrooms = 0;
// State of each heater of cfg.devs (same order). away*: what Away restores (awaySaved: taken at Away on).
struct Heater { char id[DEV_ID]; HeaterState s; bool targetKnown; bool awaySaved, awayOn; char awayDp[14]; float awayT; };
Heater heaters[MAX_DEVS];
int nheaters = 0;

enum Screen { MAIN, SETTINGS, S_ROOMS, S_HEATER, S_PRESETS, S_WIFI, S_ABOUT, S_WEATHER, WEATHER, S_LANG, S_DEVICE, S_ADD, S_ROOMPRE, S_TZ, S_TUYA, S_TUYA_DC };
Screen screen = MAIN;
bool fr = false;          // language
int sel = 0;              // selected room
bool away = false;        // Away mode active (heaters in Eco); platform persists away + encodeAway()
bool awayChanged = false; // platform persists the Away state when set
float listScroll = 0;     // room list scroll offset (px)
bool dirty = true;
bool langChanged = false; // platform persists the language when set
int tzSel = TZ_DEFAULT;    // Settings › Time zone (index in ZONES)
bool tzChanged = false;    // platform applies and persists the zone when set
bool retryRequested = false;
bool scanRequested = false;  // Wi-Fi screen: platform starts a scan
uint32_t retryUntil = 0;  // "Reconnecting…" shown until this millis()
int retryAttempts = 0;

// heater link (wired by the platform)
void (*onCommand)(const Cmd &) = nullptr;  // each panel action becomes one command
uint32_t cmdIssued = 0;                    // id of the last command issued
CloudStatus cloudStatus = CS_NONE;         // Settings "Devices"
uint32_t lastTouch = 0;                    // millis() of the last touch-down, for adaptive polling
bool holdTemp = false;                     // finger on the dial / ±: hold temp_set until it lifts

// environment from the platform, set before draw()
// test: result of the Heater connection Test button (platform-driven)
enum TestState : uint8_t { T_IDLE, T_RUNNING, T_OK, T_FAIL };
// scan: the cleaned scan list (pickNetworks); wifiPhase: the connect attempt of the Wi-Fi screen
struct ScanList { Net nets[6]; int n; bool scanning, failed; };
struct Env { bool offline; bool timeValid; struct tm t; const char *ssid; uint32_t now; TestState test;
             ScanList scan; WifiPhase wifiPhase; bool wifiConnected; time_t utc; };  // utc: for the zone list
Env env;

// weather (Open-Meteo through the platform): the place chosen in Settings › Weather and the unit are saved
// by the platform when weatherChanged; wx is the latest forecast for that place.
Place place = {};                 // name "" = no place yet
bool unitF = false;               // temperatures in °F
bool weatherChanged = false;      // platform saves place + unit (a new place is fetched at once)
Weather wx;
enum WxState : uint8_t { WXS_IDLE, WXS_LOADING, WXS_FAILED };  // shown while there is no forecast
WxState wxState = WXS_IDLE;
// place search: searchRequested -> the platform looks up searchQuery, fills places / nplaces, sets search
enum SearchState : uint8_t { SR_IDLE, SR_RUNNING, SR_DONE, SR_FAILED };
SearchState search = SR_IDLE;
bool searchRequested = false;
char searchQuery[64] = "";
Place places[MAX_PLACES];
int nplaces = 0;

// ---------------- strings ----------------
struct Lang {
  const char *target, *comfort, *eco, *antiFreeze, *allOff, *allComfort, *allEco, *allAntiFreeze;
  const char *heating, *idle, *off, *now, *on, *away, *awayOn;
  const char *settings, *language, *roomsS, *heater, *presets, *wifi, *about;
  const char *nwTitle, *cantReach, *nwBody, *wifiSettings, *retry, *reconnecting, *trying, *autoRetry, *still;
  const char *mComfort, *mEco, *mAntiFreeze, *mProg, *offline, *tuyaOk, *tuyaErr, *tuyaNone, *tuyaStarting;
  const char *notLinked, *updating;
};
const Lang EN = {"Target", "Comfort", "Eco", "Anti-freeze", "All OFF", "All Comfort", "All Eco", "All Anti-freeze",
  "HEATING", "IDLE", "OFF", "Now", "ON", "Away", "Away · on",
  "Settings", "Language", "Rooms", "Devices", "Preset temperatures", "Wi-Fi", "About",
  "No Wi-Fi connection", "Can't reach", "Heater commands can't be sent until the connection is back.", "Wi-Fi settings",
  "Retry now", "Reconnecting…", "Trying to connect…", "Retrying automatically every 30 s.", "Still offline. Retrying automatically every 30 s.",
  "COMFORT", "ECO", "ANTI-FREEZE", "PROGRAMME", "OFFLINE", "Tuya · OK", "Tuya · error", "Tuya · not set up", "Tuya · connecting…",
  "NO HEATER", "UPDATING…"};
const Lang FR = {"Consigne", "Confort", "Éco", "Hors-gel", "Tout ARRÊT", "Tout Confort", "Tout Éco", "Tout Hors-gel",
  "CHAUFFE", "EN ATTENTE", "ARRÊT", "Actuel", "MARCHE", "Absent", "Absent · actif",
  "Paramètres", "Langue", "Pièces", "Appareils", "Températures préréglées", "Wi-Fi", "À propos",
  "Pas de connexion Wi-Fi", "Impossible de joindre", "Les commandes de chauffage ne peuvent pas être envoyées tant que la connexion n’est pas rétablie.",
  "Paramètres Wi-Fi", "Réessayer", "Reconnexion…", "Tentative de connexion…", "Nouvel essai automatique toutes les 30 s.",
  "Toujours hors ligne. Nouvel essai automatique toutes les 30 s.",
  "CONFORT", "ÉCO", "HORS-GEL", "PROGRAMME", "HORS LIGNE", "Tuya · OK", "Tuya · erreur", "Tuya · non configuré", "Tuya · connexion…",
  "PAS DE CHAUFFAGE", "MISE À JOUR…"};
inline const Lang &L() { return fr ? FR : EN; }

// Tuya account and firmware update texts.
struct ULang {
  const char *tuya, *notSet, *notSetSub, *dc, *accessId, *secret, *tapToEnter, *tuyaHint1, *tuyaHint2, *setupTitle, *setupBody, *setup;
  const char *updates, *check, *checking, *latest, *installed, *never, *lastChecked, *checkFailed, *available, *availShort, *install;
  const char *kept, *downloading, *verifying, *noPower, *dlHint, *verHint, *installing, *restartSub, *writing, *writeHint;
  const char *failTitle, *failConn, *failSum, *failWrite, *nothingChanged, *close, *backTitle, *backBody;
  const char *confirming, *confirmSub, *doneTitle, *doneSub, *doneKept, *today, *ok;
};
const ULang UEN = {"Tuya account", "Not set", "Enter the keys of your Tuya cloud project", "Data centre", "Access ID",
  "Access Secret", "Tap to enter",
  "Tap a value to change it. The secret is never shown again, only its last 4 characters.",
  "Kept only on this panel, like all other settings. Never part of the firmware or the GitHub repository; updates keep it.",
  "Tuya account not set",
  "This panel has no Tuya keys yet, so it cannot reach the heaters. Enter the Access ID, Access Secret and data centre of your Tuya cloud project.",
  "Set up account",
  "FIRMWARE UPDATES", "Check for updates", "Asking GitHub for the latest version…", "Cezanne Control %s is the latest version",
  "Version %s installed", "Not checked yet", "Last checked: %s", "Couldn't reach GitHub", "Version %s is available", "%s available", "Install",
  "Rooms, heaters, presets, Wi-Fi and the Tuya account are kept.", "Downloading %s", "Checking the file…",
  "Do not power off or unplug the panel", "The heaters keep their settings. While it installs, the screen may be unstable for up to 10 seconds.",
  "Nothing is written until the file matches its checksum.", "Installing Cezanne Control %s…",
  "If the new version does not start and reconnect, the panel goes back to the previous one by itself.",
  "Installing %s", "The screen may flicker or shake for up to 10 seconds. This is normal: do not touch or unplug the panel.",
  "Version %s could not be installed", "The connection dropped at %d %%.", "The file did not match its checksum.",
  "The panel could not write the update.", "Nothing was changed: the panel still runs %s.", "Close",
  "Version %s did not start correctly",
  "It restarted before it could reconnect to Wi-Fi, so the panel went back to %s by itself. Your settings were not touched.",
  "Starting Cezanne Control %s", "Checking the connection…", "Updated to Cezanne Control %s", "Installed %s · started and reconnected",
  "Your settings were kept. This message is shown once.", "today %02d:%02d", "OK"};
const ULang UFR = {"Compte Tuya", "Non configuré", "Saisissez les clés de votre projet cloud Tuya", "Centre de données", "Access ID",
  "Access Secret", "Toucher pour saisir",
  "Touchez une valeur pour la changer. Le secret n’est plus jamais affiché, seulement ses 4 derniers caractères.",
  "Conservé uniquement sur ce panneau, comme tous les autres réglages. Jamais dans le logiciel ni dans le dépôt GitHub ; les mises à jour le gardent.",
  "Compte Tuya non configuré",
  "Ce panneau n’a pas encore de clés Tuya et ne peut donc pas joindre les chauffages. Saisissez l’Access ID, l’Access Secret et le centre de données de votre projet cloud Tuya.",
  "Configurer le compte",
  "MISES À JOUR DU LOGICIEL", "Rechercher", "Recherche de la dernière version sur GitHub…", "Cezanne Control %s est la dernière version",
  "Version %s installée", "Pas encore vérifié", "Dernière vérification : %s", "GitHub injoignable", "La version %s est disponible",
  "%s disponible", "Installer",
  "Pièces, chauffages, préréglages, Wi-Fi et compte Tuya sont conservés.", "Téléchargement de %s", "Vérification du fichier…",
  "N’éteignez pas et ne débranchez pas le panneau",
  "Les chauffages gardent leurs réglages. Pendant l’installation, l’écran peut être instable jusqu’à 10 secondes.",
  "Rien n’est écrit tant que le fichier ne correspond pas à sa somme de contrôle.", "Installation de Cezanne Control %s…",
  "Si la nouvelle version ne démarre pas et ne se reconnecte pas, le panneau revient seul à la précédente.",
  "Installation de %s", "L’écran peut scintiller ou trembler jusqu’à 10 secondes. C’est normal : ne touchez pas et ne débranchez pas le panneau.",
  "La version %s n’a pas pu être installée", "La connexion a été coupée à %d %%.", "Le fichier ne correspondait pas à sa somme de contrôle.",
  "Le panneau n’a pas pu écrire la mise à jour.", "Rien n’a changé : le panneau utilise toujours %s.", "Fermer",
  "La version %s n’a pas démarré correctement",
  "Elle a redémarré avant de se reconnecter au Wi-Fi ; le panneau est revenu seul à %s. Vos réglages n’ont pas été touchés.",
  "Démarrage de Cezanne Control %s", "Vérification de la connexion…", "Mis à jour : Cezanne Control %s",
  "Installé %s · démarré et reconnecté", "Vos réglages ont été conservés. Ce message n’apparaît qu’une fois.",
  "aujourd’hui à %02d:%02d", "OK"};
inline const ULang &U() { return fr ? UFR : UEN; }
inline const char *roomName(const Room &r) {
  int k = roomIndex(cfg, r.id);
  return k < 0 ? "" : roomLabel(cfg.rooms[k].name, fr);
}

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

// Busy indicator: a quarter ring turning once every 0.9 s (redrawn by the platform while it shows).
void spinner(float cx, float cy, float size, uint32_t now) {
  float a0 = (float)(now % 900) * 360.0f / 900.0f - 90;
  arc(cx, cy, size * 8.5f / 24, size * 1.8f / 24, a0, 100, C_LABEL);
}
void icon(const Icon &ic, float x, float y, uint32_t c) {
  int x0 = (int)lroundf(x), y0 = (int)lroundf(y);
  const uint8_t *a = ic.a;
  for (int j = 0; j < ic.h; j++)
    for (int i = 0; i < ic.w; i++, a++)
      if (*a) blend(x0 + i, y0 + j, c, *a);
}

// ---------------- text ----------------
// Decodes one character; malformed input (e.g. a Latin-1 SSID from a scan) gives '?' and never
// steps over the terminating NUL.
uint32_t utf8(const char *&s) {
  uint8_t c = *s++;
  if (c < 0x80) return c;
  int k = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
  uint32_t v = c & (0x3F >> k);
  for (int i = 0; i < k; i++) {
    if (((uint8_t)*s & 0xC0) != 0x80) return '?';
    v = (v << 6) | (*s++ & 0x3F);
  }
  return k == 0 || k == 3 ? '?' : v;  // the fonts have no 4-byte characters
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
inline bool live(const Room &r) { return r.linked && r.valid && r.online; }

// Command feedback. A panel action that sends commands asks for the "sent" tick (dial / ±: once the finger
// has stopped for SEND_TICK_MS, when the panel actually sends the temperature); then the linked room shows
// a spinner and UPDATING… until the heater's next reply (double chime), or until WAIT_TIMEOUT_MS (silent).
enum Sound : uint8_t { SND_SENT = 1, SND_CONFIRMED = 2 };
uint8_t soundReq = 0;  // platform plays and clears
const uint32_t SEND_TICK_MS = 700, WAIT_TIMEOUT_MS = 30000;
bool waiting = false, tempTick = false;
uint32_t waitSince = 0, tempAt = 0;
bool waitingShown() { return waiting && !tempTick; }
uint32_t colourOf(const Room &r) { return live(r) && r.on ? C_ORANGE : C_OFF; }
const char *stateOf(const Room &r) {
  if (!r.linked) return L().notLinked;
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
  if (!r.linked) snprintf(b, n, "--");  // no heater: no target to show
  else if (dialOff(r)) snprintf(b, n, "%s", L().off);
  else { char t[16]; deg(t, r.target); snprintf(b, n, "%s", t); }
  return b;
}
inline bool roomWaiting(const Room &r) { return r.linked && waitingShown(); }
const char *dialState(const Room &r) { return roomWaiting(r) ? L().updating : dialOff(r) ? "" : stateOf(r); }

// Copies s into out, cut with "…" so it fits maxW px; returns the width drawn.
float fitText(const Font &f, const char *s, float maxW, char *out, size_t n) {
  copyUtf8(out, s, n);
  if (textW(f, out) <= maxW) return textW(f, out);
  size_t len = strlen(out);
  char t[96];
  while (len > 0) {
    do len--; while (len > 0 && ((unsigned char)out[len] & 0xC0) == 0x80);
    out[len] = 0;
    snprintf(t, sizeof t, "%s…", out);
    if (textW(f, t) <= maxW) break;
  }
  copyUtf8(out, len ? t : "…", n);
  return textW(f, out);
}

// ---------------- actions (optimistic: the panel shows the change at once) ----------------
void update(uint32_t now) {
  if (tempTick && !holdTemp && now - tempAt >= SEND_TICK_MS) { tempTick = false; soundReq |= SND_SENT; waitSince = now; dirty = true; }
  if (waiting && !tempTick && now - waitSince > WAIT_TIMEOUT_MS) { waiting = false; dirty = true; }
}
void issue(Cmd c, bool dial = false) {
  c.id = ++cmdIssued;
  if (onCommand) onCommand(c);
  waiting = true;
  if (dial) { tempTick = true; tempAt = env.now; }
  else { tempTick = false; soundReq |= SND_SENT; waitSince = env.now; }
}
void manual() { if (away) { away = false; awayChanged = true; } dirty = true; }  // any manual change ends Away
inline bool heaterLive(int k) { return heaters[k].s.valid && heaters[k].s.online; }
inline bool inRoom(int k, const Room &r) { return cfg.devs[k].room && cfg.devs[k].room == r.id; }
// Room display from its heaters: the first online one in Settings order, else the first.
void deriveRoom(Room &r) {
  int lead = -1;
  for (int k = 0; k < nheaters; k++) if (inRoom(k, r) && (lead < 0 || (!heaterLive(lead) && heaterLive(k)))) lead = k;
  r.linked = lead >= 0;
  if (lead < 0) { r.valid = r.online = r.on = r.targetKnown = false; r.mode = HMode::Unknown; r.modeDp[0] = 0; return; }
  const Heater &h = heaters[lead];
  r.valid = h.s.valid; r.online = h.s.online; r.on = h.s.on; r.mode = h.s.mode; r.target = h.s.target;
  r.targetKnown = h.targetKnown;
  strncpy(r.modeDp, h.s.modeDp, sizeof r.modeDp - 1); r.modeDp[sizeof r.modeDp - 1] = 0;
}
void deriveRooms() { for (int i = 0; i < nrooms; i++) deriveRoom(rooms[i]); dirty = true; }

// One heater (commands carry its id). A room action calls these for each of its heaters in turn.
void setOnH(int k, bool on) { issue(forDev(cmdBool("switch", on), cfg.devs[k].id)); heaters[k].s.on = on; }
void setModeH(int k, const char *dp) {  // the new mode's target is unknown until the heater reports it
  Heater &h = heaters[k];
  issue(forDev(cmdStr("mode", dp), cfg.devs[k].id));
  h.s.mode = modeFromDp(dp);
  strncpy(h.s.modeDp, dp, sizeof h.s.modeDp - 1); h.s.modeDp[sizeof h.s.modeDp - 1] = 0;
  h.targetKnown = false;
}
// temp_set always travels in its own command, after the mode (a mode change resets the target).
void setTempH(int k, int t10) { issue(forDev(cmdInt("temp_set", t10), cfg.devs[k].id)); heaters[k].s.target = t10 / 10.0f; heaters[k].targetKnown = true; }
const char *connText(CloudStatus c) {
  return c == CS_OK ? L().tuyaOk : c == CS_ERROR ? L().tuyaErr : c == CS_STARTING ? L().tuyaStarting : L().tuyaNone;
}
// Preset = mode, then the preset temperature of the heater's room (its own, else the default; Anti-freeze:
// mode only, fixed 7 °C).
void presetHeater(int k, HMode m) {
  Heater &h = heaters[k];
  if (!h.s.on) setOnH(k, true);
  setModeH(k, dpFromMode(m));
  if (m == HMode::Comfort) setTempH(k, roomPreset(cfg, cfg.devs[k].room, P_COMFORT));
  else if (m == HMode::Eco) setTempH(k, roomPreset(cfg, cfg.devs[k].room, P_ECO));
  else if (m == HMode::AntiFreeze) { h.s.target = 7.0f; h.targetKnown = true; }  // fixed by the heater
}
void presetRoom(Room &r, HMode m) {
  if (!live(r)) return;
  manual();
  for (int k = 0; k < nheaters; k++) if (inRoom(k, r) && heaterLive(k)) presetHeater(k, m);
  deriveRoom(r);
}
void preset(HMode m) { presetRoom(rooms[sel], m); }
void allPreset(HMode m) { for (int i = 0; i < nrooms; i++) presetRoom(rooms[i], m); }
void powerRoom(Room &r, bool on) {
  for (int k = 0; k < nheaters; k++) if (inRoom(k, r) && heaterLive(k)) setOnH(k, on);
  deriveRoom(r);
}
void togglePower() { Room &r = rooms[sel]; if (!live(r)) return; manual(); powerRoom(r, !r.on); }
void allOff() { for (int i = 0; i < nrooms; i++) if (live(rooms[i])) { manual(); powerRoom(rooms[i], false); } }
void setTarget(float t) {
  Room &r = rooms[sel];
  float lo, hi;
  if (!live(r) || !r.targetKnown || !targetRange(r.mode, lo, hi)) return;
  t = roundf(t * 2) / 2;
  t = t < lo ? lo : t > hi ? hi : t;
  if (t == r.target) return;
  manual();
  for (int k = 0; k < nheaters; k++) {
    float l2, h2;
    if (!inRoom(k, r) || !heaterLive(k) || !targetRange(heaters[k].s.mode, l2, h2)) continue;
    heaters[k].s.target = t;
    issue(forDev(cmdInt("temp_set", tempDp(t)), cfg.devs[k].id), true);
  }
  deriveRoom(r);
}
void step(float d) { setTarget(rooms[sel].target + d); }
// Away: every heater in a room goes to Eco at the Away preset (switched on if needed); Away again restores
// each heater's switch and mode from before, and Eco's own target when it was in Eco (the only case known).
void toggleAway() {
  bool any = false;
  for (int k = 0; k < nheaters; k++) if (cfg.devs[k].room && heaterLive(k)) any = true;
  if (!any) return;
  for (int k = 0; k < nheaters; k++) {
    if (!cfg.devs[k].room || !heaterLive(k)) continue;
    Heater &h = heaters[k];
    if (!away) {
      h.awaySaved = true;
      h.awayOn = h.s.on;
      const char *cur = h.s.modeDp[0] ? h.s.modeDp : dpFromMode(h.s.mode);
      strncpy(h.awayDp, cur ? cur : "", sizeof h.awayDp - 1); h.awayDp[sizeof h.awayDp - 1] = 0;
      h.awayT = h.s.mode == HMode::Eco && h.targetKnown ? h.s.target : 0;
      if (!h.s.on) setOnH(k, true);
      setModeH(k, dpFromMode(HMode::Eco));
      setTempH(k, cfg.preset[P_AWAY]);
    } else if (h.awaySaved) {  // a heater added during Away has nothing to restore
      if (!strcmp(h.awayDp, dpFromMode(HMode::Eco))) { if (h.awayT > 0) setTempH(k, tempDp(h.awayT)); }
      else if (h.awayDp[0]) setModeH(k, h.awayDp);
      if (!h.awayOn) setOnH(k, false);
      h.awaySaved = false;
    }
  }
  away = !away;
  awayChanged = true;
  deriveRooms();
}
// Away memory for NVS: one "id|on|dp|target x10" per heater saved at Away on.
std::string encodeAway() {
  std::string v;
  for (int k = 0; k < nheaters; k++) {
    const Heater &h = heaters[k];
    if (!h.awaySaved) continue;
    if (!v.empty()) v += '\n';
    v += std::string(h.id) + "|" + (h.awayOn ? "1" : "0") + "|" + h.awayDp + "|" + std::to_string((int)lroundf(h.awayT * 10));
  }
  return v;
}
void decodeAway(const char *v) {
  for (const char *p = v ? v : ""; *p;) {
    const char *eol = strchr(p, '\n');
    std::string line(p, eol ? (size_t)(eol - p) : strlen(p));
    size_t a = line.find('|'), b = line.find('|', a + 1), c = line.find('|', b + 1);
    if (a != std::string::npos && b != std::string::npos && c != std::string::npos) {
      int k = devIndex(cfg, line.substr(0, a).c_str());
      if (k >= 0 && k < nheaters) {
        Heater &h = heaters[k];
        h.awaySaved = true; h.awayOn = line[a + 1] == '1';
        copyStr(h.awayDp, line.substr(b + 1, c - b - 1).c_str(), sizeof h.awayDp);
        h.awayT = atoi(line.c_str() + c + 1) / 10.0f;
      }
    }
    if (!eol) break;
    p = eol + 1;
  }
}
// Heater states from the cloud, matched by id. Ignored while a panel command is still on its way (it
// would show the old value); a change made elsewhere (app, heater buttons) while Away is on ends Away.
// A new heater name from the Tuya account is kept in Settings.
void applyDevices(const DevPoll *p, int n) {
  if (n <= 0 || p[0].s.cmdDone < cmdIssued) return;
  bool any = false, anyOk = false;
  for (int i = 0; i < n; i++) {
    int k = devIndex(cfg, p[i].id);
    if (k < 0 || k >= nheaters) continue;
    any = true;
    Heater &h = heaters[k];
    const HeaterState &s = p[i].s;
    h.s = s;
    if (s.valid) h.targetKnown = true;
    if (s.valid && s.online) anyOk = true;
    if (p[i].name[0] && strcmp(cfg.devs[k].name, p[i].name)) { copyUtf8(cfg.devs[k].name, p[i].name, DEV_NAME); settingsChanged = true; }
    if (away && cfg.devs[k].room && s.valid && s.online && (!s.on || s.mode != HMode::Eco)) { away = false; awayChanged = true; }
  }
  if (!any) return;
  if (waiting) {  // the heaters' first word after the panel's commands
    if (!tempTick && anyOk) soundReq |= SND_CONFIRMED;
    waiting = tempTick = false;
  }
  deriveRooms();
}

// Rebuilds rooms[] and heaters[] from cfg (after load or any Settings change). Heater state stays with its
// heater id; a heater new to the list asks for a poll; Away ends when no heater is left in a room.
void syncRooms() {
  Heater oldH[MAX_DEVS];
  int oldNh = nheaters;
  memcpy(oldH, heaters, sizeof oldH);
  bool added = false;
  nheaters = cfg.nd;
  for (int k = 0; k < nheaters; k++) {
    Heater h{};
    copyStr(h.id, cfg.devs[k].id, DEV_ID);
    bool found = false;
    for (int j = 0; j < oldNh; j++) if (!strcmp(oldH[j].id, h.id)) { h = oldH[j]; found = true; break; }
    if (!found) added = true;
    heaters[k] = h;
  }
  Room old[MAX_ROOMS];
  int oldN = nrooms;
  memcpy(old, rooms, sizeof old);
  uint8_t selId = oldN ? old[sel].id : 0;
  nrooms = cfg.n;
  for (int i = 0; i < nrooms; i++) {
    Room r = {cfg.rooms[i].id, false, 21.0f, false, HMode::Unknown, false, false, false, 0, false, ""};
    for (int j = 0; j < oldN; j++) if (old[j].id == r.id) { r = old[j]; break; }
    deriveRoom(r);
    rooms[i] = r;
  }
  if (added && oldN) pollRequested = true;
  if (away) {
    bool any = false;
    for (int k = 0; k < nheaters; k++) if (cfg.devs[k].room) any = true;
    if (!any) { away = false; awayChanged = true; }
  }
  sel = 0;
  for (int i = 0; i < nrooms; i++) if (rooms[i].id == selId) sel = i;
  dirty = true;
}

const char *const MO_EN[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sept", "Oct", "Nov", "Dec"};
const char *const MO_FR[12] = {"Janv", "Févr", "Mars", "Avr", "Mai", "Juin", "Juil", "Août", "Sept", "Oct", "Nov", "Déc"};
void dateTime(char *b) {
  static const char *wdEn[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *wdFr[] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
  if (!env.timeValid) { b[0] = 0; return; }
  const struct tm &t = env.t;
  sprintf(b, "%s, %d %s %02d:%02d", (fr ? wdFr : wdEn)[t.tm_wday], t.tm_mday, (fr ? MO_FR : MO_EN)[t.tm_mon], t.tm_hour, t.tm_min);
}

struct Rect { float x, y, w, h; bool in(int px, int py, float m = 0) const { return px >= x - m && px < x + w + m && py >= y - m && py < y + h + m; } };

// Settings › Tuya account (NVS tuDc / tuId / tuSec; the platform saves on accountChanged).
TuyaAccount acct = {DC_DEFAULT, "", ""};
bool accountChanged = false;
Rect rSetup = {0, 0, 0, 0};  // Main without an account: "Set up account"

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

Rect rPill, rPreset[3], rRetry, rWifiSet, rWx;  // rWx: Main weather chip (w 0 = none)
float minusCX, plusCX;
const Rect rLogo = {12, 3, 160, 44};
const Rect rBack = {12, 3, 44, 44};

float listMax() { float m = nrooms * CARD_H + (nrooms - 1) * CARD_GAP - (BODY_BOT - BODY_TOP); return m > 0 ? m : 0; }

// ---------------- header ----------------
float weatherChip(float right);  // Main header: weather symbol + temperature (ui_weather.h)
void header(bool wifiOk) {
  icon(I_logoArc26, 12, 12, C_ORANGE);
  icon(I_logoFlame26, 12, 12, C_TEXT);
  float x = text(F_B16, 46, midBase(HDR_CY, 16), "Cezanne", C_TEXT, 0.32f);
  text(F_R16, x + 5, midBase(HDR_CY, 16), "Control", C_CONTROL, 0.32f);
  char dt[40];
  dateTime(dt);
  float dx = 438 - textW(F_R15, dt);
  text(F_R15, dx, midBase(HDR_CY, 15), dt, C_TEXT);
  rWx = {0, 0, 0, 0};
  if (wifiOk && place.name[0]) weatherChip(dx - 10);
  if (wifiOk) icon(I_wifi20, 448, 15, C_GREEN);
  else { icon(I_wifiArcs20, 448, 15, C_LABEL); icon(I_slash20, 448, 15, C_ORANGE); }
  hline(12, 468, 50, C_LINE);
}

// ---------------- main screen ----------------
float para(const Font &f, float size, float x, float top, float w, const char *s, uint32_t c, bool draw, bool center);
void filledPill(float x, float y, float w, float h, const Font &f, float size, const char *s);
// No Tuya keys yet: a card instead of the rooms, with a button to Settings › Tuya account.
void drawSetupCard() {
  float y = BODY_TOP + 4, x = 26;
  float bottom = para(F_R13, 13, x, y + 40, 428, U().setupBody, C_TEXT, false, false) + 12 + 44 + 14;
  rrect(12, y, 456, bottom - y, 10, true, C_CARD);
  circle(x + 4, y + 23, 4, true, C_ORANGE);
  text(F_M15, x + 16, midBase(y + 23, 15), U().setupTitle, C_ORANGE);
  float by = para(F_R13, 13, x, y + 40, 428, U().setupBody, C_TEXT, true, false) + 12;
  float bw = 40 + textW(F_M14, U().setup);
  filledPill(454 - bw, by, bw, 44, F_M14, 14, U().setup);
  rSetup = {454 - bw, by, bw, 44};
}
void drawMain() {
  if (listScroll > listMax()) listScroll = listMax();  // the room list may have shrunk
  header(true);
  rSetup = {0, 0, 0, 0};
  if (!accountReady(acct)) { drawSetupCard(); return; }
  char b[64], b2[16];
  // room list (clipped to the list viewport)
  clipY0 = (int)BODY_TOP; clipY1 = (int)BODY_BOT;
  for (int i = 0; i < nrooms; i++) {
    const Room &r = rooms[i];
    float y = BODY_TOP + i * (CARD_H + CARD_GAP) - listScroll;
    if (y > BODY_BOT || y + CARD_H < BODY_TOP) continue;
    rrect(LIST_X, y, CARD_W, CARD_H, 10, true, i == sel ? C_CARDSEL : C_CARD);
    float x = LIST_X + 12;
    char nm[64];
    fitText(F_R13, roomName(r), CARD_W - 12 - 12 - 15 - 6, nm, sizeof nm);
    text(F_R13, x, y + 16.5f + 0.3715f * 13, nm, C_TEXT);
    if (roomWaiting(r)) spinner(LIST_X + CARD_W - 12 - 7.5f, y + 9 + 7.5f, 15, env.now);
    else if (!live(r) || !r.on) icon(I_pow15, LIST_X + CARD_W - 12 - 15, y + 9, C_LABEL);
    else icon(I_flame15, LIST_X + CARD_W - 12 - 15, y + 9, C_ORANGE);
    if (r.linked) deg(b, r.sensor ? r.current : r.target); else snprintf(b, sizeof b, "--");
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
  char nm[64];
  fitText(F_M20, roomName(r), 260, nm, sizeof nm);
  textC(F_M20, 20, SEC_CX, BODY_TOP + lineH(20) / 2, nm, C_TEXT);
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
  text(F_M50, SEC_CX - textW(F_M50, b) / 2, top + (1.0f - 1.121f) / 2 * 50 + 0.932f * 50, b, live(r) && r.on && r.targetKnown && !roomWaiting(r) ? C_WHITE : C_LABEL);  // grey: asked for, not confirmed
  float t2 = top + 50 + 2 + 4;
  const char *st = dialState(r);
  if (roomWaiting(r)) {  // spinner + UPDATING…, centred as one line
    float tw = textW(F_R14, st, 1.4f), x0 = SEC_CX - (14 + 6 + tw) / 2;
    spinner(x0 + 7, t2 + lineH(14) / 2, 14, env.now);
    text(F_R14, x0 + 20, topBase(t2, 14), st, C_LABEL, 1.4f);
  } else text(F_R14, SEC_CX - textW(F_R14, st, 1.4f) / 2, topBase(t2, 14), st, C_LABEL, 1.4f);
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

// ---------------- settings screens ----------------
struct SLang {
  const char *roomsN, *addRoom, *newRoom, *tuyaCloud, *test, *testing, *okStatus, *perRoom, *noRoom, *heaterFallback;
  const char *away;
  const char *connected, *connecting, *scan, *scanning, *password, *cancel, *connect, *current, *secured, *open, *couldnt;
  const char *device, *screenL, *firmware, *heaters, *source, *restart, *restarting, *roomNameT, *ok, *space;
  const char *notConnected, *scanFailed;
  const char *grpHome, *grpPanel, *grpSystem, *devices, *oneHeater, *withoutRoom;
  const char *nHeaters, *noHeaters, *addHeater, *addTitle, *addHint, *looking, *listFailed, *noneOnAccount, *add, *added;
  const char *roomH, *removeHeater, *roleHeater, *online, *tryAgain;
  const char *defaultPresets, *perRoomP, *defaultsHint1, *defaultsHint2, *tagDefault, *tagOwn, *useDefault, *useOwn;
  const char *fromDefault, *defaultIs, *hintDefault1, *hintDefault2, *hintOwn1, *hintOwn2, *sharedHint;
  const char *timeZone, *tzDst, *tzNoDst, *tzHint1, *tzHint2, *tzRegion[5];
};
const SLang SEN = {"%d rooms", "Add room", "Room %d", "Tuya cloud", "Test", "Testing…", "Connected · %s",
  "HEATERS", "No room", "Heater",
  "Away",
  "Connected · signal strong", "Connecting…", "Scan", "Scanning…", "Password for %s", "Cancel", "Connect", "Connected",
  "Secured", "Open", "Couldn't connect to %s",
  "Device", "Screen", "Firmware", "Heaters", "Source", "Restart panel", "Restarting…", "Room name", "OK", "space",
  "Not connected", "Scan failed",
  "HOME", "PANEL", "CONNECTION AND SYSTEM", "Devices", "1 heater", "%s · %d without room",
  "%d heaters", "No heater", "Add heater", "Add a heater", "Heaters on your Tuya account. Add one, then choose its room.",
  "Looking for heaters…", "Couldn't reach the Tuya cloud", "No heater on this Tuya account", "Add", "Added",
  "ROOM", "Remove heater", "Follows its room's target and mode. A room's heaters are set one after another.", "Online", "Try again",
  "DEFAULT PRESETS", "PER ROOM", "Used by every room without its own presets.", "Anti-freeze is fixed at 7.0° by the heaters.",
  "DEFAULT", "OWN", "Default presets", "Own presets", "Default: %s", "Default is %s",
  "%s follows the default presets.", "Change them on the previous page.",
  "Comfort and Eco for %s only.", "Choosing a preset sends these values to each of its heaters.",
  "Away and Anti-freeze are the same for every room.",
  "Time zone", "summer time switches automatically", "no summer time",
  "The panel clock comes from internet time servers and follows this zone.", "The weather place does not change it.",
  {"EUROPE", "AMERICAS", "AFRICA AND MIDDLE EAST", "ASIA AND OCEANIA", "OTHER"}};
const SLang SFR = {"%d pièces", "Ajouter une pièce", "Pièce %d", "Cloud Tuya", "Tester", "Test en cours…",
  "Connecté · %s", "CHAUFFAGES", "Aucune pièce", "Chauffage",
  "Absent",
  "Connecté · signal fort", "Connexion…", "Chercher", "Recherche…", "Mot de passe pour %s", "Annuler", "Connecter", "Connecté",
  "Sécurisé", "Ouvert", "Connexion impossible à %s",
  "Appareil", "Écran", "Logiciel", "Chauffages", "Code source", "Redémarrer", "Redémarrage…", "Nom de la pièce", "OK", "espace",
  "Non connecté", "Échec de la recherche",
  "MAISON", "PANNEAU", "CONNEXION ET SYSTÈME", "Appareils", "1 chauffage", "%s · %d sans pièce",
  "%d chauffages", "Aucun chauffage", "Ajouter un chauffage", "Ajouter un chauffage", "Chauffages de votre compte Tuya. Ajoutez-en un, puis choisissez sa pièce.",
  "Recherche des chauffages…", "Cloud Tuya injoignable", "Aucun chauffage sur ce compte Tuya", "Ajouter", "Ajouté",
  "PIÈCE", "Retirer le chauffage", "Suit la consigne et le mode de sa pièce. Les chauffages d’une pièce sont réglés l’un après l’autre.", "En ligne", "Réessayer",
  "PRÉRÉGLAGES PAR DÉFAUT", "PAR PIÈCE", "Utilisés par chaque pièce sans préréglages propres.", "Le hors-gel est fixé à 7,0° par les chauffages.",
  "DÉFAUT", "PROPRES", "Par défaut", "Propres", "Par défaut : %s", "Par défaut : %s",
  "%s suit les préréglages par défaut.", "Modifiez-les sur la page précédente.",
  "Confort et Éco pour %s seulement.", "Choisir un préréglage envoie ces valeurs à chacun de ses chauffages.",
  "Absent et Hors-gel sont les mêmes pour toutes les pièces.",
  "Fuseau horaire", "heure d’été automatique", "pas d’heure d’été",
  "L’horloge du panneau vient de serveurs de temps sur internet et suit ce fuseau.", "Le lieu de la météo ne la change pas.",
  {"EUROPE", "AMÉRIQUES", "AFRIQUE ET MOYEN-ORIENT", "ASIE ET OCÉANIE", "AUTRE"}};
inline const SLang &S() { return fr ? SFR : SEN; }

struct WLang {
  const char *weather, *now, *feels, *humidity, *wind, *today, *updated, *credit, *aqi;
  const char *level[6], *kind[5], *day[7];
  const char *change, *searchPlace, *noPlaceFound, *searching, *searchFailed, *hint1, *hint2, *unit, *notSet, *noPlace;
  const char *choosePlace, *openSettings, *loading, *loadFailed;
};
const WLang WEN = {"Weather", "Now", "Feels like", "Humidity", "Wind", "Today", "Updated %s", "Data: Open-Meteo.com · Copernicus CAMS", "AQI",
  {"Good", "Fair", "Moderate", "Poor", "Very poor", "Extremely poor"}, {"Clear", "Partly cloudy", "Cloudy", "Rain", "Snow"},
  {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
  "Change", "Search a place", "No place found for \"%s\"", "Searching…", "Couldn't reach Open-Meteo",
  "Type the full name of a city or town (Saint-Etienne, not St Etienne).", "Places and forecasts come from Open-Meteo.com.",
  "Temperature unit", "Not set", "No place yet", "Choose the place for the forecast in Settings.", "Weather settings",
  "Loading the forecast…", "Couldn't reach Open-Meteo. Trying again in a few minutes."};
const WLang WFR = {"Météo", "Maintenant", "Ressenti", "Humidité", "Vent", "Aujourd’hui", "Mis à jour %s",
  "Données : Open-Meteo.com · Copernicus CAMS", "IQA",
  {"Bon", "Moyen", "Dégradé", "Mauvais", "Très mauvais", "Extrêmement mauvais"}, {"Ensoleillé", "Éclaircies", "Couvert", "Pluie", "Neige"},
  {"Dimanche", "Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi"},
  "Changer", "Chercher un lieu", "Aucun lieu trouvé pour \"%s\"", "Recherche…", "Open-Meteo injoignable",
  "Tapez le nom complet de la ville (Saint-Etienne, pas St Etienne).", "Lieux et prévisions viennent d’Open-Meteo.com.",
  "Unité de température", "Non défini", "Aucun lieu", "Choisissez le lieu des prévisions dans les Paramètres.", "Paramètres météo",
  "Chargement des prévisions…", "Open-Meteo injoignable. Nouvel essai dans quelques minutes."};
inline const WLang &WX() { return fr ? WFR : WEN; }

// Touch areas registered while a settings screen or the keyboard is drawn (taps act on release).
enum Act : uint8_t { A_NONE, A_BACK, A_LANG, A_OPEN, A_ROOM_EDIT, A_ROOM_DEL, A_ROOM_ADD, A_TEST, A_DEV_OPEN, A_DEV_ROOM, A_DEV_DEL, A_DEV_ADD, A_ADD_PICK,
  A_PRESET_MINUS, A_PRESET_PLUS, A_PRE_ROOM, A_PRE_SRC, A_ROOM_PRE_MINUS, A_ROOM_PRE_PLUS, A_TZ, A_RESTART,
  A_KB_KEY, A_KB_SHIFT, A_KB_PAGE, A_KB_SPACE, A_KB_BKSP, A_KB_OK, A_KB_CANCEL, A_KB_SHOW, A_WIFI_SCAN, A_WIFI_NET,
  A_WX_CHANGE, A_WX_PICK, A_WX_UNIT, A_TUYA_EDIT, A_TUYA_DC_OPEN, A_DC,
  A_UPD_CHECK, A_UPD_INSTALL, A_UPD_CANCEL, A_UPD_RETRY, A_UPD_CLOSE, A_UPD_OK };
struct Hit { Rect r; uint8_t act; int arg; };
Hit hits[64];
int nhits = 0;
void addHit(float x, float y, float w, float h, int act, int arg = 0) {
  float y0 = y < clipY0 ? clipY0 : y, y1 = y + h > clipY1 ? clipY1 : y + h;  // only the visible part
  if (y1 <= y0 || nhits >= 64) return;
  hits[nhits++] = {{x, y0, w, y1 - y0}, (uint8_t)act, arg};
}
const Rect *hitRect(int act, int arg = 0) {
  for (int i = 0; i < nhits; i++) if (hits[i].act == act && hits[i].arg == arg) return &hits[i].r;
  return nullptr;
}
int hitAt(int x, int y, int &arg) {
  for (int i = nhits - 1; i >= 0; i--) if (hits[i].r.in(x, y, 2)) { arg = hits[i].arg; return hits[i].act; }
  return A_NONE;
}

Keyboard kb;
bool kbOpen = false;
enum KbFor : uint8_t { KB_ROOM, KB_PASS, KB_PLACE, KB_TUYA_ID, KB_TUYA_SEC };
KbFor kbFor = KB_ROOM;
uint8_t kbRoom = 0;
bool testRequested = false, restartRequested = false;
// Settings › Devices: the heater page shows cfg.devs[devSel]; Add heater asks the platform for the account's
// heaters (addRequested), which answers with accountList().
int devSel = 0;
bool addRequested = false;
enum AddState : uint8_t { AD_IDLE, AD_LOADING, AD_DONE, AD_FAILED };
AddState addState = AD_IDLE;
Found found[MAX_DEVS];
int nfound = 0;
void accountList(const Found *f, int n) {  // n < 0: the cloud could not be reached
  if (n < 0) { addState = AD_FAILED; nfound = 0; }
  else { nfound = n > MAX_DEVS ? MAX_DEVS : n; for (int i = 0; i < nfound; i++) found[i] = f[i]; addState = AD_DONE; }
  dirty = true;
}
const char *FW_VERSION = "1.6";
float pane = 0, paneMax = 0;  // scroll of the current settings sub-screen


// Settings › About › firmware updates. The platform checks GitHub (updCheckRequested), downloads and installs
// (updInstallRequested / updCancelRequested) and answers with the update*() calls below.
enum UpdState : uint8_t { U_IDLE, U_CHECKING, U_AVAILABLE, U_DOWNLOADING, U_VERIFYING, U_INSTALLING, U_RESTARTING, U_CONFIRMING, U_DONE,
                          U_FAILED, U_WENT_BACK };
enum UpdFail : uint8_t { UF_NONE, UF_CONNECTION, UF_CHECKSUM, UF_WRITE };
struct UpdUi {
  UpdState st = U_IDLE;
  Release rel = {};            // the latest release (or, after a boot on a new version, the installed one)
  bool newer = false, checked = false, checkFailed = false;
  time_t checkedAt = 0, installedAt = 0;
  int pct = 0;
  UpdFail fail = UF_NONE;
};
UpdUi upd;
bool updCheckRequested = false, updInstallRequested = false, updCancelRequested = false;
inline bool updBusy() { return upd.st == U_DOWNLOADING || upd.st == U_VERIFYING || upd.st == U_INSTALLING || upd.st == U_RESTARTING; }
// Install phases, in order: download into memory, checksum, write to flash.
enum UpdPhase : uint8_t { UP_DOWNLOAD, UP_VERIFY, UP_INSTALL };

void updateChecked(const Release *r, time_t at) {  // r null: GitHub could not be read
  upd.checkFailed = !r;
  if (r) { upd.rel = *r; upd.newer = versionNewer(r->version, FW_VERSION); upd.checked = true; upd.checkedAt = at; }
  if (upd.st == U_CHECKING || upd.st == U_IDLE || upd.st == U_AVAILABLE) upd.st = upd.newer ? U_AVAILABLE : U_IDLE;
  dirty = true;
}
void updateProgress(int pct, UpdPhase ph) {
  if (upd.st != U_DOWNLOADING && upd.st != U_VERIFYING && upd.st != U_INSTALLING) return;
  UpdState st = ph == UP_INSTALL ? U_INSTALLING : ph == UP_VERIFY ? U_VERIFYING : U_DOWNLOADING;
  if (st < upd.st) return;  // a late report of an earlier phase
  upd.pct = pct; upd.st = st; dirty = true;
}
void updateFailed(UpdFail f, int pct) { upd.fail = f; upd.pct = pct; upd.st = U_FAILED; dirty = true; }
void updateRestarting() { upd.st = U_RESTARTING; dirty = true; }
// At boot, after an install: About shows the outcome once (rel = the version installed, its notes).
void updateBoot(OtaBoot o, const Release &rel, time_t installedAt) {
  if (o == OB_NONE) return;
  upd.rel = rel; upd.installedAt = installedAt;
  upd.st = o == OB_UPDATED ? U_CONFIRMING : U_WENT_BACK;
  screen = S_ABOUT; pane = 0; dirty = true;
}
void updateConfirmed() { if (upd.st == U_CONFIRMING) { upd.st = U_DONE; dirty = true; } }


const float PANE_TOP = 51;

void outlinedPill(float x, float y, float w, float h, const Font &f, float size, const char *s, bool enabled) {
  rrect(x, y, w, h, h / 2, false, 0, 1.5f, C_BORDER);
  textC(f, size, x + w / 2, y + h / 2, s, enabled ? C_TEXT : C_OFF);
}

float paneBegin();
void paneEnd(float contentBottom);
void subHeader(const char *title, bool back = true) {
  circle(34, HDR_CY, 22, false, 0, 1.5f, back ? C_BORDER : C_LINE);
  icon(I_back20, 24, 15, back ? C_TEXT : C_OFF);
  text(F_B16, 66, midBase(HDR_CY, 16), title, C_TEXT, 0.32f);
  hline(12, 468, 50, C_LINE);
  if (back) addHit(12, 3, 44, 44, A_BACK);
}

// Wrapped paragraph in width w from `top`; returns the y below it. Drawn only when draw is true (else measured).
float para(const Font &f, float size, float x, float top, float w, const char *s, uint32_t c, bool draw = true, bool center = false) {
  const float lh = size * 1.45f;
  float y = top;
  char line[200];
  const char *p = s;
  while (*p == ' ') p++;
  while (*p) {
    int ln = 0;
    const char *q = p;
    while (*q) {
      const char *e = q;
      while (*e && *e != ' ') e++;
      int wl = (int)(e - q);
      if (ln + 1 + wl >= (int)sizeof line) break;
      char trial[200];
      memcpy(trial, line, ln);
      int tl = ln;
      if (tl) trial[tl++] = ' ';
      memcpy(trial + tl, q, wl); tl += wl; trial[tl] = 0;
      if (ln && textW(f, trial) > w) break;
      memcpy(line, trial, tl + 1); ln = tl;
      q = e;
      while (*q == ' ') q++;
    }
    if (!ln) break;
    if (draw) text(f, center ? x + (w - textW(f, line)) / 2 : x, topBase(y + (lh - lineH(size)) / 2, size), line, c);
    y += lh;
    p = q;
  }
  return y;
}

void filledPill(float x, float y, float w, float h, const Font &f, float size, const char *s) {
  rrect(x, y, w, h, h / 2, true, C_TEXT);
  textC(f, size, x + w / 2, y + h / 2, s, C_BG);
}

void presetSummary(char *b, size_t n) {
  char c[16], e[16];
  deg(c, cfg.preset[P_COMFORT] / 10.0f); deg(e, cfg.preset[P_ECO] / 10.0f);
  snprintf(b, n, "%s · %s", c, e);
}

void heatersText(char *b, size_t n, int count) { if (count == 1) snprintf(b, n, "%s", S().oneHeater); else snprintf(b, n, S().nHeaters, count); }

// Value shown on a Settings row; true = a problem (orange). dot: status dot colour, 0 = none.
bool settingsValue(Screen s, char *b, size_t n, uint32_t &dot) {
  dot = 0;
  b[0] = 0;
  switch (s) {
    case S_ROOMS: snprintf(b, n, S().roomsN, nrooms); return false;
    case S_HEATER:
      if (cloudStatus == CS_ERROR || cloudStatus == CS_NONE) { snprintf(b, n, "%s", connText(cloudStatus)); dot = C_ORANGE; return true; }
      dot = cloudStatus == CS_OK ? C_GREEN : C_LABEL;
      if (!cfg.nd) { snprintf(b, n, "%s", S().noHeaters); return true; }
      {
        char h[32]; int free = 0;
        for (int k = 0; k < cfg.nd; k++) if (!cfg.devs[k].room) free++;
        heatersText(h, sizeof h, cfg.nd);
        if (free) { snprintf(b, n, S().withoutRoom, h, free); return true; }
        snprintf(b, n, "%s", h); return false;
      }
    case S_PRESETS: presetSummary(b, n); return false;
    case S_LANG: snprintf(b, n, "%s", fr ? "Français" : "English"); return false;
    case S_TZ: {  // first city and the current offset: "Paris · UTC+1"
      const Zone &z = ZONES[tzSel];
      const char *names = fr ? z.fr : z.en, *dot = strstr(names, " · ");
      char o[16];
      offsetText(utcOffsetAt(z.posix, env.utc), o, sizeof o);
      snprintf(b, n, "%.*s · %s", dot ? (int)(dot - names) : (int)strlen(names), names, o);
      return false;
    }
    case S_WEATHER:
      if (!place.name[0]) { snprintf(b, n, "%s", WX().notSet); return false; }
      snprintf(b, n, "%s · %s", place.name, unitF ? "°F" : "°C"); return false;
    case S_WIFI:
      if (!env.wifiConnected) { snprintf(b, n, "%s", S().notConnected); dot = C_ORANGE; return true; }
      snprintf(b, n, "%s", env.ssid ? env.ssid : ""); dot = C_GREEN; return false;
    case S_TUYA:
      if (!accountReady(acct)) { snprintf(b, n, "%s", U().notSet); dot = C_ORANGE; return true; }
      snprintf(b, n, "%s", fr ? DCS[acct.dc].fr : DCS[acct.dc].en);
      dot = cloudStatus == CS_OK ? C_GREEN : cloudStatus == CS_ERROR ? C_ORANGE : C_LABEL;
      return false;
    case S_ABOUT:
      if (upd.newer) { snprintf(b, n, U().availShort, upd.rel.version); dot = C_TEXT; return false; }
      snprintf(b, n, "%s", FW_VERSION); return false;
    default: return false;
  }
}

// Settings list (canvas "Settings"): three groups, most used first; each row shows its value, problems in orange.
void drawSettingsList() {
  subHeader(L().settings);
  struct Row { Screen to; const Icon *ic; const char *lab; };
  const Row home[3] = {{S_ROOMS, &I_setRooms20, L().roomsS}, {S_HEATER, &I_setPlug20, S().devices}, {S_PRESETS, &I_setSliders20, L().presets}};
  const Row panel[3] = {{S_LANG, &I_setGlobe20, L().language}, {S_TZ, &I_setClock20, S().timeZone}, {S_WEATHER, &I_setWx20, WX().weather}};
  const Row sys[3] = {{S_WIFI, &I_setWifi20, L().wifi}, {S_TUYA, &I_setKey20, U().tuya}, {S_ABOUT, &I_setInfo20, L().about}};
  const struct { const char *title; const Row *rows; int n; } groups[3] = {
    {S().grpHome, home, 3}, {S().grpPanel, panel, 3}, {S().grpSystem, sys, 3}};
  const float ROW = 43;  // 9 rows: the list scrolls a little
  float y = paneBegin() - 4;
  char v[64], fit[64];
  for (auto &g : groups) {
    text(F_M12, 16, topBase(y + 6, 12), g.title, C_LABEL, 0.96f);
    float top = y + 24;
    rrect(12, top, 456, ROW * g.n, 10, true, C_CARD);
    for (int i = 0; i < g.n; i++, top += ROW) {
      const Row &r = g.rows[i];
      float cy = top + ROW / 2;
      if (i) hline(12, 468, top, C_LINE);
      icon(*r.ic, 26, cy - 10, C_LABEL);
      float lx = text(F_R15, 58, midBase(cy, 15), r.lab, C_TEXT);
      uint32_t dot;
      bool warn = settingsValue(r.to, v, sizeof v, dot);
      float room = 430 - (lx + 12) - (dot ? 16 : 0);
      float vw = fitText(F_R13, v, room, fit, sizeof fit);
      text(F_R13, 430 - vw, midBase(cy, 13), fit, warn ? C_ORANGE : C_LABEL);
      if (dot) circle(430 - vw - 10, cy, 4, true, dot);
      icon(I_chev16, 442, cy - 8, C_LABEL);
      addHit(12, top, 456, ROW, A_OPEN, r.to);
    }
    y = top + 4;
  }
  paneEnd(y);
}

// Settings › Language: one row per language, the current one marked.
void drawLanguage() {
  subHeader(L().language);
  const char *opt[2] = {"English", "Français"};
  for (int k = 0; k < 2; k++) {
    float top = 59 + 58 * k, cy = top + 26;
    bool on = (k == 1) == fr;
    rrect(12, top, 456, 52, 10, true, C_CARD);
    text(F_R15, 26, midBase(cy, 15), opt[k], C_TEXT);
    circle(444, cy, 10, false, 0, 1.5f, on ? C_TEXT : C_BORDER);
    if (on) circle(444, cy, 5, true, C_TEXT);
    addHit(12, top, 456, 52, A_LANG, k);
  }
}

// Settings › Time zone: the time in the chosen zone, then the zones by region (cities, current offset, radio).
float sectionLabel(float y, const char *s);
float paneBegin();
void paneEnd(float contentBottom);
void drawTimeZone() {
  subHeader(S().timeZone);
  float y = paneBegin();
  const Zone &cur = ZONES[tzSel];
  char b[64], o[16];
  rrect(12, y, 456, 60, 10, true, C_CARD);
  dateTime(b);
  text(F_R17, 26, midBase(y + 21, 17), b[0] ? b : "--:--", C_TEXT);
  offsetText(utcOffsetAt(cur.posix, env.utc), o, sizeof o);
  snprintf(b, sizeof b, "%s · %s", o, zoneHasDst(tzSel) ? S().tzDst : S().tzNoDst);
  text(F_R12, 26, midBase(y + 42, 12), b, C_LABEL);
  y += 60 + 12;
  char fit[96];
  for (int i = 0; i < NZONES;) {
    int r = ZONES[i].region, n = 0;
    while (i + n < NZONES && ZONES[i + n].region == r) n++;
    y = sectionLabel(y, S().tzRegion[r]);
    rrect(12, y, 456, 48 * n, 10, true, C_CARD);
    for (int k = 0; k < n; k++, i++, y += 48) {
      float cy = y + 24;
      bool on = i == tzSel;
      if (k) hline(12, 468, (int)y, C_LINE);
      offsetText(utcOffsetAt(ZONES[i].posix, env.utc), o, sizeof o);
      float ow = textW(F_R13, o);
      text(F_R13, 424 - ow, midBase(cy, 13), o, C_LABEL);
      fitText(F_R15, fr ? ZONES[i].fr : ZONES[i].en, 424 - ow - 12 - 26, fit, sizeof fit);
      text(F_R15, 26, midBase(cy, 15), fit, C_TEXT);
      circle(444, cy, 10, false, 0, 1.5f, on ? C_TEXT : C_BORDER);
      if (on) circle(444, cy, 5, true, C_TEXT);
      addHit(12, y, 456, 48, A_TZ, i);
    }
    y += 12;
  }
  text(F_R12, 14, topBase(y, 12), S().tzHint1, C_LABEL); y += lineH(12) + 2;
  text(F_R12, 14, topBase(y, 12), S().tzHint2, C_LABEL); y += lineH(12);
  paneEnd(y);
}

// Sub-screen content scrolls: draw at y - pane, clipped below the header; returns the drawing origin.
float paneBegin() { clipY0 = (int)PANE_TOP; clipY1 = H; return 59 - pane; }
void paneEnd(float contentBottom) {
  float m = contentBottom + pane + 8 - H;
  paneMax = m > 0 ? m : 0;
  if (pane > paneMax) pane = paneMax;
  clipY0 = 0; clipY1 = H;
}

void drawRooms() {
  subHeader(L().roomsS);
  float y = paneBegin();
  char fit[64];
  for (int i = 0; i < cfg.n; i++, y += 58) {
    float cy = y + 26;
    rrect(12, y, 456, 52, 10, true, C_CARD);
    icon(I_rooms18, 26, cy - 9, C_LABEL);
    rrect(52, cy - 20, 360, 40, 8, true, C_BG, 1.5f, C_LINE);
    fitText(F_R15, roomLabel(cfg.rooms[i].name, fr), 336, fit, sizeof fit);
    text(F_R15, 63, midBase(cy, 15), fit, C_TEXT);
    addHit(52, cy - 20, 360, 40, A_ROOM_EDIT, i);
    bool canDel = cfg.n > 1;
    icon(I_trash18, 433, cy - 9, canDel ? C_LABEL : C_OFF);
    if (canDel) addHit(420, cy - 22, 44, 44, A_ROOM_DEL, i);
  }
  bool full = cfg.n >= MAX_ROOMS;
  rrect(12, y, 456, 44, 10, false, 0, 1.5f, C_BORDER);
  float tw = textW(F_R14, S().addRoom), x0 = 240 - (tw + 24) / 2;
  icon(I_plus16, x0, y + 14, full ? C_OFF : C_TEXT);
  text(F_R14, x0 + 24, midBase(y + 22, 14), S().addRoom, full ? C_OFF : C_TEXT);
  if (!full) addHit(12, y, 456, 44, A_ROOM_ADD);
  paneEnd(y + 44);
}

const char *heaterName(int k) { return cfg.devs[k].name[0] ? cfg.devs[k].name : S().heaterFallback; }
const char *roomNameById(uint8_t id) {
  for (int i = 0; i < nrooms; i++) if (rooms[i].id == id) return roomName(rooms[i]);
  return S().noRoom;
}
// Short state of one heater: "Comfort · 21.0°", "OFFLINE", "OFF", "…".
void heaterLine(int k, char *b, size_t n) {
  const HeaterState &h = heaters[k].s;
  if (!h.valid) { snprintf(b, n, "…"); return; }
  if (!h.online) { snprintf(b, n, "%s", L().offline); return; }
  if (!h.on) { snprintf(b, n, "%s", L().off); return; }
  const char *m = h.mode == HMode::Comfort ? L().comfort : h.mode == HMode::Eco ? L().eco
                : h.mode == HMode::AntiFreeze ? L().antiFreeze : h.mode == HMode::Programme ? L().mProg : L().on;
  char t[16]; deg(t, h.target);
  snprintf(b, n, "%s · %s", m, t);
}

// Settings › Devices: Tuya cloud status + Test, the added heaters (room, online), Add heater.
void drawHeater() {
  subHeader(L().heater);
  float y = paneBegin();
  float cy = y + 30;
  rrect(12, y, 456, 60, 10, true, C_CARD);
  bool none = cloudStatus == CS_NONE, running = env.test == T_RUNNING;
  bool bad = !none && !running && (env.test == T_FAIL || cloudStatus == CS_ERROR || cloudStatus == CS_STARTING);
  char st[80], h[32];
  heatersText(h, sizeof h, cfg.nd);
  if (none) snprintf(st, sizeof st, "%s", L().tuyaNone);
  else if (running) snprintf(st, sizeof st, "%s", S().testing);
  else if (bad) snprintf(st, sizeof st, "%s", cloudStatus == CS_STARTING && env.test != T_FAIL ? L().tuyaStarting : L().tuyaErr);
  else snprintf(st, sizeof st, S().okStatus, h);
  circle(31, cy, 5, true, none ? C_OFF : (running || bad) ? C_ORANGE : C_GREEN);
  text(F_R15, 48, midBase(cy - 9, 15), S().tuyaCloud, C_TEXT);
  text(F_R12, 48, midBase(cy + 10, 12), st, C_LABEL);
  bool canTest = !none && !running;
  float bw = 28 + textW(F_R13, S().test);
  outlinedPill(462 - bw, cy - 20, bw, 40, F_R13, 13, S().test, canTest);
  if (canTest) addHit(462 - bw, cy - 20, bw, 40, A_TEST);
  y += 60 + 6 + 8;
  text(F_M12, 14, topBase(y, 12), S().perRoom, C_LABEL, 0.96f);
  y += lineH(12) + 2 + 6;
  char fit[64], line[48];
  for (int k = 0; k < cfg.nd; k++, y += 62) {
    float rcy = y + 28;
    rrect(12, y, 456, 56, 10, true, C_CARD);
    icon(I_setFlame20, 26, rcy - 10, heaterLive(k) && heaters[k].s.on ? C_ORANGE : C_LABEL);
    uint8_t room = cfg.devs[k].room;
    const char *rn = room ? roomNameById(room) : S().noRoom;
    float rw = fitText(F_R13, rn, 150, line, sizeof line);
    text(F_R13, 430 - rw, midBase(rcy, 13), line, room ? C_TEXT : C_ORANGE);
    fitText(F_R15, heaterName(k), 430 - rw - 12 - 58, fit, sizeof fit);
    text(F_R15, 58, midBase(rcy - 9, 15), fit, C_TEXT);
    char hl[48]; heaterLine(k, hl, sizeof hl);
    text(F_R12, 58, midBase(rcy + 10, 12), hl, C_LABEL);
    icon(I_chev16, 442, rcy - 8, C_LABEL);
    addHit(12, y, 456, 56, A_DEV_OPEN, k);
  }
  bool full = cfg.nd >= MAX_DEVS;
  rrect(12, y, 456, 44, 10, false, 0, 1.5f, C_BORDER);
  float tw = textW(F_R14, S().addHeater), x0 = 240 - (tw + 24) / 2;
  icon(I_plus16, x0, y + 14, full ? C_OFF : C_TEXT);
  text(F_R14, x0 + 24, midBase(y + 22, 14), S().addHeater, full ? C_OFF : C_TEXT);
  if (!full) addHit(12, y, 456, 44, A_DEV_ADD);
  paneEnd(y + 44);
}

// Settings › Devices › a heater: its state, its room (or none), Remove.
void drawDevice() {
  if (devSel < 0 || devSel >= cfg.nd) { subHeader(L().heater); return; }
  char fit[64];
  fitText(F_B16, heaterName(devSel), 380, fit, sizeof fit);
  subHeader(fit);
  float y = paneBegin();
  float cy = y + 30;
  rrect(12, y, 456, 60, 10, true, C_CARD);
  icon(I_setFlame20, 26, cy - 10, heaterLive(devSel) && heaters[devSel].s.on ? C_ORANGE : C_LABEL);
  char hl[48]; heaterLine(devSel, hl, sizeof hl);
  text(F_R15, 58, midBase(cy, 15), hl, C_TEXT);
  if (heaterLive(devSel)) {
    float w = textW(F_R12, S().online);
    text(F_R12, 458 - w, midBase(cy, 12), S().online, C_GREEN);
    circle(458 - w - 9, cy, 3.5f, true, C_GREEN);
  }
  y += 60 + 8;
  text(F_M12, 14, topBase(y, 12), S().roomH, C_LABEL, 0.96f);
  y += lineH(12) + 2 + 6;
  const float cw = 225, ch = 44;
  int n = nrooms + 1;
  for (int i = 0; i < n; i++) {
    uint8_t id = i < nrooms ? rooms[i].id : 0;
    const char *lab = i < nrooms ? roomName(rooms[i]) : S().noRoom;
    float x = 12 + (i % 2) * (cw + 6), top = y + (i / 2) * (ch + 6);
    bool on = cfg.devs[devSel].room == id;
    if (on) rrect(x, top, cw, ch, 10, true, C_TEXT);
    else rrect(x, top, cw, ch, 10, true, C_CARD, 1.5f, C_LINE);
    fitText(F_R14, lab, cw - 24, fit, sizeof fit);
    text(F_R14, x + 12, midBase(top + ch / 2, 14), fit, on ? C_BG : C_TEXT);
    addHit(x, top, cw, ch, A_DEV_ROOM, id);
  }
  y += ((n + 1) / 2) * (ch + 6) + 2;
  // the hint on up to two lines
  const char *hint = S().roleHeater;
  const char *dot = strstr(hint, ". ");
  if (dot) {
    char l1[96]; size_t len = (size_t)(dot - hint) + 1; if (len >= sizeof l1) len = sizeof l1 - 1;
    memcpy(l1, hint, len); l1[len] = 0;
    text(F_R12, 14, topBase(y, 12), l1, C_LABEL);
    text(F_R12, 14, topBase(y + lineH(12) + 2, 12), dot + 2, C_LABEL);
    y += 2 * lineH(12) + 2;
  } else { text(F_R12, 14, topBase(y, 12), hint, C_LABEL); y += lineH(12); }
  y += 10;
  float bw = 32 + textW(F_R13, S().removeHeater);
  rrect(12, y, bw, 44, 22, false, 0, 1.5f, C_BORDER);
  textC(F_R13, 13, 12 + bw / 2, y + 22, S().removeHeater, 0xf87171);
  addHit(12, y, bw, 44, A_DEV_DEL);
  paneEnd(y + 44);
}

// Settings › Devices › Add heater: the heaters of the Tuya account, Add on each one not added yet.
void drawAddHeater() {
  subHeader(S().addTitle);
  float y = paneBegin();
  text(F_R13, 14, topBase(y, 13), S().addHint, C_LABEL);
  y += lineH(13) + 10;
  if (addState == AD_LOADING || addState == AD_IDLE) {
    spinner(26, y + 12, 16, env.now);
    text(F_R14, 46, midBase(y + 12, 14), S().looking, C_LABEL);
    paneEnd(y + 24);
    return;
  }
  if (addState == AD_FAILED || nfound == 0) {
    text(F_R14, 14, midBase(y + 12, 14), addState == AD_FAILED ? S().listFailed : S().noneOnAccount, addState == AD_FAILED ? C_ORANGE : C_LABEL);
    y += 34;
    float bw = 32 + textW(F_R13, S().tryAgain);
    outlinedPill(12, y, bw, 44, F_R13, 13, S().tryAgain, true);
    addHit(12, y, bw, 44, A_DEV_ADD);
    paneEnd(y + 44);
    return;
  }
  char fit[64];
  for (int i = 0; i < nfound; i++, y += 62) {
    float rcy = y + 28;
    bool have = devIndex(cfg, found[i].id) >= 0, full = cfg.nd >= MAX_DEVS;
    rrect(12, y, 456, 56, 10, true, C_CARD);
    icon(I_setFlame20, 26, rcy - 10, C_LABEL);
    const char *lab = have ? S().added : S().add;
    float bw = 28 + textW(F_R13, lab);
    if (bw < 84) bw = 84;
    fitText(F_R15, found[i].name[0] ? found[i].name : S().heaterFallback, 462 - bw - 12 - 58, fit, sizeof fit);
    text(F_R15, 58, midBase(rcy - 9, 15), fit, C_TEXT);
    text(F_R12, 58, midBase(rcy + 10, 12), found[i].online ? S().online : L().offline, found[i].online ? C_GREEN : C_LABEL);
    outlinedPill(462 - bw, rcy - 20, bw, 40, F_R13, 13, lab, !have && !full);
    if (!have && !full) addHit(462 - bw, rcy - 20, bw, 40, A_ADD_PICK, i);
  }
  paneEnd(y - 6);
}

uint8_t preRoom = 0;  // room shown on S_ROOMPRE

// One preset row: label (and a second line), then − value + when adjustable, else the value in grey.
void presetRow(float y, float h, const char *lab, const char *sub, int value10, bool adjustable, int actMinus, int actPlus, int kind) {
  float cy = y + h / 2;
  char b[16];
  if (sub) { text(F_R15, 26, midBase(cy - 9, 15), lab, C_TEXT); text(F_R12, 26, midBase(cy + 10, 12), sub, C_LABEL); }
  else text(F_R15, 26, midBase(cy, 15), lab, C_TEXT);
  deg(b, value10 / 10.0f);
  if (!adjustable) { textC(F_M22, 22, 370, cy, b, C_LABEL); return; }
  circle(302, cy, 22, false, 0, 1.5f, C_BORDER);
  textC(F_R26, 22, 302, cy, "−", C_TEXT);
  textC(F_M22, 22, 370, cy, b, C_TEXT);
  circle(438, cy, 22, false, 0, 1.5f, C_BORDER);
  textC(F_R26, 22, 438, cy, "+", C_TEXT);
  addHit(280, cy - 22, 44, 44, actMinus, kind);
  addHit(416, cy - 22, 44, 44, actPlus, kind);
}
float sectionLabel(float y, const char *s) {
  text(F_M12, 14, topBase(y, 12), s, C_LABEL, 0.96f);
  return y + lineH(12) + 2 + 6;
}

// Settings › Preset temperatures: the default presets, then each room on the defaults or its own.
void drawPresets() {
  subHeader(L().presets);
  float y = sectionLabel(paneBegin() + 4, S().defaultPresets);
  struct { const char *lab; PresetKind kind; } rows[3] = {{L().comfort, P_COMFORT}, {L().eco, P_ECO}, {S().away, P_AWAY}};
  rrect(12, y, 456, 3 * 52, 10, true, C_CARD);
  for (int i = 0; i < 3; i++) {
    if (i) hline(12, 468, (int)(y + i * 52), C_LINE);
    presetRow(y + i * 52, 52, rows[i].lab, nullptr, cfg.preset[rows[i].kind], true, A_PRESET_MINUS, A_PRESET_PLUS, rows[i].kind);
  }
  y += 3 * 52 + 6;
  text(F_R12, 14, topBase(y, 12), S().defaultsHint1, C_LABEL); y += lineH(12) + 2;
  text(F_R12, 14, topBase(y, 12), S().defaultsHint2, C_LABEL); y += lineH(12) + 12;
  y = sectionLabel(y, S().perRoomP);
  rrect(12, y, 456, nrooms * 48, 10, true, C_CARD);
  char c[16], e[16], v[40], nm[64];
  for (int i = 0; i < nrooms; i++, y += 48) {
    uint8_t id = rooms[i].id;
    bool own = hasOwnPresets(cfg, id);
    float cy = y + 24;
    if (i) hline(12, 468, (int)y, C_LINE);
    deg(c, roomPreset(cfg, id, P_COMFORT) / 10.0f); deg(e, roomPreset(cfg, id, P_ECO) / 10.0f);
    snprintf(v, sizeof v, "%s · %s", c, e);
    float vw = textW(F_R13, v);
    text(F_R13, 430 - vw, midBase(cy, 13), v, own ? C_TEXT : C_LABEL);
    const char *tag = own ? S().tagOwn : S().tagDefault;
    float tw = textW(F_R11, tag, 0.44f) + 16, tx = 430 - vw - 10 - tw;
    rrect(tx, cy - 10, tw, 20, 10, true, own ? C_TEXT : 0x33353d);
    text(F_R11, tx + 8, midBase(cy, 11), tag, own ? C_BG : C_LABEL, 0.44f);
    fitText(F_R15, roomName(rooms[i]), tx - 12 - 26, nm, sizeof nm);
    text(F_R15, 26, midBase(cy, 15), nm, C_TEXT);
    icon(I_chev16, 442, cy - 8, C_LABEL);
    addHit(12, y, 456, 48, A_PRE_ROOM, id);
  }
  paneEnd(y);
}

// One room's presets: on the defaults (shown in grey) or its own Comfort and Eco.
void drawRoomPresets() {
  char title[96], fit[96];
  snprintf(title, sizeof title, "%s · %s", L().presets, roomNameById(preRoom));
  fitText(F_B16, title, 400, fit, sizeof fit);
  subHeader(fit);
  bool own = hasOwnPresets(cfg, preRoom);
  float y = paneBegin() + 4;
  rrect(12, y, 456, 44, 22, true, C_CARD);
  rrect(own ? 240 : 15, y + 3, 225, 38, 19, true, C_TEXT);
  textC(F_R14, 14, 127.5f, y + 22, S().useDefault, own ? C_LABEL : C_BG);
  textC(F_R14, 14, 352.5f, y + 22, S().useOwn, own ? C_BG : C_LABEL);
  addHit(12, y, 228, 44, A_PRE_SRC, 0);
  addHit(240, y, 228, 44, A_PRE_SRC, 1);
  y += 44 + 8;
  rrect(12, y, 456, 120, 10, true, C_CARD);
  hline(12, 468, (int)(y + 60), C_LINE);
  const char *labs[2] = {L().comfort, L().eco};
  char d[16], sub[48];
  for (int i = 0; i < 2; i++) {
    PresetKind k = (PresetKind)i;
    deg(d, cfg.preset[k] / 10.0f);
    snprintf(sub, sizeof sub, own ? S().defaultIs : S().fromDefault, d);
    presetRow(y + i * 60, 60, labs[i], sub, roomPreset(cfg, preRoom, k), own, A_ROOM_PRE_MINUS, A_ROOM_PRE_PLUS, k);
  }
  y += 120 + 10;
  char l1[128];
  snprintf(l1, sizeof l1, own ? S().hintOwn1 : S().hintDefault1, roomNameById(preRoom));
  text(F_R12, 14, topBase(y, 12), l1, C_LABEL); y += lineH(12) + 2;
  text(F_R12, 14, topBase(y, 12), own ? S().hintOwn2 : S().hintDefault2, C_LABEL); y += lineH(12) + 10;
  text(F_R12, 14, topBase(y, 12), S().sharedHint, C_LABEL); y += lineH(12);
  paneEnd(y);
}

// Settings › About: device, firmware, source, then the firmware updates card (canvas "Updates") and Restart.
void dayMonth(const char *isoDate, char *b, size_t n) {  // "2026-12-04" -> "4 Dec" / "4 Déc"
  int y = 0, m = 0, d = 0;
  if (sscanf(isoDate, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12) { b[0] = 0; return; }
  snprintf(b, n, "%d %s", d, (fr ? MO_FR : MO_EN)[m - 1]);
}
void whenText(time_t at, char *b, size_t n) {  // "today 16:52" / "4 Dec 16:52"
  struct tm t; localtime_r(&at, &t);
  if (t.tm_yday == env.t.tm_yday && t.tm_year == env.t.tm_year) { snprintf(b, n, U().today, t.tm_hour, t.tm_min); return; }
  snprintf(b, n, "%d %s %02d:%02d", t.tm_mday, (fr ? MO_FR : MO_EN)[t.tm_mon], t.tm_hour, t.tm_min);
}
float notesList(float y, bool draw) {
  for (int i = 0; i < upd.rel.nnotes; i++) {
    if (draw) circle(30, y + 13 * 1.45f / 2, 2, true, C_LABEL);
    y = para(F_R13, 13, 40, y, 414, upd.rel.notes[i], C_TEXT, draw);
  }
  return y;
}
// One state of the updates card, from its inner top; returns the inner bottom. Measured first (draw false).
float updCard(float y, bool draw) {
  char t[160], u[200], v[48];
  const float X = 26, W = 428;
  switch (upd.st) {
    case U_IDLE: {
      float bw = 32 + textW(F_R13, U().check), tw = W - bw - 12;
      snprintf(t, sizeof t, upd.checked && !upd.newer ? U().latest : U().installed, FW_VERSION);
      if (upd.checkFailed) snprintf(u, sizeof u, "%s", U().checkFailed);
      else if (upd.checked) { whenText(upd.checkedAt, v, sizeof v); snprintf(u, sizeof u, U().lastChecked, v); }
      else snprintf(u, sizeof u, "%s", U().never);
      float ty = para(F_R15, 15, X, y, tw, t, C_TEXT, false);
      float h = para(F_R12, 12, X, ty + 2, tw, u, C_LABEL, false) - y;
      if (h < 44) h = 44;
      if (draw) {
        float o = y + (h - (ty - y) - 2 - 12 * 1.45f) / 2;
        float ty2 = para(F_R15, 15, X, o, tw, t, C_TEXT);
        para(F_R12, 12, X, ty2 + 2, tw, u, upd.checkFailed ? C_ORANGE : C_LABEL);
        outlinedPill(454 - bw, y + (h - 44) / 2, bw, 44, F_R13, 13, U().check, true);
        addHit(454 - bw, y + (h - 44) / 2, bw, 44, A_UPD_CHECK);
      }
      return y + h;
    }
    case U_CHECKING:
      if (draw) { spinner(X + 9, y + 22, 18, env.now); text(F_R15, X + 30, midBase(y + 22, 15), U().checking, C_TEXT); }
      return y + 44;
    case U_AVAILABLE: {
      snprintf(t, sizeof t, U().available, upd.rel.version);
      sizeText(upd.rel.size, fr, u, sizeof u);
      dayMonth(upd.rel.date, v, sizeof v);
      if (v[0]) { strncat(u, " · ", sizeof u - strlen(u) - 1); strncat(u, v, sizeof u - strlen(u) - 1); }
      if (draw) {
        circle(X + 4, y + 11, 4, true, C_TEXT);
        float mw = textW(F_R12, u);
        text(F_R12, 454 - mw, midBase(y + 11, 12), u, C_LABEL);
        char fit[96]; fitText(F_M15, t, W - 16 - mw - 12, fit, sizeof fit);
        text(F_M15, X + 16, midBase(y + 11, 15), fit, C_TEXT);
      }
      y = notesList(y + 28, draw) + 6;
      float bw = 40 + textW(F_M14, U().install), tw = W - bw - 12;
      float kh = para(F_R12, 12, X, y, tw, U().kept, C_LABEL, false) - y, h = kh > 44 ? kh : 44;
      if (draw) {
        para(F_R12, 12, X, y + (h - kh) / 2, tw, U().kept, C_LABEL);
        filledPill(454 - bw, y + (h - 44) / 2, bw, 44, F_M14, 14, U().install);
        addHit(454 - bw, y + (h - 44) / 2, bw, 44, A_UPD_INSTALL);
      }
      return y + h;
    }
    case U_DOWNLOADING: case U_VERIFYING: case U_INSTALLING: {
      bool ver = upd.st != U_DOWNLOADING;  // past the download: no Cancel
      if (upd.st == U_VERIFYING) snprintf(t, sizeof t, "%s", U().verifying);
      else snprintf(t, sizeof t, upd.st == U_INSTALLING ? U().writing : U().downloading, upd.rel.version);
      snprintf(v, sizeof v, "%d %%", upd.pct);
      if (draw) {
        spinner(X + 7, y + 11, 15, env.now);
        text(F_R15, X + 24, midBase(y + 11, 15), t, C_TEXT);
        float pw = textW(F_M15, v);
        text(F_M15, 454 - pw, midBase(y + 11, 15), v, C_TEXT);
        rrect(X, y + 28, W, 8, 4, true, C_LINE);
        if (upd.pct > 0) rrect(X, y + 28, W * upd.pct / 100.0f, 8, 4, true, C_TEXT);
        rrect(X, y + 46, W, 42, 8, true, C_CARDSEL);
        icon(I_pow20, X + 12, y + 57, C_TEXT);
        text(F_M13, X + 42, midBase(y + 67, 13), U().noPower, C_TEXT);
      }
      y += 46 + 42 + 10;
      const char *hint = upd.st == U_INSTALLING ? U().writeHint : ver ? U().verHint : U().dlHint;
      float bw = 32 + textW(F_R13, S().cancel), tw = W - bw - 12;
      float kh = para(F_R12, 12, X, y, tw, hint, C_LABEL, false) - y, h = kh > 44 ? kh : 44;
      if (draw) {
        para(F_R12, 12, X, y + (h - kh) / 2, tw, hint, C_LABEL);
        outlinedPill(454 - bw, y + (h - 44) / 2, bw, 44, F_R13, 13, S().cancel, !ver);
        if (!ver) addHit(454 - bw, y + (h - 44) / 2, bw, 44, A_UPD_CANCEL);
      }
      return y + h;
    }
    case U_FAILED: case U_WENT_BACK: {
      bool back = upd.st == U_WENT_BACK;
      snprintf(t, sizeof t, back ? U().backTitle : U().failTitle, upd.rel.version);
      if (back) snprintf(u, sizeof u, U().backBody, FW_VERSION);
      else {
        char r[96];
        if (upd.fail == UF_CHECKSUM) snprintf(r, sizeof r, "%s", U().failSum);
        else if (upd.fail == UF_WRITE) snprintf(r, sizeof r, "%s", U().failWrite);
        else snprintf(r, sizeof r, U().failConn, upd.pct);
        char nc[96]; snprintf(nc, sizeof nc, U().nothingChanged, FW_VERSION);
        snprintf(u, sizeof u, "%s %s", r, nc);
      }
      if (draw) circle(X + 4, y + 11, 4, true, C_ORANGE);
      y = para(F_M15, 15, X + 16, y, W - 16, t, C_ORANGE, draw) + 4;
      y = para(F_R13, 13, X, y, W, u, C_TEXT, draw) + 8;
      if (draw) {
        const char *main = back ? U().ok : S().tryAgain;
        float bw = 40 + textW(F_M14, main);
        filledPill(454 - bw, y, bw, 44, F_M14, 14, main);
        addHit(454 - bw, y, bw, 44, back ? A_UPD_OK : A_UPD_RETRY);
        if (!back) {
          float cw = 32 + textW(F_R13, U().close);
          outlinedPill(454 - bw - 10 - cw, y, cw, 44, F_R13, 13, U().close, true);
          addHit(454 - bw - 10 - cw, y, cw, 44, A_UPD_CLOSE);
        }
      }
      return y + 44;
    }
    case U_CONFIRMING:
      snprintf(t, sizeof t, U().confirming, upd.rel.version);
      if (draw) {
        spinner(X + 9, y + 22, 18, env.now);
        text(F_R15, X + 30, midBase(y + 13, 15), t, C_TEXT);
        text(F_R12, X + 30, midBase(y + 33, 12), U().confirmSub, C_LABEL);
      }
      return y + 44;
    case U_DONE: {
      snprintf(t, sizeof t, U().doneTitle, upd.rel.version);
      whenText(upd.installedAt, v, sizeof v);
      snprintf(u, sizeof u, U().doneSub, v);
      if (draw) {
        circle(X + 16, y + 18, 16, true, C_GREEN);
        icon(I_check18, X + 7, y + 6, C_BG);
        text(F_M15, X + 44, midBase(y + 9, 15), t, C_TEXT);
        text(F_R12, X + 44, midBase(y + 28, 12), u, C_LABEL);
      }
      y = notesList(y + 46, draw) + 6;
      float bw = 44 + textW(F_M14, U().ok), tw = W - bw - 12;
      float kh = para(F_R12, 12, X, y, tw, U().doneKept, C_LABEL, false) - y, h = kh > 44 ? kh : 44;
      if (draw) {
        para(F_R12, 12, X, y + (h - kh) / 2, tw, U().doneKept, C_LABEL);
        filledPill(454 - bw, y + (h - 44) / 2, bw, 44, F_M14, 14, U().ok);
        addHit(454 - bw, y + (h - 44) / 2, bw, 44, A_UPD_OK);
      }
      return y + h;
    }
    default: return y;
  }
}

float sectionLabel(float y, const char *s);
void drawAbout() {
  bool busy = updBusy();
  subHeader(L().about, !busy);
  float y = paneBegin();
  char fw[40];
  snprintf(fw, sizeof fw, "Cezanne Control · %s", FW_VERSION);
  const char *dt[3] = {S().device, S().firmware, S().source};
  const char *dd[3] = {"Waveshare ESP32-S3-Touch-LCD-4B", fw, "github.com/sciobanu/CezanneControl"};
  const float RH = 37;
  rrect(12, y, 456, 8 + 3 * RH, 10, true, C_CARD);
  char fit[64];
  for (int i = 0; i < 3; i++) {
    float top = y + 4 + i * RH, cy = top + RH / 2;
    float lw = text(F_R13, 26, midBase(cy, 13), dt[i], C_LABEL) - 26;
    float vw = fitText(F_R14, dd[i], 428 - lw - 16, fit, sizeof fit);
    text(F_R14, 454 - vw, midBase(cy, 14), fit, C_TEXT);
    if (i < 2) hline(26, 454, (int)(top + RH), C_LINE);
  }
  y += 8 + 3 * RH + 10;
  y = sectionLabel(y, U().updates);
  float h = updCard(y + 12, false) - y + 12;
  rrect(12, y, 456, h, 10, true, C_CARD);
  updCard(y + 12, true);
  y += h + 10;
  const char *lab = restartRequested ? S().restarting : S().restart;
  float bw = 32 + 24 + textW(F_R13, lab);
  bool can = !restartRequested && !busy;
  rrect(12, y, bw, 44, 22, false, 0, 1.5f, C_BORDER);
  uint32_t c = can ? C_TEXT : C_OFF;
  icon(I_restart16, 28, y + 14, c);
  text(F_R13, 52, midBase(y + 22, 13), lab, c);
  if (can) addHit(12, y, bw, 44, A_RESTART);
  paneEnd(y + 44);
}

// Full screen while the new firmware is being started: no touch.
void drawRestartPage() {
  clear(0x111215);
  char t[96];
  snprintf(t, sizeof t, U().installing, upd.rel.version);
  spinner(240, 170, 28, env.now);
  textC(F_R17, 17, 240, 214, t, C_TEXT);
  float tw = textW(F_M13, U().noPower), pw = tw + 28 + 22, px = 240 - pw / 2;
  rrect(px, 238, pw, 36, 18, true, C_CARD);
  icon(I_pow16, px + 14, 248, C_TEXT);
  text(F_M13, px + 36, midBase(256, 13), U().noPower, C_TEXT);
  para(F_R12, 12, 60, 290, 360, U().restartSub, C_LABEL, true, true);
}

// Settings › Tuya account: status + Test, data centre, Access ID, Access Secret (masked), hints.
void drawTuya() {
  subHeader(U().tuya);
  float y = paneBegin();
  bool ready = accountReady(acct), running = env.test == T_RUNNING;
  bool bad = ready && !running && (env.test == T_FAIL || cloudStatus == CS_ERROR);
  char st[80], h[32], sub[96];
  heatersText(h, sizeof h, cfg.nd);
  const char *dcName = fr ? DCS[acct.dc].fr : DCS[acct.dc].en;
  if (!ready) snprintf(st, sizeof st, "%s", U().notSet);
  else if (running) snprintf(st, sizeof st, "%s", S().testing);
  else if (bad) snprintf(st, sizeof st, "%s", S().listFailed);
  else if (cloudStatus == CS_OK) snprintf(st, sizeof st, S().okStatus, h);
  else snprintf(st, sizeof st, "%s", L().tuyaStarting);
  if (ready) snprintf(sub, sizeof sub, "%s", dcName); else snprintf(sub, sizeof sub, "%s", U().notSetSub);
  float cy = y + 30;
  rrect(12, y, 456, 60, 10, true, C_CARD);
  uint32_t dot = !ready || bad ? C_ORANGE : running || cloudStatus != CS_OK ? C_LABEL : C_GREEN;
  circle(31, cy, 5, true, dot);
  text(F_R15, 48, midBase(cy - 9, 15), st, !ready || bad ? C_ORANGE : C_TEXT);
  char fit[96];
  fitText(F_R12, sub, 300, fit, sizeof fit);
  text(F_R12, 48, midBase(cy + 10, 12), fit, C_LABEL);
  bool canTest = ready && !running;
  float bw = 28 + textW(F_R13, S().test);
  outlinedPill(462 - bw, cy - 20, bw, 40, F_R13, 13, S().test, canTest);
  if (canTest) addHit(462 - bw, cy - 20, bw, 40, A_TEST);
  y += 60 + 8;
  char idm[64], sm[64];
  maskKey(acct.id, idm, sizeof idm); maskKey(acct.secret, sm, sizeof sm);
  struct { const char *lab, *val; int act, arg; } rows[3] = {
    {U().dc, dcName, A_TUYA_DC_OPEN, 0}, {U().accessId, idm[0] ? idm : U().tapToEnter, A_TUYA_EDIT, 0},
    {U().secret, sm[0] ? sm : U().tapToEnter, A_TUYA_EDIT, 1}};
  rrect(12, y, 456, 52 * 3, 10, true, C_CARD);
  for (int i = 0; i < 3; i++) {
    float top = y + 52 * i, rcy = top + 26;
    if (i) hline(12, 468, (int)top, C_LINE);
    text(F_R14, 26, midBase(rcy, 14), rows[i].lab, C_TEXT);
    bool empty = rows[i].val == U().tapToEnter;
    float vw = fitText(F_R14, rows[i].val, 230, fit, sizeof fit);
    text(F_R14, 430 - vw, midBase(rcy, 14), fit, empty ? C_LABEL : C_TEXT);
    icon(I_chev16, 442, rcy - 8, C_LABEL);
    addHit(12, top, 456, 52, rows[i].act, rows[i].arg);
  }
  y += 52 * 3 + 10;
  y = para(F_R12, 12, 14, y, 452, U().tuyaHint1, C_LABEL) + 6;
  y = para(F_R12, 12, 14, y, 452, U().tuyaHint2, C_LABEL);
  paneEnd(y);
}

// Settings › Tuya account › Data centre: where the Tuya cloud project lives.
void drawTuyaDc() {
  subHeader(U().dc);
  float y = paneBegin();
  rrect(12, y, 456, 46 * NDCS, 10, true, C_CARD);
  for (int i = 0; i < NDCS; i++, y += 46) {
    float cy = y + 23;
    bool on = i == acct.dc;
    if (i) hline(12, 468, (int)y, C_LINE);
    text(F_R15, 26, midBase(cy, 15), fr ? DCS[i].fr : DCS[i].en, C_TEXT);
    const char *host = DCS[i].host + 8;  // without https://
    float hw = textW(F_R12, host);
    text(F_R12, 424 - hw, midBase(cy, 12), host, C_LABEL);
    circle(444, cy, 10, false, 0, 1.5f, on ? C_TEXT : C_BORDER);
    if (on) circle(444, cy, 5, true, C_TEXT);
    addHit(12, y, 456, 46, A_DC, i);
  }
  paneEnd(y);
}

void drawWifi();  // Wi-Fi sub-screen (below)

// Keyboard overlay: Cancel / title / OK header, the text field, 3 key rows and a bottom row.
const float KB_FIELD_Y = 59, KB_ROW_Y = 119, KB_KEY_H = 56, KB_ROW_STEP = 62, KB_KEY_W = 42, KB_KEY_STEP = 46;
float kbKeyX(int row, int col) {
  int k = 0;
  while (k < 10 && KB_KEYS[kb.page][row][k]) k++;
  return 12 + (10 - k) * KB_KEY_STEP / 2 + col * KB_KEY_STEP;
}
bool kbCanOk() {
  if (kbFor == KB_TUYA_ID || kbFor == KB_TUYA_SEC) return keyValid(kb.buf);
  if (kbFor == KB_PLACE) return !blankName(kb.buf) && kb.chars() >= 2;
  return kbFor == KB_ROOM ? !blankName(kb.buf) : strlen(kb.buf) >= 8;
}
char kbTitle[80];
void drawKeyboard() {
  // header
  float cw = 28 + textW(F_R13, S().cancel);
  outlinedPill(12, 5, cw, 40, F_R13, 13, S().cancel, true);
  addHit(12, 5, cw, 40, A_KB_CANCEL);
  float ow = 36 + textW(F_M14, S().ok);
  bool ok = kbCanOk();
  rrect(468 - ow, 5, ow, 40, 20, true, ok ? C_TEXT : C_CARD);
  textC(F_M14, 14, 468 - ow / 2, 25, S().ok, ok ? C_BG : C_OFF);
  if (ok) addHit(468 - ow, 5, ow, 40, A_KB_OK);
  char fit[96];
  float tw = fitText(F_M15, kbTitle, 468 - ow - 12 - (12 + cw + 12), fit, sizeof fit);
  text(F_M15, 12 + cw + 12 + (468 - ow - 12 - (12 + cw + 12) - tw) / 2, midBase(HDR_CY, 15), fit, C_TEXT);
  hline(12, 468, 50, C_LINE);
  // field
  float fw = kb.password ? 456 - 52 : 456;
  rrect(12, KB_FIELD_Y, fw, 48, 8, true, C_BG, 1.5f, C_BORDER);
  char shown[200];
  kb.shown(shown, sizeof shown);
  const char *p = shown;
  while (*p && textW(F_R17, p) > fw - 34) { p++; while (((unsigned char)*p & 0xC0) == 0x80) p++; }  // keep the end visible
  float ex = text(F_R17, 24, midBase(KB_FIELD_Y + 24, 17), p, C_TEXT);
  rrect(ex + 2, KB_FIELD_Y + 12, 2, 24, 1, true, C_ORANGE);  // cursor
  if (kb.password) {
    rrect(468 - 44, KB_FIELD_Y + 2, 44, 44, 22, kb.show, C_CARDSEL, 1.5f, C_BORDER);
    icon(I_eye20, 468 - 32, KB_FIELD_Y + 14, kb.show ? C_TEXT : C_LABEL);
    addHit(468 - 44, KB_FIELD_Y + 2, 44, 44, A_KB_SHOW);
  }
  // character keys
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 10; c++) {
      const char *k = KB_KEYS[kb.page][r][c];
      if (!k) continue;
      float x = kbKeyX(r, c), y = KB_ROW_Y + r * KB_ROW_STEP;
      rrect(x, y, KB_KEY_W, KB_KEY_H, 8, true, C_CARD);
      textC(F_M20, 20, x + KB_KEY_W / 2, y + KB_KEY_H / 2, k, C_TEXT);
      addHit(x, y, KB_KEY_W, KB_KEY_H, A_KB_KEY, r * 10 + c);
    }
  // bottom row: shift, 123/abc, àé/abc, space, backspace
  float y = KB_ROW_Y + 3 * KB_ROW_STEP;
  bool up = kb.page == KB_UPPER;
  rrect(12, y, 64, KB_KEY_H, 8, true, up ? C_TEXT : C_CARD);
  icon(I_shift22, 12 + 21, y + 17, up ? C_BG : C_TEXT);
  if (up && !kb.shiftOnce) rrect(12 + 22, y + 44, 20, 2, 1, true, C_BG);  // caps lock mark
  addHit(12, y, 64, KB_KEY_H, A_KB_SHIFT);
  const char *pl = kb.page == KB_NUM ? "abc" : "123";
  rrect(80, y, 64, KB_KEY_H, 8, true, C_CARD);
  textC(F_M15, 15, 112, y + KB_KEY_H / 2, pl, C_TEXT);
  addHit(80, y, 64, KB_KEY_H, A_KB_PAGE, kb.page == KB_NUM ? KB_LOWER : KB_NUM);
  const char *al = kb.page == KB_ACC ? "abc" : "àé";
  rrect(148, y, 64, KB_KEY_H, 8, true, C_CARD);
  textC(F_M15, 15, 180, y + KB_KEY_H / 2, al, C_TEXT);
  addHit(148, y, 64, KB_KEY_H, A_KB_PAGE, kb.page == KB_ACC ? KB_LOWER : KB_ACC);
  rrect(216, y, 184, KB_KEY_H, 8, true, C_CARD);
  textC(F_R14, 14, 308, y + KB_KEY_H / 2, S().space, C_LABEL);
  addHit(216, y, 184, KB_KEY_H, A_KB_SPACE);
  rrect(404, y, 64, KB_KEY_H, 8, true, C_CARD);
  icon(I_bksp22, 404 + 21, y + 17, C_TEXT);
  addHit(404, y, 64, KB_KEY_H, A_KB_BKSP);
}

void openKeyboard(KbFor f, const char *title, const char *init, int maxChars) {
  kbFor = f;
  copyUtf8(kbTitle, title, sizeof kbTitle);
  kb.begin(init, maxChars, f == KB_PASS || f == KB_TUYA_SEC);
  kbOpen = true;
}

void wifiPicked(int i);   // Wi-Fi sub-screen (below)
void wifiPassword();      // keyboard OK on a password
void wxStartSearch();     // keyboard OK on a place name (ui_weather.h)
void wxPick(int i);       // a search result tapped

void act(int a, int arg) {
  switch (a) {
    case A_BACK:
      if (updBusy()) break;
      if ((screen == S_HEATER || screen == S_TUYA) && env.test != T_RUNNING) env.test = T_IDLE;  // a stale result would outlive a recovery
      if (screen == S_WEATHER) { search = SR_IDLE; nplaces = 0; }  // results are not kept
      screen = screen == SETTINGS || screen == WEATHER ? MAIN : screen == S_DEVICE || screen == S_ADD ? S_HEATER
             : screen == S_ROOMPRE ? S_PRESETS : screen == S_TUYA_DC ? S_TUYA : SETTINGS;
      pane = 0;
      break;
    case A_LANG: if (fr != (arg == 1)) { fr = arg == 1; langChanged = true; } break;
    case A_TZ: if (arg >= 0 && arg < NZONES && arg != tzSel) { tzSel = arg; tzChanged = true; } break;
    case A_OPEN: screen = (Screen)arg; pane = 0; break;
    case A_ROOM_EDIT:
      kbRoom = cfg.rooms[arg].id;
      openKeyboard(KB_ROOM, S().roomNameT, roomLabel(cfg.rooms[arg].name, fr), NAME_CHARS);
      break;
    case A_ROOM_DEL: if (removeRoom(cfg, cfg.rooms[arg].id)) { syncRooms(); settingsChanged = true; } break;
    case A_ROOM_ADD: {
      char n[32];
      snprintf(n, sizeof n, S().newRoom, cfg.n + 1);
      if (addRoom(cfg, n)) { syncRooms(); settingsChanged = true; }
      break;
    }
    case A_TEST: testRequested = true; break;
    case A_DEV_OPEN: devSel = arg; screen = S_DEVICE; pane = 0; break;
    case A_DEV_ROOM:
      if (devSel < cfg.nd) { setDevRoom(cfg, cfg.devs[devSel].id, (uint8_t)arg); syncRooms(); settingsChanged = true; }
      break;
    case A_DEV_DEL:
      if (devSel < cfg.nd) { removeDevice(cfg, cfg.devs[devSel].id); syncRooms(); settingsChanged = true; }
      screen = S_HEATER; pane = 0;
      break;
    case A_DEV_ADD:
      if (cfg.nd >= MAX_DEVS) break;
      screen = S_ADD; pane = 0; addState = AD_LOADING; nfound = 0; addRequested = true;
      break;
    case A_ADD_PICK:
      if (arg < nfound && addDevice(cfg, found[arg].id, found[arg].name)) {
        syncRooms(); settingsChanged = true; pollRequested = true;
        devSel = cfg.nd - 1; screen = S_DEVICE; pane = 0;
      }
      break;
    case A_PRESET_MINUS: bumpPreset(cfg, (PresetKind)arg, -5); settingsChanged = true; break;
    case A_PRESET_PLUS: bumpPreset(cfg, (PresetKind)arg, 5); settingsChanged = true; break;
    case A_PRE_ROOM: preRoom = (uint8_t)arg; screen = S_ROOMPRE; pane = 0; break;
    case A_PRE_SRC:
      if (hasOwnPresets(cfg, preRoom) != (arg == 1)) { setOwnPresets(cfg, preRoom, arg == 1); settingsChanged = true; }
      break;
    case A_ROOM_PRE_MINUS: if (bumpRoomPreset(cfg, preRoom, (PresetKind)arg, -5)) settingsChanged = true; break;
    case A_ROOM_PRE_PLUS: if (bumpRoomPreset(cfg, preRoom, (PresetKind)arg, 5)) settingsChanged = true; break;
    case A_RESTART: if (!updBusy()) restartRequested = true; break;
    case A_TUYA_EDIT:
      openKeyboard(arg ? KB_TUYA_SEC : KB_TUYA_ID, arg ? U().secret : U().accessId, "", (int)KEY_BYTES - 1);
      break;
    case A_TUYA_DC_OPEN: screen = S_TUYA_DC; pane = 0; break;
    case A_DC:
      if (arg >= 0 && arg < NDCS && arg != acct.dc) { acct.dc = arg; accountChanged = true; }
      screen = S_TUYA; pane = 0;
      break;
    case A_UPD_CHECK: upd.st = U_CHECKING; updCheckRequested = true; break;
    case A_UPD_INSTALL: case A_UPD_RETRY:
      upd.st = U_DOWNLOADING; upd.pct = 0; upd.fail = UF_NONE; updInstallRequested = true;
      break;
    case A_UPD_CANCEL: if (upd.st == U_DOWNLOADING) { updCancelRequested = true; upd.st = U_AVAILABLE; upd.pct = 0; } break;
    case A_UPD_CLOSE: upd.st = upd.newer ? U_AVAILABLE : U_IDLE; break;
    case A_UPD_OK:
      if (upd.st == U_DONE) { upd.st = U_IDLE; upd.newer = false; screen = MAIN; }
      else if (upd.st == U_WENT_BACK) upd.st = upd.newer ? U_AVAILABLE : U_IDLE;
      break;
    case A_KB_KEY: { const char *k = KB_KEYS[kb.page][arg / 10][arg % 10]; if (k) kb.type(k); break; }
    case A_KB_SHIFT: kb.shift(); break;
    case A_KB_PAGE: kb.setPage((KbPage)arg); break;
    case A_KB_SPACE: kb.space(); break;
    case A_KB_BKSP: kb.backspace(); break;
    case A_KB_SHOW: kb.show = !kb.show; break;
    case A_KB_CANCEL: kbOpen = false; break;
    case A_KB_OK:
      if (kbFor == KB_ROOM) { if (renameRoom(cfg, kbRoom, kb.buf)) settingsChanged = true; }
      else if (kbFor == KB_PLACE) wxStartSearch();
      else if (kbFor == KB_TUYA_ID) { copyTrim(acct.id, kb.buf, sizeof acct.id); accountChanged = true; }
      else if (kbFor == KB_TUYA_SEC) { copyTrim(acct.secret, kb.buf, sizeof acct.secret); accountChanged = true; }
      else wifiPassword();
      memset(kb.buf, 0, sizeof kb.buf);  // a typed key or password does not stay in memory
      kbOpen = false;
      break;
    case A_WIFI_SCAN: scanRequested = true; break;
    case A_WIFI_NET: wifiPicked(arg); break;
    case A_WX_CHANGE: openKeyboard(KB_PLACE, WX().searchPlace, "", 40); break;
    case A_WX_PICK: wxPick(arg); break;
    case A_WX_UNIT: if (unitF != (arg == 1)) { unitF = arg == 1; weatherChanged = true; } break;
    default: return;
  }
  dirty = true;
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

// ---------------- Wi-Fi screen ----------------
// connectRequested: the platform joins joinSsid / joinPass (and clears joinPass once it has it).
bool connectRequested = false;
char joinSsid[SSID_BYTES] = "", joinPass[PASS_BYTES] = "";

// The error line under the current network, or nullptr.
const char *wifiNotice(char *b, size_t n) {
  if (env.wifiPhase == WF_FAILED) { snprintf(b, n, S().couldnt, joinSsid); return b; }
  if (env.scan.failed) { snprintf(b, n, "%s", S().scanFailed); return b; }
  return nullptr;
}
void drawWifi() {
  subHeader(L().wifi);
  float y = paneBegin();
  bool connecting = env.wifiPhase == WF_CONNECTING, busy = connecting || env.scan.scanning;
  char fit[64], b[96];
  // current network
  float cy = y + 30;
  rrect(12, y, 456, 60, 10, true, C_CARD);
  bool online = env.wifiConnected && !connecting;
  if (online || connecting) icon(I_wifi20, 26, cy - 10, connecting ? C_LABEL : C_GREEN);
  else { icon(I_wifiArcs20, 26, cy - 10, C_LABEL); icon(I_slash20, 26, cy - 10, C_ORANGE); }
  const char *lab = env.scan.scanning ? S().scanning : S().scan;
  float bw = 28 + textW(F_R13, lab), bx = 462 - bw;
  outlinedPill(bx, cy - 20, bw, 40, F_R13, 13, lab, !busy);
  if (!busy) addHit(bx, cy - 20, bw, 40, A_WIFI_SCAN);
  fitText(F_R15, connecting ? joinSsid : (env.ssid ? env.ssid : ""), bx - 58 - 12, fit, sizeof fit);
  text(F_R15, 58, topBase(cy - 19, 15), fit, C_TEXT);
  text(F_R12, 58, topBase(cy + 3, 12), connecting ? S().connecting : online ? S().connected : S().notConnected, C_LABEL);
  y += 66;
  if (wifiNotice(b, sizeof b)) {
    fitText(F_R13, b, 452, fit, sizeof fit);
    text(F_R13, 14, topBase(y, 13), fit, C_ORANGE);
    y += lineH(13) + 10;
  }
  // scanned networks (hidden while a scan runs)
  for (int i = 0; !env.scan.scanning && i < env.scan.n; i++, y += 54) {
    const Net &n = env.scan.nets[i];
    bool cur = env.wifiConnected && env.ssid && !strcmp(n.ssid, env.ssid);  // offline: the saved network can be re-joined
    float ry = y + 24;
    rrect(12, y, 456, 48, 10, true, C_CARD);
    icon(I_wifiArcs18, 26, ry - 9, C_LABEL);
    const char *note = cur ? S().current : n.secure ? S().secured : S().open;
    float nw = textW(F_R12, note);
    text(F_R12, 454 - nw, midBase(ry, 12), note, C_LABEL);
    fitText(F_R15, n.ssid, 454 - nw - 12 - 56, fit, sizeof fit);
    text(F_R15, 56, midBase(ry, 15), fit, cur ? C_LABEL : C_TEXT);
    if (!cur && !busy) addHit(12, y, 456, 48, A_WIFI_NET, i);
  }
  paneEnd(y);
}
void wifiPicked(int i) {
  if (i < 0 || i >= env.scan.n) return;
  const Net &n = env.scan.nets[i];
  copyUtf8(joinSsid, n.ssid, sizeof joinSsid);
  if (!n.secure) { joinPass[0] = 0; connectRequested = true; return; }
  char t[80];
  snprintf(t, sizeof t, S().password, n.ssid);
  openKeyboard(KB_PASS, t, "", PASS_BYTES - 1);
}
void wifiPassword() {
  copyUtf8(joinPass, kb.buf, sizeof joinPass);
  memset(kb.buf, 0, sizeof kb.buf);  // the password is not kept on screen
  connectRequested = true;
}

}  // namespace ui
#include "ui_weather.h"  // Weather page and Settings › Weather (namespace ui)
namespace ui {

void draw(uint16_t *buffer) {
  fb = buffer;
  nhits = 0;
  clear(C_BG);
  if (upd.st == U_RESTARTING) drawRestartPage();
  else if (kbOpen) drawKeyboard();
  else if (screen == SETTINGS) drawSettingsList();
  else if (screen == S_ROOMS) drawRooms();
  else if (screen == S_HEATER) drawHeater();
  else if (screen == S_PRESETS) drawPresets();
  else if (screen == S_ROOMPRE) drawRoomPresets();
  else if (screen == S_TZ) drawTimeZone();
  else if (screen == S_WIFI) drawWifi();
  else if (screen == S_ABOUT) drawAbout();
  else if (screen == S_TUYA) drawTuya();
  else if (screen == S_TUYA_DC) drawTuyaDc();
  else if (screen == S_LANG) drawLanguage();
  else if (screen == S_DEVICE) drawDevice();
  else if (screen == S_ADD) drawAddHeater();
  else if (screen == S_WEATHER) drawWeatherSettings();
  else if (screen == WEATHER) drawWeatherPage();
  else if (env.offline) drawNoWifi();
  else drawMain();
  dirty = false;
}

// ---------------- touch ----------------
enum Drag { D_NONE, D_LIST, D_DIAL, D_MINUS, D_PLUS, D_OTHER, D_TAP, D_WX };  // D_WX: any touch on Weather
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
  if (rWx.w > 0 && rWx.in(x, y)) { drag = D_OTHER; screen = WEATHER; dirty = true; return; }
  if (!accountReady(acct)) {
    drag = D_OTHER;
    if (rSetup.in(x, y, 4)) { screen = S_TUYA; pane = 0; dirty = true; }
    return;
  }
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

void pressNoWifi(int x, int y) {
  drag = D_OTHER;
  if (rLogo.in(x, y)) { screen = SETTINGS; dirty = true; return; }
  if (rWifiSet.in(x, y, 3)) { screen = S_WIFI; pane = 0; dirty = true; return; }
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
    if (screen == WEATHER && !kbOpen) drag = D_WX;  // any touch goes back to Main, on release
    else if (kbOpen || screen != MAIN) { drag = D_TAP; scrollStart = pane; moved = false; }
    else if (env.offline) pressNoWifi(x, y);
    else pressMain(x, y);
  } else if (down) {
    if (drag == D_TAP && !kbOpen) {  // Settings and its sub-screens scroll by dragging
      int dy = y - downY;
      if (dy > 8 || dy < -8) moved = true;
      if (moved) {
        float s = scrollStart - dy;
        s = s < 0 ? 0 : s > paneMax ? paneMax : s;
        if (s != pane) { pane = s; dirty = true; }
      }
    } else if (drag == D_LIST) {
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
    if (drag == D_TAP && !moved) {
      int arg = 0, a = hitAt(downX, downY, arg);
      if (a != A_NONE) act(a, arg);
    } else if (drag == D_LIST && !moved) {
      int i = (int)((downY - BODY_TOP + listScroll) / (CARD_H + CARD_GAP));
      float within = downY - BODY_TOP + listScroll - i * (CARD_H + CARD_GAP);
      if (i >= 0 && i < nrooms && within < CARD_H && i != sel) { sel = i; settingsChanged = true; dirty = true; }  // selId is saved
    } else if ((drag == D_MINUS || drag == D_PLUS) && !repeated) step(drag == D_MINUS ? -0.5f : 0.5f);
    else if (drag == D_WX) { screen = MAIN; dirty = true; }
    drag = D_NONE;
  }
  holdTemp = down && (drag == D_DIAL || drag == D_MINUS || drag == D_PLUS);
  was = down;
}

}  // namespace ui
