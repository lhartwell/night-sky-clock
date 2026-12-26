# Night Sky Clock. Copyright (C) 2026 Maka Hartwell. See NOTICE.txt
# SPDX-License-Identifier: GPL-3.0-only
"""Stands in for the internet while the clock runs in the emulator: good, broken, slow and missing replies on port 8099."""
import json, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

T0 = 1798092000
hourly = {"time": [T0 + i * 3600 for i in range(168)], "temperature_2m": [30 + i % 24 * .7 for i in range(168)],
          "cloud_cover": [i % 100 for i in range(168)], "weather_code": [3] * 168, "is_day": [int(7 < i % 24 < 17) for i in range(168)]}
WEATHER = json.dumps({"timezone": "America/Chicago", "current": {
    "time": T0 + 65700, "temperature_2m": 41.2, "apparent_temperature": 36.0, "relative_humidity_2m": 71, "is_day": 0,
    "weather_code": 2, "cloud_cover": 38, "wind_speed_10m": 7.9}, "hourly": hourly,
    "daily": {"temperature_2m_max": [48.4], "temperature_2m_min": [33.1]}}).encode()
LAUNCHES = json.dumps({"count": 1, "results": [{"name": "Falcon 9 | Test", "net": "2026-12-26T01:00:00Z", "net_precision": {"id": 1},
    "status": {"id": 1}, "launch_service_provider": {"name": "SpaceX", "abbrev": "SpX"}, "mission": {"name": "Test"},
    "pad": {"latitude": 28.5, "longitude": -80.6, "location": {"name": "Cape Canaveral"}}}] * 8}).encode()
STATS = json.dumps({"year": 2026, "total": 312, "generated_at": "2026-12-24T20:00:00Z", "outcomes": {"success": 301},
    "by_provider": [{"name": "SpaceX", "key": "spx", "count": 160}], "starlink": {"launches_ytd": 111, "active_in_orbit": 9876}}).encode()
PAGES = {"/good": WEATHER, "/junk": b"<html>oops", "/empty": b"", "/ol": LAUNCHES, "/stats": STATS}
hits = {}


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def do_GET(self):
        path = self.path.split("&")[0]
        hits[path] = hits.get(path, 0) + 1
        if path == "/hang":
            time.sleep(60)
            return
        if path == "/trickle":
            self.send_response(200); self.send_header("Content-Length", "9000"); self.end_headers()
            try:
                for _ in range(300): self.wfile.write(b"x"); self.wfile.flush(); time.sleep(.4)
            except OSError: pass
            return
        if path == "/cut":
            self.send_response(200); self.send_header("Content-Length", str(len(WEATHER))); self.end_headers()
            self.wfile.write(WEATHER[:900])
            return
        body = LAUNCHES if path == "/launches" and hits[path] % 3 else PAGES.get(path)
        self.send_response(200 if body is not None else 404)
        self.send_header("Content-Length", str(len(body or b""))); self.end_headers()
        self.wfile.write(body or b"")


ThreadingHTTPServer(("127.0.0.1", 8099), Handler).serve_forever()
