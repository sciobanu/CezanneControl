// Panel settings: rooms (ids + names), which room Radiateur Salon1 is linked to, preset temperatures
// and Wi-Fi credentials, with the rules the Settings screens enforce and the NVS value formats.
// Pure C++: builds on the PC for tests and on the ESP32.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <string>

const int MAX_ROOMS = 8, NAME_CHARS = 20, NAME_BYTES = 48, SSID_BYTES = 33, PASS_BYTES = 64;

struct RoomCfg { uint8_t id; char name[NAME_BYTES]; };
enum PresetKind : uint8_t { P_COMFORT, P_ECO, P_AWAY };

struct Settings {
  int n;
  RoomCfg rooms[MAX_ROOMS];
  uint8_t link;        // id of the room Salon1 drives, 0 = none
  int16_t preset[3];   // °C x10, by PresetKind
  char ssid[SSID_BYTES];
  char pass[PASS_BYTES];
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
inline void settingsSanitize(Settings &s) { if (s.link && roomIndex(s, s.link) < 0) s.link = 0; }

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
