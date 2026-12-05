# ESP32 / ESP8266 Project for using sensors and LED-Strips (WS28xx)
Small PlatformIO project reading out multiple sensors or controlling LEDs using WS28xx.
Sensor data can be sent via HTTP request or MQTT. MQTT is live-only: readings
taken while the broker is away are dropped, where HTTP keeps the last 30 per
series. A simple backend written in Go exists:
[go-iotserver](https://github.com/pat-rohn/go-iotedge)

## Get Started
This project uses [PlatformIO](https://platformio.org/). `platformio.ini` is intentionally
untracked (it holds machine-specific ports); copy a matching `[env:...]` section from
[platformio-examples.ini](platformio-examples.ini) into your own `platformio.ini`, then
build — PlatformIO downloads all `lib_deps` automatically.

## Boards and features
| | ESP32 / ESP32-S3 | ESP8266 (`d1_mini_lite`) |
| --- | --- | --- |
| Sensors, upload over HTTP/MQTT, health, Home Assistant sensor discovery | yes | yes |
| Device page, HTTP API, serial console, setup access point, mDNS | yes | yes |
| Sensor colour on the strip (CO2 or temperature) | yes | yes |
| Lamp: light control, presets, buttons, sunrise alarm, wake light, Home Assistant control | yes | no |
| OTA | yes | no (does not fit, see below) |
| Display (MOD-LCD2.8RTP, `ENABLE_DISPLAY=1`) | yes (off by default on the older ESP32, see below) | no |

`GET /api/status` lists what a build has in `Features` (`sensors`, `leds`,
`lamp`, `alarm`, `ota`, `display`). On a build without the lamp, `/api/led`,
`/api/button/1`, `/api/button/2` and `/api/alarm/test` answer `503`. The device
page and the app hide what a device lacks; a device that reports no
`Features` (older firmware) is treated as having everything.

## Code layout
The firmware is split into local PlatformIO libraries under `lib/`; `src/` is
the WiFi firmware that wires them together (`main.cpp`, the device page and
HTTP API in `webpage.cpp`). A library depends only on `core` and on libraries
listed before it; none includes anything from `src/`.

| Library | Contents | Boards |
| --- | --- | --- |
| `lib/core` | configuration (`configman.h`) and its codec and store, time, the sensor reading cache, serial console, firmware version | all |
| `lib/sensors` | sensor detection and drivers | all |
| `lib/link` | WiFi station, setup access point, mDNS | all |
| `lib/uplink` | ingest body codec, HTTP/MQTT timeseries, health, remote log, MQTT session and topic router, Home Assistant discovery (device block, sensors, health) | all |
| `lib/leds` | strip driver and modes, sensor colour | all |
| `lib/lamp` | light service, presets, buttons, sunrise alarm, wake light, Home Assistant entities and commands (`ha_bridge`, `domain/ha_lamp`) | ESP32 |
| `lib/ota` | ArduinoOTA | ESP32 |
| `lib/display` | MOD-LCD2.8RTP screens, touch, backlight | ESP32 |

`src/build_features.h` decides which of the ESP32-only parts a build contains.
Host tests (`pio test -c platformio-tests.ini -e native`) compile the
hardware-free parts of `core`, `uplink` and `display` directly.

## Configure Device
- Access point will be created, named after the device's `SensorID`. A new device is called
  `EnlightenedDevice-` plus the last six hex digits of its MAC address, e.g. `EnlightenedDevice-25931C`, and device will have IP 192.168.4.1
- Connect to http://192.168.4.1 and set the device up on the **Settings** tab
- To stay connected (on Android) configure static IP (e.g. 192.168.4.5/24 - 255.255.255.0) and use DNS1 0.0.0.0
- Device will reboot
- Without network: over USB serial (115200 baud), `config` prints the configuration,
  `config {"Key":value}` changes it (validated like `PUT /api/config`) and `restart` restarts.
  `resets` lists the reset reason of the last 16 boots (power-on, brownout, watchdog, crash...)
  and `resets clear` empties that list
- Reset log (ESP32): each boot's reset reason is stored in NVS and sent to the server as a log
  entry (`POST /api/log`, "Reset #12: brownout"; brownouts are warnings, crashes and watchdogs
  errors). Resets while offline are sent once the device is online again, so a loose power plug
  shows up after the fact. An EN-pin reset looks like a power-on to the chip

## Device Web Page
The device serves a control page at `/`: **Light**, **Alarm** and **Settings**
tabs, with Light as the start page (a device without the lamp shows only the
sensor colour and has no Alarm tab). It is one gzipped asset embedded in the
firmware — no external fonts, scripts or styles, so it works from the device's
own access point with no internet. Source is [web/index.html](web/index.html);
`extra_scripts/web_assets.py` compresses it into `src/web_assets.generated.h`
at build time.

## HTTP API (version 2)
`GET /api/status` reports `ApiVersion`, and a client should refuse a device
that does not match rather than guessing from a 404.

| Method | Path | Notes |
| --- | --- | --- |
| `GET` | `/` | The page. The one route a token never gates — a browser cannot put a header on a navigation |
| `GET` | `/api/status` | Everything live: version, `Features`, uptime, WiFi, time, light, alarm, cached sensor readings |
| `GET` | `/api/config` | Stored configuration; secrets omitted, `HasWiFiPassword`/`HasApiToken`/`HasIngestToken` say whether one is set |
| `PUT` | `/api/config` | **Partial**: absent keys keep their stored value. Answers with the stored document plus `RestartRequired` |
| `POST` | `/api/led` | **Partial**: `{"Brightness":40}` leaves colour and mode alone. `503` without `lamp` |
| `POST` | `/api/alarm/test?seconds=` | Runs a sunrise now without touching the schedule. `503` without `alarm` |
| `POST` | `/api/button/1`, `/api/button/2` | Acts as though the physical button was pressed. `503` without `lamp` |
| `POST` | `/restart` | |

**Authorization is uniform.** With an `ApiToken` set, every `/api/*` request and
`/restart` must carry `X-Authorization`, reads included. With no token the
device is unprotected, which is what makes first-time setup over the access
point work.

**`IngestToken`** is a different secret: the shared token go-iotedge expects
from devices when its `Security.IngestAuth` is `warn` or `enforce`. The device
sends it as `Authorization: Bearer <token>` on every request to the server and
as MQTT password (username = `SensorID`). Empty sends nothing, which is what a
server with `IngestAuth` off expects. Changing it needs a restart.

**Writes are partial**, so a client sends only what it is changing and cannot
clobber fields it does not model. An absent secret keeps the stored one; an
explicit `""` clears it.


## Over-the-Air (OTA) Updates
The firmware runs an [ArduinoOTA](https://docs.platformio.org/en/latest/platforms/espressif32.html#over-the-air-ota-update)
listener, so a device that is already on your WiFi can be reflashed without a USB cable.
For the short version — what to install on a fresh machine and which build output to send —
see [OTA_QUICKSTART.md](OTA_QUICKSTART.md).

### Enabling it
OTA is started when **both** of these hold:

- the device is in station mode (not the fallback access point),
- `IsOfflineMode` is `false`.

It is **not** gated on `ApiToken`. If a token is set, OTA reuses it as the upload password — the
same token that guards the configuration endpoints — and the serial console reports `OTA enabled
(password protected)`. If no token is set, OTA still listens, with no password, and says so
loudly on the console.

> **Security note:** with no `ApiToken` configured, any host that can reach the device on the
> network can flash arbitrary firmware onto it. Set an `ApiToken` to require a password.

OTA used to require a non-empty `ApiToken`, which made a stray token unrecoverable: the token
gates the configuration endpoints, so clearing it took OTA down with it and left USB as the only way
back in. Clearing a token is now an explicit `"ClearApiToken": true` in `PUT /api/config` (a blank
`ApiToken` still means "keep the stored one", because `GET` redacts it).

OTA is only brought up during `setup()`, so **restart** the device after changing `ApiToken`. The
OTA hostname is the device's `SensorID`, advertised over mDNS, so give every device a unique
`SensorID`.

### Uploading
Point PlatformIO at the device instead of a serial port:

```ini
[env:my_device_ota]
; ... same platform/board/build_flags as your USB env ...
upload_protocol = espota
upload_port = sensor-name.local   ; or the device's IP address
upload_flags =
	--auth=<your ApiToken>
```

```console
pio run -e my_device_ota -t upload
```

The default OTA ports are 3232 on ESP32 and 8266 on ESP8266; `espota` picks the right one per
platform. A wrong token fails with `Authentication Failed`.

### Caveats
- **ESP8266 (1 MB modules such as `d1_mini_lite`) has no OTA.** ArduinoOTA stages the new
  image in free flash before `eboot` copies it over, so the image must fit *next to* the running
  one, and with a ~500 KB image in a 958 KB sketch region it does not. ESP8266 builds therefore
  leave OTA out; flash these boards over USB, or move to a 2 MB+ module.
- **ESP32 flash headroom is tight.** With the default two-slot partition table the app partition
  is 1.25 MB and the Feather display build already uses ~97 % of it. Switching to a single-slot table
  (`huge_app.csv`) to gain room removes the second slot and disables OTA altogether. The 16 MB
  layout in `src/default_16MB.csv` has plenty of space.
- **No OTA in access-point mode.** A device that fell back to its own access point (e.g. wrong
  WiFi credentials) can only be recovered over USB.
- **`ApiToken` is a single shared secret.** Anyone who can reach the device with that token can
  flash arbitrary firmware, and the configuration page keeps it in the browser's `localStorage`.
  The image itself is neither signed nor encrypted and travels the LAN in plaintext — treat OTA
  as trusted-network only.
- **Deep sleep shrinks the window.** With `DeepSleepTime > 0` the device is only reachable during
  the few seconds it is awake; keep retrying, or disable deep sleep while updating.
- Uploading interrupts sensor readings and LED output for the duration of the transfer, and the
  device reboots afterwards.


## Display (Olimex MOD-LCD2.8RTP)
ESP32 builds with `-D ENABLE_DISPLAY=1` (the ESP32-S3 example envs) drive a
[MOD-LCD2.8RTP](https://github.com/OLIMEX/MOD-LCD2.8RTP) 2.8" touch screen on
its UEXT connector. It shows a clock with the next alarm, the device's own sensor values,
or both in turn. With a sensor, the clock also shows up to three readings in a line at
the bottom (greyed out when they are stale). During the sunrise it brightens along with the LEDs, and a touch stops
the alarm. Only Rev B, with the AR1021 touch controller, is supported.

The display is off by default on the older chips: with it, the image no longer fits
the 1.25 MB app partition of a 4 MB ESP32 such as the Feather. To use one there, add
`-D ENABLE_DISPLAY=1` and `board_build.partitions = min_spiffs.csv` to the env and
flash it once over USB (the new partition layout erases the stored config).

Set `DisplayType` to 1 and the pins in the settings. Wiring for a Feather
(Adafruit HUZZAH32, whose silkscreen names pins by function):

| UEXT | 1 | 2 | 3 | 5 | 6 | 7 | 8 | 9 | 10 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Signal | 3.3V | GND | backlight | SCL | SDA | D/C | MOSI | SCK | CS |
| Feather label | 3V | GND | A1 | SCL | SDA | A5 | MO | SCK | 21 |
| GPIO | – | – | 25 | 22 | 23 | 4 | 18 | 5 | 21 |
| Setting | | | `DisplayBacklight` | | | `DisplayDC` | `DisplayMOSI` | `DisplaySCK` | `DisplayCS` |

The backlight is always on as shipped. To dim it, cut solder jumper SJ2 between pads 1
and 2 and bridge pads 2 and 3. UEXT pin 3 then switches the backlight (low = on), and the
night brightness applies. Without the change, leave `DisplayBacklight` at -1; night mode
then only uses dim colours.

Touch: a tap steps through clock, sensors and an info screen, or wakes a screen set to
0 % at night. A long press acts like button 1. The info screen shows the name, host
name, IP address, Wi-Fi network and signal (dBm, % and bars), MAC address, MQTT and
time sync state, uptime, firmware version and free heap. It goes back to the clock or
sensor screen after 30 s.

## Home Assistant
With `UseMQTT` on, the device announces itself to Home Assistant over MQTT
discovery (go-iotedge's broker; with `IngestAuth` `enforce` HA logs in with the
ingest token as password). Everything sits on one HA device, `enlightened:<SensorID>`,
with a "Visit" link to the device page:

- the sensors (stale after three measure intervals) and health diagnostics;
- ESP32 lamp builds with LEDs: the light (brightness, colour, effects `solid`,
  `campfire`, `colorful`, `pulse`), only when `MQTTTopic` is set;
- the sunrise alarm: on/off, a switch and a time per weekday, duration,
  "Sunrise running", "Next alarm" (timestamp), Test and Stop buttons and a
  "Sunrise" event entity (`sunrise_started`, `sunrise_finished`, `sunrise_stopped`);
- the wake light: its state (`disabled`, `no-clock`, `off`, `red`, `orange`,
  `green`, with `fading` and `next` as attributes), the schedule as one line
  (`07:30 green 15, 19:30 red 15`) and the number of LEDs;
- display brightness and night brightness, with a display;
- Restart, CO2 calibration (with an SCD30) and button 1/2 presses as device triggers.

HA changes the alarm and the wake light like the app does: a command becomes a
partial config write, checked and saved like `PUT /api/config`; one that
changes nothing writes nothing. The alarm keeps running without HA. Topics and
payloads: `mqtt/topics.md` in enlightened-protocol; the contract test there
(`ha/`) runs the payloads through a real Home Assistant. A light configured by
hand in HA's YAML on `<MQTTTopic>json/set` can be removed: discovery now adds it.

## Rain Gauge
Set `RainfallSensorPin` to the tipping-bucket input. Every reading sends two values:

- `WaterClicks`: clicks since the previous reading. The server stores these; sum them per
  hour or day for rain totals.
- `Rain`: rain in mm since boot (clicks × `RainMmPerClick`, default 0.165). Home Assistant
  discovers it as a `precipitation` sensor in mm with `state_class: total_increasing`, so a
  restart counts as a new cycle, not as negative rain. Daily or monthly totals: a statistics
  graph card with `stat_types: [change]` and `period: day`, or a `utility_meter` helper.

A changed `RainMmPerClick` applies after a restart, so `Rain` starts again from 0 instead
of dropping to a lower total that Home Assistant would count a second time.

## Known Hardware Caveat
On ESP32-S3 R8 modules, do **not** enable octal PSRAM (`qio_opi`) while using GPIO 33–37
(e.g. buttons on 35/36) — those pins belong to the PSRAM bus and the device ends in a
boot loop (`assert failed: ets_timer_arm`). Details in the comment block in
`platformio.ini` / [platformio-examples.ini](platformio-examples.ini).


## Example Wemos with DHT22
![alt text](https://raw.githubusercontent.com/pat-rohn/wemos-d1-lite/main/wemosd1dht22.png)

- 
