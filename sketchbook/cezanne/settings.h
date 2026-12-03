// Panel settings: rooms (ids + names), which room Radiateur Salon1 is linked to, preset temperatures
// and Wi-Fi credentials, with the rules the Settings screens enforce and the NVS value formats.
// Pure C++: builds on the PC for tests and on the ESP32.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <string>

const int MAX_ROOMS = 8, NAME_CHARS = 20, NAME_BYTES = 48, SSID_BYTES = 33, PASS_BYTES = 64;
const int DEV_ID = 24, DEV_NAME = 48, MAX_DEVS = 8;  // Tuya device ids are 22 characters

struct RoomCfg { uint8_t id; char name[NAME_BYTES]; int16_t own[2]; };  // own: Comfort, Eco °C x10; 0 = default presets
struct DevCfg { char id[DEV_ID]; char name[DEV_NAME]; uint8_t room; };  // a heater; room 0 = none
enum PresetKind : uint8_t { P_COMFORT, P_ECO, P_AWAY };

struct Settings {
  int n;
  RoomCfg rooms[MAX_ROOMS];
  uint8_t link;        // before Devices: id of the room the one heater drove (read once, see migrateLink)
  int16_t preset[3];   // °C x10, by PresetKind
  char ssid[SSID_BYTES];
  char pass[PASS_BYTES];
  DevCfg devs[MAX_DEVS];  // added heaters, in Settings order
  int nd;
};

// Copies a UTF-8 string into dst (size n) without splitting a multi-byte character.
inline void copyUtf8(char *dst, const char *src, size_t n) {
  size_t len = strlen(src);
  if (len > n - 1) {
    len = n - 1;
    while (len > 0 && ((unsigned char)src[len] & 0xC0) == 0x80) len--;
  }
  memcpy(dst, src, len);
  dst[len] = 0;
}

inline void settingsDefaults(Settings &s, const char *ssid, const char *pass) {
  memset(&s, 0, sizeof s);
  s.n = 1;
  s.rooms[0].id = 1;
  copyUtf8(s.rooms[0].name, "Living room", NAME_BYTES);
  s.link = 1;
  s.preset[P_COMFORT] = 210; s.preset[P_ECO] = 180; s.preset[P_AWAY] = 160;
  copyUtf8(s.ssid, ssid ? ssid : "", SSID_BYTES);
  copyUtf8(s.pass, pass ? pass : "", PASS_BYTES);
}

inline int roomIndex(const Settings &s, uint8_t id) {
  for (int i = 0; i < s.n; i++) if (s.rooms[i].id == id) return i;
  return -1;
}

inline bool blankName(const char *name) {
  for (const char *p = name; *p; p++) if (*p != ' ') return false;
  return true;
}

inline bool addRoom(Settings &s, const char *name) {
  if (s.n >= MAX_ROOMS) return false;
  // new id = highest id present + 1: renames and removals never shift other rooms' ids (a removed
  // highest id may come back, harmless: its link and selection were cleared with it)
  int top = 0;
  for (int i = 0; i < s.n; i++) if (s.rooms[i].id > top) top = s.rooms[i].id;
  static_assert(MAX_ROOMS < 255, "room ids are uint8_t");
  if (top >= 255) return false;
  RoomCfg &r = s.rooms[s.n++];
  r = RoomCfg{};
  r.id = (uint8_t)(top + 1);
  copyUtf8(r.name, name, NAME_BYTES);
  return true;
}

inline bool removeRoom(Settings &s, uint8_t id) {
  int k = roomIndex(s, id);
  if (k < 0 || s.n <= 1) return false;
  for (int i = k; i < s.n - 1; i++) s.rooms[i] = s.rooms[i + 1];
  s.n--;
  if (s.link == id) s.link = 0;
  for (int i = 0; i < s.nd; i++) if (s.devs[i].room == id) s.devs[i].room = 0;
  return true;
}

inline bool renameRoom(Settings &s, uint8_t id, const char *name) {
  int k = roomIndex(s, id);
  if (k < 0 || blankName(name)) return false;
  copyUtf8(s.rooms[k].name, name, NAME_BYTES);
  return true;
}

// After loading: a link to a room that no longer exists (power cut between NVS writes) is dropped,
// so a room added later with that id does not inherit the heater.
inline void settingsSanitize(Settings &s) {
  if (s.link && roomIndex(s, s.link) < 0) s.link = 0;
  for (int i = 0; i < s.nd; i++) if (s.devs[i].room && roomIndex(s, s.devs[i].room) < 0) s.devs[i].room = 0;
}

inline void toggleLink(Settings &s, uint8_t id) { s.link = s.link == id ? 0 : id; }

inline void presetRange(PresetKind k, int &lo10, int &hi10) {
  lo10 = 50;
  hi10 = k == P_COMFORT ? 290 : 255;  // Comfort 5–29 °C; Eco and Away (Eco mode) 5–25.5 °C
}

inline void bumpPreset(Settings &s, PresetKind k, int d10) {
  int lo, hi, v = s.preset[k] + d10;
  presetRange(k, lo, hi);
  s.preset[k] = (int16_t)(v < lo ? lo : v > hi ? hi : v);
}

// NVS "rooms" value: one "id:name" per line.
// ---- preset temperatures per room: Comfort and Eco can be the room's own; Away is the same everywhere ----
inline bool hasOwnPresets(const Settings &s, uint8_t room) {
  int i = roomIndex(s, room);
  return i >= 0 && s.rooms[i].own[0] > 0;
}
// The preset a room uses (°C x10): its own Comfort / Eco when set, else the default.
inline int roomPreset(const Settings &s, uint8_t room, PresetKind k) {
  int i = roomIndex(s, room);
  if (k != P_AWAY && i >= 0 && s.rooms[i].own[0] > 0) return s.rooms[i].own[k];
  return s.preset[k];
}
// Own presets on: they start from the defaults; off: the room follows the defaults again.
inline void setOwnPresets(Settings &s, uint8_t room, bool on) {
  int i = roomIndex(s, room);
  if (i < 0 || on == (s.rooms[i].own[0] > 0)) return;
  s.rooms[i].own[0] = on ? s.preset[P_COMFORT] : 0;
  s.rooms[i].own[1] = on ? s.preset[P_ECO] : 0;
}
inline int16_t clampPreset(PresetKind k, int v) {
  int lo, hi;
  presetRange(k, lo, hi);
  return (int16_t)(v < lo ? lo : v > hi ? hi : v);
}
// Changes a room's own Comfort or Eco; false when the room uses the defaults.
inline bool bumpRoomPreset(Settings &s, uint8_t room, PresetKind k, int d10) {
  int i = roomIndex(s, room);
  if (i < 0 || k == P_AWAY || s.rooms[i].own[0] <= 0) return false;
  s.rooms[i].own[k] = clampPreset(k, s.rooms[i].own[k] + d10);
  return true;
}
// NVS "rPre": one "id|comfort|eco" (°C x10) per room with own presets.
inline std::string encodeRoomPresets(const Settings &s) {
  std::string v;
  for (int i = 0; i < s.n; i++) {
    if (s.rooms[i].own[0] <= 0) continue;
    if (!v.empty()) v += '\n';
    v += std::to_string(s.rooms[i].id) + "|" + std::to_string(s.rooms[i].own[0]) + "|" + std::to_string(s.rooms[i].own[1]);
  }
  return v;
}
// Parses an encodeRoomPresets value (rooms no longer there are skipped, values clamped); malformed: false, s untouched.
inline bool decodeRoomPresets(Settings &s, const char *v) {
  int16_t own[MAX_ROOMS][2] = {};
  for (const char *p = v ? v : ""; *p;) {
    int id, c, e, used = 0;
    if (sscanf(p, "%d|%d|%d%n", &id, &c, &e, &used) != 3 || (p[used] && p[used] != '\n')) return false;
    int i = roomIndex(s, (uint8_t)id);
    if (id > 0 && id < 256 && i >= 0) { own[i][0] = clampPreset(P_COMFORT, c); own[i][1] = clampPreset(P_ECO, e); }
    p += used;
    if (*p) p++;
  }
  for (int i = 0; i < s.n; i++) { s.rooms[i].own[0] = own[i][0]; s.rooms[i].own[1] = own[i][1]; }
  return true;
}

inline std::string encodeRooms(const Settings &s) {
  std::string v;
  for (int i = 0; i < s.n; i++) {
    if (i) v += '\n';
    v += std::to_string(s.rooms[i].id) + ":" + s.rooms[i].name;
  }
  return v;
}

// Parses an encodeRooms value; anything malformed leaves s untouched and returns false.
inline bool decodeRooms(Settings &s, const char *v) {
  if (!v || !*v) return false;
  RoomCfg tmp[MAX_ROOMS];
  int n = 0;
  const char *p = v;
  while (*p) {
    if (n == MAX_ROOMS) return false;
    const char *eol = strchr(p, '\n');
    size_t len = eol ? (size_t)(eol - p) : strlen(p);
    const char *colon = (const char *)memchr(p, ':', len);
    if (!colon || colon == p) return false;
    int id = 0;
    for (const char *q = p; q < colon; q++) {
      if (*q < '0' || *q > '9') return false;
      id = id * 10 + (*q - '0');
      if (id > 255) return false;
    }
    if (id == 0) return false;
    for (int i = 0; i < n; i++) if (tmp[i].id == id) return false;
    std::string name(colon + 1, p + len - (colon + 1));
    if (name.empty() || blankName(name.c_str())) return false;
    tmp[n] = RoomCfg{};
    tmp[n].id = (uint8_t)id;
    copyUtf8(tmp[n].name, name.c_str(), NAME_BYTES);
    n++;
    if (!eol) break;
    p = eol + 1;
    if (!*p) return false;  // trailing newline
  }
  s.n = n;
  memcpy(s.rooms, tmp, sizeof(RoomCfg) * n);
  return true;
}

// Default room names are shown translated (like the design canvas); a renamed room keeps its name.
inline const char *roomLabel(const char *name, bool fr) {
  static const char *const MAP[][2] = {{"Living room", "Salon"}, {"Bedroom 1", "Chambre 1"}, {"Bedroom 2", "Chambre 2"},
                                       {"Office", "Bureau"}, {"Kitchen", "Cuisine"}, {"Bathroom", "Salle de bain"}};
  if (fr) for (auto &m : MAP) if (!strcmp(name, m[0])) return m[1];
  return name;
}

// ---------------- heaters (Settings › Devices) ----------------
inline int devIndex(const Settings &s, const char *id) {
  for (int i = 0; i < s.nd; i++) if (!strcmp(s.devs[i].id, id)) return i;
  return -1;
}
inline bool addDevice(Settings &s, const char *id, const char *name) {
  if (!id || !*id || strlen(id) >= (size_t)DEV_ID || s.nd >= MAX_DEVS || devIndex(s, id) >= 0) return false;
  DevCfg &d = s.devs[s.nd++];
  memset(&d, 0, sizeof d);
  memcpy(d.id, id, strlen(id));
  copyUtf8(d.name, name ? name : "", DEV_NAME);
  return true;
}
inline bool removeDevice(Settings &s, const char *id) {
  int k = devIndex(s, id);
  if (k < 0) return false;
  for (int i = k; i < s.nd - 1; i++) s.devs[i] = s.devs[i + 1];
  s.nd--;
  return true;
}
inline void setDevRoom(Settings &s, const char *id, uint8_t room) {
  int k = devIndex(s, id);
  if (k >= 0 && (room == 0 || roomIndex(s, room) >= 0)) s.devs[k].room = room;
}
inline int heatersIn(const Settings &s, uint8_t room) {
  int n = 0;
  for (int i = 0; i < s.nd; i++) if (room && s.devs[i].room == room) n++;
  return n;
}

// NVS "devs" value: one "room|id|name" per line ("" = no heater).
inline std::string encodeDevices(const Settings &s) {
  std::string v;
  for (int i = 0; i < s.nd; i++) {
    if (i) v += '\n';
    v += std::to_string(s.devs[i].room) + "|" + s.devs[i].id + "|" + s.devs[i].name;
  }
  return v;
}
// Parses an encodeDevices value; anything malformed leaves s untouched and returns false.
inline bool decodeDevices(Settings &s, const char *v) {
  if (!v) return false;
  DevCfg tmp[MAX_DEVS];
  int n = 0;
  for (const char *p = v; *p;) {
    if (n == MAX_DEVS) return false;
    const char *eol = strchr(p, '\n');
    std::string line(p, eol ? (size_t)(eol - p) : strlen(p));
    size_t a = line.find('|'), b = a == std::string::npos ? a : line.find('|', a + 1);
    if (b == std::string::npos || a == 0 || b == a + 1 || b - a - 1 >= (size_t)DEV_ID) return false;
    int room = 0;
    for (size_t k = 0; k < a; k++) {
      if (line[k] < '0' || line[k] > '9') return false;
      room = room * 10 + (line[k] - '0');
      if (room > 255) return false;
    }
    DevCfg &d = tmp[n];
    memset(&d, 0, sizeof d);
    d.room = (uint8_t)room;
    memcpy(d.id, line.data() + a + 1, b - a - 1);
    for (int i = 0; i < n; i++) if (!strcmp(tmp[i].id, d.id)) return false;
    copyUtf8(d.name, line.c_str() + b + 1, DEV_NAME);
    n++;
    if (!eol) break;
    p = eol + 1;
  }
  s.nd = n;
  memcpy(s.devs, tmp, sizeof(DevCfg) * n);
  return true;
}

// First start with Devices: the heater built in before (seedId) becomes the first device, in the room the
// old "link" pointed to. Does nothing once a heater list exists.
inline void migrateLink(Settings &s, const char *seedId) {
  if (s.nd || !seedId || !*seedId) return;
  if (addDevice(s, seedId, "")) s.devs[0].room = s.link && roomIndex(s, s.link) >= 0 ? s.link : 0;
}
