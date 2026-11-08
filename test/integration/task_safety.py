#!/usr/bin/env python3
"""Web task against loop() on a running device: reads /api/status and
/api/config in parallel while the config is saved and the sensor cache replaced
every second or two. On a lamp also changes the light and starts short alarm
tests, so the strip is animated while it runs. Fails if the device restarts.

Usage: task_safety.py http://<device> [seconds]
Changes MeasureInterval and the light, and sets them back."""
import json, sys, threading, time, urllib.request

BASE = sys.argv[1]
SECONDS = int(sys.argv[2]) if len(sys.argv) > 2 else 600

def req(path, method="GET", body=None, timeout=8):
    data = None if body is None else json.dumps(body).encode()
    r = urllib.request.Request(BASE + path, data=data, method=method,
                               headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(r, timeout=timeout) as resp:
        return json.loads(resp.read().decode())

original = req("/api/config")["MeasureInterval"]
start = req("/api/status")
print(f"start: {start['SensorID']} {start['Version']}, up {start['UpTimeSeconds']} s, "
      f"heap {start['FreeHeap']}, MeasureInterval {original}")

stop = False
counts = {"reads": 0, "read_errors": 0}
lock = threading.Lock()

def reader(path):
    while not stop:
        try:
            req(path, timeout=5)
            key = "reads"
        except Exception:
            key = "read_errors"
        with lock:
            counts[key] += 1

def lighter():
    tick = 0
    while not stop:
        tick += 1
        try:
            # Colorful (3), campfire (2) and pulse (5) keep loop() pushing pixels.
            req("/api/led", "POST", {"Mode": (3, 2, 5)[tick % 3], "Red": tick % 256,
                                     "Green": 40, "Blue": 80, "Brightness": 5 + tick % 20},
                timeout=5)
            if tick % 60 == 0:
                req("/api/alarm/test?seconds=3", "POST", {}, timeout=5)
            key = "lights"
        except Exception:
            key = "light_errors"
        with lock:
            counts[key] += 1
        time.sleep(0.5)

threads = [threading.Thread(target=reader, args=(p,), daemon=True)
           for p in ("/api/status", "/api/status", "/api/config")]
has_lamp = "lamp" in start["Features"] and start["Light"]["HasStrip"]
original_light = {k: start["Light"][k] for k in ("Mode", "Red", "Green", "Blue", "Brightness")} if has_lamp else None
if has_lamp:
    counts.update(lights=0, light_errors=0)
    threads.append(threading.Thread(target=lighter, daemon=True))
for t in threads:
    t.start()

saves = save_errors = 0
restarts = 0
last_up = start["UpTimeSeconds"]
heaps = [start["FreeHeap"]]
end = time.time() + SECONDS
next_report = time.time() + 60
try:
    while time.time() < end:
        try:
            req("/api/config", "PUT", {"MeasureInterval": 1 if saves % 2 == 0 else 2})
            saves += 1
        except Exception:
            save_errors += 1
        time.sleep(3)
        try:
            status = req("/api/status")
        except Exception:
            continue
        if status["UpTimeSeconds"] < last_up:
            restarts += 1
            print(f"RESTART: up {last_up} s -> {status['UpTimeSeconds']} s")
        last_up = status["UpTimeSeconds"]
        heaps.append(status["FreeHeap"])
        if time.time() >= next_report:
            next_report += 60
            print(f"up {last_up} s, heap {heaps[-1]}, {saves} saves, {counts}", flush=True)
finally:
    stop = True
    for t in threads:
        t.join(timeout=10)
    for _ in range(5):
        try:
            req("/api/config", "PUT", {"MeasureInterval": original})
            if has_lamp:
                req("/api/led", "POST", original_light)
            break
        except Exception:
            time.sleep(2)

time.sleep(3)
final = req("/api/status")
kept = req("/api/config")["MeasureInterval"] == original
print(f"end: up {final['UpTimeSeconds']} s, heap {final['FreeHeap']} (min {min(heaps)}), "
      f"{saves} saves, {save_errors} save errors, {counts}, "
      f"MeasureInterval {'restored' if kept else 'NOT RESTORED'}")
if restarts or final["UpTimeSeconds"] < last_up or not kept:
    raise SystemExit("FAILED")
print("OK")
