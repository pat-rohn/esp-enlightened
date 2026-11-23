#!/usr/bin/env python3
"""Home Assistant over MQTT, through the real broker: discovery, the alarm and
wake light entities' state and commands, sunrise events, button triggers, light
effects and HA's birth message. Changes made over MQTT must reach the config,
changes over the web API must reach the state topics.

Usage: mqtt_home_assistant.py http://<device> <broker-host> [port]
Env MQTT_PASSWORD: the ingest token, when go-iotedge enforces it.
Env TEST_HA_ONLINE=1 also publishes HA's birth message, which every device
on the broker answers.
Changes the alarm, the wake light and the light, and sets them all back."""
import json, os, socket, struct, sys, time, urllib.request

BASE = sys.argv[1]
BROKER = sys.argv[2]
PORT = int(sys.argv[3]) if len(sys.argv) > 3 else 1883
PASSWORD = os.environ.get("MQTT_PASSWORD", "")

def req(path, method="GET", body=None):
    data = None if body is None else json.dumps(body).encode()
    r = urllib.request.Request(BASE + path, data=data, method=method,
                               headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(r, timeout=8) as resp:
        return json.loads(resp.read().decode() or "{}")

def encoded(text):
    raw = text.encode()
    return struct.pack("!H", len(raw)) + raw

def packet(kind, payload):
    length = len(payload)
    header = bytearray([kind])
    while True:
        byte = length % 128
        length //= 128
        header.append(byte | 0x80 if length else byte)
        if not length:
            return bytes(header) + payload

def matches(filter_, topic):
    f, t = filter_.split("/"), topic.split("/")
    for i, level in enumerate(f):
        if level == "#":
            return True
        if i >= len(t) or (level != "+" and level != t[i]):
            return False
    return len(f) == len(t)

class Mqtt:
    def __init__(self):
        self.sock = socket.create_connection((BROKER, PORT), timeout=5)
        client_id = f"ha-test-{int(time.time())}"
        flags = 2
        tail = b""
        if PASSWORD:
            flags |= 0xC0
            tail = encoded("ha-test") + encoded(PASSWORD)
        body = encoded("MQTT") + bytes([4, flags]) + struct.pack("!H", 60) + encoded(client_id) + tail
        self.sock.sendall(packet(0x10, body))
        kind, payload = self.read()
        if kind != 0x20 or payload[1] != 0:
            raise SystemExit(f"broker refused the connection: {payload!r}")
        self.backlog = []

    def read_exact(self, count):
        data = b""
        while len(data) < count:
            chunk = self.sock.recv(count - len(data))
            if not chunk:
                raise SystemExit("broker closed the connection")
            data += chunk
        return data

    def read(self):
        kind = self.read_exact(1)[0]
        length, shift = 0, 0
        while True:
            byte = self.read_exact(1)[0]
            length |= (byte & 0x7F) << shift
            shift += 7
            if not byte & 0x80:
                return kind & 0xF0, self.read_exact(length)

    def subscribe(self, topic):
        self.sock.sendall(packet(0x82, struct.pack("!H", 1) + encoded(topic) + b"\x00"))

    def publish(self, topic, text):
        self.sock.sendall(packet(0x30, encoded(topic) + text.encode()))

    def message(self, seconds):
        """(topic, payload) of the next publish, or None."""
        end = time.time() + seconds
        while time.time() < end:
            self.sock.settimeout(max(0.1, end - time.time()))
            try:
                kind, payload = self.read()
            except socket.timeout:
                return None
            if kind == 0x30:
                length = struct.unpack("!H", payload[:2])[0]
                return payload[2:2 + length].decode(), payload[2 + length:].decode()
        return None

    def drain(self, seconds=0.5):
        got = []
        while (m := self.message(seconds)) is not None:
            got.append(m)
        return got

    def wait(self, filter_, seconds, predicate=lambda payload: True):
        """The payload of the first message on `filter_` that passes, or None."""
        end = time.time() + seconds
        while time.time() < end:
            m = self.message(end - time.time())
            if m is None:
                return None
            if matches(filter_, m[0]) and predicate(m[1]):
                return m[1]
        return None

failures = []
def check(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}{'' if ok else ': ' + str(detail)}")
    if not ok:
        failures.append(name)

def as_json(text):
    try:
        return json.loads(text)
    except ValueError:
        return None

config = req("/api/config")
device = config["SensorID"]
light_topic = config["MQTTTopic"]
original = {"SunriseSettings": config["SunriseSettings"], "WakeLight": config["WakeLight"]}
start = req("/api/status")["Light"]
original_light = {k: start[k] for k in ("Mode", "Red", "Green", "Blue", "Brightness")}
print(f"{device}, light topic {light_topic!r}")

def light_mode(want, seconds=3):
    """/api/status follows the strip within a loop pass or two."""
    end = time.time() + seconds
    while time.time() < end:
        if req("/api/status")["Light"]["Mode"] == want:
            return True
        time.sleep(0.2)
    return False

def command(group, field, payload):
    mqtt.publish(f"iotedge/{device}/{group}/{field}/set", payload)

def alarm_state(predicate, seconds=6):
    text = mqtt.wait(f"iotedge/{device}/alarm/state", seconds, lambda p: predicate(json.loads(p)))
    return None if text is None else json.loads(text)

def wake_state(predicate, seconds=6):
    text = mqtt.wait(f"iotedge/{device}/wakelight/state", seconds, lambda p: predicate(json.loads(p)))
    return None if text is None else json.loads(text)

mqtt = Mqtt()
mqtt.subscribe("homeassistant/#")
mqtt.subscribe(f"iotedge/{device}/#")
mqtt.subscribe(light_topic + "json/status")
retained = mqtt.drain(1.5)
discovery = {t: p for t, p in retained if t.startswith("homeassistant/") and f"/{device}_" in t}
states = {t: p for t, p in retained if t.startswith(f"iotedge/{device}/")}

try:
    for entity in ("light/%s_light", "switch/%s_alarm", "switch/%s_alarm_monday", "text/%s_alarm_monday_time",
                   "number/%s_sunrise_duration", "sensor/%s_next_alarm", "event/%s_sunrise_event",
                   "sensor/%s_wake_light", "text/%s_wake_light_schedule", "button/%s_restart",
                   "device_automation/%s_button_1"):
        topic = f"homeassistant/{entity % device}/config"
        check(f"discovery {entity % device} is retained", topic in discovery, sorted(discovery)[:5])
    payload = as_json(discovery.get(f"homeassistant/switch/{device}_alarm/config", "{}")) or {}
    check("discovery links the device page",
          (payload.get("device") or {}).get("configuration_url", "").startswith("http://"), payload.get("device"))
    alarm = as_json(states.get(f"iotedge/{device}/alarm/state", ""))
    check("alarm state is retained and matches the config", alarm is not None and
          alarm["Enabled"] == config["SunriseSettings"]["IsActivated"], alarm)
    wake = as_json(states.get(f"iotedge/{device}/wakelight/state", ""))
    check("wake light state is retained", wake is not None and wake["Leds"] == config["WakeLight"]["Leds"], wake)
    light = as_json(states.get(light_topic + "json/status", "") or "")

    # Alarm commands reach the config and come back on the state topic.
    command("alarm", "monday_time", "6:05")
    state = alarm_state(lambda s: s["Monday"]["Time"] == "06:05")
    check("monday_time reaches the state topic", state is not None, state)
    check("... and the config", req("/api/config")["SunriseSettings"]["Monday"]["AlarmTime"] == "06:05")
    command("alarm", "monday", "OFF" if config["SunriseSettings"]["Monday"]["IsActive"] else "ON")
    want = not config["SunriseSettings"]["Monday"]["IsActive"]
    check("a day switch reaches the state topic", alarm_state(lambda s: s["Monday"]["On"] == want) is not None)
    command("alarm", "duration", "7")
    check("duration reaches the config", alarm_state(lambda s: s["Duration"] == 7) is not None and
          req("/api/config")["SunriseSettings"]["SunriseLightTime"] == 7)
    command("alarm", "monday_time", "25:00")
    check("a bad time changes nothing", alarm_state(lambda s: True, 2) is None and
          req("/api/config")["SunriseSettings"]["Monday"]["AlarmTime"] == "06:05")
    req("/api/config", "PUT", {"SunriseSettings": {"Tuesday": {"AlarmTime": "05:55"}}})
    check("a change over the web API reaches the state topic",
          alarm_state(lambda s: s["Tuesday"]["Time"] == "05:55") is not None)
    if config["SunriseSettings"]["IsActivated"]:
        command("alarm", "enabled", "ON")
        check("ON while armed is ignored (no state, no write)", alarm_state(lambda s: True, 2) is None)
        command("alarm", "enabled", "OFF")
        check("the alarm switch reaches the state topic",
              alarm_state(lambda s: not s["Enabled"]) is not None)
    command("alarm", "enabled", "ON")
    state = alarm_state(lambda s: s["Enabled"])
    check("the alarm switch reaches the state topic", state is not None, state)
    req("/api/config", "PUT", {"SunriseSettings": {"Monday": {"IsActive": True}}})
    state = alarm_state(lambda s: s["Monday"]["On"])
    check("next alarm is set while the alarm is armed", state is not None and state["Next"] is not None, state)
    command("alarm", "enabled", "OFF")
    state = alarm_state(lambda s: not s["Enabled"])
    check("next alarm is empty while disarmed", state is not None and state["Next"] is None, state)

    # Wake light.
    command("wakelight", "leds", "2")
    check("wake light LEDs reach the config", wake_state(lambda s: s["Leds"] == 2) is not None and
          req("/api/config")["WakeLight"]["Leds"] == 2)
    command("wakelight", "schedule", "6:00 orange, 07:00 green 5, 20:00 red")
    state = wake_state(lambda s: s["Schedule"] == "06:00 orange, 07:00 green 5, 20:00 red")
    check("the schedule line reaches the state topic", state is not None, state)
    check("... and the config", [e["At"] for e in req("/api/config")["WakeLight"]["Schedule"]] ==
          ["06:00", "07:00", "20:00"])
    command("wakelight", "schedule", "07:00 purple")
    check("a bad schedule changes nothing", wake_state(lambda s: True, 2) is None and
          len(req("/api/config")["WakeLight"]["Schedule"]) == 3)
    check("the wake light reports a state", req("/api/status")["WakeLight"]["State"] in
          ("off", "red", "orange", "green"), req("/api/status").get("WakeLight"))

    # Sunrise events and the buttons.
    mqtt.drain(0.3)
    command("alarm", "test", "PRESS")
    event = mqtt.wait(f"iotedge/{device}/alarm/event", 5)
    check("test sunrise sends sunrise_started", as_json(event or "") == {"event_type": "sunrise_started", "test": True},
          event)
    check("... and Running", alarm_state(lambda s: s["Running"], 3) is not None)
    command("alarm", "stop", "PRESS")
    event = mqtt.wait(f"iotedge/{device}/alarm/event", 5)
    check("stop sends sunrise_stopped", as_json(event or "") == {"event_type": "sunrise_stopped", "test": True}, event)
    check("... and Running is off", alarm_state(lambda s: not s["Running"], 4) is not None)
    req("/api/alarm/test?seconds=2", "POST", {})
    events = []
    end = time.time() + 6
    while time.time() < end and len(events) < 2:
        e = mqtt.wait(f"iotedge/{device}/alarm/event", end - time.time())
        if e is not None:
            events.append(json.loads(e)["event_type"])
    check("a short sunrise starts and finishes", events == ["sunrise_started", "sunrise_finished"], events)
    req("/api/button/1", "POST")
    check("button 1 fires the device trigger",
          mqtt.wait(f"iotedge/{device}/button/1", 4, lambda p: p == "short_press") is not None)

    # Light effects.
    time.sleep(1)
    mqtt.drain(0.5)
    mqtt.publish(light_topic + "json/set", '{"state":"ON","effect":"campfire"}')
    state = as_json(mqtt.wait(light_topic + "json/status", 5, lambda p: json.loads(p).get("effect") == "campfire")
                    or "")
    check("an effect reaches json/status", state is not None, state)
    check("... and the strip", light_mode(2))
    mqtt.publish(light_topic + "json/set", '{"state":"ON","brightness":30}')
    state = as_json(mqtt.wait(light_topic + "json/status", 5) or "")
    check("ON with a brightness keeps the effect", state is not None and state.get("effect") == "campfire" and
          light_mode(2), state)
    mqtt.publish(light_topic + "json/set", '{"effect":"solid"}')
    state = mqtt.wait(light_topic + "json/status", 5, lambda p: json.loads(p).get("effect") == "solid")
    check("solid goes back to the plain light", state is not None and light_mode(0), state)

    # HA's birth message brings discovery and state again. It reaches every
    # device on the broker, so only with TEST_HA_ONLINE=1.
    if os.environ.get("TEST_HA_ONLINE") == "1":
        mqtt.drain(0.3)
        mqtt.publish("homeassistant/status", "online")
        again = mqtt.drain(2.5)
        topics = {t for t, _ in again}
        check("HA online: discovery again", f"homeassistant/switch/{device}_alarm/config" in topics, len(topics))
        check("HA online: state again", f"iotedge/{device}/alarm/state" in topics)
    else:
        print("skip HA online (reaches every device; TEST_HA_ONLINE=1 to run it)")

    # Restarted HA reads the retained light state.
    reader = Mqtt()
    reader.subscribe(light_topic + "json/status")
    check("the light state is retained", reader.wait(light_topic + "json/status", 3) is not None)
finally:
    req("/api/config", "PUT", original)
    req("/api/led", "POST", original_light)
    time.sleep(1)
    after = req("/api/config")
    print("restored:", after["SunriseSettings"] == original["SunriseSettings"] and
          after["WakeLight"] == original["WakeLight"])

if failures:
    raise SystemExit(f"FAILED: {', '.join(failures)}")
print("OK")
