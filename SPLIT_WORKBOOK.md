# Split workbook: libraries, apps and a protocol repo

Goal: get the firmware ready for more than one device image (today's WiFi
firmware, a BLE alarm clock, a LoRaWAN sensor node) without copying code
between them. The split happens inside this repo first. Only the wire
contracts move to a repo of their own.

This workbook covers the preparation only:

- **S1** puts seams (interfaces and injected settings) into the current code.
- **S2** moves the code into local libraries and firmware apps.
- **S3** creates `enlightened-protocol`.
- **S4** makes the controller run without go-iotedge (or any server).

The BLE alarm clock and the LoRaWAN node come later and get their own
workbooks. They are the reason for the design choices here.

## Why not many repos

One person maintains this. Most changes cross module borders: a new config key
touches the codec, the web page, the app and often a service. Separate library
repos would turn each of those changes into several PRs and version bumps.
What really has several consumers in different languages is the **protocol**:

- the firmware sends it,
- go-iotedge reads it,
- the app mirrors the config keys,
- and later a LoRa codec runs on the network server.

That is the only part that gets its own repo.

## Current state (2026-11-03, branch `display`)

About 10k lines in `src/`. Coupling that blocks a split:

| Problem | Where |
| --- | --- |
| `main.cpp` (861 lines) holds every global and does all the wiring: WiFi connect, AP, mDNS, MQTT session, health, deep sleep, measuring | `src/main.cpp` |
| Modules read the global config instead of being given what they need. Calls to `configman::getConfig()`: main.cpp 78, handle_buttons.cpp 7, display_service.cpp 6, webpage.cpp 4, serial_console.cpp 1 | see counts |
| Display reads WiFi directly (`WiFi.status/RSSI/SSID/localIP/softAPIP/macAddress`) | `src/display/display_service.cpp:570-601` |
| The timeseries base class does HTTP itself (`postData`, `initDevice`, `reportHealth`), MQTT inherits it | `src/timeseries/timeseries.cpp` |
| Logger has its own HTTPClient; online state is a public flag set from `main.cpp` | `src/logging.cpp`, `logging.h` |
| `DeviceHealth::WiFiRSSI` assumes WiFi | `src/timeseries/timeseries.h` |
| Offline mode means `timeSeries == nullptr`, checked by callers | `main.cpp` (`reportDeviceHealth`, `measureAndSendSensorData`) |
| Display depends on `sunrise::CSunriseAlarm` and `sensor::getCachedValues()` | `display_service.h/.cpp` |
| `ota_update::begin()` takes the whole `Configuration` | `src/ota_update.h` |
| Host tests include sources by relative path (`#include "../../../src/config.cpp"`), so any move breaks them | `test/host/*.cpp` |
| `web_assets.py` writes into `src/` | `extra_scripts/web_assets.py:22` |

## Decisions (2026-11-06)

- **Branch:** S1 starts on a new branch `split` taken from `display`.
- **ESP8266 scope:** the ESP8266 (`d1_mini_lite`) is a simple sensor node:
  WiFi (station + setup AP), sensors, upload over HTTP/MQTT, the device
  page/API for setup, and the sensor indication (CO2 or temperature colour on
  the WS2812). **Not on ESP8266:** Olimex display, sunrise alarm, light presets
  and buttons, HA light control, OTA, LoRaWAN, Bluetooth. Libraries that are
  ESP32-only say so in `library.json` (`"platforms": "espressif32"`) and carry
  no `#ifdef ESP8266`.
  - OTA on the D1 mini is probably broken already: the image is 531,553 bytes,
    and the sketch area is 958,448 bytes, so only about 427 KB is free for
    the new image. ESP8266 OTA needs room for the whole new image. Dropping
    it costs nothing real.
  - The API stays the same on every board. Routes for missing features stay
    registered and answer `503 "… is not available on this device"`, as
    `/api/alarm/test` already does. No `kApiVersion` bump.
  - `/api/status` gets an additive `Features` list (e.g.
    `["sensors","leds","lamp","alarm","display","ota"]`). The app and the
    device page show the light and alarm controls only for listed features;
    a missing `Features` (older firmware) means "everything". Without it the
    app would offer light and alarm controls on any D1 mini with a WS2812,
    because it decides on `NumberOfLEDs > 0` alone
    (`enlightened/src/app/led-detail/led-detail.component.ts:118`).
  - `Configuration` and its codec stay complete on every board (core is
    portable), so a config saved through the app keeps its alarm and display
    keys on an ESP8266. It costs a few hundred bytes of RAM.
- **Display → alarm dependency:** none. The display only calls
  `isRunning()` and `progress()` on the sunrise alarm, plus the button-1
  callback it already gets. It receives a
  `std::function<SunriseState()>` (`{bool running; double progress;}`) like
  the other sources in S1.1, so `lib/display` depends on core only.
- **D1 minis used as lamp or alarm:** not a blocker. They stay on the last
  firmware before S2.7 or move to an ESP32.
- **`ConfigVersion`:** deferred. S1.4 changes no keys, so there is nothing to
  migrate. Add it with the first rename or move of a stored key; new keys
  don't need it (the stored config is parsed leniently).
- **Protocol repo:** JSON Schema, hand-written encoders/decoders and shared
  test vectors. No code generation: there are about six bodies, and the
  vectors catch drift. Revisit if the contracts grow a lot.

## Baseline (2026-11-06, `display` at 4af2429)

| Env | Flash | RAM |
| --- | --- | --- |
| `d1_mini_lite` | 531,553 / 958,448 (55.5%) | 43,732 / 81,920 (53.4%) |
| `featheresp32` | 1,267,949 / 1,310,720 (96.7%) | 54,340 / 327,680 (16.6%) |
| `waveshare-esp32-s3-n8r8` | 1,219,557 / 3,342,336 (36.5%) | 52,728 |

The Feather is at 96.7% of its app partition. Every seam has to stay
flash-neutral there, and BLE will not fit without a different partition
table.

Test device: `DisplayTest` (Feather HUZZAH32 + MOD-LCD2.8RTP Rev B), on USB
`/dev/ttyUSB0` and at 192.168.1.201, MQTT on. `api_contract.py --mutations
--commands` and `check_page.py` pass against it at 4af2429.

## Status (2026-11-06, branch `split`)

**S1 done**, with less than planned. Each seam was flashed to DisplayTest and
checked (WiFi, mDNS, display, MQTT, init/health/log to go-iotedge).

| Commit | Seam |
| --- | --- |
| `7a7908c` | Reading cache (`readings.h`) apart from the sensor drivers; display gets its I2C bus from main |
| `3201a49` | `uplink/ingest_codec`: one encoder per ingest body, host-tested; one HTTP POST helper |
| `c5d69b4` | `link/wifi_link`: station connect, setup AP, mDNS; display gets link status from the app |
| `4eec15c` | Display gets `SunriseState` through a callback |
| `1a18f0a` | `uplink/mqtt_session` and the logger move to `uplink/` |

Flash after S1: Feather 1,267,469 (−480 B), S3 1,219,077, D1 mini 531,097.
`main.cpp` 861 → 709 lines.

Changed or dropped from the plan, and why:

- **S1.1 settings injection: reduced.** `configman` is part of core, and
  every library may depend on core, so reading the config there is not a
  wrong-direction dependency. Only the real cross-library edges were cut
  (sensor cache, I2C bus, sunrise, WiFi). After S1 no file includes anything
  outside core and its own planned library.
- **S1.2 `ILink` interface: not added.** There is one link (WiFi); the
  display takes a plain `LinkStatus` struct from the app. The BLE work can
  extract an interface when there is a second implementation.
- **S1.3 `IUplink`: reduced** to the codec, the HTTP helper and the MQTT
  session. `CTimeseries` already has virtual `newValue/sendData/initDevice/
  reportHealth`. No `NullUplink`: offline mode is two null checks.
- **S1.4 config sections: dropped.** Pure renaming across ~100 call sites
  with no library needing it.
- **S1.5 `Device` struct: not done.** `main.cpp` is the WiFi app's
  composition root and moves as a whole in S2.

**S2 done.**

| Commit | Step |
| --- | --- |
| `0b0beca` | `lib/core`; `config.h` → `configman.h` (16 installed libraries ship a `config.h`); `version_gen.py` writes into `lib/core/src` |
| `efa8459` | `lib/leds`, `lib/lamp`, `lib/ota` |
| `3da4885` | `lib/sensors`, `lib/link`, `lib/uplink`, `lib/display`; fixes `MyWire`, a copy of `Wire` made during static init that the new link order made empty (touch not found) |
| `6358663` | ESP8266 scope cut: lamp and OTA are ESP32-only (`library.json` platform filter, `src/build_features.h`); lamp and alarm routes answer 503; `/api/status` `Features`; device page and `api_contract.py` follow it |
| `07ebc96` | Unused PubSubClient dropped; S3 env in CI |
| `7cc2642` | README code layout and board table, `DESIGN.md` tree, path note in `BUGS.md` |

Flash after S2: Feather 1,269,965 (+2 KB vs. baseline), S3 1,221,809,
D1 mini 503,548 (−28 KB). Deviations:

- **`src/` stays the WiFi app**; no `apps/wifi-node/` yet. With one app,
  moving it would only change every `platformio.ini`, CI and the page
  scripts. Move it when the second app (BLE clock) arrives.
- **Host tests still include sources by relative path**, now from `lib/`;
  building libraries in the native env was not needed.
- **No `dependencies` in `library.json`.** The envs keep their `lib_deps`;
  the ESP8266 env never listed LovyanGFX, and the lamp and OTA libraries use
  only the framework and NeoPixel/ArduinoMqttClient, which the env needs anyway.
- Not tested on a real ESP8266: the D1 mini build compiles, but no D1 mini
  was connected. Check `api_contract.py` and the device page on one.

**S3 done (local).** `../enlightened-protocol` is a local git repo
(`861b074`), not published. It holds JSON Schemas for the four ingest bodies
and the device API (status with `Features`, config), MQTT topics, vectors
taken from the firmware codec, the stored-config fixture and real
`/api/status` answers, and `check.py`.

| Repo | Commit (branch) | Test |
| --- | --- | --- |
| esp-enlightened | `c547115` (`split`) | `test_protocol_vectors.cpp`: builds each body byte for byte |
| go-iotedge | `743fefd` (`protocol-vectors`) | `TestProtocolVectors*`: strict decode (unknown fields fail) and compare |
| enlightened | `0ca1fb4`, `61688c0` (`split`) | `Features` gating in the app; `npm run check:protocol`: config keys, editable fields, `DeviceFeature` |

All three skip when `../enlightened-protocol` is missing, so CI and other
checkouts keep passing. A renamed field in a vector fails the firmware and
go-iotedge tests; a renamed config key fails the app check (verified).

S3.7 (2026-11-07): `../enlightened-protocol` tagged `v1.0.0` (`5beae26`);
the firmware CI checks it out at that tag and sets `ENLIGHTENED_PROTOCOL_DIR`,
and with the variable set missing vectors fail instead of being ignored
(`9cf4233`). Still to do by hand: create `pat-rohn/enlightened-protocol` on
GitHub (public, like the other three) and push `main` and the tag. Until
then the firmware CI fails on the checkout step.

## Rules for all phases

1. **Each phase changes no behaviour.** The device page, HTTP API v2,
   `kApiVersion`, the stored `config.json` keys, the MQTT topics and the HTTP
   bodies to go-iotedge all stay byte-identical. Renames on the wire
   (`wifi_rssi` → `rssi`) are a later, deliberate contract change. The one
   planned exception is the ESP8266 scope cut, which is its own commit (S2.7).
   S4 (run without go-iotedge) changes behaviour on purpose and is its own
   phase; it keeps the wire contracts unchanged.
2. Every commit builds `d1_mini_lite` and `featheresp32` and passes the host
   tests. Small commits: one seam or one library per commit.
3. Keep the rules from `DESIGN.md` and the display workbook: loop-only bus
   access, the web task only stages config, and no blocking work in display
   code.
4. Record flash and RAM per env before S1 and after each phase (the
   `pio run` summary). A seam that costs more than a few KB needs a reason.

## Phase S1: seams in place

Everything stays in `src/`. Only the dependencies change.

### S1.0 Baseline

- [ ] Record flash/RAM for `d1_mini_lite`, `featheresp32`, `waveshare-esp32-s3-n8r8`.
- [ ] Run `test/integration/api_contract.py` and `test/web/check_page.py`
      against a live device and keep the output as the reference.

### S1.1 Inject settings instead of reading the global config

Each module gets its settings section or a narrow callback in its constructor
or `begin()`. Modules that must see live changes (the display re-reads mode,
brightness and night hours every tick) get an accessor for just their
section, e.g. `std::function<const DisplaySettings&()>`. They must not keep a
reference to the global config, because `applyStagedConfig()` swaps it.

| Module | Needs | Change |
| --- | --- | --- |
| `handle_buttons` | `LightLow/Medium/High`, `Button2GetURL` | Becomes a small class in `led/` with a light-presets accessor; the `Button2GetURL` call goes through the uplink or an `IHttpGet` (S1.3) |
| `display_service` | `Display`, `AlarmSettings`, `MeasureInterval`, info-screen fields | Accessors for the three sections; the info screen gets a `DeviceInfo` struct from the app (name, firmware, link status) |
| `display_service` → sunrise | `isRunning()`, `progress()` | A `std::function<SunriseState()>` instead of `CSunriseAlarm*` |
| `display_service` → sensors | cached values | A `std::function<const std::map<String, SensorData>&()>` instead of calling `sensor::getCachedValues()` |
| `webpage` | `ApiToken`, `NumberOfLEDs`, full config for `/api/config` | Keeps `configman` (it *is* the config API), but token and LED count come from the app; this stays the one module allowed to see the whole config |
| `ota_update` | hostname, password | Takes `OtaSettings{name, password}` |
| `serial_console` | serialized config | Gets a callback |
| `sensors` | pins | Already passed as arguments; keep it that way |

- [ ] `handle_buttons` → `led::CButtonActions`.
- [ ] Display: settings accessors, sensor-values source, `DeviceInfo`.
- [ ] `ota_update`, `serial_console` narrowed.
- [ ] Afterwards `grep getConfig src/` hits only `main.cpp`, `config*.cpp`
      and `webpage.cpp`.

### S1.2 `ILink`: the network link

New `src/link/link.h`:

```cpp
struct LinkStatus { bool up; bool accessPoint; int rssi; String address; String name; };
class ILink {
public:
  virtual ~ILink() = default;
  virtual bool begin() = 0;     // connect, or open the setup AP
  virtual void loop() = 0;      // reconnect, MDNS.update() on ESP8266
  virtual LinkStatus status() const = 0;
  virtual void shutdown() = 0;  // before deep sleep / restart
};
```

- [ ] `link/wifi_link.cpp`: moves `tryConnect`, `createAccesPoint`,
      `startMdns`, `currentIP`, `isAccessPoint`, the AP addresses and the
      ESP8266/ESP32 `#ifdef`s out of `main.cpp`. The 30 s restart on a failed
      connect and the AP fallback for unconfigured devices stay as they are.
- [ ] `link/null_link`: for future apps and tests only. Offline mode opens
      the AP today, so on the WiFi firmware offline is `WifiLink` in AP mode.
- [ ] Display info screen and `DeviceHealth` read `ILink::status()`. The wire
      field stays `wifi_rssi`.
- [ ] The display's `LinkStatus` (AP / MQTT state) becomes this struct plus
      the uplink status from S1.3.

### S1.3 `IUplink`: where data goes

```cpp
struct UplinkCaps { bool buffered; bool downlink; bool remoteLog; };
class IUplink {
public:
  virtual ~IUplink() = default;
  virtual UplinkCaps caps() const = 0;
  virtual bool initDevice(const DeviceDesc &) = 0;   // may return Interval/Buffer
  virtual void newValue(const String &tag, double value) = 0;
  virtual bool flush() = 0;
  virtual bool reportHealth(const DeviceHealth &) = 0;
  virtual void log(const String &msg, logging::Level) = 0;
  virtual void loop() = 0;                           // MQTT poll/reconnect
  virtual bool connected() const = 0;
};
```

- [ ] `uplink/http_client`: the one place that does `HTTPClient` + Bearer
      token (out of `CTimeseries::postData` and `CLogger::postData`; they are
      duplicates now).
- [ ] `HttpUplink` = today's `ts_http` + `initDevice` + health + log.
- [ ] `MqttUplink` = today's `ts_mqtt` + `connectToMqtt`/`publishAvailability`
      from `main.cpp` + HA discovery. It *uses* an `HttpUplink` for
      `initDevice` and logs, as today (the server has no MQTT registration).
- [ ] `MqttUplink` exposes its client (subscribe + publish) to
      `mqtt_events` (HA light control). `mqtt_events` belongs to the lamp
      (`lib/lamp` in S2) and drives the strip itself, instead of `main.cpp`'s
      `handleMQTT()` reaching into it.
- [ ] `NullUplink` for offline mode; drop the `timeSeries == nullptr` checks.
- [ ] `CLogger` becomes a thin front: serial always, `uplink->log()` when
      `caps().remoteLog`. `m_IsOnline` goes away.
- [ ] `measureAndSendSensorData()`: the `BufferedValues` counter moves into
      `HttpUplink` (`caps().buffered`); the loop calls `newValue()` and
      `flush()`.

### S1.4 Configuration sections (internal only)

`Configuration` gets grouped members: `Network` (WiFi, server, tokens, MQTT),
`Light` (LED pin/count, presets, buttons), `Sensors` (pins, interval, buffer,
deep sleep), plus the existing `AlarmSettings` and `Display`. **The JSON keys
stay flat and unchanged**: `configuration_codec.cpp` maps them, so
`config.json`, API v2 and the app see no difference.

- [ ] Split the struct; update the codec; extend `test_config_contract.cpp`
      with a round-trip of `current-redacted-config.json` that must stay
      byte-identical.
- [ ] Add `ConfigVersion` to the stored file? Only if a migration needs it.
      Leave it as an open question.

### S1.5 Shrink `main.cpp`

- [ ] `struct Device` owns all `unique_ptr`s (link, uplink, strip, LED
      service, sunrise, buttons, display, web page) in construction order.
      `configureDevice()` becomes "destroy and rebuild `Device`"; the
      destruction-order comments move into the struct's member order.
- [ ] `device.cpp` builds it from the config (the composition root).
      `main.cpp` keeps `setup()`/`loop()` and the order of the loop steps, and
      aims for about 150 lines.
- [ ] Deep sleep goes into a function that calls `link->shutdown()` and
      `uplink->...` instead of touching WiFi/MQTT directly.

### S1 acceptance

- [ ] Host tests pass; all three envs build; flash/RAM within a few KB of S1.0.
- [ ] `api_contract.py` and `check_page.py` give the same output as S1.0.
- [ ] On a device: WiFi connect, AP setup, MQTT + HA discovery, HTTP upload,
      health in go-iotedge, OTA, display info screen, sunrise, buttons, deep
      sleep on one sensor node.

## Phase S2: libraries and apps in this repo

### Layout

```
lib/core/       domain/*, config_store, configuration codec, timehelper,
                logging front, serial_console, chip_info, version
lib/link/       ILink, WifiLink, NullLink
lib/uplink/     IUplink, http_client, HttpUplink, MqttUplink (incl. HA
                sensor discovery), NullUplink
lib/sensors/    sensors/*
lib/leds/       ledstrip, sensor_color_policy        (portable: the sensor
                indication on ESP8266 and ESP32)
lib/lamp/       leds_service, light presets, button_inputs, button actions,
                sunrise_alarm, mqtt_events (HA light control)
                                                     (platforms espressif32)
lib/ota/        ota_update                           (platforms espressif32)
lib/display/    display/*                            (platforms espressif32)
apps/wifi-node/ main.cpp, device.cpp, webpage.cpp, web_assets.generated.h
web/            stays, belongs to wifi-node
test/host/
```

Dependency direction, no cycles:

```
core ◀── link, uplink, sensors, leds, ota
leds ◀── lamp
core ◀── display            (sunrise state comes in as a callback)
uplink ◀── lamp             (mqtt_events uses the MQTT client)
apps ──▶ any lib.   No lib includes from apps/ or another app.
```

### Build setup

Keep **one** PlatformIO project at the root, so there is still one untracked
`platformio.ini` and one `platformio-examples.ini`:

```ini
[platformio]
src_dir = apps

[env:featheresp32]
build_src_filter = +<wifi-node/>
lib_deps = ...only what wifi-node needs
```

`lib/` is found by the library dependency finder. Each lib gets a
`library.json` with its own `dependencies` (sensor drivers in `lib/sensors`,
LovyanGFX in `lib/display`, NeoPixel in `lib/leds`), so an app's `lib_deps`
shrinks to what it really uses.

The alternative is one PlatformIO project per app with `lib_extra_dirs`. It is
cleaner per app, but it means several untracked `platformio.ini` files and a
more complex CI. Rejected for now.

### Steps (one commit each, each builds)

- [ ] S2.1 `lib/core`. Switch host tests from `#include "../../../src/…cpp"`
      to building the lib in the native env (`test_build_src` or
      `lib_extra_dirs`; check which works with `platformio-tests.ini`).
      Move `version_gen.py` output into `lib/core`.
- [ ] S2.2 `lib/leds`, then `lib/lamp` and `lib/ota`. Until S2.7 the
      ESP8266 env still links `lamp` and `ota`, so leave their
      `library.json` platform filter out until then.
- [ ] S2.3 `lib/sensors` with its driver deps in `library.json`.
- [ ] S2.4 `lib/link`, `lib/uplink`.
- [ ] S2.5 `lib/display` (ESP32 only). `display_policy` and `touch_decode`
      stay host-testable.
- [ ] S2.6 `apps/wifi-node`; point `web_assets.py` at it; update `.gitignore`
      for the generated header's new path.
- [ ] S2.7 **ESP8266 scope cut** (the one behaviour change, own commit):
      `d1_mini_lite` stops linking `lamp`, `ota`, `display`; add the
      `espressif32` platform filter to their `library.json`; the wifi-node
      app builds those parts only on ESP32; the LED, button and alarm routes
      answer 503 on ESP8266. `/api/status` reports `Features`; the device
      page hides what isn't listed (`check_page.py` against a D1 mini).
      Matching app change in `enlightened` (separate commit there): read
      `Features` in `adapters/device-status.ts`, gate the light and alarm UI
      on it, keep "absent = everything".
      Record the new ESP8266 flash/RAM figures.
      Trim per-env `lib_deps` in `platformio-examples.ini`. `ENABLE_DISPLAY`
      becomes "link `lib/display` or not".
- [ ] S2.8 CI: add `waveshare-esp32-s3-n8r8` to the matrix. Optionally add a
      tiny `apps/ci-libs-only` env per lib that proves it builds without the
      others.
- [ ] S2.9 Update README (build steps, layout), `DESIGN.md` (architecture
      tree), the display workbook (module paths) and the iot-workspace skill
      (firmware caller paths `src/timeseries/`, `src/logging.cpp`).

### S2 acceptance

Same as S1, plus: flash/RAM per env not higher than after S1 (it should drop
where an env stops linking libraries it doesn't use).

## Phase S3: `enlightened-protocol` repo

A new sibling repo `../enlightened-protocol` (to be created; GitHub owner as
for `timeseries`). It becomes the source of truth for every contract between
the repos, with test vectors that all consumers run.

### Contents

```
schemas/http/        init-device, upload-data, update-sensor, api-log,
                     monitoring-health (JSON Schema)
schemas/device-api/  API v2: config keys (names, types, redacted fields),
                     status, led, alarm; kApiVersion
mqtt/topics.md       measurement, health, availability, HA discovery,
                     identifier enlightened:<device>
ble/                 (empty; filled by the BLE alarm-clock workbook)
lorawan/             (empty; payload layout + JS codec, LoRa workbook)
vectors/             <contract>/<case>.json: input → expected bytes/JSON
go/                  Go package that embeds schemas + vectors for go tests
README.md            versioning rules, how to consume
```

### Consumption

| Consumer | How | Local dev |
| --- | --- | --- |
| esp-enlightened (native tests only) | `lib_deps = <repo>.git#vX.Y.Z` in `platformio-tests.ini` | `symlink://../enlightened-protocol` |
| go-iotedge | Go module | `replace … => ../enlightened-protocol`, like `timeseries` |
| enlightened | npm git dependency, or a copy script into `src/app/` | `file:../enlightened-protocol` |

The firmware does not link the protocol repo into device builds. The C++
encoders stay in `lib/uplink`; the repo only checks them in host tests.
Device firmware gets no new runtime dependency.

### Steps

- [ ] S3.1 Create the repo; write the schemas from the contract table in the
      iot-workspace skill and the README's API v2 section. go-iotedge's
      `openapi.yaml` describes only its read API (`/api/v1`), not the ingest
      endpoints, so it stays where it is.
- [ ] S3.2 Make vectors from **real output**: capture the bodies the
      current firmware sends (native test calling the S1.3 encoders), and
      `GET /api/config`/`/api/status` from `api_contract.py`.
- [ ] S3.3 Firmware native test: encode each vector's input, compare.
- [ ] S3.4 go-iotedge test: decode each vector, check the stored result.
      (Cross-repo change: separate commit in go-iotedge.)
- [ ] S3.5 enlightened test: the config keys in `settings.ts` /
      `device-fields.ts` match `schemas/device-api`. (Separate commit there.)
- [ ] S3.6 Point the iot-workspace skill's contract section at the protocol
      repo instead of duplicating the tables; add the repo to the workspace map.
- [ ] S3.7 CI: only esp-enlightened has CI today; its native-test job
      fetches the pinned protocol version. go-iotedge and enlightened run the
      vector tests locally (`go test ./...`, `npm test`) until they get CI.

### S3 acceptance

A deliberate one-field change in a vector fails the tests in all three
consumers. A tag bump in the protocol repo is the only step needed to roll a
contract change out.

## Phase S4: run without go-iotedge

**Rule: the controller never depends on go-iotedge.** Sensors, the sensor
LED indication, the lamp, the alarm, the display, the device page and the API
work the same with no server configured, with a server that is down, and
with a broker that does not answer. The server only receives data. This is a
behaviour change, so it is its own phase and not part of S1 to S3.

Found on a D1 mini (`BennyCO2`, SCD40, one WS2812) in `esp-multi` on
2026-11-07. The same code is in `split`:

| Problem | Effect | Where (`split`) |
| --- | --- | --- |
| MQTT on with an empty `ServerAddress`: `connect()` runs on every loop pass with an empty host | About 35 attempts a second; the LED pulse barely moves and the serial log floods | `lib/uplink/src/mqtt_session.cpp` `connect()`, `src/main.cpp` loop |
| `mqtt_events::subscribe()` runs after every failed connect | "Subscribing to topics" on every pass | `src/main.cpp` loop |
| Unreachable broker or HTTP server: each attempt blocks for the TCP or HTTP timeout (about 5 s by default) | LED animation, buttons and display freeze for that time, again and again | `mqtt_session.cpp`, `lib/uplink/src/http_post.cpp` |
| HTTP upload keeps every unsent reading | With no server the buffer grows until the heap runs out (about 27 KB free on the D1 mini) | `lib/uplink/src/timeseries.h` `CTimeseriesData::addValue` |
| No NTP: the loop `return`s before measuring | No readings, so no CO2 colour on a network without internet; `initTime()` blocks for 5 s on each pass | `src/main.cpp` loop, `lib/core/src/timehelper.cpp` |
| Logger posts to `http:///api/log` when no server is set | One failing request per log line | `lib/uplink/src/logging.cpp` |
| `mqtt_events::poll()` prints "No mqtt Client" | Floods the log on every pass in offline mode | `lib/lamp/src/mqtt_events.cpp` |

Steps (one commit each, each builds, host tests pass):

- [x] S4.1 `RetryBackoff` in `lib/core/src/domain` (doubling delay with a
      cap, a reset on success, safe across `millis()` rollover), with host
      tests.
- [x] S4.2 MQTT: no connect attempt when the broker host is empty (log it
      once); back off on a failed connect; subscribe only after a successful
      connect. `mqtt_events::poll()` stays silent without a client.
- [x] S4.3 HTTP: `http_post` does nothing when no server is set, uses a
      short timeout (about 3 s, connect timeout too on ESP32) and backs off
      after a transport error. This covers the logger, `initDevice`,
      health and uploads.
- [x] S4.4 Cap the HTTP upload buffer per series and drop the oldest
      readings.
- [x] S4.5 Time sync no longer gates the loop: retry NTP with a backoff,
      and measure and drive the LEDs without a clock. Readings go to the
      uplink only once the clock is set (no 1970 timestamps); a deep-sleep
      node stays awake until it can send, as today.
- [ ] S4.6 When S1.3's `IUplink` arrives: a missing server is a
      `NullUplink`, and `CLogger` writes to Serial only. Until then the
      checks from S4.2 and S4.3 cover it.
- [x] S4.7 No WiFi: a configured device no longer restarts after 30 s
      without its network. It runs on (sensors, LEDs, display) and
      `CWifiLink::poll()` retries in the background; OTA, init-device and
      health start once WiFi is up, and a failed init-device is retried with
      the health report. Also covers a WiFi connection lost later.

Status (2026-11-07, branch `split`): S4.1 to S4.5 done, not yet flashed.

| Commit | Step |
| --- | --- |
| `e8dbf4b` | S4.1 `domain/retry_backoff.h`, host-tested; the touch driver uses it instead of `touch::nextBackoffMs` |
| `37e8ef3` | S4.2 MQTT: no attempt without a broker (logged once), 5 s → 1 min backoff, `connect()` is true only for a new connection and `main.cpp` subscribes only then; `mqtt_events::poll()` silent |
| `b44ef3c` | S4.3 `postJson()`: no host → no request (logged once), 3 s timeout (connect too on ESP32), 5 s → 1 min backoff shared by all posts after a transport error; any HTTP answer resets it |
| `2df7c58` | S4.4 `CTimeseriesData` in `timeseries_data.h`, at most 30 readings per series, oldest dropped; host-tested |
| `64cae73`, `dac4215` | S4.5 NTPClient replaced by background SNTP (`configTime`): `startSync()` returns at once, `isTimeSet()` checks `time()`. Upload and the sunrise alarm wait for the clock; LEDs and display do not. NTPClient dropped from `platformio-examples.ini` |
| `922a0f0` | Part of S4.6: `CLogger` prints to Serial only when no server is set; `m_IsOnline` starts false |
| `669fe57` | S4.7: `connect()` returns false after 30 s instead of `ESP.restart()`; `poll()` retries (10 s → 2 min) and logs the WiFi status; `startNetworkServices()` in `main.cpp`; `postJson()` skips without WiFi |

Deviation from S4.5: no NTP backoff. SNTP retries in the background without
blocking, so there is nothing to back off. Side effect: on the ESP32 the
clock survives deep sleep, so a waking node can send at once. The time zone
is still set only once the node is online, as before.

A lost WiFi connection no longer stops the loop either (S4.7).
SweetHome4 (192.168.1.91, its WiFi `chropfmatt-u` out of range), on USB with
`669fe57`: boots without WiFi after 30 s, measures every 5 s, retries at 10,
20, 40, 80, 120 s, health fails quietly once a minute. flamelight on
`669fe57`: normal WiFi path, clock at 6 s, loop fine, a second OTA works.
Later on `chropfmatt-u` (RSSI -93): joins at boot after 9 s; the first MQTT
attempt fails on DNS (7 s), the 5 s backoff retries and connects; init-device,
health, log and MQTT values all reach the server. Late connect, tested on
`e3a9a73`: the weak signal missed the 30 s boot window, `poll()` connected
at 42.7 s, and init-device went out with the right IP. Note: the
ESP32 reports "connection failed" for a network that is out of range too.

Flash after S4.5: Feather 1,269,501, S3 1,221,321, D1 mini 501,544. The local
`platformio.ini` still lists NTPClient; remove it there as well.

Device tests (2026-11-07, firmware `cc28042`). Loop check: `PUT
/api/config` with a live key (`BufferedValues`), then the time until `GET`
shows it. Only `loop()` applies a staged config, and the web server runs in
its own task, so this measures whether the loop is running and how fast.

- **flamelight** (192.168.1.192, waveshare S3, 60 LEDs, MQTT on): updated
  by OTA. With the server set: 5 min, loop 49 to 71 ms, heap about 219 KB.
  With `ServerAddress` empty: restarts and keeps it, clock synced within
  4 s, 5 min with loop 48 to 67 ms and heap steady at about 222 KB, light
  control via `/api/led` in 40 ms, `api_contract.py --mutations --commands`
  passes. Server set again: back up, loop fine after one 3.3 s pass at
  6 s uptime (startup connect). Upload and health reaching go-iotedge
  were not checked (dashboard needs a login).
- **DisplayTest** (192.168.1.201, Feather + display): updated by OTA,
  contract checks pass, but within about 3 min the loop stopped. The web
  server still answered; staged config, `/restart` and OTA did not. On USB
  later: the loop kept running (health every 60 s), but the screen
  flickered and went white; `c547115` (before S4) does the same within
  30 s. Both show AR1021 I2C timeouts (`Error 263`) from boot. Most likely
  the loose display wiring or power spikes resetting the panel (RC reset
  only), not S4. The loop hang may be the same I2C fault; unproven. Left
  on `c547115`; flash `cc28042` again after rewiring.
- **D1 mini** (USB): flashed, but it cannot join `Zyxel_1FAD`, and
  `wifi_link` restarts it every 30 s, so the loop never runs. Not tested.
- **SweetHome4** (192.168.1.91): did not answer for 10 min, not updated.

Seen on flamelight after every boot: the light is on at 7/3/1 with owner
`button` (it was off before the restart). Not checked whether `c82e630` did
the same.

go-iotedge check (2026-11-07, dashboard API, read-only):

- Devices and monitoring: flamelight and SweetHome4 registered with
  `669fe57` in their description, both online; setup log lines for every
  restart of the new firmware are stored. flamelight's no-server restart
  left no log line, as intended.
- The D1 mini is `SweetHome3` (192.168.1.136): it did join WiFi later on
  `cc28042` and was online until it was unplugged (18:22 UTC). Its SCD40
  was unplugged for flashing, so it sent "No sensors found" as a warning
  every 10.5 s (the loop's sensor retry), 100+ entries. Any device with a
  missing sensor does this. Fixed in `e5e3831`: the search backs off
  (10 s → 5 min) and the server gets one warning. flamelight with
  `FindSensors` on and no sensor: one warning in 3+ min, searches at 10,
  26, 47 s, ... Each search still blocks the loop 3.5 to 5.8 s (SCD4x
  probe in the driver); the backoff only makes it rare.
- D1 mini (`SweetHome3`) on `e1076a6`, flashed over USB (ESP8266 has no
  OTA since S2.7): WiFi at 4.6 s, clock at 14 s, one "No sensors found"
  warning, then at 60 s "Sensors found: ...MHZ19(04.43)" (sensor plugged
  in while running), so the late-sensor path works. The description read
  "No Sensors;No Sensors;MHZ19(04.43);": each failed search appended to it.
  Fixed in `e3a9a73`, which also stops the search re-reading config.json. This CH340 board needs the FLASH button for
  serial uploads only sometimes.
- Readings: the local measurements table has nothing from the last 24 h
  for any device, SweetHome1 on old firmware included. MQTT readings go to
  the forward target (`MQTTRedirectAddress`); forwarding is on for this
  server (confirmed), so an empty local table is expected.

More devices (2026-11-07 evening):

- **AnnaLight** (Feather, alarm light, 44 LEDs, buttons on 32/14, server
  `192.168.1.144:3004`, sunrise Mon-Fri 06:45): came on USB with firmware
  from before 2026-09-05, set to WiFi `RohnersWLAN2` (out of range), so it
  restarted every 30 s. Flashed over USB (config kept), then, once S4.7
  let it run without WiFi, WiFi set to `Zyxel_1FAD` through the serial
  console. Now at 192.168.1.105 on `614fd1a`. Its server address is
  unchanged and not reachable here, so its logs fail quietly.
- **Phantom button presses at boot** (seen on AnnaLight and flamelight):
  buttons started armed, so a pin reading LOW while the board booted
  counted as a press. Every restart dimmed the light (button 1, the
  "owner button, 7/3/1" state on flamelight) and fired `Button2GetURL`,
  on AnnaLight a relay toggle at 192.168.1.125. Fixed in `614fd1a`:
  a button arms only after it has been seen released. Checked on both
  lamps: no press at boot, light stays off. A real press still needs a
  check by hand.
- Open: right after joining WiFi, resolving `frick-server.local` failed
  twice on SweetHome4 and each failure blocked 7 s (MQTT, then the HTTP
  log post), so boot was held up 14 s. The 3 s HTTP timeout does not cover
  the name lookup. Later attempts are spaced by the backoffs.

`main.cpp` cleanup (2026-11-07): `9f74c7c` (first reading right after boot;
`lastUpdate` was back-dated in ms instead of s; unused `sensorOffsets`
dropped), `bc48313` (dead code), `ae0a75f` (`healthTick()`,
`goToDeepSleep()`, one online check in the loop, ...). 823 → 778 lines.
Tested on flamelight (contract checks pass, restart in 1.3 s, 12 config
saves applied in 140 to 280 ms, no reboot), AnnaLight (boot without
phantom presses, 10 saves at about 180 ms) and SweetHome4 (init-device
with sensors, readings). A config save now blocks the loop about
0.15 to 0.3 s (streamed write plus rename), against about 50 ms before
`7a642ab`.

Open: on SweetHome4 (RSSI -93) an MQTT connect blocked the loop 31.5 s
and ended with error -1: TCP to the broker opened, the CONNACK never
came, and ArduinoMqttClient waits 30 s by default. Lower it with
`setConnectionTimeout()` (about 5 s), like the 3 s HTTP timeout.

S4 acceptance, on a D1 mini and on DisplayTest:

- [ ] For each case below, the sensor colour updates every
      `MeasureInterval`, the pulse runs smoothly, the device page answers
      within a second, and the serial log shows no line more than once a
      minute:
  - MQTT off, no server
  - MQTT on, no server
  - MQTT on, server address that does not answer
  - HTTP, server address that does not answer
  - no internet (NTP unreachable)
- [ ] With an unreachable server, free heap is stable over an hour.
- [ ] When the server comes back, upload, health and MQTT resume without a
      restart.
- [ ] Saving `ServerAddress` and `UseMQTT` through `PUT /api/config` on the
      D1 mini keeps the stored config. In `esp-multi` (2026-11-07) that save
      followed by a restart left the D1 mini with factory defaults; the
      serial log showed `config.json` written about 20 times and a cut-off
      line ending in "…mory".
      Cause: `serializeConfig()` returned `"{}"` when it could not allocate
      its ~2 KB buffer ("Can't allocate so much memory", no newline), and
      that was saved; the next boot read it as all defaults. Fixed in
      `7a642ab`: the document is written straight to `config.json.tmp`,
      checked and renamed over `config.json`; a failed save stays staged
      and is retried (10 x 0.5 s), a restart waits for it; an unreadable
      file is kept as `config.bad.json`; six host tests with a failing
      in-memory LittleFS. Device test on the D1 mini pending
      (`test/integration/config_save.py`: 30 saves under load, 5 save+restart
      cycles).

## Out of scope here

- BLE alarm clock (NimBLE, GATT service, RTC, passkey on the display, app BLE
  transport) gets its own workbook; it adds `lib/link/ble_link` and
  `apps/alarmclock-ble`.
- LoRaWAN node (RadioLib, session in RTC memory, binary payload, ChirpStack or
  TTN, go-iotedge uplink ingest) gets its own workbook; it adds
  `uplink/LoraUplink` and `apps/lora-sensor`.
- Wire renames (`wifi_rssi` → `rssi`) and any API v3.

## Open questions

None at the moment.
