#!/usr/bin/env python3
"""
Test-Server fuer das Webinterface, ohne Wecker-Hardware.
Bildet die REST-API der Firmware nach (Daten nur im Speicher).

    python firmware/web/mock_server.py      ->  http://localhost:8080
"""
import json
import os
import time
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
START = time.time()
STATE = {"scream_until": 0, "time_offset": 0}
CFG = {
    "timezone": "CET-1CEST,M3.5.0,M10.5.0/3", "tzLabel": "Europe/Berlin",
    "ntp1": "pool.ntp.org", "ntp2": "time.cloudflare.com", "hostname": "seltsamer-wecker",
    "hasPassword": False,
    "alarms": [{"enabled": True, "time": "07:00", "days": 31, "duration": 30}],
    "hourlyEnabled": True, "hourlyDuration": 3, "nightEnabled": True, "nightFrom": "22:00", "nightTo": "07:00",
    "brightnessDay": 255, "brightnessNight": 40, "showSecondHand": False, "soundMode": 2, "volume": 75,
    "rotation": 0, "maxFps": 30, "spiHz": 40000000, "screamVoice": 1,
}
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
                "heap": 168000, "version": "1.3.0", "build": "Test-Server", "soundMode": CFG["soundMode"],
                "hasSample": True,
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
        if self.path == "/api/scream":
            s = json.loads(body or b"{}").get("seconds", 5)
            STATE["scream_until"] = time.time() + s
            print(f"AAAAHHH! ({s} s)")
            return self._send(200, {"ok": True})
        if self.path in ("/api/stop", "/api/time", "/api/restart", "/api/factory", "/api/wifireset"):
            if self.path == "/api/stop":
                STATE["scream_until"] = 0
            print("POST", self.path, body[:80])
            return self._send(200, {"ok": True})
        if self.path.startswith("/update"):
            print(f"Update empfangen: {len(body)} Bytes")
            return self._send(200, "OK", "text/plain")
        self._send(404, "Nicht gefunden", "text/plain")

    def log_message(self, fmt, *args):
        pass


if __name__ == "__main__":
    print("Test-Webinterface: http://localhost:8080")
    ThreadingHTTPServer(("127.0.0.1", 8080), H).serve_forever()
