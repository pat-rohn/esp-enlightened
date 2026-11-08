#!/usr/bin/env python3
"""The lamp's MQTT side, through the real broker: commands on json/set reach the
strip, partial commands leave the rest alone, bad ones are ignored, and json/status
follows changes made over the web API, by button 1 and by a sunrise.

Usage: mqtt_light.py http://<device> <broker-host> [port]
Changes the light and sets it back. Sends no password: the broker must allow that."""
import json, socket, struct, sys, time, urllib.request

BASE = sys.argv[1]
BROKER = sys.argv[2]
PORT = int(sys.argv[3]) if len(sys.argv) > 3 else 1883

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

class Mqtt:
    def __init__(self):
        self.sock = socket.create_connection((BROKER, PORT), timeout=5)
        client_id = f"mqtt-light-test-{int(time.time())}"
        body = encoded("MQTT") + bytes([4, 2]) + struct.pack("!H", 60) + encoded(client_id)
        self.sock.sendall(packet(0x10, body))
        kind, payload = self.read()
        if kind != 0x20 or payload[1] != 0:
            raise SystemExit(f"broker refused the connection: {payload!r}")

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

    def next_state(self, seconds):
        """The next state message, or None."""
        end = time.time() + seconds
        while time.time() < end:
            self.sock.settimeout(max(0.1, end - time.time()))
            try:
                kind, payload = self.read()
            except socket.timeout:
                return None
            if kind == 0x30:
                length = struct.unpack("!H", payload[:2])[0]
                return json.loads(payload[2 + length:].decode())
        return None

failures = []
def check(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}{'' if ok else ': ' + str(detail)}")
    if not ok:
        failures.append(name)

config = req("/api/config")
topic = config["MQTTTopic"]
start = req("/api/status")["Light"]
original = {k: start[k] for k in ("Mode", "Red", "Green", "Blue", "Brightness")}
print(f"{config['SensorID']}, topic {topic!r}")
mqtt = Mqtt()
mqtt.subscribe(topic + "json/status")
time.sleep(0.5)
while mqtt.next_state(0.5):
    pass

def light():
    return req("/api/status")["Light"]

try:
    mqtt.publish(topic + "json/set", json.dumps(
        {"state": "ON", "brightness": 20, "color": {"r": 10, "g": 20, "b": 30}}))
    state = mqtt.next_state(5)
    now = light()
    check("full command reaches the strip",
          (now["Red"], now["Green"], now["Blue"], now["Brightness"], now["Mode"], now["Owner"]) ==
          (10, 20, 30, 20, 0, "mqtt"), now)
    check("full command answers on json/status", state is not None and state["state"] == "ON" and
          state["brightness"] == 20 and state["color"] == {"r": 10, "g": 20, "b": 30}, state)

    mqtt.publish(topic + "json/set", '{"brightness":30}')
    state = mqtt.next_state(5)
    now = light()
    check("a brightness alone keeps the colour and state",
          (now["Red"], now["Mode"], now["Brightness"]) == (10, 0, 30), now)
    check("... and json/status says so", state is not None and state["color"]["r"] == 10 and
          state["state"] == "ON", state)

    mqtt.publish(topic + "json/set", '{"brightness":255}')
    mqtt.next_state(5)
    check("brightness above 100 is clamped", light()["Brightness"] == 100, light())

    mqtt.publish(topic + "json/set", '{"brightness":20}')
    mqtt.next_state(5)
    for bad in ("toggle", "{}", '{"state":"MAYBE"}'):
        mqtt.publish(topic + "json/set", bad)
        check(f"bad command {bad!r} changes nothing", mqtt.next_state(1.5) is None)
    for other in ("set", "switch"):
        mqtt.publish(topic + other, "ON")
        check(f"{other!r} is not listened to any more", mqtt.next_state(1.5) is None)

    req("/api/led", "POST", {"Red": 40, "Green": 50, "Blue": 60})
    state = mqtt.next_state(5)
    check("a web request reaches json/status", state is not None and
          state["color"] == {"r": 40, "g": 50, "b": 60}, state)

    req("/api/alarm/test?seconds=2", "POST", {})
    state = mqtt.next_state(5)
    check("a sunrise starting reaches json/status", state is not None and state["state"] == "ON", state)
    state = mqtt.next_state(6)
    check("a sunrise ending reaches json/status", state is not None and state["state"] == "OFF", state)

    req("/api/alarm/test?seconds=30", "POST", {})
    time.sleep(2)
    while mqtt.next_state(0.3):
        pass
    req("/api/button/1", "POST")
    state = mqtt.next_state(5)
    check("button 1 stopping a sunrise reaches json/status", state is not None and
          state["state"] == "OFF", state)
finally:
    req("/api/led", "POST", original)
    time.sleep(1)
    print("light restored:", light())

if failures:
    raise SystemExit(f"FAILED: {', '.join(failures)}")
print("OK")
