# Display workbook: Olimex MOD-LCD2.8RTP Rev.B

Goal: an optional touch display that shows an alarm-clock face and/or sensor
values. It should fit the "one firmware, runtime config" model.

Datasheets are in [mod-lcd2.8rtp/](mod-lcd2.8rtp/), from
https://github.com/OLIMEX/MOD-LCD2.8RTP:

| File | What |
| --- | --- |
| `MOD-LCD2.8RTP_RevB.pdf` | Board schematic for **our revision** |
| `Hardware-changes.txt` | Rev B → C → D changes |
| `ILI9341V_v1.0.pdf` | Display controller |
| `CXT280H02H34-200P50R.pdf` | LCD panel (2.8", 240x320, 4-wire resistive) |
| `AR1021-Datasheet.pdf`, `AR1020-AR1021-LINUX-SPI-I2C-V102.pdf` | Touch controller on Rev B |
| `NS2009 ... .pdf` | Touch controller on Rev C+ (not on our board, kept so we can support both) |

## Hardware facts (Rev B schematic)

- **Display:** ILI9341V, 240x320, RGB565, SPI write-only. MISO is **not**
  routed to UEXT, so nothing can be read back (no ID probing).
- **Touch:** AR1021 (Rev B only; NS2009 replaced it in Rev C). Wired for I2C at
  address **0x4D**, 4.7k pull-ups on the board. The IRQ pin (`SDO/I2C_IRQ`) is
  **not on UEXT**, so we have to poll. Olimex's demo reads 5 bytes
  (`requestFrom(0x4D, 5)`): status/pen byte, then X and Y as 12-bit values.
- **Reset:** the LCD RESET has an RC power-on reset (20k / 1uF) and is not on
  UEXT. Use the ILI9341 software reset (0x01); `RST = -1` in the driver.
- **Backlight:** FET1 is a **P-channel** MOSFET (the Rev B symbol says N-MOS;
  Rev C fixed the symbol). R12 (100k) pulls its gate up to 3.3V, and R13
  (4.7k) connects the gate to the middle pad of the solder jumper **SJ2**.
  - Factory state: SJ2 bridged 1-2, so the gate is on GND and the backlight is
    always on.
  - SJ2 pad 3 is on the `RXD` net, which goes to **UEXT pin 3**. That net
    otherwise only reaches LCD pin 36 (NC) and, through the open SJ3, the
    AR1021 UART, so nothing else uses it in I2C mode.
  - **Board change (decided, see below):** cut SJ2 1-2 and bridge 2-3.
- **Power:** 3.3 V only (UEXT pin 1). The backlight draws most of the current,
  so budget about 60–100 mA.

### UEXT pinout (10-pin, 2.54 mm, ribbon cable included)

| UEXT | Signal | Note |
| --- | --- | --- |
| 1 | +3.3V | |
| 2 | GND | |
| 3 | RXD net | **backlight** after the SJ2 change (low = on) |
| 4 | TXD net | unused (touch UART, we use I2C) |
| 5 | SCL | touch I2C |
| 6 | SDA | touch I2C |
| 7 | **D/C** | sits where UEXT normally has MISO |
| 8 | MOSI | |
| 9 | SCK | |
| 10 | CS | |

### Backlight board change (SJ2)

1. Cut the trace between SJ2 pads 1 and 2 with a scalpel. Check with a
   multimeter that pads 1 and 2 are no longer connected.
2. Bridge SJ2 pads 2 and 3 with solder.
3. Wire UEXT pin 3 to a free GPIO (`DisplayBacklight` in the config).

Result: GPIO **LOW = backlight on**, HIGH = off. While the GPIO floats (boot,
flashing, firmware without display support) R12 keeps the backlight **off**.
Dimming is inverted PWM via LEDC, about 5 kHz (the 4.7k gate resistor
rounds the edges slightly, which is fine at that frequency). To undo the change,
cut 2-3 and bridge 1-2 again.

## Target boards and pins

- **ESP32-S3 (waveshare n8r8)** is the main target. Proposed pins avoid the
  flash pins 26–32 and the PSRAM pins 33–37 (DESIGN.md §11), and keep the
  Arduino S3 default I2C (SDA 8 / SCL 9) for the touch and the existing sensors:
  SCK 12, MOSI 11, CS 10, DC 14, SDA 8, SCL 9, backlight 21.
- **ESP32 (`featheresp32` env, the ESP32-D0WD-V3 dev board "SweetHome4",
  192.168.1.201)**: the feather variant puts I2C on **SDA 23 / SCL 22**
  (`Wire.begin(SDA, SCL)` in `sensors.cpp`), so SPI can't use the usual
  MOSI 23. Wiring, by Feather label (see `doc/huzzah32/README.md`): SCK 5 (SCK),
  MOSI 18 (MO), CS 21 (21), DC 4 (A5), SDA 23, SCL 22, backlight 25 (A1). The
  first choice (SCK 18, MOSI 19, CS 5) clashed with the labels and gave a white screen. GPIO 32 is
  taken by the analog sensor in that device's config.
- **ESP8266 (d1_mini_lite)**: left out. It doesn't have the RAM for sprites
  next to the web server and TLS-free HTTP stack, and has too few free pins.
  Compile it out with `ENABLE_DISPLAY=0`.

Touch shares the I2C bus with the sensors. 0x4D doesn't collide with any
supported sensor (0x44, 0x58, 0x61, 0x62, 0x76/0x77). The sensor scan in
`sensors.cpp` (`findAndInitSensors`) does reach 0x4D and calls
`initI2CSensor(0x4D)`. Unknown addresses already fall through without effect,
so an explicit skip is only for a clearer log.

## Software design

### Library

**LovyanGFX** (recommended): pins and SPI host are configured at **runtime**,
so they can come from `config.json` like every other pin. It supports
ESP32/S3/C3, has sprites (flicker-free partial redraw) and smooth fonts.

Rejected:
- TFT_eSPI: pins are compile-time `User_Setup` defines. That breaks the
  one-image model.
- Adafruit_ILI9341 + GFX (what the Olimex demo uses): slower and has no
  sprites, although it would work.

Touch: a small own driver (`touch_ar1021`, about 80 lines) on the existing
`Wire`, with the decoding and calibration as pure functions so they are
native-testable. Leave room for `touch_ns2009` later (Rev C+ boards).

### Module layout (`src/display/`)

```
display/
├── display_config.h/.cpp   — LovyanGFX device built from Configuration pins
├── touch_ar1021.h/.cpp     — I2C poll + raw→screen mapping (calibration)
├── touch_decode.h/.cpp     — pure: 5-byte frame → {pen, x, y}; native tests
├── display_service.h/.cpp  — owns screens, decides when to redraw, routes taps
├── backlight.h/.cpp        — inverted LEDC PWM, brightness 0..100 %
├── brightness_policy.h/.cpp — pure: day/night/sunrise → brightness; native tests
└── screens/
    ├── clock_screen        — big HH:MM, date, next alarm, NTP-sync marker
    ├── sensors_screen      — tiles from sensor::getCachedValues() (own sensors only)
    └── alarm_screen        — shown while sunrise runs: big STOP / SNOOZE
```

`main.cpp` owns `std::unique_ptr<display::CDisplayService>` and creates it in
`configureDevice()` next to `sunriseAlarm`, only if `DisplayType != 0`.

### Rules it must follow (from DESIGN.md)

1. **Only `loop()` touches SPI/I2C.** The async web task never draws. It
   reads/writes state through the existing staged-config / atomic-flag
   pattern, the same as the sensor cache.
2. **Non-blocking.** Redraw only what changed: digits once a minute (seconds
   colon optional), sensor tiles when `cacheValues()` gets new values, and
   nothing otherwise. A full 320x240 frame at 40 MHz is about 30 ms. That's
   acceptable once on a screen change, but not every tick, because it would
   stall the sunrise ramp. Sprites stay small (a clock-digit sprite of about
   200x80x2 B ≈ 32 KB fits without PSRAM).
3. **Touch poll** every ~40 ms in the fast part of `loop()` (next to
   `handleButtons`), not behind the 500 ms gate, so taps feel instant.
   Debounce and treat a long press as a separate gesture.
4. Works offline / in AP mode: with no NTP sync the clock face shows `--:--`
   and the AP SSID/IP instead (handy for provisioning).

### Behaviour

| Mode (`DisplayMode`) | Shows |
| --- | --- |
| 0 Clock | clock face; switches to the alarm screen while the sunrise runs |
| 1 Sensors | sensor tiles |
| 2 Auto | clock, sensors every N s or on tap |

Touch actions: tap = next screen. On the alarm screen, STOP calls the same
path as Button1 (`handleButton1(sunriseAlarm, ledStrip)`), and SNOOZE needs a
new `CSunriseAlarm::snooze(minutes)`. A long press toggles the light (same as
Button2 / `/api/button2`).

Brightness (`brightness_policy`, a pure function of time, settings and sunrise
progress):

- **Day:** `DisplayBrightness`.
- **Night** (`DisplayNightFrom`..`DisplayNightTo`): `DisplayNightBrightness`,
  default very low (a few %), plus dim colours (dark red/grey on black) so
  the clock can stay readable without lighting the room. 0 % = backlight off
  and a tap wakes it for 10 s.
- **Sunrise:** the alarm stays an **LED alarm**: no alarm on a device without
  LEDs (`NumberOfLEDs > 0` required, as today). While the sunrise runs, the
  screen follows it. The backlight ramps from the night level to 100 %, and
  the background goes from black through warm orange to white, using the
  same progress as the LED ramp. This needs a small getter on
  `CSunriseAlarm` (`double progress() const`, 0..1). Optional, switched by
  `DisplaySunrise` (default on).
- If `DisplayBacklight = -1` (board not modified), brightness falls back to
  dim colours only.

### Configuration (new keys)

```
DisplayType      int  0 = none, 1 = MOD-LCD2.8RTP Rev B (AR1021), 2 = Rev C+ (NS2009)
DisplaySCK/MOSI/CS/DC  int  -1 default
DisplayBacklight int  GPIO on UEXT pin 3 after the SJ2 change, -1 = always on
DisplayRotation  int  0..3
DisplayMode      int  see table
DisplayNightFrom / DisplayNightTo  Time
DisplayBrightness / DisplayNightBrightness  int  0..100 %
DisplaySunrise   bool screen follows the sunrise ramp
```

- Touches `domain/configuration.h`, `configuration_codec.cpp` and their native
  tests. Pin changes need a restart; mode, brightness, night hours and
  `DisplaySunrise` can apply live (add them to the `restartRequired` logic).
- **Cross-repo:** the enlightened app mirrors config keys
  (`src/app/settings.ts`, `settings-view/device-fields.ts`). Add the fields
  there in the same piece of work. Bump `kApiVersion` only if the API shape
  changes incompatibly; new optional keys shouldn't need it.
- Device web page (`web/`): add the same fields to the config form.
- go-iotedge / timeseries: nothing. The display only shows the device's own
  sensors, so there are no new contracts.

## Phases

1. **Bring-up:** `ENABLE_DISPLAY` flag, LovyanGFX in lib_deps for ESP32 envs,
   hard-coded pins, "hello" + colour bars, AR1021 raw coordinates on serial,
   backlight fade 0→100 % (checks the SJ2 change and the inverted PWM).
   Confirms wiring, SPI speed (try 40 MHz, fall back to 27) and rotation.
2. **Config + service skeleton:** config keys with codec and tests, the
   `CDisplayService` lifecycle in `configureDevice()`, and the I2C scan skip
   for 0x4D.
3. **Clock + alarm screen:** time from `CTimeHelper`, next alarm from
   `AlarmSettings`, STOP/SNOOZE, `brightness_policy` (day/night),
   `CSunriseAlarm::progress()` and the sunrise screen.
4. **Sensor screen + auto mode:** tiles from the cache, units, stale marker
   using `getCachedValuesAgeSeconds()`.
5. **App/web page fields** (enlightened + `web/`), README section, wiring
   picture.
6. Later: touch calibration screen (stored in config), NS2009 driver.

## Status (2026-10-30, branch `display`)

Done: phases 2–5 in code, built for featheresp32, ESP32-S3 and d1_mini_lite (display
compiled out there), 59 host tests passing. App fields on the enlightened `display` branch.
**Not run on hardware yet**. Phase 1 (bring-up) happens on the real board.

Differences from the plan above:
- Screens live in `display_service.cpp` rather than `screens/`; panel set-up is
  `panel.h/.cpp`; brightness, colours and the next alarm are in `display_policy`.
- No SNOOZE. Any touch during the sunrise stops it (same as button 1), and a long
  press anywhere acts as button 1.
- The touch controller uses `sensor::i2cBus()`: a second `TwoWire` on port 0 skips its
  buffer allocation in `begin()` on core 2.0.17 and would crash.
- Flash on featheresp32 is at 96 % of the OTA app slot (1.26 of 1.31 MB). The next
  big addition needs a larger partition table or trimmed fonts.

To check at bring-up:
- colours (`rgb_order` / `invert` in `panel.cpp`)
- touch axes and range (`kDefaultCalibration`, and the rotation formulas in
  `touch_decode.cpp`). The serial log prints `Touch raw x/y -> sx/sy` on each press.
- the AR1021 answer to a poll with nothing pending (the decoder rejects filler, but confirm)
- 40 MHz SPI over the ribbon cable

## Hardware fault on DisplayTest (2026-11-07)

During the split work (see `../SPLIT_WORKBOOK.md`, S4) the DisplayTest
screen flickered and then went white, on `cc28042` and on `c547115` alike,
within about 30 s of boot. The firmware kept running. The AR1021 reported
I2C timeouts (`i2cRead returned Error 263`) from boot. Likely cause: the
loose wiring or power spikes resetting the panel, which has only an RC
reset and cannot be read back. Once on `cc28042` the loop also stopped
after a few minutes; that may be the same I2C fault. Rewire, then check
again before blaming the firmware.

## Decisions (2026-10-30)

1. **Backlight:** the board change is OK. SJ2 goes to 2-3 and UEXT pin 3 to a
   GPIO, giving PWM dimming.
2. **Sensor values:** only the device's own sensors. No MQTT subscription,
   no go-iotedge read API.
3. **Alarm:** stays a LED (sunrise) alarm. The screen may join in by
   brightening along with the sunrise; there is no screen-only or buzzer alarm.

## Open questions

- None right now.
