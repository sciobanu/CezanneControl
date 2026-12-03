// Weather screens of the Cezanne Control UI (part of ui.h, included from it): the Main header chip, the
// Weather page and Settings › Weather (place search on Open-Meteo, temperature unit). Layout from the
// design canvas (Weather.dc.html, Settings.dc.html). Data comes from the platform: see ui.h "weather".
#pragma once
namespace ui {

// ---------------- labels ----------------
inline const char *aqiLabel(int aqi) { return WX().level[aqiBand(aqi)]; }
const uint32_t AQI_RING[6] = {0x22c55e, 0x84cc16, 0xeab308, 0xf97316, 0xef4444, 0xdc2626};  // green -> red
const uint32_t AQI_TEXT[6] = {0x22c55e, 0x84cc16, 0xeab308, 0xf97316, 0xf87171, 0xf05252};  // reds lightened for text
inline const char *dayLabel(int i, int y, int m, int d) { return i == 0 ? WX().today : WX().day[weekday(y, m, d)]; }
void tempText(char *b, size_t n, float c) { snprintf(b, n, "%d°", toUnit(c, unitF)); }
void chipText(char *b, size_t n) { if (wx.valid) tempText(b, n, wx.temp); else snprintf(b, n, "--°"); }

// The line under the place card on Settings › Weather, or nullptr.
const char *wxSearchNotice(char *b, size_t n) {
  if (search == SR_DONE && nplaces == 0) { snprintf(b, n, WX().noPlaceFound, searchQuery); return b; }
  if (search == SR_FAILED) { snprintf(b, n, "%s", WX().searchFailed); return b; }
  return nullptr;
}

// ---------------- symbols ----------------
// One symbol = layers in the design's colours: sun orange, cloud grey, drops blue, flakes white.
struct WxIcons { const Icon *sun, *psun, *pcloud, *cloud, *rcloud, *drops, *flakes; };
const WxIcons WXI64 = {&I_wxSun64, &I_wxPSun64, &I_wxPCloud64, &I_wxCloud64, &I_wxRCloud64, &I_wxDrops64, &I_wxFlakes64};
const WxIcons WXI24 = {&I_wxSun24, &I_wxPSun24, &I_wxPCloud24, &I_wxCloud24, &I_wxRCloud24, &I_wxDrops24, &I_wxFlakes24};
const WxIcons WXI22 = {&I_wxSun22, &I_wxPSun22, &I_wxPCloud22, &I_wxCloud22, &I_wxRCloud22, &I_wxDrops22, &I_wxFlakes22};
const WxIcons WXI20 = {&I_wxSun20, &I_wxPSun20, &I_wxPCloud20, &I_wxCloud20, &I_wxRCloud20, &I_wxDrops20, &I_wxFlakes20};
void wxIcon(int kind, int size, float x, float y) {
  const WxIcons &s = size >= 64 ? WXI64 : size >= 24 ? WXI24 : size >= 22 ? WXI22 : WXI20;
  switch (kind) {
    case WX_CLEAR: icon(*s.sun, x, y, C_ORANGE); break;
    case WX_PARTLY: icon(*s.psun, x, y, C_ORANGE); icon(*s.pcloud, x, y, C_CONTROL); break;
    case WX_RAIN: icon(*s.rcloud, x, y, C_CONTROL); icon(*s.drops, x, y, C_BLUE); break;
    case WX_SNOW: icon(*s.rcloud, x, y, C_CONTROL); icon(*s.flakes, x, y, C_TEXT); break;
    default: icon(*s.cloud, x, y, C_CONTROL); break;
  }
}

// ---------------- Main header chip ----------------
// Drawn right-aligned to `right`; grey cloud and "--°" until the first forecast arrives. Its touch area is the
// whole header between the logo and the Wi-Fi symbol.
float weatherChip(float right) {
  char b[16];
  chipText(b, sizeof b);
  float w = 20 + 4 + textW(F_R15, b), x0 = right - w;
  wxIcon(wx.valid ? wx.kind : WX_CLOUDY, 20, x0, HDR_CY - 10);
  text(F_R15, x0 + 24, midBase(HDR_CY, 15), b, wx.valid ? C_TEXT : C_LABEL);
  rWx = {176, 3, 442 - 176, 44};  // easy to hit: from the logo to the Wi-Fi symbol, over the date
  return x0;
}

// ---------------- Weather page ----------------
void wxCentred(const Font &f, float size, float cy, const char *s, uint32_t c) {
  char fit[160];
  float w = fitText(f, s, 440, fit, sizeof fit);
  text(f, 240 - w / 2, midBase(cy, size), fit, c);
}

// Header: "Weather" (tap: back to Main, no arrow) | "City, Country" centred | date, time, Wi-Fi as on Main.
void weatherHeader() {
  float tx = text(F_B16, 12, midBase(HDR_CY, 16), WX().weather, C_TEXT, 0.32f);
  float tw = tx - 12 < 64 ? 64 : tx - 12;
  addHit(12, 3, tw, 44, A_BACK);
  char dt[40], fit[96], line[160];
  dateTime(dt);
  float dx = 438 - textW(F_R15, dt);
  text(F_R15, dx, midBase(HDR_CY, 15), dt, C_TEXT);
  if (env.wifiConnected) icon(I_wifi20, 448, 15, C_GREEN);
  else { icon(I_wifiArcs20, 448, 15, C_LABEL); icon(I_slash20, 448, 15, C_ORANGE); }
  if (place.name[0]) {
    snprintf(line, sizeof line, "%s%s%s", place.name, place.country[0] ? ", " : "", place.country);
    float x0 = tx + 10, x1 = dx - 10;
    float w = fitText(F_R15, line, x1 - x0, fit, sizeof fit);
    text(F_R15, x0 + (x1 - x0 - w) / 2, midBase(HDR_CY, 15), fit, C_LABEL);
  }
  hline(12, 468, 50, C_LINE);
}

void drawWeatherPage() {
  pane = 0; paneMax = 0;  // no scrolling
  weatherHeader();
  char b[96], fit[96];
  if (!place.name[0]) {
    wxCentred(F_R15, 15, 200, WX().choosePlace, C_LABEL);
    float bw = 32 + textW(F_R13, WX().openSettings);
    outlinedPill(240 - bw / 2, 228, bw, 44, F_R13, 13, WX().openSettings, true);
    addHit(240 - bw / 2, 228, bw, 44, A_OPEN, S_WEATHER);
    return;
  }
  if (!wx.valid) {
    if (wxState == WXS_FAILED) wxCentred(F_R14, 14, 220, WX().loadFailed, C_ORANGE);
    else {
      float tw = textW(F_R14, WX().loading), x0 = 240 - (16 + 8 + tw) / 2;
      spinner(x0 + 8, 220, 16, env.now);
      text(F_R14, x0 + 24, midBase(220, 14), WX().loading, C_LABEL);
    }
    return;
  }

  // now: symbol, temperature / label, air quality, details
  const float cy = 106;
  wxIcon(wx.kind, 64, 18, cy - 32);
  float x = 94;
  tempText(b, sizeof b, wx.temp);
  const char *kl = WX().kind[wx.kind];
  float top = cy - (46 + 2 + lineH(14)) / 2;
  text(F_M46, x, top + (1.0f - 1.121f) / 2 * 46 + 0.932f * 46, b, C_TEXT);
  text(F_R14, x, topBase(top + 48, 14), kl, C_LABEL);
  float cw = textW(F_M46, b), lw = textW(F_R14, kl);
  x += (cw > lw ? cw : lw) + 12;
  // details, right-aligned to 462
  const char *dt[3] = {WX().feels, WX().humidity, WX().wind};
  char dd[3][24];
  tempText(dd[0], sizeof dd[0], wx.feels);
  snprintf(dd[1], sizeof dd[1], "%d %%", wx.hum);
  snprintf(dd[2], sizeof dd[2], "%d km/h", (int)lroundf(wx.wind));
  float wdt = 0, wdd = 0;
  for (int i = 0; i < 3; i++) {
    float a = textW(F_R13, dt[i]), c = textW(F_R13, dd[i]);
    if (a > wdt) wdt = a;
    if (c > wdd) wdd = c;
  }
  float dlX = 462 - wdd - 10 - wdt, rowH = lineH(13) + 4, dtop = cy - (3 * lineH(13) + 8) / 2;
  for (int i = 0; i < 3; i++) {
    text(F_R13, dlX, topBase(dtop + i * rowH, 13), dt[i], C_LABEL);
    text(F_R13, 462 - textW(F_R13, dd[i]), topBase(dtop + i * rowH, 13), dd[i], C_TEXT);
  }
  // air quality: ring in the level colour, index + AQI, level name (wrapped once if too long)
  if (wx.aqi >= 0) {
    int band = aqiBand(wx.aqi);
    const float K = 38.0f / 36;
    circle(x + 19, cy, 16 * K, false, 0, 4 * K, AQI_RING[band]);
    float tx = x + 38 + 8, avail = dlX - 12 - tx;
    if (avail > 96) avail = 96;
    const char *lv = aqiLabel(wx.aqi);
    char l1[48], l2[48] = "";
    copyUtf8(l1, lv, sizeof l1);
    if (textW(F_M13, l1) > avail) {  // break at the last space that fits
      for (char *sp = strrchr(l1, ' '); sp; sp = strrchr(l1, ' ')) {
        *sp = 0;
        if (textW(F_M13, l1) <= avail) { copyUtf8(l2, lv + (sp - l1) + 1, sizeof l2); break; }
      }
      if (!l2[0]) copyUtf8(l1, lv, sizeof l1);
    }
    int lines = l2[0] ? 2 : 1;
    float lh = 13 * 1.2f, h = 30 + 2 + lines * lh, at = cy - h / 2;
    snprintf(b, sizeof b, "%d", wx.aqi);
    float base = at + (1.0f - 1.121f) / 2 * 30 + 0.932f * 30;
    float nx = text(F_M30, tx, base, b, C_TEXT);
    text(F_R12, nx + 4, base, WX().aqi, C_LABEL);
    float ly = at + 32 + (lh - lineH(13)) / 2;
    text(F_M13, tx, topBase(ly, 13), l1, AQI_TEXT[band]);
    if (l2[0]) text(F_M13, tx, topBase(ly + lh, 13), l2, AQI_TEXT[band]);
  }

  // next hours
  const float HY = 162;
  rrect(12, HY, 456, 96, 10, true, C_CARD);
  float htop = HY + (96 - (lineH(12) + 4 + 24 + 4 + lineH(15) + 4 + lineH(11))) / 2;
  for (int i = 0; i < wx.nh; i++) {
    const WxHour &h = wx.hours[i];
    float hx = 12 + 76 * i + 38, yy = htop;
    if (i == 0) snprintf(b, sizeof b, "%s", WX().now); else snprintf(b, sizeof b, "%02d:00", h.hour);
    text(F_R12, hx - textW(F_R12, b) / 2, topBase(yy, 12), b, C_LABEL);
    yy += lineH(12) + 4;
    wxIcon(h.kind, 24, hx - 12, yy);
    yy += 24 + 4;
    tempText(b, sizeof b, h.temp);
    text(F_M15, hx - textW(F_M15, b) / 2, topBase(yy, 15), b, C_TEXT);
    yy += lineH(15) + 4;
    snprintf(b, sizeof b, "%d %%", h.rain);
    text(F_R11, hx - textW(F_R11, b) / 2, topBase(yy, 11), b, C_BLUE);
  }

  // next days
  for (int i = 0; i < wx.nd; i++) {
    const WxDay &d = wx.days[i];
    float y = 266 + i * 44, dcy = y + 20;
    rrect(12, y, 456, 40, 10, true, C_CARD);
    fitText(F_R14, dayLabel(i, d.y, d.m, d.d), 96, fit, sizeof fit);
    text(F_R14, 26, midBase(dcy, 14), fit, C_TEXT);
    wxIcon(d.kind, 22, 133, dcy - 11);
    fitText(F_R13, WX().kind[d.kind], 144, fit, sizeof fit);
    text(F_R13, 166, midBase(dcy, 13), fit, C_LABEL);
    snprintf(b, sizeof b, "%d %%", d.rain);
    text(F_R12, 362 - textW(F_R12, b), midBase(dcy, 12), b, C_BLUE);
    char mx[16], mn[16];
    tempText(mx, sizeof mx, d.tmax); tempText(mn, sizeof mn, d.tmin);
    float x1 = 454 - textW(F_R14, mx), xs = x1 - textW(F_R14, " / ") - 4;  // ° is narrow: a little air
    text(F_R14, x1, midBase(dcy, 14), mx, C_TEXT);
    text(F_R14, xs, midBase(dcy, 14), " / ", C_TEXT);
    text(F_R14, xs - textW(F_R14, mn), midBase(dcy, 14), mn, C_LABEL);
  }

  // footer: forecast time (place's local time) and the credit
  char hm[8];
  snprintf(hm, sizeof hm, "%02d:%02d", wx.hh, wx.mm);
  snprintf(b, sizeof b, WX().updated, hm);
  text(F_R11, 14, topBase(461, 11), b, C_LABEL);
  text(F_R11, 466 - textW(F_R11, WX().credit), topBase(461, 11), WX().credit, C_LABEL);
}

// ---------------- Settings › Weather ----------------
void wxStartSearch() {
  copyUtf8(searchQuery, kb.buf, sizeof searchQuery);
  nplaces = 0;
  search = SR_RUNNING;
  searchRequested = true;
}
void wxPick(int i) {
  if (i < 0 || i >= nplaces) return;
  place = places[i];
  weatherChanged = true;
  wx = Weather();  // the previous place's forecast no longer applies
  wxState = WXS_LOADING;
  search = SR_IDLE;
  nplaces = 0;
}

void drawWeatherSettings() {
  subHeader(WX().weather);
  float y = paneBegin();
  char fit[96], b[120];
  bool running = search == SR_RUNNING;
  // place card
  float cy = y + 31;
  rrect(12, y, 456, 62, 10, true, C_CARD);
  icon(I_pin20, 26, cy - 10, C_LABEL);
  float bw = 28 + textW(F_R13, WX().change), bx = 462 - bw;
  outlinedPill(bx, cy - 20, bw, 40, F_R13, 13, WX().change, !running);
  if (!running) addHit(bx, cy - 20, bw, 40, A_WX_CHANGE);
  if (place.name[0]) {
    fitText(F_R15, place.name, bx - 58 - 12, fit, sizeof fit);
    text(F_R15, 58, topBase(cy - 19, 15), fit, C_TEXT);
    placeSub(place, b, sizeof b);
    fitText(F_R12, b, bx - 58 - 12, fit, sizeof fit);
    text(F_R12, 58, topBase(cy + 3, 12), fit, C_LABEL);
  } else text(F_R15, 58, midBase(cy, 15), WX().noPlace, C_LABEL);
  y += 68;
  // search state
  if (running) {
    spinner(21, y + lineH(13) / 2, 14, env.now);
    text(F_R13, 34, topBase(y, 13), WX().searching, C_LABEL);
    y += lineH(13) + 10;
  } else if (wxSearchNotice(b, sizeof b)) {
    fitText(F_R13, b, 452, fit, sizeof fit);
    text(F_R13, 14, topBase(y, 13), fit, C_ORANGE);
    y += lineH(13) + 10;
  }
  // results
  for (int i = 0; search == SR_DONE && i < nplaces; i++, y += 58) {
    const Place &p = places[i];
    float t = y + 26 - (lineH(15) + 2 + lineH(12)) / 2;
    rrect(12, y, 456, 52, 10, true, C_CARD);
    fitText(F_R15, p.name, 428, fit, sizeof fit);
    text(F_R15, 26, topBase(t, 15), fit, C_TEXT);
    placeSub(p, b, sizeof b);
    fitText(F_R12, b, 428, fit, sizeof fit);
    text(F_R12, 26, topBase(t + lineH(15) + 2, 12), fit, C_LABEL);
    addHit(12, y, 456, 52, A_WX_PICK, i);
  }
  // hint
  fitText(F_R12, WX().hint1, 452, fit, sizeof fit);
  text(F_R12, 14, topBase(y + 4, 12), fit, C_LABEL);
  text(F_R12, 14, topBase(y + 4 + lineH(12) + 2, 12), WX().hint2, C_LABEL);
  y += 4 + 2 * lineH(12) + 2 + 12;
  // temperature unit
  cy = y + 26;
  rrect(12, y, 456, 52, 10, true, C_CARD);
  icon(I_thermo20, 26, cy - 10, C_LABEL);
  text(F_R15, 58, midBase(cy, 15), WX().unit, C_TEXT);
  const char *opt[2] = {"°C", "°F"};
  float ow[2], cwid = 6 + 4;
  for (int k = 0; k < 2; k++) { ow[k] = 28 + textW(F_M14, opt[k]); if (ow[k] < 56) ow[k] = 56; cwid += ow[k]; }
  float cx = 462 - cwid;
  rrect(cx, cy - 23, cwid, 46, 22, true, C_BG);
  float ox = cx + 3;
  for (int k = 0; k < 2; k++) {
    bool on = (k == 1) == unitF;
    if (on) rrect(ox, cy - 20, ow[k], 40, 20, true, C_TEXT);
    textC(F_M14, 14, ox + ow[k] / 2, cy, opt[k], on ? C_BG : C_LABEL);
    addHit(ox, cy - 20, ow[k], 40, A_WX_UNIT, k);
    ox += ow[k] + 4;
  }
  paneEnd(y + 52);
}

}  // namespace ui
