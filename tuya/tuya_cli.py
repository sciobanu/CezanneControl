#!/usr/bin/env python3
"""Tiny Tuya Cloud (OpenAPI) client for Radiateur Salon1 — reference for the ESP32 port.

Usage:
  tuya_cli.py status                 read all DP values
  tuya_cli.py on | off               switch
  tuya_cli.py mode comfort|eco|antifreeze
  tuya_cli.py temp 21.5              target temperature (sent alone, see note)
  tuya_cli.py comfort 21             mode first, then temperature (two commands)
Credentials: tuya_secrets.json next to this file (chmod 600, never commit/share).
Note: send `mode` and `temp_set` separately - a mode change resets the target.
"""
import hashlib, hmac, json, os, sys, time, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
HOST = "https://openapi.tuyaeu.com"          # Central Europe data center
DEVICE = None  # set from tuya_secrets.json "device_id"
MODES = {"comfort": "comfor", "eco": "economics", "antifreeze": "antifreezing"}

with open(os.path.join(HERE, "tuya_secrets.json")) as f:
    cfg = json.load(f)
CID, SECRET = cfg["access_id"], cfg["access_secret"]
DEVICE = cfg["device_id"]


def _sign(method, path, body, token=""):
    t = str(int(time.time() * 1000))
    content_hash = hashlib.sha256(body.encode()).hexdigest()
    string_to_sign = "\n".join([method, content_hash, "", path])
    msg = CID + token + t + string_to_sign      # nonce is empty
    sign = hmac.new(SECRET.encode(), msg.encode(), hashlib.sha256).hexdigest().upper()
    h = {"client_id": CID, "t": t, "sign_method": "HMAC-SHA256", "sign": sign,
         "Content-Type": "application/json"}
    if token:
        h["access_token"] = token
    return h


def _call(method, path, payload=None, token=""):
    body = json.dumps(payload, separators=(",", ":")) if payload is not None else ""
    req = urllib.request.Request(HOST + path, data=body.encode() if body else None,
                                 method=method, headers=_sign(method, path, body, token))
    with urllib.request.urlopen(req, timeout=10) as r:
        res = json.load(r)
    if not res.get("success"):
        sys.exit(f"Tuya error {res.get('code')}: {res.get('msg')}")
    return res["result"]


def token():
    return _call("GET", "/v1.0/token?grant_type=1")["access_token"]


def status(tok):
    return {d["code"]: d["value"] for d in _call("GET", f"/v1.0/iot-03/devices/{DEVICE}/status", token=tok)}


def send(tok, code, value):
    ok = _call("POST", f"/v1.0/iot-03/devices/{DEVICE}/commands",
               {"commands": [{"code": code, "value": value}]}, tok)
    print(f"sent {code}={value!r}: {ok}")


def main(a):
    if not a:
        sys.exit(__doc__)
    tok = token()
    cmd = a[0]
    if cmd == "status":
        pass
    elif cmd in ("on", "off"):
        send(tok, "switch", cmd == "on")
    elif cmd == "mode":
        send(tok, "mode", MODES[a[1]])
    elif cmd == "temp":
        send(tok, "temp_set", int(round(float(a[1]) * 2)) * 5)   # 0.5 C steps, x10 scale
    elif cmd in MODES and len(a) == 2:
        send(tok, "mode", MODES[cmd]); time.sleep(1.5)
        send(tok, "temp_set", int(round(float(a[1]) * 2)) * 5)
    else:
        sys.exit(__doc__)
    if cmd != "status":
        time.sleep(1.5)
    st = status(tok)
    print(json.dumps(st, indent=2, ensure_ascii=False))
    if "temp_set" in st:
        print(f"-> {'ON' if st.get('switch') else 'OFF'}, mode {st.get('mode')}, target {st['temp_set'] / 10:.1f} C, state {st.get('work_state')}")


if __name__ == "__main__":
    main(sys.argv[1:])
