// Host tests for settings.h: rooms, Salon1 link, presets and their NVS encoding.
#include "check.h"
#include "settings.h"

static Settings fresh() { Settings s; settingsDefaults(s, "Home", "secret12"); return s; }

TEST(settings_defaults) {
  Settings s = fresh();
  CHECK(s.n == 1);
  CHECK(s.rooms[0].id == 1); CHECK_EQ_STR(s.rooms[0].name, "Living room");
  CHECK(s.link == 1);
  CHECK(s.preset[P_COMFORT] == 210); CHECK(s.preset[P_ECO] == 180); CHECK(s.preset[P_AWAY] == 160);
  CHECK_EQ_STR(s.ssid, "Home"); CHECK_EQ_STR(s.pass, "secret12");
}
TEST(settings_add_remove_limits) {
  Settings s = fresh();
  for (int i = 0; i < 7; i++) CHECK(addRoom(s, "Room"));
  CHECK(!addRoom(s, "Room"));
  CHECK(s.n == 8);
  while (s.n > 1) CHECK(removeRoom(s, s.rooms[s.n - 1].id));
  CHECK(!removeRoom(s, s.rooms[0].id));
  CHECK(s.n == 1);
}
TEST(settings_ids_stable) {
  Settings s = fresh();
  addRoom(s, "A"); addRoom(s, "B");
  uint8_t a = s.rooms[1].id, b = s.rooms[2].id;
  removeRoom(s, a);
  addRoom(s, "C");
  CHECK(s.rooms[s.n - 1].id == b + 1);
  CHECK(roomIndex(s, a) == -1);
}
TEST(settings_remove_linked_unlinks) {
  Settings s = fresh();
  addRoom(s, "Kitchen");
  s.link = s.rooms[1].id;
  removeRoom(s, s.rooms[1].id);
  CHECK(s.link == 0);
}
TEST(settings_rename_rejects_blank) {
  Settings s = fresh();
  CHECK(!renameRoom(s, 1, "   "));
  CHECK_EQ_STR(s.rooms[0].name, "Living room");
  CHECK(renameRoom(s, 1, "Séjour"));
  CHECK_EQ_STR(s.rooms[0].name, "Séjour");
}
TEST(settings_toggle_link) {
  Settings s = fresh();
  addRoom(s, "Kitchen");
  toggleLink(s, 1); CHECK(s.link == 0);
  toggleLink(s, s.rooms[1].id); CHECK(s.link == s.rooms[1].id);
}
TEST(settings_preset_clamp) {
  Settings s = fresh();
  bumpPreset(s, P_COMFORT, 500); CHECK(s.preset[P_COMFORT] == 290);
  bumpPreset(s, P_ECO, 500); CHECK(s.preset[P_ECO] == 255);
  bumpPreset(s, P_AWAY, -500); CHECK(s.preset[P_AWAY] == 50);
}
TEST(settings_rooms_roundtrip) {
  Settings s = fresh();
  addRoom(s, "Séjour"); addRoom(s, "Kitchen");
  removeRoom(s, s.rooms[1].id);
  std::string v = encodeRooms(s);
  Settings t = fresh();
  CHECK(decodeRooms(t, v.c_str()));
  CHECK(t.n == s.n);
  for (int i = 0; i < s.n; i++) { CHECK(t.rooms[i].id == s.rooms[i].id); CHECK_EQ_STR(t.rooms[i].name, s.rooms[i].name); }
}
TEST(settings_decode_garbage_keeps_defaults) {
  const char *bad[] = {"", "x", "1:A\n1:B", "1:a\n2:b\n3:c\n4:d\n5:e\n6:f\n7:g\n8:h\n9:i", "0:A", "1:"};
  for (const char *v : bad) {
    Settings s = fresh();
    CHECK(!decodeRooms(s, v));
    CHECK(s.n == 1); CHECK_EQ_STR(s.rooms[0].name, "Living room");
  }
}
TEST(settings_room_label) {
  CHECK_EQ_STR(roomLabel("Living room", true), "Salon");
  CHECK_EQ_STR(roomLabel("Séjour", true), "Séjour");
  CHECK_EQ_STR(roomLabel("Kitchen", false), "Kitchen");
}
TEST(settings_sanitize_drops_dangling_link) {
  Settings s = fresh();
  addRoom(s, "Kitchen");
  s.link = 3;  // saved link whose room was removed before a power cut
  settingsSanitize(s);
  CHECK(s.link == 0);
  addRoom(s, "Office");  // gets id 3: must not inherit the heater
  CHECK(s.link == 0);
  s.link = 2; settingsSanitize(s); CHECK(s.link == 2);
}
static const char *A = "devfake00xxxxxxxxxxxxx", *B = "devfake01xxxxxxxxxxxxx";
TEST(devices_add_remove) {
  Settings s = fresh();
  CHECK(s.nd == 0);
  CHECK(addDevice(s, A, "Radiateur Salon1")); CHECK(!addDevice(s, A, "again")); CHECK(!addDevice(s, "", "x"));
  CHECK(addDevice(s, B, "Radiateur Salon2"));
  CHECK(s.nd == 2); CHECK(s.devs[0].room == 0); CHECK(devIndex(s, B) == 1);
  CHECK(removeDevice(s, A)); CHECK(s.nd == 1); CHECK_EQ_STR(s.devs[0].id, B); CHECK(!removeDevice(s, A));
  char id[DEV_ID];
  for (int k = 0; k < MAX_DEVS; k++) { snprintf(id, sizeof id, "d%02d", k); addDevice(s, id, "h"); }
  CHECK(s.nd == MAX_DEVS);
}
TEST(devices_rooms) {
  Settings s = fresh();
  addRoom(s, "Kitchen");
  addDevice(s, A, "S1"); addDevice(s, B, "S2");
  setDevRoom(s, A, 1); setDevRoom(s, B, 1);
  CHECK(heatersIn(s, 1) == 2); CHECK(heatersIn(s, 2) == 0);
  setDevRoom(s, B, 2); CHECK(heatersIn(s, 1) == 1); CHECK(heatersIn(s, 2) == 1);
  setDevRoom(s, B, 9); CHECK(s.devs[1].room == 2);  // no such room: unchanged
  removeRoom(s, 2); CHECK(s.devs[1].room == 0);     // its heater keeps existing, without room
}
TEST(devices_roundtrip) {
  Settings s = fresh();
  addDevice(s, A, "Radiateur Salon1"); addDevice(s, B, "Radiateur Séjour | 2");
  setDevRoom(s, A, 1);
  std::string v = encodeDevices(s);
  Settings t = fresh();
  CHECK(decodeDevices(t, v.c_str()));
  CHECK(t.nd == 2); CHECK_EQ_STR(t.devs[0].id, A); CHECK(t.devs[0].room == 1);
  CHECK_EQ_STR(t.devs[1].name, "Radiateur Séjour | 2"); CHECK(t.devs[1].room == 0);
  CHECK(decodeDevices(t, "")); CHECK(t.nd == 0);  // every heater removed
}
TEST(devices_decode_garbage_keeps) {
  const char *bad[] = {"x", "1|", "300|abc|n", "1||n", "1|a|n\n1|a|m"};
  for (const char *v : bad) {
    Settings s = fresh(); addDevice(s, A, "S1");
    CHECK(!decodeDevices(s, v)); CHECK(s.nd == 1);
  }
}
TEST(room_presets_default_and_own) {
  Settings s = fresh();
  addRoom(s, "Kitchen");  // id 2
  CHECK(roomPreset(s, 1, P_COMFORT) == 210); CHECK(!hasOwnPresets(s, 1));
  CHECK(!bumpRoomPreset(s, 1, P_COMFORT, 5)); CHECK(roomPreset(s, 1, P_COMFORT) == 210);  // no own presets: nothing to bump
  setOwnPresets(s, 2, true);
  CHECK(hasOwnPresets(s, 2)); CHECK(roomPreset(s, 2, P_COMFORT) == 210); CHECK(roomPreset(s, 2, P_ECO) == 180);  // starts from the defaults
  CHECK(bumpRoomPreset(s, 2, P_COMFORT, 15)); CHECK(roomPreset(s, 2, P_COMFORT) == 225);
  bumpPreset(s, P_COMFORT, 5);
  CHECK(roomPreset(s, 1, P_COMFORT) == 215); CHECK(roomPreset(s, 2, P_COMFORT) == 225);  // own values don't follow
  CHECK(roomPreset(s, 2, P_AWAY) == 160);  // Away is the same for every room
  bumpRoomPreset(s, 2, P_COMFORT, 1000); CHECK(roomPreset(s, 2, P_COMFORT) == 290);
  bumpRoomPreset(s, 2, P_ECO, -1000); CHECK(roomPreset(s, 2, P_ECO) == 50);
  setOwnPresets(s, 2, false);
  CHECK(!hasOwnPresets(s, 2)); CHECK(roomPreset(s, 2, P_COMFORT) == 215);
}
TEST(room_presets_roundtrip) {
  Settings s = fresh();
  addRoom(s, "Kitchen"); addRoom(s, "Bathroom");  // ids 2, 3
  setOwnPresets(s, 3, true); bumpRoomPreset(s, 3, P_COMFORT, 20); bumpRoomPreset(s, 3, P_ECO, 10);
  CHECK_EQ_STR(encodeRoomPresets(s).c_str(), "3|230|190");
  Settings t = fresh(); addRoom(t, "Kitchen"); addRoom(t, "Bathroom");
  CHECK(decodeRoomPresets(t, "3|230|190\n9|200|170"));  // a room gone since is ignored
  CHECK(roomPreset(t, 3, P_COMFORT) == 230); CHECK(roomPreset(t, 3, P_ECO) == 190); CHECK(!hasOwnPresets(t, 2));
  CHECK(!decodeRoomPresets(t, "3|abc|190")); CHECK(roomPreset(t, 3, P_COMFORT) == 230);  // malformed: untouched
  CHECK(decodeRoomPresets(t, "2|999|10"));  // out of range: clamped
  CHECK(roomPreset(t, 2, P_COMFORT) == 290); CHECK(roomPreset(t, 2, P_ECO) == 50); CHECK(!hasOwnPresets(t, 3));
  CHECK(decodeRoomPresets(t, "")); CHECK(!hasOwnPresets(t, 2));
}
TEST(room_presets_not_inherited) {  // a removed room's id may come back: it starts on the defaults
  Settings s = fresh();
  addRoom(s, "Kitchen");
  setOwnPresets(s, 2, true); bumpRoomPreset(s, 2, P_COMFORT, 20);
  removeRoom(s, 2); addRoom(s, "Office");
  CHECK(s.rooms[1].id == 2); CHECK(!hasOwnPresets(s, 2));
  Settings t = fresh();
  CHECK(decodeRooms(t, "1:Living room\n2:Kitchen")); CHECK(!hasOwnPresets(t, 2));
}
TEST(devices_sanitize_and_migrate) {
  Settings s = fresh();
  addDevice(s, A, "S1"); s.devs[0].room = 7;  // room gone before a power cut
  settingsSanitize(s); CHECK(s.devs[0].room == 0);
  Settings m = fresh();                      // before Devices: one built-in heater linked to room 1
  migrateLink(m, A); CHECK(m.nd == 1); CHECK_EQ_STR(m.devs[0].id, A); CHECK(m.devs[0].room == 1);
  migrateLink(m, B); CHECK(m.nd == 1);       // only once
  Settings u = fresh(); u.link = 0; migrateLink(u, A); CHECK(u.nd == 1); CHECK(u.devs[0].room == 0);
}
int main() {
  RUN(settings_defaults); RUN(settings_add_remove_limits); RUN(settings_ids_stable); RUN(settings_remove_linked_unlinks);
  RUN(settings_rename_rejects_blank); RUN(settings_toggle_link); RUN(settings_preset_clamp); RUN(settings_rooms_roundtrip);
  RUN(settings_decode_garbage_keeps_defaults); RUN(settings_room_label); RUN(settings_sanitize_drops_dangling_link);
  RUN(devices_add_remove); RUN(devices_rooms); RUN(devices_roundtrip); RUN(devices_decode_garbage_keeps); RUN(devices_sanitize_and_migrate);
  RUN(room_presets_default_and_own); RUN(room_presets_roundtrip); RUN(room_presets_not_inherited);
  return REPORT("test_settings");
}
