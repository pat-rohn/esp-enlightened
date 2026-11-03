# Adafruit HUZZAH32 ESP32 Feather

The board behind the `featheresp32` env: ESP32-D0WD-V3 (dual core, 240 MHz), 4 MB flash,
Silicon Labs CP210x USB serial (`10c4:ea60`, `/dev/ttyUSB0`). Device "SweetHome4" uses one,
with the MOD-LCD2.8RTP display.

Source: <https://learn.adafruit.com/adafruit-huzzah32-esp32-feather/pinouts>. Images © Adafruit,
copied here for offline use.

![HUZZAH32 pinout](huzzah32-pinout.png)

| Top | Bottom |
| --- | --- |
| ![top](huzzah32-top.jpg) | ![bottom](huzzah32-bottom.jpg) |

## Labels vs. GPIO numbers

The silkscreen names most pins by function, not by GPIO number. The Arduino variant
(`variants/feather_esp32/pins_arduino.h`) uses the same mapping.

| Label | GPIO | Notes |
| --- | --- | --- |
| A0 | 26 | DAC2 |
| A1 | 25 | DAC1 |
| A2 | 34 | input only |
| A3 | 39 | input only |
| A4 | 36 | input only |
| A5 | 4 | |
| SCK | 5 | default SPI clock (VSPI CS0 in hardware, any pin works via the GPIO matrix) |
| MO | 18 | default SPI MOSI |
| MI | 19 | default SPI MISO |
| RX | 16 | Serial1 |
| TX | 17 | Serial1 |
| 21 | 21 | |
| 13 | 13 | red LED next to USB (`LED_BUILTIN`) |
| 12 | 12 | strapping pin (flash voltage), keep low at boot |
| 27 | 27 | |
| 33 | 33 | |
| 15 | 15 | strapping pin (boot log) |
| 32 | 32 | |
| 14 | 14 | |
| SCL | 22 | default I2C, `Wire.begin(SDA, SCL)` in `sensors.cpp` |
| SDA | 23 | default I2C |
| A13 | 35 | not on a header, VBAT/2 divider |

## Wiring the MOD-LCD2.8RTP (UEXT)

| UEXT pin | Signal | Feather label | GPIO | Config key |
| --- | --- | --- | --- | --- |
| 1 | +3.3V | 3V | – | – |
| 2 | GND | GND | – | – |
| 3 | backlight (only after the SJ2 change) | A1 | 25 | `DisplayBacklight` |
| 4 | TXD | leave free | – | – |
| 5 | SCL (touch) | SCL | 22 | – (fixed I2C pins) |
| 6 | SDA (touch) | SDA | 23 | – (fixed I2C pins) |
| 7 | D/C | A5 | 4 | `DisplayDC` |
| 8 | MOSI | MO | 18 | `DisplayMOSI` |
| 9 | SCK | SCK | 5 | `DisplaySCK` |
| 10 | CS | 21 | 21 | `DisplayCS` |

UEXT pins zig-zag between the two rows; pin 1 has the square pad / ▸ mark:

```
 1 3.3V   3 backlight   5 SCL   7 D/C    9 SCK
 2 GND    4 TXD         6 SDA   8 MOSI  10 CS
```

Matching config, over HTTP (`PUT /api/config`) or the USB serial console (`config {...}`):

```json
{"DisplayType":1,"DisplaySCK":5,"DisplayMOSI":18,"DisplayCS":21,"DisplayDC":4,"DisplayBacklight":25,"DisplayRotation":1}
```

## Pitfalls

- An earlier pin choice (SCK 18, MOSI 19, CS 5) put the clock on the pin labelled **MO**
  and CS on the pin labelled **SCK**. Wired by label, the panel stayed white. Wire by
  label and use the config above.
- A2, A3, A4 and A13 are input only; don't use them for D/C, CS or the backlight.
- GPIO 12 and 15 are strapping pins; avoid them for anything driven at boot.
