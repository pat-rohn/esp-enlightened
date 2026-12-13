# Home Assistant workbook: alarm clock (and wake light) over MQTT

Goal: control the sunrise alarm, and later the kid's wake-up light, from Home
Assistant. The stored config stays as it is, and the device keeps working
when the network, the broker or HA are down.

## Current state (2026-11-23)

| What | In HA today | How |
| --- | --- | --- |
| Sensors (CO2, temperature, …) | yes, discovery | `homeassistant/sensor/<device>_<metric>/config`, state on `iotedge/<device>/state/<metric>` ([ts_mqtt.cpp](lib/uplink/src/ts_mqtt.cpp)) |
| Health diagnostics | yes, discovery | `iotedge/<device>/health` + `availability` |
| Light | only through hand-written YAML | `<MQTTTopic>json/set` / `json/status`, JSON schema ([mqtt_events.h](lib/lamp/src/mqtt_events.h)) |
| Sunrise alarm | **no** | only HTTP: `/api/config` (`SunriseSettings`), `/api/alarm/test`, `/api/status` (`Alarm.IsActivated`, `Alarm.IsRunning`) |
| Wake light | **no** | only HTTP: `/api/config` (`WakeLight`), `/api/status` (`WakeLight.State`, `Fading`) |

The alarm config that has to keep working unchanged:

```json
"SunriseSettings": {
  "IsActivated": false,
  "SunriseLightTime": 20.0,
  "Monday": { "AlarmTime": "8:30", "IsActive": false },
  ...
}
```

## Status (2026-11-23, branch `wake-light`)

Done: H1–H6, F1–F9, F11 (W1–W3), T1–T4 and the cross-repo items. Open: F10
(OTA `update` entity, needs a design in go-iotedge), W4 (override), T5 (HA in
Docker), the security note and the open questions below.

How it turned out, where it differs from the plan above:

- Code: `lib/uplink/src/mqtt_router.*` (H1, one callback, filters subscribed
  per connection, messages handed out in `loop()`), `lib/uplink/src/ha_discovery.*`
  (device block, sensor and health discovery, `ha::Publisher` seam),
  `lib/lamp/src/domain/ha_lamp.*` (H2, W1: entities, state JSON, commands,
  schedule line, next alarm; host-tested), `lib/lamp/src/ha_bridge.*` (H3–H5,
  W2–W3: publishes state when it changes, checked once a second, and the
  sunrise events). `alarm_ha` became `ha_lamp`, as it also covers the wake
  light, display, light and device commands.
- Command topics are `iotedge/<device>/<group>/<field>/set` for the groups
  `alarm`, `wakelight`, `display` and `device` (restart, CO2 calibration).
  The full list is in enlightened-protocol `mqtt/topics.md`.
- The light is announced only when `MQTTTopic` is set (otherwise every device
  would share `json/set`). A light added by hand in HA's YAML on the same
  topics can be removed.
- "ON" from HA keeps a running effect (HA sends it with every brightness
  change); `solid` is the effect for the plain light.
- Light state on MQTT goes out after `/api/status` has the new light, so a
  client reading both agrees (`mqtt_light.py` caught the old order).
- T2: vectors `ha-commands`, `ha-alarm-state`, `ha-wakelight-state`,
  `ha-display-state`, `ha-discovery`; the firmware writes the outputs with
  `HA_VECTORS_WRITE=1`. T3: `enlightened-protocol/ha/`, 7 tests, pass with
  HA 2025.12.4 (at home, pinned) and 2026.10.4. HA skips a second retained
  message on a topic, so live states are fired without the flag there.
- T4 is `test/integration/mqtt_home_assistant.py` (not `mqtt_alarm.py`).
  It passed on AnnaLight and flamelight, as did `mqtt_light.py` and
  `api_contract.py --mutations --commands`.
- Flamelight restarted once, 2026-11-23 22:29, about when a test sent HA's
  birth message (`homeassistant/status` = `online`, which every device on the
  broker gets). It had handled that message fine in an earlier run. The
  reason is not known (no reset reason in `/api/status`, go-iotedge's log
  needs the dashboard login). Suspected: the handler published ~40 discovery
  messages and a health report (HTTP fallback up to 3 s) from inside the MQTT
  poll; on flamelight's weaker Wi-Fi (−68 dBm) a full TCP buffer could block
  long enough for a watchdog. Changed: the handler only sets a flag, discovery
  goes through an outbox at 3 messages per loop pass, and no health report is
  sent there. The live test sends the birth message only with
  `TEST_HA_ONLINE=1`. Not tested on flamelight since, by request. The boot
  log line (`IoT Device setup: ...`) now ends with `- Reset: <reason>`, and
  on ESP32 the reset log sends every boot's reason to go-iotedge, also those
  from while the device was offline (`resets` on the serial console).
- Flash: the Feather with `ENABLE_DISPLAY` was already at 98.6 % and now
  needs 101 %. AnnaLight has no display and is built without it
  (`annalight_ota` in the local `platformio.ini`, 95 %); the Feather example
  env and CI leave the display out too. The S3 still builds the display.

## Principle: HA is a third client of the stored config

The web page and the app change the alarm by sending a `SunriseSettings`
document. The codec checks it, the config is staged, and `loop()` saves it and
calls `sunriseAlarm->applySettings()` ([main.cpp](src/main.cpp),
`checkWebpageTriggers()`). HA goes down the same path:

- no new config keys, no second copy of the schedule, no HA-side automation
  that has to run for the alarm to fire;
- the codec's validation (bad times are refused) and its merge (absent days keep
  their stored schedule, see [configuration_codec.cpp](lib/core/src/domain/configuration_codec.cpp))
  apply to HA commands for free;
- a change from the app or the page also updates HA, because the state goes out
  after every applied config.

## Entities (device `enlightened:<SensorID>`, same HA device as the sensors)

| Entity | HA platform | Backed by |
| --- | --- | --- |
| Alarm | `switch` | `IsActivated` |
| Monday … Sunday | `switch` ×7 | `DaySettings[d].IsActive` |
| Monday time … Sunday time | `text` ×7, pattern `^([01]?\d\|2[0-3]):[0-5]\d$` | `DaySettings[d].AlarmTime` |
| Sunrise duration | `number` | `SunriseLightTime` |
| Test sunrise | `button` | `CSunriseAlarm::requestTest()` |
| Sunrise running | `binary_sensor` | `isRunningOrRequested()` |
| Next alarm (optional) | `sensor`, `device_class: timestamp` | computed from the schedule and the clock |

`text` for the times because HA's MQTT integration has no `time` platform (check
again before implementing). The day entities could get `entity_category: config`
so the device page stays readable.

## Topics

- State: `iotedge/<device>/alarm/state`, retained, one JSON object with all
  fields. Each entity reads its field with a `value_template`.
- Commands: `iotedge/<device>/alarm/<field>/set`, not retained (so a reconnect
  doesn't replay old commands). One subscription: `iotedge/<device>/alarm/+/set`.
- Availability: the existing `iotedge/<device>/availability`.

## Firmware steps

- [x] **H1 Message router.** ArduinoMqttClient has a single `onMessage`
  callback, which `mqtt_events::subscribe()` takes for the light today. Replace
  it with a router that dispatches on `messageTopic()` (light, alarm, later the
  wake light). Subscribing stays "once per new connection" (`mqtt->connect()`).
- [x] **H2 Pure codec `alarm_ha`** (host-tested, `lib/lamp/src/domain/`):
  command topic + payload → partial `{"SunriseSettings": {...}}` document,
  and `SunriseSettings` + running flag → state JSON. Unknown fields and bad
  payloads are ignored and logged, never applied.
- [x] **H3 Apply commands** through the staged-config path, the same one
  `POST /api/config` uses. The test button calls `requestTest()`.
- [x] **H4 Publish state** after connecting, after every `applyStagedConfig()`,
  and when a sunrise starts or ends.
- [x] **H5 Discovery** next to `publishDiscovery()` in `ts_mqtt.cpp`, same
  device block and availability. Only on `HAS_LAMP` builds and only when the
  device reports the `alarm` feature.
- [x] **H6 (optional) Light discovery**: `light`, `schema: json`, on the
  existing `json/status` / `json/set` topics, which replaces the hand-written
  YAML without changing topics.

Each config change from HA writes flash once, the same as a save from the app.
That is fine for the rate a person changes an alarm.

## More HA integration (beyond the alarm)

Found while planning the alarm. Ordered by value for the effort; F1–F4 and F7
first.

### Small fixes to what exists

- [x] **F1 Retain the light state.** `mqtt_events::sendStateTopic()` publishes
  `<MQTTTopic>json/status` without the retain flag. After HA or the broker
  restarts, the light shows "unknown" until someone touches it.
- [x] **F2 Richer device block**, one helper shared by every discovery message
  (sensors, health, alarm, light):
  - `configuration_url: http://<ip>/`: "Visit" link on the HA device page
    (republish when the IP changes);
  - `connections: [["mac", "<mac>"]]`: HA merges the device with router and
    network integrations;
  - `model` from the board or build env, plus `hw_version`.
- [x] **F3 HA birth message.** Subscribe to `homeassistant/status`. On
  `online`, publish discovery and every state again. This covers HA restarting
  while the device stays connected. go-iotedge's broker keeps retained messages
  only in memory, so a broker restart loses them too. The device does publish
  them again on its reconnect, but only through `m_DiscoveredMetrics` and
  `m_DiagnosticsDiscovered`, which F3 should reset in one place.
- [x] **F4 `expire_after` on measurement sensors**, a few times
  `MeasureInterval`, or the deep sleep time on sleeping devices. A dead sensor
  then shows "unavailable" instead of its last value.

### New controls

- [x] **F5 Light effects.** Add `effect: true` and an `effect_list` with the
  `LedStrip::LEDModes` `campfire`, `colorful`, `sunrise` and `pulse` to the
  light's discovery (H6). `parseLightCommand()` and the state JSON need the
  `effect` field.
- [x] **F6 Physical buttons as HA triggers.** `device_automation` discovery
  (`homeassistant/device_automation/<device>_button1_short/config`, …) for
  short and long presses of button 1 and 2. The device publishes the press on
  `iotedge/<device>/button/<n>` and keeps its local action. Lets a button run
  any HA automation.
- [x] **F7 Alarm events.** An `event` entity (or device triggers) with
  `event_types: [sunrise_started, sunrise_finished, sunrise_stopped]`, the last
  one for a stop by button. Together with the "next alarm" timestamp this is
  the main reason to have the alarm in HA: coffee machine, blinds, heating.
- [x] **F8 Buttons**, `entity_category: config`:
  - Restart (same flag as `POST /restart`, so a staged config is saved first);
  - Stop sunrise (`CSunriseAlarm::interruptAlarm()`, run from `loop()`);
  - CO2 calibration (same checks as `/api/sensors/calibrate`: sensor present,
    two minutes of measuring).
- [x] **F9 Display** (brightness and night brightness as `number`s; no backlight switch, the firmware has none). Backlight on/off and brightness as a `light` (or a
  `number`), plus a `number` for `NightBrightness`. Goes through the
  staged-config path like the alarm.

### More work

- [ ] **F10 `update` entity for OTA.** HA shows the installed version next to
  the latest one and offers "Install". This needs a source for the latest
  version and its URL: go-iotedge (which already knows the firmware version
  of every device from health reports) or a release file. HA's install command
  starts the existing OTA path, and the device reports progress in the state
  JSON. Needs a design in go-iotedge first.
- [ ] **F11 Wake light**: see "Kid wake-up light" below (W1–W4).

## Testing

Five layers, cheapest first. T1–T4 run without Home Assistant installed. Each
optional layer skips when its tools are missing, like the protocol vectors do.

- [x] **T1 Firmware host tests** (`pio test -c platformio-tests.ini -e native`):
  - `alarm_ha` codec: `SunriseSettings` → state JSON; every command topic and
    payload → partial document → the codec's merge → the expected
    `SunriseSettings`. Other days and fields stay unchanged.
  - Bad commands change nothing: `25:00`, `8:60`, `abc`, an unknown day or
    field, a non-boolean switch payload, an empty payload, a payload that is
    too long.
  - A command that changes nothing (HA sends `ON` to a switch already on)
    stages no config, so it costs no flash write.
  - Topic router: light, alarm, `homeassistant/status` and unknown topics go
    to the right handler, also with a different `MQTTTopic` and device name.
  - Discovery builders, tested through a small **publisher seam** (an
    interface with `publish(topic, payload, retain)`, `MqttClient` in the
    firmware, a recording fake in the tests). All entities share one device
    block and identifier, `unique_id`s are unique, every command topic has a
    subscription, everything is retained, no topic ends in `/data` or
    `/health`. Includes F1 (light state retained) and F3 (birth message
    publishes everything again).
- [x] **T2 Protocol vectors** in `enlightened-protocol`: `vectors/ha-alarm/`
  with the state JSON, every command (topic, payload, resulting config), and
  the discovery payloads. Schemas in `schemas/`, topics in `mqtt/topics.md`.
  The firmware's native tests compare against them, and go-iotedge gets the
  regression test that alarm topics are ignored.
- [x] **T3 Contract test against real Home Assistant (no broker, no device).**
  `pytest-homeassistant-custom-component` (PyPI) packages HA core's test
  fixtures: an in-process `hass`, a mocked MQTT client (`mqtt_mock`,
  `mqtt_mock_entry`) and `async_fire_mqtt_message()`. The test:
  1. fires the discovery vectors from T2 and checks that HA accepts them
     (HA's own schema validation): entity ids, device classes, units, one
     device;
  2. fires the state vector and checks every entity's state;
  3. calls services (`switch.turn_on`, `text.set_value`, `button.press`, …)
     and checks that `mqtt_mock.async_publish` got the command topic and
     payload from the vectors.

  This catches what only HA knows: a discovery key HA rejects or renamed, a
  `value_template` that doesn't render, a wrong platform option. The package
  is pinned to one HA release and pulls in HA core, so it gets its own venv and
  `requirements.txt` (`enlightened-protocol/ha/`). Pin it to the HA version
  that runs at home and update it when HA is updated. Skip when not installed.
- [x] **T4 Live device test**, `test/integration/mqtt_alarm.py`, written like
  `mqtt_light.py` (plain sockets, no packages):
  - retained discovery and state appear after connecting;
  - each command shows up in `GET /api/config` and survives a restart;
  - a change over `PUT /api/config` shows up on the state topic;
  - Test sunrise (button) gives `Sunrise running` on and off, plus the F7 events;
  - a bad command changes nothing;
  - publishing `online` on `homeassistant/status` brings everything again (F3).

  Restores the config at the end. Run it once with `IngestAuth=enforce`
  (token as password).
- [ ] **T5 End to end (manual or occasional).** A throwaway HA in Docker
  (`homeassistant/home-assistant`, same version as at home), connected to a
  go-iotedge on a test port, with a fresh config (never the live
  `home-assistant/` folder). Checklist: the device page shows all entities and
  the "Visit" link; changing an alarm in HA updates the app; the button
  triggers fire; HA restart and broker restart lose nothing.

## Cross-repo checks

- [x] **go-iotedge** (checked 2026-11-23, `40f5c05`): no change needed for this.
  - `processData()` in `mqtt.go` handles only topics ending in `/health` and
    `/data`, and ignores everything else. `iotedge/<device>/alarm/state` and
    `.../alarm/<field>/set` are never stored as measurements. Rule for the
    firmware: no alarm topic may end in `/data` or `/health`.
  - `OnACLCheck` returns `true`: every client that logged in may publish and
    subscribe to any topic, so HA can send commands and the device can
    subscribe. With `IngestAuth=enforce`, HA logs in with the ingest token as
    password (any username), as it already must.
  - The server's own HA messages go through the inline client and are skipped
    by `OnPublished`, so nothing loops.
- [x] **go-iotedge regression test**: add alarm topics next to the `json/set`
  test in `iotedge_regression_test.go` (no error log, data buffer stays empty).
- [ ] **Security note**: `IngestAuth` defaults to `off`. Then anyone on the LAN
  who can reach port 1883 can change the alarm, as they already can switch the
  light. Use `enforce` when HA controls the alarm. go-iotedge's planned
  per-device ACL (`doc/EDGE_SERVER_WORKBOOK.md`, S3) must then allow HA to
  write `iotedge/+/alarm/+/set` and `<MQTTTopic>json/set`, and each device to
  read only its own command topics.
- [ ] **Discovery format**: go-iotedge's untracked `WORKBOOK.md` plans
  device-based discovery (`homeassistant/device/<sensor-id>/config`). The
  firmware uses one config topic per entity today. Keep that for the alarm too,
  and move everything together if device discovery comes.
- [x] **enlightened-protocol**: add the alarm topics and payloads to
  `mqtt/topics.md`, with vectors for the state JSON and every command.
- [x] **iot-workspace skill**: extend the MQTT table.
- [ ] **enlightened app**: nothing to change (it talks HTTP to the device), but
  test that an alarm changed in HA shows up in the app.

## Kid wake-up light (OK-to-wake)

Done on branch `wake-light` (`55c0d8a`, `6475827`), contract in
enlightened-protocol `1b6c3e6`. No MQTT or HA yet.

What it does: the last `WakeLight.Leds` pixels (0 = off) show red, orange or
green over whatever the rest of the strip shows. A daily `Schedule` of at most
8 entries `{At "HH:MM", State off|red|orange|green, FadeMinutes 0..120}`, with
distinct times, decides the colour. A fade ends at its switch time. Without a
set clock the light shows red. The colours (`Red`, `Orange`, `Green`, each
`{Red, Green, Blue}`) include the brightness. A `PUT /api/config` replaces the
whole schedule and applies live (`checkWebpageTriggers()` calls
`wakeLight->applySettings()`). `/api/status` reports
`WakeLight {State disabled|no-clock|off|red|orange|green, Fading}`.
Code: `lib/lamp/src/domain/wake_light.h` (pure), `lib/lamp/src/wake_light_service.*`.

Same principle as the alarm: HA writes through the staged-config path, and the
light keeps following its schedule without HA.

### Entities

| Entity | HA platform | Backed by |
| --- | --- | --- |
| Wake light | `sensor`, `device_class: enum`, options `disabled`, `no-clock`, `off`, `red`, `orange`, `green` | `CWakeLight::state()`; `Fading` and the next switch as attributes (`json_attributes_topic`) |
| Wake light schedule | `text`, `entity_category: config` | the whole `Schedule` as one line, e.g. `07:30 green 15, 19:30 red 15` |
| Wake light LEDs | `number` 0..`NumberOfLEDs`, `entity_category: config` | `Leds` (0 turns it off) |

- **One schedule entity, not slots.** The list has a variable length and a PUT
  replaces it whole, so one `text` maps 1:1 to it. 8 entries × ~16 characters
  stays well under HA's 255-character limit for `text`. Fixed slots would need
  24 entities (time, state, fade × 8). The firmware parses the line into a
  `{"WakeLight":{"Schedule":[...]}}` document and the codec's checks apply
  (at most 8, distinct times, known states, fade 0..120). A bad line changes
  nothing, and the state topic then shows the stored schedule again.
- **Colours stay on the device page and in the app.** Three `light` entities
  for "the colour shown when red" would confuse in HA.
- **Automations come for free** from the enum sensor: "notify when it turns
  green", "no-clock for 10 minutes → warn the parents".

Topics: state `iotedge/<device>/wakelight/state` (retained JSON: `State`,
`Fading`, `Leds`, `Schedule` line, next switch); commands
`iotedge/<device>/wakelight/<field>/set`. Publish when the state or `Fading`
changes (`run()` checks once a second), after every applied config, and on
connect / HA birth (F3).

### Steps

- [x] **W1 Schedule line codec** (pure, host-tested, next to `wake_light.h`):
  `Schedule` ↔ `"HH:MM state fade, ..."`. Accept `7:30` and `07:30`, extra
  spaces, an empty line for an empty schedule. Write it in a fixed form, sorted
  by time.
- [x] **W2** Subscribe through the H1 router, apply through H3, discovery
  through H5 (only when the build has the lamp and `WakeLight` is in the
  config).
- [x] **W3** Publish state on change (keep the last published state in
  `CWakeLight`'s caller, not in the pure code).
- [ ] **W4 (new firmware feature, optional) Override**: a `select` `auto`,
  `red`, `orange`, `green`, `off` that holds until the next scheduled switch,
  e.g. "green now" on a weekend morning. It is runtime state, not stored, and
  lost on restart. This needs a change in `wake_light::evaluate()` and its host
  tests, and the same field in `/api/status` for the app.

### Tests (adds to T1–T4)

- T1: schedule line round trip, and refusals: 9 entries, two at the same time,
  `purple`, fade 121, `24:00`, junk. A refused line stages nothing. State only
  publishes on a change, not every second.
- T2: `vectors/ha-wakelight/` with state JSON, schedule lines and their
  `Schedule` documents.
- T3: the enum sensor accepts every state; `text.set_value` publishes the
  line unchanged.
- T4 (`AnnaLight`, which has `Leds 0` now): set `Leds` and a schedule over
  MQTT, check `/api/config` and `/api/status`, then set both back.

## Open questions

- Per-day `text` entities or one schedule entity? Per-day is easier to use in
  HA, but adds 14 entities.
- The wake light has one schedule for every day; the alarm has one per
  weekday. Decided 2026-11-23: keep one schedule for every day for now. Suggestion if it comes back: an optional `Days` list per
  schedule entry, with the alarm's weekday names (`["Saturday","Sunday"]`).
  Absent means every day, so stored configs keep working. Two entries may
  then share a time if their days don't overlap. In the HA line:
  `07:30 green 15 Mon-Fri, 08:30 green 15 Sat-Sun, 19:30 red 15`.
  Touches firmware (`evaluate()` looks back across days, codec, page), the
  app (the editor must keep `Days`, or a save from an old app drops them) and
  enlightened-protocol. W4 stays useful for holidays.
- Publish a "next alarm" timestamp? It is useful for HA automations
  (heating, coffee) but needs the computation on the device.
