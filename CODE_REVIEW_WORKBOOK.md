# Code review workbook (2026-11-08)

A full read of the firmware on branch `split` at `7ca7a67`: `src/`, all
of `lib/`, `web/index.html`, the host tests and the device scripts. It builds
on `BUGS.md` (review of 2026-07-16): items from there keep their IDs (B, D,
M); new findings are numbered R1 and up.

The code is in decent shape: the config handoff, the ingest codec, the
display policy and the S4 work are clean and tested. What is left
clusters in five areas, in order of risk:

1. **Two tasks, no locks (ESP32).** The async web server runs its handlers
   on its own task. Several of them read or drive state that `loop()` changes
   at the same time.
2. **The loop still blocks** for seconds in a few places S4 did not reach.
3. **No range checks on config numbers.** One bad value can put a device
   into a boot loop.
4. **Alarm and buttons:** the alarm can restart after being stopped.
5. **Sensor data quality** (mostly open `BUGS.md` items).

Most of this is ESP32-only: on the ESP8266, ESPAsyncTCP callbacks never run
at the same time as `loop()`.

## 1. Web task against loop (ESP32)

`configman` already does this right for config *writes*: handlers stage a
copy, and `loop()` applies it. The rest does not follow that rule.

### R1 Config read while it is being replaced

- **Where:** `src/webpage.cpp` `GET /api/config` (`serializeConfig(&config)`),
  `isAuthorized()` (`config.ApiToken`), `/api/status` (`config.SensorID`,
  `config.NumberOfLEDs`, ...), and `configman::stageConfig()`, which parses
  against the global `config`.
- **Against:** `configman::applyStagedConfig()` doing `config = *pending`
  in `loop()`.
- **Effect:** a `String` read on one core while it is reassigned on the
  other can read freed memory. Rare (the assignment is short), but every
  `/api/status` and every token check reads the config, and each save
  replaces it.
  `BUGS.md` C7 already names the `GET` case as "remaining narrower race".
- **Fix:** a mutex around `config` reads and the assignment, or copy what
  a handler needs under a short critical section. `getConfig()` returning a
  reference makes the lock hard to enforce. Consider
  `configman::snapshot()` (a copy under the lock) for the web task.

### R2 Readings cache replaced while `/api/status` iterates it

- **Where:** `lib/core/src/readings.cpp`: `cacheValues()` assigns the
  `std::map` in `loop()`; `getCachedValues()` hands the same map by
  reference to `/api/status` and to the display.
- **Effect:** iterating a map while it is reassigned is undefined, and can
  crash. Every measurement (every `MeasureInterval`) opens the window.
- **Fix:** guard with the same mutex, or swap in a new map under a lock and
  copy it out for the handler.

### R3 Light and alarm driven from the web task

- **Where:** `POST /api/led` calls `CLEDService::apply()`, which writes
  `m_LedStrip` fields, `applyModeAndColor()` (NeoPixel `show()`) and
  `mqtt_events::sendStateTopic()`. `POST /api/alarm/test` calls
  `CSunriseAlarm::startTest()`. Both on the web task.
- **Against:** `loop()` running `runModeAction()`/`sunriseAlarm->run()` on
  the same strip, and the MQTT client in `loop()`.
- **Effect:** two tasks pushing pixels (RMT) and two tasks writing to one
  `MqttClient`. Torn colours are the mild case; a corrupted MQTT stream or
  a crash the bad one.
- **Fix:** stage these like the config: the handler validates and stores a
  request, `loop()` applies it, and the answer reports the requested state.
  The button routes do this already (`std::atomic<bool>` flags).
- **Clients checked (decided: answering with the requested state is fine):**
  - App, `led-detail.component.ts`: only logs the `setLight` answer, and its
    sliders stay the source of what it shows. It does not re-read
    `/api/status` after `setLight` (only after a button press). It always
    sends the full state.
  - App, `alarm.store.ts`: sets `running` itself on a 200, and takes
    `IsRunning` from the next status read.
  - Device page, `web/index.html`: merges the answer into its copy of
    `Light`, so the answer must stay a complete `Light`: all colours,
    `Brightness`, `Mode`, `Owner` (`manual`).
  - `api_contract.py`: expects a partial write to answer with the other
    channels unchanged, and 400 for a bad value.
- **What that requires:**
  - Validate in the handler, so 400 and 409 stay immediate.
  - Merge a partial request onto a request still pending, not onto the
    strip. Otherwise `{Brightness}` followed by `{Red}` within one loop pass
    loses the brightness.
  - The light now changes on the next loop pass, so a blocked loop delays
    it. Today it changes at once even during a 30 s MQTT connect. So R5 to
    R7 go first (see P3).

### R4 Request bodies are not capped

- **Where:** `collectBody()` in `src/webpage.cpp`: `calloc(total + 1)` with
  `total` from the client's `Content-Length`.
- **Effect:** one request with a large `Content-Length` takes that much
  heap until it finishes. On the D1 mini (about 25 KB free) it fails
  cleanly; on an ESP32 it can starve everything else for a while.
- **Fix:** refuse bodies above 4 KB (a full config is about 2 KB) with 413.

## 2. Loop blocking (left over after S4)

| ID | Where | Blocks | Fix |
| --- | --- | --- | --- |
| R5 | `sensors.cpp` `findAndInitSensors()`: I2C scan of addresses 8 to 119 with `delay(50)` each | about 5.6 s per sensor search (seen on SweetHome4: 15.2 → 20.8 s). The S4 notes blame the SCD4x probe; it is this loop. | Drop the per-address `delay(50)` (a probe takes about 1 ms); keep the `delay(100)` only after a hit. |
| R6 | `mqtt_session.cpp` `connect()` | up to 30 s when TCP opens but no CONNACK comes (SweetHome4, 31.5 s) | `m_Client.setConnectionTimeout(5000)` |
| R7 | name lookup of `frick-server.local` (MQTT and HTTP) | about 7 s per failed lookup, twice at boot on SweetHome4 | resolve once and reuse the IP until a connection fails, or give the lookup its own short timeout. Both clients already count a failed lookup as a failure for their backoff, so this only shortens each failure |
| R8 | `handle_buttons.cpp` `handleButton2()` → `CallEvent()` | HTTP GET with the default timeout, no WiFi check, empty URL tried too | skip without WiFi or URL, 3 s timeout (like `postJson()`) |
| R9 | `ledstrip.cpp` `colorfulMode()` | `delay(20..70)` on every pass, on top of the returned interval | drop the `delay`; `m_NextLEDActionTime` already paces it |
| R10 | `sensors.cpp` `getEnv()` (BMP280 + SHT30) | `bmp.begin()` on every read plus `delay(500)` | begin once in init; read SHT30 with a non-blocking two-step or a shorter wait |
| R11 | `logging.cpp` `logMessage()` | one synchronous HTTP POST per log line (up to 3 s, plus R7) | acceptable while log lines are rare; queue them if that changes |

## 3. Validation and robustness

### R12 No ranges on config numbers

- **Where:** `configuration_codec.cpp` `deserializeConfig()`: every
  `pickInt()` takes any integer. Only the display fields have ranges.
- **Effect:** `NumberOfLEDs` 100000 makes `LedStrip` allocate hundreds
  of KB at boot and crash. The value is stored before the restart, so the
  device boot-loops, and the serial console (a loop() feature) cannot reach
  it. `MeasureInterval <= 0` measures on every pass; `* 1000` overflows
  for large values. `LightLow/Medium/High` channels above 255 wrap.
  `MQTTPort`, `DeepSleepTime` and the pin numbers likewise.
- **Fix:** ranges in strict mode (refuse with the field name, like the
  display fields): `NumberOfLEDs` -1..500, `MeasureInterval` 1..7199 (below
  2 hours), `BufferedValues` 1..30 (the upload cap), `DeepSleepTime`
  -1..86400, `MQTTPort` 1..65535, colours 0..255, pins -1..48. Lenient mode
  ignores an out-of-range value, as for wrong types, so a stored bad value
  falls back at boot and ends the boot loop. Host tests per field.
- **Also:** `config.schema.json` in `enlightened-protocol` only says
  `integer` today, so add `minimum`/`maximum` there. The app has no limits on
  these fields and shows the device's 400 as a toast, which is enough.
- **Check before flashing:** flamelight is within range (60 LEDs, 30 s).
  192.168.1.91 and .201 did not return readable config JSON on 2026-11-08, so
  they are unchecked.

### M9 (open) A strip with `NumberOfLEDs = -1`

`LedStrip(pin, -1)` gives Adafruit_NeoPixel 65,535 pixels: about 197 KB
asked for, and on a board with PSRAM (waveshare S3) it gets it. Every
device without LEDs runs this ("LedStrip with pin 255 (-1)" in the logs).
Create the strip with `max(0, n)`. Done: SweetHome4 at about 70 s uptime went
from 159,620 to 222,940 bytes free. The gain is smaller than the 197 KB above,
and why was not checked.

### R13 `config.json` read one byte at a time

`configstore::read()` appends `String(char)` per byte: about 2,000 small
allocations at boot. Use `file.readString()` or read into a buffer of
`file.size()`.

## 4. Alarm and buttons

### R14 Button 1 calls `run()` to ask whether a sunrise is running

`handleButton1()` uses `sunrise->run()` as a query. `run()` advances the
sunrise and, during the alarm minute, starts one. Use `isRunning()`.

### M14 (open) The alarm restarts after being stopped in its minute

`CSunriseAlarm::run()` fires when hour and minute match and no sunrise is
running. Stopping it with the button during that minute (06:45) lets the
next pass start it again; a sunrise shorter than a minute repeats; a loop
stalled through the whole minute (R5 to R8) misses it. Remember the
day and minute it last fired; fire once.

### M15 (open) Stopping the sunrise by button does not tell Home Assistant

The early `return` in `handleButton1()` skips `sendStateTopic()`.

### R20 `Owner` stays `sunrise` after a sunrise ends

`stopSunrise()` turns the strip off but leaves `m_Owner`, so `/api/status`
reports `sunrise` until the next write. Seen on flamelight after an alarm test.

### R15 `handleButton1()` repeats the same block five times

Each level sets mode, level, factor, colour, owner and applies. One
`setLevel(level, colour, mode)` helper; fold in R14 and M15.

## 5. Sensors

Open from `BUGS.md`, still in the code:

- **B22 / R16 SCD30 calibration:** see the evaluation below.
- **B11:** BME280 pressure is in Pa but labelled "mbar" (factor 100).
- **B14:** rain and wind ISRs call `Serial.print`, the wind ISR does
  floating-point maths and calls the non-IRAM `getFactor()`, counters are
  not `volatile`. On ESP32 that can crash in the ISR.
- **B18:** `campfireMode()` reads out of bounds on strips over 256 LEDs
  (`uint8_t(i)`).
- **B23 / B24:** SHT30 read ignores a short read; an SHT30 alone never
  produces values.
- **M17:** MH-Z19 `char version[4]` printed without a terminator.

New:

- **R17** SCD30 and SCD40 drop temperatures at or below 0 °C
  (`temperature > 0`), so an outdoor node loses winter readings.
- **R18** `B13` (DS18B20 −127 °C) could not be confirmed in the current
  `one_wire.h`; check it with a disconnected probe.

### B22 / R16 SCD30 calibration: evaluation

**Decided:** open the window and replug stays as the way to calibrate. Other
ways can be added.

How the code differs from that workflow today:

1. **It fires on every boot, not only on a replug.** `initSCD30()` forces
   420 ppm after any restart: a config change that needs one, OTA, `/restart`,
   a crash, a deep-sleep wake. A restart in a room at 900 ppm makes the sensor
   read about 480 ppm too low from then on.
2. **It fires too early.** The force comes straight after `begin()`. Sensirion
   asks for two minutes of continuous measuring in stable air first.
3. **A power cut looks like a replug.** After a cut, every SCD30 calibrates
   to room air.
4. **The correction below 400 ppm overshoots.** It runs in `initSCD30()` and
   `getSCD30()` and sets the reference to `400 + (420 - CO2)`, which is
   `820 - CO2`. A reading of 380 tells the sensor the air is at 440 ppm, and
   the lower the reading, the larger the error. It fires on the first reading
   under 400, and fresh air sits close to that line.

Correction to the first version of this review: "rely on the sensor's own
ASC" does not work as written. `begin(MyWire, false)` turns ASC off. It stays
off here, since replug is the calibration path.

| Option | Verdict | Why |
| --- | --- | --- |
| Replug, power-on only, after 2 min | **Do** | Same workflow; fixes points 1 and 2. Keep the window open for those 2 minutes. |
| Skip it if the reading is implausible for fresh air | **Do** | One comparison; covers point 3 in most cases |
| `POST /api/sensors/calibrate` + app button | **Do** | No unplugging, works at a known reference, can't fire by accident, works over BLE later |
| Long press on a button | No | No long-press detection today, buttons drive the light, and a slip changes the calibration |
| On the display | Not now | Only DisplayTest has a display, and there is no menu to put it in; revisit with the touch work |

Design:

- **Power-on check:** `esp_reset_reason() == ESP_RST_POWERON`, on the ESP8266
  `ESP.getResetInfoPtr()->reason == REASON_DEFAULT_RST`. Test on the Feather:
  the EN pin, and so a USB flash, may also report power-on.
- **Timing:** a non-blocking deadline in the sensor poll. Readings keep
  flowing during the 2 minutes, and the 5 s wait in `initSCD30()` goes.
- **Below 400 ppm:** drop both recalibrations and keep reporting 400.
- **Plausibility guard:** skip the replug calibration when the settled reading
  is above 620 ppm (420 + 200), and log it. The cost: a sensor that has
  drifted further than that needs the API instead of a replug.
- **API:** body `{"Ppm": 420}`, range 400..2000, default 420. `guarded()` for
  the token, stored for `loop()` like R3. 409 without an SCD30 or before it has
  run for 2 minutes. `Sensors.Co2Calibration` in `/api/status` (`none`,
  `settling`, `ready`), not `Features`: that list is what a build can do, and
  this depends on what is plugged in. Schema in `enlightened-protocol` `v1.2.0`,
  and a button with a confirmation in the app, in its settings. Not on the
  device's own page.
- **Deep sleep:** a node that sleeps within 2 minutes of power-on never reaches
  the replug calibration, and cannot be reached for the API either.
- **Other sensors:** the SCD4x (`todo: calibrate` in `sensors.cpp`) and MH-Z19
  stay out for now; the API can grow to cover them.

Sources: [Sensirion SCD30 field calibration](https://sensirion.com/en/media/documents/33C09C07/620638B8/Sensirion_SCD30_Field_Calibration.pdf)
(two minutes). The 400..2000 range comes from the
[`scd30-interface` driver docs](https://docs.rs/scd30-interface/latest/scd30_interface/blocking/struct.Scd30.html),
a secondary source; check it against the
[interface description](https://cdn.sparkfun.com/assets/d/c/0/7/2/SCD30_Interface_Description.pdf).
The earlier claim here that repeated recalibration wears the sensor's NVM is
withdrawn: no source found for it.

## 6. MQTT and uplink

- **D3 (decided: no buffering):** in MQTT mode readings are dropped while the
  broker is away; HTTP mode keeps the last 30 per series. Say in the README
  that MQTT is live-only, and close D3.
- **B20, B21 (open):** `set` and `switch` topics are subscribed but not
  parsed, and replay stale state; MQTT brightness above 100 is not
  clamped.
- **R19** Health goes out over MQTT *and* HTTP every minute in MQTT mode
  (`CTimeseriesMQTT::reportHealth()`). Intended as a fallback, but it
  doubles the traffic and the server's work. Send HTTP only when MQTT
  failed.

## 7. Dead code and small cleanups

| Item | Where |
| --- | --- |
| `applyColorSmoothly()`, `showError()` (M11), `m_LedColor` | `lib/leds/src/ledstrip.cpp` |
| `readConfigAsString()`, `prettyPrintConfig()`, `setConfig()` (M4) | `lib/core/src/configman.cpp`, `configuration_codec.cpp` |
| `windsensor::getValue()` | `lib/sensors/src/windsensor.cpp` |
| commented-out SGP30 block | `sensors.cpp` `initI2CSensor()` |
| `getChipInfo()` defined in a header (M3) | `lib/core/src/chip_info.h` |
| `getTimestamp()` uses `millis() % 1000` as milliseconds (M18) | `lib/core/src/timehelper.cpp` |
| time zone fixed to CET/CEST | `timehelper.cpp` `startSync()` (fine for now; a config key if a device moves) |
| `DESGIN.md` file name | repo root |

## 8. Tests

Host-tested today: config codec and contract, request body, deadline,
backoff, ingest codec and protocol vectors, display policy and touch
decode, the upload buffer, config saving with a failing file system.

Not tested, and worth it because the logic is pure:

- sunrise scheduling (`run()` firing, M14, R14): needs a fake clock;
- button debounce and arming (`button_inputs.cpp`): needs a fake
  `digitalRead`;
- `CLEDService::apply()` parsing and ranges;
- `mqtt_events::onMqttMessage()` parsing (B20, B21);
- the config ranges from R12.

## 9. `BUGS.md` housekeeping

Fixed since July, to move to its archive: B4 (all additive deadlines are
compared with `deadlineReached()` or a signed difference), B8 (`9f74c7c`),
B12 (`e3a9a73`), B16 (`2df7c58`), B17 (`initTime()` removed, `64cae73`),
D6 (`669fe57`), M8 (`9f74c7c`), M19 (`m_IsOnline` initialised,
`922a0f0`). M5 is gone with the old embedded page.

## Phases

Each step: one commit, all envs build, host tests pass. Device check on
flamelight (S3), AnnaLight (Feather, buttons) and SweetHome4 (sensors,
weak WiFi) where it matters.

- [x] **P1 Concurrency (R1, R2):** a `configman` lock (`ReadLock`, no snapshot
      copy: only `loop()` writes, so only the web task needs it) and a locked
      readings cache (`copyCachedValues()`). Results on 2026-11-08:
      - **ThreadSanitizer, host:** `test_web_task_reads_while_loop_replaces_config_and_readings`
        built with `-fsanitize=thread` gives 0 races, and 255 with the lock
        disabled. The normal host run does not use the sanitizer.
      - **flamelight (10 min, `task_safety.py`):** 193 saves, 39,395 reads,
        1 read error, no restart, heap back to 219,896. `config_save.py` and
        `api_contract.py --mutations` pass. It has no sensors, so this covers
        R1 only.
      - **SweetHome4 (10 min, -90 dBm):** no restart, heap min 118,616, back
        above 132,000. WiFi let only 53 reads and 4 saves through (373 read
        errors, 42 save errors), so this is weak evidence for R2 on a device;
        ThreadSanitizer is the main proof. OTA failed twice at this signal
        level, so it was flashed over USB.
- [x] **P2 Robustness (R4, R12, M9, R13):** body cap, config ranges with
      host tests and schema limits (`enlightened-protocol` `v1.1.0`), strip
      size guard, buffered file read. Results on 2026-11-08:
      - **Host:** 97 tests. A stored `NumberOfLEDs` of 100000 falls back when
        the file is read. Not tried on a device: the API now refuses the value,
        so it cannot be planted that way.
      - **flamelight:** `api_contract.py --mutations` passes. 100000 LEDs and
        7200 s answer 400 with the field name, a 5000-byte body answers 413,
        and a full config (1960 bytes) goes through GET then PUT unchanged.
      - **SweetHome4 (no LEDs):** boots and measures; see M9 for the heap.
- [x] **P3 Loop blocking, then R3 (R5 to R10, R3).** Results on 2026-11-08:
      - **R5 to R7, SweetHome4:** the sensor search no longer shows in the
        boot log. Boot to first reading took 12 to 17 s, not the 10 s aimed
        for: at -90 dBm WiFi alone took up to 10 s, and the first lookup right
        after joining failed in both boots (up to 7 s). Before: about 13 s more
        (the 5.6 s scan and a second failed lookup), and an MQTT connect that
        could block 30 s.
      - **HTTP by IP:** `init-device` and health answered 200 by go-iotedge,
        with registration retried a minute after the failed boot lookup.
      - **R3, flamelight (10 min, `task_safety.py`):** animated modes, 1086
        light requests, about 18 alarm tests, 193 saves, 38,155 reads: no error
        and no restart. Heap min 187,948, back to 219,508. Light restored.
      - **R3, other checks:** `api_contract.py --mutations --commands` passes,
        including a read straight after a write. ThreadSanitizer on the hand-off
        gives 0 races, and 5 with the lock disabled.
      - **Not tested:** R10 (no BMP280 + SHT30 device at hand), R8 and real
        buttons, the MQTT state topic after a web request, colorful mode's speed
        by eye, and the device page in a browser. `test/web/check_page.py`
        passes, but it only checks the page statically.
      - **One scare:** connection refused about 5 s after a test run. It did not
        recur in the hammer. Probably the `/restart` that ends
        `api_contract.py --commands`, handled late; not proven.
- [x] **P4 Alarm and buttons (R14, M14, M15, R15, R20):** the "fire once" rule
      and the button levels are pure code with host tests (114 tests). A missed
      minute is not caught up: no block left should last a minute. Results on
      2026-11-08, flamelight, `test/integration/alarm_stop.py`:
      - **Old firmware:** "the alarm started again in its minute", and the owner
        stayed `sunrise` after an alarm test.
      - **New firmware:** the alarm fires, the button stops it, and it stays
        stopped for the 50 checks to the end of the minute. The owner is
        `button` after the button and `manual` after an alarm test. The stored
        alarm was restored both times. `api_contract.py --mutations` passes.
      - **Not tested:** a physical button (the test uses `POST /api/button/1`,
        the same handler), and the MQTT state message from M15.
      - **Still open:** Home Assistant is told neither when a sunrise starts nor
        when it ends by itself; M15 only covers the button.
- [x] **P5 Sensors (B22/R16, B11, B14, B18, B23/B24, M17, R17).** Results on
      2026-11-08: host tests (123) cover the calibration rules, the SHT30 CRC
      and the wind peak; app tests (158) cover the status field, the request and
      the confirmation. On flamelight, `api_contract.py --mutations` passes and
      `POST /api/sensors/calibrate` answers 409 (no SCD30) and 400 (bad `Ppm`,
      not JSON). **None of this has met real sensors**: see "Checks left for
      you" below.
- [x] **P6 MQTT (D3 note in the README, B20, B21, R19).** `set` and `switch`
      had no users anywhere in the repos, so they are not subscribed any more.
      Results on 2026-11-08:
      - **`test/integration/mqtt_light.py`, flamelight, real broker:** 8 failures
        on the P5 firmware, all 12 checks pass now. This also covers two items
        left open earlier: `json/status` after a web request (R3), and after
        button 1 stops a sunrise (M15).
      - **R19:** health reaches the broker every minute from flamelight and
        SweetHome4, and SweetHome4 sent no HTTP health post in over 2 minutes.
      - **Not tested:** Home Assistant itself.
- [ ] **P7 Cleanup (section 7) and `BUGS.md`:** fold its open items into this
      workbook so there is one list, then remove `BUGS.md` and update what
      refers to it.

## Checks left for you

Not possible from here: no reachable device has these sensors or a pressable
button.

**P5, sensors**
- [ ] **SCD30, replug (SweetHome1):** with the window open, power it on. After 2
      minutes the serial log says "replugged, reads ... ppm" and "calibration to
      420 ppm done". Readings should sit near 420 in that air.
- [ ] **SCD30, power-on check:** `POST /restart` indoors, and flash over USB:
      neither should log "powered on, calibrating". The EN pin, and so a USB
      flash, may count as power-on on the Feather; report it if so.
- [ ] **SCD30, guard:** power it on indoors above 620 ppm: "not fresh air: not
      calibrating", readings unchanged.
- [ ] **SCD30, app:** the button shows on its settings screen, greyed out in the
      first 2 minutes, then asks before calibrating. Only try this in fresh air.
- [ ] **BME280:** pressure about 1013, not 101300. Stored history stays 100 times
      higher, so the graph jumps at the update.
- [ ] **SHT30 alone, and BMP280 + SHT30:** temperature and humidity appear (the
      latter keeps the BMP280's temperature, and readings arrive within 20 ms of
      asking instead of 550 ms).
- [ ] **Rain and wind sensors:** clicks count, no crash during a config save; the
      wind peak looks sensible.
- [ ] **MH-Z19:** the version prints cleanly in the serial log.
- [ ] **Campfire on a strip over 256 LEDs**, if you have one.

**P3 and P4, lamp**
- [ ] A real button 1: off, low, medium, high; stops a running sunrise.
- [ ] Button 2 still calls its URL.
- [ ] The device page: sliders, modes, alarm test.
- [ ] Colorful mode runs at the old speed.
- [ ] Home Assistant shows the light as it is, after a change from the app and a
      sunrise stopped with the button (the MQTT messages themselves are checked).

## Decisions (2026-11-08)

1. **R3:** answering with the requested state is fine (clients checked, see
   R3).
2. **B22/R16:** window and replug stays; see the evaluation in section 5.
3. **D3:** no buffering; MQTT is live-only.
4. **R12:** at most 500 LEDs, `MeasureInterval` below 2 hours.
5. **`BUGS.md`:** fold into this workbook in P7.
6. **SCD30 guard:** skip a replug calibration when the settled reading is above
   620 ppm. A sensor that has drifted further than that needs the API.
