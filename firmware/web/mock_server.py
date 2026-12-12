#!/usr/bin/env python3
"""
Test-Server fuer das Webinterface, ohne Wecker-Hardware.
Bildet die REST-API der Firmware nach (Daten nur im Speicher).

    python firmware/web/mock_server.py      ->  http://localhost:8080

Mit MOCK_FAST=1 zaehlen Pomodoro-Minuten als Sekunden (Phasenwechsel schnell testen).
"""
import json
import os
import time
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
START = time.time()
STATE = {"scream_until": 0, "time_offset": 0, "sound_active": None}
CFG = {
    "timezone": "CET-1CEST,M3.5.0,M10.5.0/3", "tzLabel": "Europe/Berlin",
    "ntp1": "pool.ntp.org", "ntp2": "time.cloudflare.com", "hostname": "seltsamer-wecker",
    "hasPassword": False,
    "alarms": [{"enabled": True, "time": "07:00", "days": 31, "duration": 30}],
    "hourlyEnabled": True, "hourlyDuration": 3, "nightEnabled": True, "nightFrom": "22:00", "nightTo": "07:00",
    "brightnessDay": 255, "brightnessNight": 40, "showSecondHand": False, "soundMode": 2, "volume": 75,
    "rotation": 0, "maxFps": 30, "spiHz": 40000000, "screamVoice": 1,
    "timerSeconds": 600, "timerSound": 2, "pomoWork": 25, "pomoBreak": 5, "pomoRounds": 4,
    "pomoWorkEndSound": 2, "pomoBreakEndSound": 1, "pomoDoneSound": 2, "signalScreamSecs": 5,
}
MIN = 1 if os.environ.get("MOCK_FAST") else 60  # Sekunden pro Pomodoro-Minute
SIG = {0: "still", 1: "sanfter Ton", 2: "Schrei"}
T = {"mode": 0, "phase": 0, "paused": False, "end": 0.0, "total": 0.0, "pausedRemain": 0.0, "round": 0}


def t_begin(phase, secs):
    T.update(phase=phase, total=secs, paused=False, end=time.time() + secs)


def t_remaining():
    if not T["mode"]:
        return 0.0
    return T["pausedRemain"] if T["paused"] else max(0.0, T["end"] - time.time())


def t_signal(kind):
    print("Signal:", SIG[kind])
    if kind == 2:
        STATE["scream_until"] = time.time() + CFG["signalScreamSecs"]


def t_finish(signal=True):
    if T["mode"] == 1:
        T["mode"] = 0
        if signal:
            t_signal(CFG["timerSound"])
    elif T["phase"] == 1:
        if CFG["pomoRounds"] and T["round"] >= CFG["pomoRounds"]:
            T["mode"] = 0
            if signal:
                t_signal(CFG["pomoDoneSound"])
        else:
            if signal:
                t_signal(CFG["pomoWorkEndSound"])
            t_begin(2, CFG["pomoBreak"] * MIN)
    else:
        T["round"] += 1
        if signal:
            t_signal(CFG["pomoBreakEndSound"])
        t_begin(1, CFG["pomoWork"] * MIN)


def t_info():
    if T["mode"] and not T["paused"] and time.time() >= T["end"]:
        t_finish()
    return {"mode": T["mode"], "phase": T["phase"], "paused": T["paused"], "remaining": int(t_remaining() * 1000),
            "total": int(T["total"] * 1000) if T["mode"] else 0, "round": T["round"], "rounds": CFG["pomoRounds"]}
RESTART_KEYS = ("hostname", "soundMode", "spiHz")


class H(BaseHTTPRequestHandler):
    def _send(self, code, body, ctype="application/json"):
        data = body if isinstance(body, bytes) else (json.dumps(body) if ctype == "application/json" else body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def _body(self):
        n = int(self.headers.get("Content-Length", 0))
        return self.rfile.read(n) if n else b""

    def do_GET(self):
        if self.path == "/":
            with open(os.path.join(HERE, "index.html"), "rb") as f:
                return self._send(200, f.read(), "text/html; charset=utf-8")
        if self.path == "/api/config":
            return self._send(200, CFG)
        if self.path == "/api/status":
            now = datetime.now()
            return self._send(200, {
                "timeValid": True, "local": [now.year, now.month, now.day, now.hour, now.minute, now.second],
                "screaming": time.time() < STATE["scream_until"], "night": False,
                "nextAlarm": "Mo 07:00 (in 14 h 3 min)", "ip": "192.168.178.42", "ssid": "Heimnetz",
                "rssi": -61, "hostname": CFG["hostname"], "uptime": int(time.time() - START),
                "heap": 168000, "fps": 29.8, "frameMaxMs": 41, "version": "1.4.3", "build": "Test-Server", "soundMode": CFG["soundMode"],
                "hasSample": True, "timer": t_info(),
                "soundActive": STATE["sound_active"], "soundOk": True,
            })
        self._send(404, "Nicht gefunden", "text/plain")

    def do_POST(self):
        body = self._body()
        if self.path == "/api/config":
            new = json.loads(body or b"{}")
            restart = any(k in new and new[k] != CFG[k] for k in RESTART_KEYS)
            pw = new.pop("webPassword", None)
            CFG.update({k: v for k, v in new.items() if k in CFG})
            if pw is not None:
                CFG["hasPassword"] = bool(pw)
            return self._send(200, {"ok": True, "restart": restart, "config": CFG})
        if self.path == "/api/volume":
            req = json.loads(body or b"{}")
            CFG["volume"] = max(0, min(100, int(req["volume"])))
            print(f"Lautstaerke {CFG['volume']} %" + (" (gespeichert)" if req.get("save") else ""))
            return self._send(200, {"ok": True, "volume": CFG["volume"]})
        if self.path == "/api/timer":
            req = json.loads(body or b"{}")
            a = req.get("action")
            t_info()
            if a == "timer":
                CFG["timerSeconds"] = max(1, min(43200, int(req.get("seconds", CFG["timerSeconds"]))))
                T.update(mode=1, round=0)
                t_begin(0, CFG["timerSeconds"])
            elif a == "pomodoro":
                T.update(mode=2, round=1)
                t_begin(1, CFG["pomoWork"] * MIN)
            elif a == "pause" and T["mode"] and not T["paused"]:
                T.update(pausedRemain=t_remaining(), paused=True)
            elif a == "resume" and T["mode"] and T["paused"]:
                T.update(end=time.time() + T["pausedRemain"], paused=False)
            elif a == "stop":
                T.update(mode=0, paused=False)
            elif a == "skip" and T["mode"] == 2:
                t_finish(signal=False)
            elif a not in ("pause", "resume", "skip"):
                return self._send(400, "Unbekannte Aktion", "text/plain")
            print("Timer:", a, T)
            return self._send(200, t_info())
        if self.path == "/api/chime":
            print("Signal: sanfter Ton (Test)")
            return self._send(200, {"ok": True})
        if self.path == "/api/scream":
            s = json.loads(body or b"{}").get("seconds", 5)
            STATE["scream_until"] = time.time() + s
            print(f"AAAAHHH! ({s} s)")
            return self._send(200, {"ok": True})
        if self.path in ("/api/stop", "/api/time", "/api/restart", "/api/factory", "/api/wifireset"):
            if self.path == "/api/stop":
                STATE["scream_until"] = 0
            if self.path == "/api/restart":
                STATE["sound_active"] = CFG["soundMode"]
            print("POST", self.path, body[:80])
            return self._send(200, {"ok": True})
        if self.path.startswith("/update"):
            print(f"Update empfangen: {len(body)} Bytes")
            return self._send(200, "OK", "text/plain")
        self._send(404, "Nicht gefunden", "text/plain")

    def log_message(self, fmt, *args):
        pass


if __name__ == "__main__":
    STATE["sound_active"] = CFG["soundMode"]  # wie beim Booten
    print("Test-Webinterface: http://localhost:8080")
    ThreadingHTTPServer(("127.0.0.1", 8080), H).serve_forever()
