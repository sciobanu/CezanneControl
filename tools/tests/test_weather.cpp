// Host tests for weather.h: Open-Meteo responses (real samples in fixtures/), symbols, AQI levels, units, URLs.
#include "check.h"
#include "weather.h"
#include <fstream>
#include <sstream>

static std::string fixture(const char *name) {
  std::ifstream f(std::string(FIXTURES) + name);
  std::stringstream s; s << f.rdbuf();
  return s.str();
}

TEST(wx_places_parsed) {
  Place p[MAX_PLACES];
  std::string j = fixture("geo_paris.json");
  CHECK(parsePlaces(j.c_str(), p, MAX_PLACES) == 5);
  CHECK_EQ_STR(p[0].name, "Paris"); CHECK_EQ_STR(p[0].region, "Île-de-France Region"); CHECK_EQ_STR(p[0].country, "France");
  CHECK(p[0].lat > 48.85 && p[0].lat < 48.86); CHECK(p[0].lon > 2.34 && p[0].lon < 2.35);
  CHECK_EQ_STR(p[1].region, "Texas");
  char b[120]; placeSub(p[1], b, sizeof b); CHECK_EQ_STR(b, "Texas, United States");
}
TEST(wx_places_limit_and_french) {
  Place p[2];
  std::string j = fixture("geo_lyo_fr.json");  // 6 KB, long postcode lists
  CHECK(parsePlaces(j.c_str(), p, 2) == 2);
  CHECK_EQ_STR(p[0].name, "Lyon"); CHECK_EQ_STR(p[1].country, "États-Unis");
}
TEST(wx_places_none_and_garbage) {
  Place p[MAX_PLACES];
  std::string j = fixture("geo_none.json");
  CHECK(parsePlaces(j.c_str(), p, MAX_PLACES) == 0);  // no "results" key at all
  CHECK(parsePlaces("<html>502</html>", p, MAX_PLACES) == -1);
  CHECK(parsePlaces("{\"results\":[{\"name\":\"X\"}]}", p, MAX_PLACES) == 0);  // no coordinates: skipped
}
TEST(wx_place_sub_missing_parts) {
  Place p = {};
  copyUtf8(p.name, "Monaco", PLACE_BYTES); copyUtf8(p.country, "Monaco", PLACE_BYTES);
  char b[120]; placeSub(p, b, sizeof b); CHECK_EQ_STR(b, "Monaco");
}
TEST(wx_forecast_parsed) {
  Weather w; w.aqi = 53;
  std::string j = fixture("forecast_paris.json");
  CHECK(parseForecast(j.c_str(), w));
  CHECK(w.valid); CHECK(w.aqi == 53);  // air quality kept
  CHECK(w.temp > 8.7f && w.temp < 8.9f); CHECK(w.feels > 6.5f && w.feels < 6.7f); CHECK(w.hum == 78);
  CHECK(w.wind > 6.5f && w.wind < 6.7f); CHECK(w.kind == WX_PARTLY);
  CHECK(w.hh == 12 && w.mm == 30);
  CHECK(w.nh == 6); CHECK(w.hours[0].hour == 12); CHECK(w.hours[5].hour == 17);
  CHECK(w.hours[4].rain == 18); CHECK(w.hours[0].kind == WX_CLOUDY);
  CHECK(w.nd == 4); CHECK(w.days[0].y == 2026 && w.days[0].m == 12 && w.days[0].d == 3);
  CHECK(w.days[1].tmin > 5.7f && w.days[1].tmax < 7.8f); CHECK(w.days[0].rain == 18);
}
TEST(wx_forecast_garbage_keeps_old) {
  Weather w; w.valid = true; w.temp = 3;
  CHECK(!parseForecast("{\"error\":true,\"reason\":\"x\"}", w));
  CHECK(!parseForecast("nonsense", w));
  CHECK(w.valid && w.temp == 3);
}
TEST(wx_air_parsed) {
  int a = -1;
  std::string j = fixture("air_paris.json");
  CHECK(parseAir(j.c_str(), a)); CHECK(a == 53);
  CHECK(!parseAir("{\"current\":{}}", a)); CHECK(a == 53);
}
TEST(wx_kinds) {
  CHECK(wxKind(0) == WX_CLEAR); CHECK(wxKind(1) == WX_PARTLY); CHECK(wxKind(2) == WX_PARTLY);
  CHECK(wxKind(3) == WX_CLOUDY); CHECK(wxKind(45) == WX_CLOUDY);  // fog
  CHECK(wxKind(51) == WX_RAIN); CHECK(wxKind(61) == WX_RAIN); CHECK(wxKind(80) == WX_RAIN); CHECK(wxKind(95) == WX_RAIN);
  CHECK(wxKind(71) == WX_SNOW); CHECK(wxKind(77) == WX_SNOW); CHECK(wxKind(86) == WX_SNOW);
  CHECK(wxKind(66) == WX_RAIN);  // freezing rain
}
TEST(wx_aqi_bands_match_design) {  // canvas: 0-20 Good, 21-40 Fair, ... 101+ Extremely poor
  CHECK(aqiBand(0) == 0); CHECK(aqiBand(20) == 0); CHECK(aqiBand(21) == 1); CHECK(aqiBand(40) == 1);
  CHECK(aqiBand(55) == 2); CHECK(aqiBand(79) == 3); CHECK(aqiBand(80) == 3); CHECK(aqiBand(100) == 4);
  CHECK(aqiBand(101) == 5); CHECK(aqiBand(400) == 5);
}
TEST(wx_units) {
  CHECK(toUnit(8.8f, false) == 9); CHECK(toUnit(8.8f, true) == 48);
  CHECK(toUnit(-0.4f, false) == 0); CHECK(toUnit(-12.5f, false) == -13); CHECK(toUnit(-40, true) == -40);
}
TEST(wx_weekday) {
  CHECK(weekday(2026, 12, 3) == 4);  // Thursday
  CHECK(weekday(2027, 1, 1) == 5); CHECK(weekday(2024, 2, 29) == 4);
}
TEST(wx_urls) {
  CHECK_EQ_STR(searchUrl("Saint-Étienne", true),
               "https://geocoding-api.open-meteo.com/v1/search?name=Saint-%C3%89tienne&count=5&language=fr&format=json");
  CHECK_EQ_STR(searchUrl("  New York ", false),
               "https://geocoding-api.open-meteo.com/v1/search?name=New%20York&count=5&language=en&format=json");
  std::string f = forecastUrl(48.85341, 2.3488);
  CHECK(f.find("latitude=48.8534&longitude=2.3488&") != std::string::npos);
  CHECK(f.find("forecast_hours=6") != std::string::npos);
  CHECK_EQ_STR(airUrl(-33.86786, 151.20732),
               "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=-33.8679&longitude=151.2073&current=european_aqi&timezone=auto");
}
int main() {
  RUN(wx_places_parsed); RUN(wx_places_limit_and_french); RUN(wx_places_none_and_garbage); RUN(wx_place_sub_missing_parts);
  RUN(wx_forecast_parsed); RUN(wx_forecast_garbage_keeps_old); RUN(wx_air_parsed); RUN(wx_kinds); RUN(wx_aqi_bands_match_design);
  RUN(wx_units); RUN(wx_weekday); RUN(wx_urls);
  return REPORT("test_weather");
}
