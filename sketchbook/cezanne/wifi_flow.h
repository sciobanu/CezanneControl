// Wi-Fi screen logic: cleans a scan result into the list the screen shows, and times a connect
// attempt to a new network (the caller falls back to the previous network on failure). Pure C++.
#pragma once
#include <stdint.h>
#include <string.h>
#include "settings.h"

struct Net { char ssid[SSID_BYTES]; int8_t rssi; bool secure; };

// Drops hidden (empty) SSIDs, keeps the strongest entry per SSID, sorts by signal, keeps max.
inline int pickNetworks(const Net *in, int n, Net *out, int max) {
  int m = 0;
  for (int i = 0; i < n; i++) {
    if (!in[i].ssid[0]) continue;
    bool dup = false;
    for (int j = 0; j < n && !dup; j++)
      if (j != i && !strcmp(in[j].ssid, in[i].ssid) && (in[j].rssi > in[i].rssi || (in[j].rssi == in[i].rssi && j < i))) dup = true;
    if (dup) continue;
    int k;  // insert into out, kept sorted and at most max long
    if (m < max) k = m++;
    else if (out[max - 1].rssi >= in[i].rssi) continue;
    else k = max - 1;
    while (k > 0 && out[k - 1].rssi < in[i].rssi) { out[k] = out[k - 1]; k--; }
    out[k] = in[i];
  }
  return m;
}

enum WifiPhase : uint8_t { WF_IDLE, WF_SCANNING, WF_CONNECTING, WF_FAILED };

const uint32_t WIFI_CONNECT_MS = 15000;

struct WifiFlow {
  WifiPhase phase = WF_IDLE;
  char trySsid[SSID_BYTES] = {}, tryPass[PASS_BYTES] = {};
  uint32_t since = 0;
  void startConnect(const char *ssid, const char *pass, uint32_t now) {
    copyUtf8(trySsid, ssid, sizeof trySsid);
    copyUtf8(tryPass, pass, sizeof tryPass);
    since = now;
    phase = WF_CONNECTING;
  }
  // 1 = connected (caller saves try* into the settings), -1 = timed out (caller reconnects to the
  // previous network), 0 = nothing new. Each outcome is reported once; the caller then calls forget().
  int step(bool connected, uint32_t now) {
    if (phase != WF_CONNECTING) return 0;
    if (connected) { phase = WF_IDLE; return 1; }
    if (now - since > WIFI_CONNECT_MS) { phase = WF_FAILED; return -1; }
    return 0;
  }
  void forget() { memset(tryPass, 0, sizeof tryPass); }
};
