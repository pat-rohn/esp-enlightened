#!/usr/bin/env python3
"""Config save check for a running device: saves under load, then
save+restart cycles.
Compares the whole (redacted) config with the starting state after each
restart. Guards against the "{}" save that reset a D1 mini to defaults.

Usage: config_save.py http://<device> [cycles]
Restarts the device. Changes BufferedValues and sets it back."""
import json, sys, threading, time, urllib.request

BASE = sys.argv[1]
CYCLES = int(sys.argv[2]) if len(sys.argv) > 2 else 5

def req(path, method="GET", body=None, timeout=8):
    data = None if body is None else json.dumps(body).encode()
    r = urllib.request.Request(BASE + path, data=data, method=method,
                               headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(r, timeout=timeout) as resp:
        return resp.status, resp.read().decode()

def config():
    return json.loads(req("/api/config")[1])

def wait_up(min_wait=3):
    time.sleep(min_wait)
    for _ in range(60):
        try:
            s = json.loads(req("/api/status", timeout=3)[1])
            if s["UpTimeSeconds"] < 120:
                return s
        except Exception:
            pass
        time.sleep(1)
    raise SystemExit("device did not come back")

base = config()
orig_bv = base["BufferedValues"]
print("start:", {k: base[k] for k in ("SensorID", "ServerAddress", "UseMQTT", "BufferedValues", "WiFiName")})

stop = False
errors = {"load": 0}
def load():
    while not stop:
        for p in ("/api/status", "/api/config"):
            try:
                req(p, timeout=5)
            except Exception:
                errors["load"] += 1
t = threading.Thread(target=load, daemon=True); t.start()

put_fail = 0
for i in range(30):
    try:
        req("/api/config", "PUT", {"BufferedValues": orig_bv + 1 if i % 2 == 0 else orig_bv})
    except Exception:
        put_fail += 1
    time.sleep(0.3)
time.sleep(2)
stop = True; t.join()
print(f"30 saves under load: {put_fail} PUT errors, {errors['load']} load errors, heap {json.loads(req('/api/status')[1])['FreeHeap']}")

bad = 0
for c in range(CYCLES):
    req("/api/config", "PUT", {"BufferedValues": orig_bv, "ServerAddress": base["ServerAddress"], "UseMQTT": base["UseMQTT"]})
    req("/restart", "POST")
    s = wait_up()
    now = config()
    diff = {k: (base.get(k), now.get(k)) for k in set(base) | set(now) if base.get(k) != now.get(k)}
    print(f"cycle {c+1}: up {s['UpTimeSeconds']} s, {'config kept' if not diff else 'CHANGED: ' + json.dumps(diff)[:300]}")
    bad += bool(diff)
print("RESULT:", "PASS" if bad == 0 else f"FAIL ({bad} cycles changed)")
