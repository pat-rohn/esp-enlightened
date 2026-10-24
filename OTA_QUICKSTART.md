# OTA from a Blank Computer

Minimal path to reflash a device that is already on your WiFi. For the full
picture — when OTA is active, passwords, caveats — see the OTA section of
[README.md](README.md).

## What you need on the machine

Pick one of the two paths.

### Path A — build and upload here (PlatformIO)

1. **Python 3.9+** (`python3 --version`). On Debian/Ubuntu: `sudo apt install python3 python3-venv python3-pip`.
2. **PlatformIO Core**: `python3 -m pip install --upgrade platformio`
   (or install the PlatformIO IDE extension in VS Code, which bundles it).
3. **Git**, and a clone of this repo.
4. A `platformio.ini` — it is untracked. Copy the `[env:...]` section for your
   board out of [platformio-examples.ini](platformio-examples.ini), then add an
   OTA variant:

   ```ini
   [env:my_device_ota]
   extends = env:my_device        ; your USB env: same platform/board/build_flags
   upload_protocol = espota
   upload_port = sensor-name.local ; or the device's IP address
   upload_flags =
       --auth=<your ApiToken>     ; omit if no ApiToken is set
   ```

Everything else (toolchain, all `lib_deps`) is downloaded by PlatformIO on the
first build. Then:

```console
pio run -e my_device_ota -t upload
```

### Path B — upload a firmware.bin someone else built

No PlatformIO, no toolchain. You need:

1. **Python 3**.
2. **`espota.py`** — the standalone uploader. From an existing PlatformIO
   install it lives at
   `~/.platformio/packages/framework-arduinoespressif32/tools/espota.py`;
   otherwise take `tools/espota.py` from the `espressif/arduino-esp32` repo
   (`framework-arduinoespressif8266` / `esp8266/Arduino` for ESP8266).
3. The **`firmware.bin`** file (see below).

```console
python3 espota.py -i sensor-name.local -p 3232 -a <your ApiToken> -f firmware.bin -r
```

- `-p 3232` for ESP32, `-p 8266` for ESP8266.
- Drop `-a` if the device has no `ApiToken`.
- `-r` prints progress; add `-d` for debug output.

## What output from the build is needed

Exactly one file:

```
.pio/build/<env>/firmware.bin
```

That is the whole OTA payload.

- **Not** `bootloader.bin`, `partitions.bin` or `boot_app0.bin`. Those are
  written only over USB on a first flash; OTA writes into the app partition of
  an already-provisioned device.
- **No filesystem image.** The web UI (`web/index.html`) is embedded into the
  firmware at compile time by `extra_scripts/web_assets.py`, so there is no
  SPIFFS/LittleFS upload step.

The `.bin` must be built for the **same board and partition table** as the one
running on the device — a mismatched image will either be rejected for size or
boot-loop.

## Prerequisites on the device

- On your WiFi in station mode (not the fallback access point at 192.168.4.1).
- `IsOfflineMode` is `false`.
- Restarted since the last `ApiToken` change — OTA reads the password only in `setup()`.

## Quick failure guide

| Symptom | Cause |
| --- | --- |
| `Authentication Failed` | Wrong or missing `--auth` / `-a` token. |
| `Host ... Not Found` / timeout | Wrong IP, device asleep (`DeepSleepTime`), or in AP mode. |
| `Not Enough Space` | No room to stage the image — 1 MB ESP8266 modules cannot do OTA at all. |
