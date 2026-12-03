#!/usr/bin/env python3
"""Probe the Open-Meteo APIs the panel uses: place search (geocoding), forecast and air quality.
Prints the fields the firmware needs and the response sizes (the ESP32 parses them in RAM).
Usage: probe_openmeteo.py "<place>" [lang]"""
import json, sys, urllib.parse, urllib.request

def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "cezanne-panel-probe"}), timeout=15) as r:
        body = r.read()
    return len(body), json.loads(body)

q = sys.argv[1] if len(sys.argv) > 1 else "Paris"
lang = sys.argv[2] if len(sys.argv) > 2 else "en"

n, g = get("https://geocoding-api.open-meteo.com/v1/search?" + urllib.parse.urlencode({"name": q, "count": 5, "language": lang, "format": "json"}))
print(f"geocoding '{q}' ({lang}): {n} bytes, keys {sorted(g)}")
res = g.get("results") or []
for r in res:
    print(f"  {r.get('name')} | {r.get('admin1')} | {r.get('country')} | lat {r.get('latitude')} lon {r.get('longitude')} | tz {r.get('timezone')} | id {r.get('id')}")
if not res:
    sys.exit("  no results")
p = res[0]
lat, lon = p["latitude"], p["longitude"]

f_params = {"latitude": lat, "longitude": lon, "timezone": "auto", "forecast_days": 4, "forecast_hours": 6,
            "current": "temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code",
            "hourly": "temperature_2m,precipitation_probability,weather_code",
            "daily": "weather_code,temperature_2m_min,temperature_2m_max,precipitation_probability_max"}
n, f = get("https://api.open-meteo.com/v1/forecast?" + urllib.parse.urlencode(f_params))
print(f"\nforecast: {n} bytes; utc_offset_seconds {f.get('utc_offset_seconds')} tz {f.get('timezone')}")
print("  current:", f["current"])
print("  hourly:", {k: v for k, v in f["hourly"].items()})
print("  daily:", {k: v for k, v in f["daily"].items()})
n, ff = get("https://api.open-meteo.com/v1/forecast?" + urllib.parse.urlencode(dict(f_params, temperature_unit="fahrenheit")))
print(f"  fahrenheit current temp: {ff['current']['temperature_2m']} {ff['current_units']['temperature_2m']}")

n, a = get("https://air-quality-api.open-meteo.com/v1/air-quality?" + urllib.parse.urlencode({"latitude": lat, "longitude": lon, "current": "european_aqi", "timezone": "auto"}))
print(f"\nair quality: {n} bytes; current {a.get('current')}")
