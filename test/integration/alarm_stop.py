#!/usr/bin/env python3
"""A sunrise stopped by button 1 stays stopped for the rest of its minute, and
the owner is correct afterwards.

Usage: alarm_stop.py http://<device>
Lights the strip. Sets the alarm to the next minute on every day, and always
restores the stored alarm and the light."""
import json, sys, time, urllib.request

BASE = sys.argv[1]
DAYS = ("Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday")

def req(path, method="GET", body=None):
    data = None if body is None else json.dumps(body).encode()
    r = urllib.request.Request(BASE + path, data=data, method=method,
                               headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(r, timeout=8) as resp:
        return json.loads(resp.read().decode() or "{}")

def status():
    return req("/api/status")

def wait_for(check, seconds, what):
    end = time.time() + seconds
    while time.time() < end:
        s = status()
        if check(s):
            return s
        time.sleep(0.5)
    raise SystemExit(f"FAILED: {what}")

start = status()
if not start["Time"]["IsSynced"]:
    raise SystemExit("the clock is not set")
stored = req("/api/config")["SunriseSettings"]
light = {k: start["Light"][k] for k in ("Mode", "Red", "Green", "Blue", "Brightness")}
print(f"start: {start['SensorID']} {start['Version']}, clock {start['Time']['Local']}, "
      f"alarm {stored['IsActivated']}, owner {start['Light']['Owner']}")

try:
    # An alarm test first: it ends by itself and must hand the owner back.
    req("/api/alarm/test?seconds=2", "POST", {})
    wait_for(lambda s: not s["Alarm"]["IsRunning"], 10, "alarm test did not end")
    owner = wait_for(lambda s: True, 1, "")["Light"]["Owner"]
    print(f"owner after an alarm test: {owner}")
    if owner != "manual":
        raise SystemExit(f"FAILED: owner stayed {owner!r}")

    # Far enough ahead that the save lands before that minute starts.
    while time.localtime().tm_sec > 45:
        time.sleep(1)
    hours, minutes = map(int, status()["Time"]["Local"].split(":"))
    minutes += 1
    hours, minutes = (hours + minutes // 60) % 24, minutes % 60
    alarm = f"{hours:02d}:{minutes:02d}"
    schedule = {"IsActivated": True, "SunriseLightTime": 20.0}
    schedule.update({d: {"IsActive": True, "AlarmTime": alarm} for d in DAYS})
    req("/api/config", "PUT", {"SunriseSettings": schedule})
    print(f"alarm set to {alarm}")

    s = wait_for(lambda s: s["Alarm"]["IsRunning"], 75, "the alarm did not fire")
    print(f"fired at {s['Time']['Local']}, owner {s['Light']['Owner']}")
    time.sleep(3)
    req("/api/button/1", "POST")
    s = wait_for(lambda s: not s["Alarm"]["IsRunning"], 5, "the button did not stop it")
    print(f"stopped at {s['Time']['Local']}, mode {s['Light']['Mode']}, owner {s['Light']['Owner']}")
    if s["Light"]["Owner"] != "button":
        raise SystemExit(f"FAILED: owner is {s['Light']['Owner']!r} after the button")

    checks = 0
    while status()["Time"]["Local"] == alarm:
        s = status()
        checks += 1
        if s["Alarm"]["IsRunning"]:
            raise SystemExit("FAILED: the alarm started again in its minute")
        time.sleep(1)
    print(f"stayed stopped through the rest of the minute ({checks} checks)")
    print("OK")
finally:
    req("/api/config", "PUT", {"SunriseSettings": stored})
    req("/api/led", "POST", light)
    time.sleep(2)
    now = req("/api/config")["SunriseSettings"]
    print("alarm restored" if now == stored else f"ALARM NOT RESTORED: {now}")
