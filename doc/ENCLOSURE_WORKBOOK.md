# Enclosure workbook: carrier PCB and table case for the display device

Goal: a table-top device made of the Olimex MOD-LCD2.8RTP (Rev B, landscape),
a **Waveshare ESP32-S3-DEV-KIT-N8R8** on a carrier PCB, and a 3D-printed case.
The ESP32 board gets its male pin headers soldered on and **plugs into
sockets** on the carrier, so it can be replaced. The carrier adds its own 5 V
supply, an LED strip output, 4 DI, 2 DO, 2 AI and I2C for Sensirion sensors.

Where the files go:

| What | Where |
| --- | --- |
| KiCad project, generator script, fab output | `../kicad/enlightened-display/` (repo `../kicad`, one folder per project like `../openscad`) |
| OpenSCAD case | `../openscad/EnlightenedDisplay/` (reuses `lib/smooth_lib.scad`, `lib/CaseBase.scad`) |
| This plan | `doc/ENCLOSURE_WORKBOOK.md` (not committed unless asked) |

## Known inputs

### Waveshare ESP32-S3-DEV-KIT-N8R8

Source: Waveshare wiki, dimension drawing, schematic and STEP
(`ESP32-S3-DEV-KIT-N8R8_20260110.zip`, includes a DXF and a STEP model).

- Board 63.30 x 25.40 mm. 4 holes, 1.80 mm from each edge (hole centres
  59.70 x 21.80 mm apart). Corner radius 1.0.
- 2 rows of 22 pins at 2.54 mm. The rows are **22.86 mm** apart (0.9"). The
  first pin is 5.05 mm from the USB edge and the last is 4.91 mm from the
  antenna edge, so 21 x 2.54 = 53.34 mm ✓.
- USB-C on the short edge. The ESP32-S3-WROOM-1 antenna is at the other end.
- Pinout (same as DevKitC-1), counted from the antenna end:
  - Row J1: 3V3, 3V3, RST, 4, 5, 6, 7, 15, 16, 17, 18, 8, 3, 46, 9, 10, 11,
    12, 13, 14, 5V, GND
  - Row J3: GND, 43 (TX), 44 (RX), 1, 2, 42, 41, 40, 39, 38, 37, 36, 35, 0,
    45, 48, 47, 21, 20, 19, GND, GND
- **Power path (from the schematic):** USB-C VBUS → Schottky D1 (B5819WS) →
  `VDDUSB` = header pin "5V" → LDO SGM2212/AMS1117 → 3V3. Because of D1,
  feeding 5 V into the header pin can't push current back into the PC's USB
  port.
- Used on the board, so not available: GPIO 19/20 (USB hub), 43/44
  (CH343 UART, console), 38 (RGB LED), 0/3/45/46 (strapping pins), 35–37
  (octal PSRAM on R8).

### MOD-LCD2.8RTP Rev B

- Panel CXT280H02: outline 50.00 x 69.20 x 3.4 mm, viewing area
  43.20 x 57.60 mm (from `mod-lcd2.8rtp/CXT280H02H34-200P50R.md`).
- **Board (from Olimex's Rev B `.kicad_pcb`, copied to
  `../kicad/enlightened-display/ref/`):**
  - 50.0 x 86.0 mm with a notch on one long edge where the panel's ribbon
    cable wraps around.
  - 4 holes of Ø3.3 mm, 4.0 mm from each corner (42 x 78 mm apart).
  - Panel on the front. UEXT (BH10S, SMD 2x5 box header) on the back, pin 1
    centre at x 33.6 / y 62.6 mm from the top-left corner of the back view
    (`General-dimensions-LCD28.jpg`).
- **Still to measure with calipers:** total height (panel + PCB + box header),
  the panel's position on the PCB, and the cable bend at the notch.
- The touch controller already has 4.7k pull-ups on SDA/SCL on the display
  board.

## Design decisions

### Power

- **Separate USB-C power input** ("PWR"): a power-only receptacle with 5.1k
  on CC1/CC2, so any USB-C charger supplies 5 V. A 5 V / 3 A charger is
  recommended.
  - Why USB-C: chargers are everywhere, the plug is reversible and you
    only need one cable type. A 5.5/2.1 barrel jack with a 5 V / 4 A supply
    would be the alternative if the LED strip needs more than 3 A (about 50
    LEDs at full white).
  - The sunrise ramp rarely runs at full white. Cap the brightness in the
    firmware.
- 5V rail: PWR → PTC fuse (3 A hold) → `+5V` → LED strip and DO loads, plus a
  1000 µF bulk capacitor at the strip connector.
- `+5V` → Schottky (1N5822, THT) → dev board pin "5V". Together with D1 on the dev
  board this makes a diode OR:
  - PWR only: everything runs.
  - Dev board USB only (flashing on the desk): the ESP32 and display run,
    the strip and DO loads stay unpowered, and no strip current flows
    through the PC's USB port.
  - Both plugged in: fine.
- 3V3 comes from the dev board's LDO. Budget: ESP32 peak 350 mA, backlight
  100 mA, SCD4x peak 175 mA, so about 650 mA. That's OK for the LDO, but its
  heat is the reason for the sensor chamber below.
- Both USB-C ports are reachable at the back of the case: PWR, and the dev
  board's port for service and the serial console.

### Display link

- 2x5 shrouded box header plus the supplied UEXT ribbon cable. The keyed
  connector lets the case tilt the display while the PCB lies flat in the
  base.

### Pin map

| Function | GPIO | ADC | Front end on the carrier | Connector |
| --- | --- | --- | --- | --- |
| SPI SCK / MOSI / CS / DC | 12 / 11 / 10 / 14 | | – | UEXT 9 / 8 / 10 / 7 |
| Backlight | 21 | | – | UEXT 3 (after the SJ2 change) |
| I2C SDA / SCL | 8 / 9 | | 4.7k pull-ups (DNP option, see I2C) | UEXT 6 / 5, I2C ports |
| **DI1** button 1 | 39 | | 10k pull-up, 100 Ω series, 100 nF | terminal (see blocks) |
| **DI2** button 2 | 40 | | 10k pull-up, 100 Ω series, 100 nF | terminal |
| **DI3** sensor | 41 | | 4.7k pull-up (OneWire/DHT/reed), 100 Ω, cap DNP | terminal |
| **DI4** sensor | 42 | | 4.7k pull-up, 100 Ω, cap DNP | terminal |
| **DO1** | 47 | | N-MOSFET low side (AO3400A, SOT-23), 100 Ω gate, 100k pull-down, flyback diode | terminal (+5V, OUT) |
| **DO2** | 48 | | same | terminal |
| **AI1** | 1 | ADC1_0 | 1k series, 100 nF, divider resistor to GND DNP (for 0–5 V) | terminal (see blocks) |
| **AI2** | 2 | ADC1_1 | same | terminal |
| LED strip data | 18 | | 74AHCT125N (DIP-14) level shifter 3.3→5 V, 330 Ω series | 3-pin terminal 3.5 mm (+5V, DIN, GND) |

Notes:

- The AIs must be on ADC1. ADC2 doesn't work while Wi-Fi is on. GPIO 1/2 are
  ADC1 and unused.
- The DIs are 3.3 V logic. The 100 Ω series resistor limits current when
  something is miswired, but it is **not** a 5 V or 12 V input. If needed, an
  external sensor that drives 5 V gets a divider.
- DO: the load sits between the `+5V` and `OUT` pins (buzzer, relay coil,
  small LEDs), about 1 A per channel. The gate pull-down keeps it off while the
  ESP32 boots.
- GPIO 47/48 are 3.3 V on the N8R8 (VDD_SPI 3.3 V). They would be 1.8 V on
  R16V modules.
- DI1/DI2 can also go to buttons mounted in the case. DI3/DI4 suit wind or
  rain pulse sensors, DS18B20 or a PIR.

### I2C and sensors (Sensirion only)

- Two parallel ports:
  - **I2C-A:** Qwiic/STEMMA QT (JST-SH 4p, 3V3). Fits Adafruit/SparkFun
    SCD40/41, SHT4x and SGP40/41 breakouts directly.
  - **I2C-B:** 1x5 2.54 mm (GND, 3V3, **5V**, SDA, SCL). The SEN5x/SEN6x need
    5 V supply with 3.3 V I2C, and Sensirion SEK boards use loose wires.
- Pull-ups: the display already has 4.7k. The carrier has 4.7k footprints so
  the bus also works without the display. Together with typical breakout
  pull-ups (10k) that's about 1.9 kΩ, which is fine. If more breakouts are
  added, take the carrier's resistors out.
- Addresses: SHT4x 0x44, SGP4x 0x59, SCD4x 0x62, SEN5x/6x 0x69, touch 0x4D.
  No collisions. Check whether the firmware's `findAndInitSensors` knows
  0x59/0x69.
- **Self-heating is the biggest sensor risk.** The ESP32, the LDO and the
  backlight warm the case by several °C. That biases temperature and
  humidity, and the SCD4x's own temperature compensation too. The case
  therefore gets a **separate, vented sensor chamber**: at the bottom front,
  air in from below, walled off from the electronics. The I2C ports sit at
  the PCB edge next to it. Alternatively, put the sensor outside on a short
  cable.
- Keep I2C cables short (≤ 30 cm).

### PCB

- Hand-soldered, mostly THT (see "Decided" below).
- 2 layers, 1.6 mm, GND pour on both sides. About 90 x 60 mm with 4 M3 holes.
  Connectors on the back edge, I2C at the front edge next to the sensor
  chamber.
- Copper keep-out under the WROOM antenna.
- **Stack height:** carrier 1.6 + socket 8.5 + dev board 1.6 + module/USB
  about 3.5, so about **15 mm** above the base plate.

### Case

- Wedge for the table, landscape display tilted about 15° back in a front
  bezel.
- The bezel clamps only the display PCB and leaves a gap of about 0.5 mm to the
  resistive touch panel, otherwise it registers phantom touches.
- Carrier on standoffs in a removable base plate. Back panel with both USB-C
  ports and the connector openings.
- Sensor chamber at the front bottom (see above). Vent slots at the top back
  for the electronics.
- M3 screws into heat-set inserts. No metal near the antenna.

## How I verify without you looking at it

Most of the checks are scripted and must pass. On top of that I render PNGs
and look at them myself.

### PCB

| Check | Tool | Catches |
| --- | --- | --- |
| ERC | `kicad-cli sch erc` | unconnected pins, power-flag errors |
| DRC + schematic parity | `kicad-cli pcb drc --schematic-parity` | clearance, unrouted nets, PCB ≠ schematic |
| **Pin-by-pin net check** | Python on `pcbnew` | Each socket pad has the net its GPIO should have (pin map table above), and each UEXT/DI/DO/AI pad is correct. A wrong pin is the most likely real error. |
| **Mechanical check** | Python on pad coordinates | rows 22.86 mm apart, 53.34 mm long, pin 1 at the right end, holes in the outline, USB edges reachable |
| Power check | Python on nets | diode directions in the 5V path, no direct link between PWR VBUS and the dev board's 5V, track widths ≥ 1.5 mm on the 3 A path |
| Fab rules | DRC with the JLCPCB/Aisler limits | things the fab rejects |
| Visual | `kicad-cli pcb render` (3D PNG top/bottom) and an SVG export of the copper layers, which I read | odd placement, silkscreen over pads |
| Output | Gerber + drill check, STEP export | broken fab files |

### Case

| Check | Tool | Catches |
| --- | --- | --- |
| Single source of truth | KiCad outline, holes and connector positions exported to OpenSCAD; dev board and display as simple solids from the datasheet numbers | PCB and case drifting apart |
| **Interference test** | `intersection()` of the case with each part (grown by the fit tolerance) must be empty | parts that collide or don't fit |
| **Access test** | sweep solids for the USB-C plugs, JST plugs, ribbon cable and screwdriver | openings that are too small or blocked |
| Sensor chamber | the chamber volume must not intersect the electronics volume, and its vent area is at least X mm² | warm air reaching the sensor |
| Mesh health | STL export, then a `trimesh` script: watertight, one body per part | prints that fail to slice |
| Printability | script on STL normals: overhangs > 45° without support, min wall ≥ 1.2 mm, fits the bed | parts that need support or are too fragile |
| Visual | OpenSCAD PNGs from several angles plus cross-sections, which I read | shape and proportions |

## How well I can do this

- **Schematic and PCB: high confidence.** The board is bigger now (about 40
  parts), but it's still simple circuitry, and every important property is
  checked by a script. The remaining risk is mechanical: whether the sockets
  line up with the real board. That's checked against the Waveshare drawing
  and the 1:1 paper test.
- **Case: medium confidence on the first print.** The geometry will be
  consistent with the models, but the models are only as good as the
  measurements. The fit also depends on your printer's tolerance. Plan for one
  test print and one adjustment.
- **Can't verify:** solder joints, the real touch behaviour behind the bezel,
  the actual temperature offset in the sensor chamber (measure against a
  reference and set the offset in the firmware), and Wi-Fi range in the case.

## What you need to consider and do

1. **Measure the display board** with calipers (outline, holes, UEXT
   position and height, total thickness). I'll ask for the specific numbers.
2. **Printer:** bed size, nozzle, material (PETG recommended near the
   warm board), and your usual hole/peg tolerance (0.2–0.3 mm).
3. **1:1 paper test before ordering:** print the PCB PDF at 100 % and push the
   dev board's header pins through it.
4. **Test print before the full case:** a thin "fit frame" (bezel ring plus
   PCB hole plate).
5. **5 V / 3 A USB-C charger** for PWR. Old 5 V / 1 A phone chargers aren't
   enough for the strip.
6. **SJ2 change on the display** (see `DISPLAY_WORKBOOK.md`) if you want
   dimming.
7. **Ordering the PCB** (JLCPCB or Aisler) is your step. I prepare the
   Gerber zip and BOM, and the CPL file for assembly if needed.

## Firmware follow-ups (esp-enlightened)

- DO1/DO2 don't exist in the configuration yet. They need new config keys
  (e.g. `DigitalOut1/2`) and a use, e.g. buzzer during the sunrise alarm.
- Map DI3/DI4/AI1/AI2 to the existing keys (`WindSensorPin`,
  `RainfallSensorPin`, `OneWirePin`, `DhtPin`, `AnalogSensorPin0/1`).
- Sensirion support: check SGP4x (0x59) and SEN5x/6x (0x69) in
  `findAndInitSensors`, and add a temperature offset setting for self-heating.
- Brightness cap for the LED strip, matched to the 3 A supply.

## Phases

- [x] 0. Get the Olimex board files, take out the outline, holes and UEXT
      position, and note the numbers to measure.
- [x] 1. KiCad project generated from `scripts/design.py`: schematic, placed
      and routed board. ERC 0, DRC 0 errors / 0 unconnected / parity clean.
- [x] 2. `check_sch.py` (186 pins), `check_board.py` (socket nets, Waveshare
      geometry, power path, edge connectors). Renders and a 1:1 PDF.
- [x] 3. `scripts/export_fab.sh`: Gerber zip, drill, BOM, STEP, 1:1 PDF.
- [x] 4. OpenSCAD case (`../openscad/EnlightenedDisplay`), geometry from
      the KiCad board. `tools/check.py`: 5 collision checks and 5 print
      checks, all passing.
- [x] 5. Fit frame and PCB dummy STLs for the test print.
- [ ] 6. After your measurements and test print: adjust, final STLs, order
      the PCB.

## Decided (2026-10-31)

- **Everything hand-soldered**, no PCB assembly. Through-hole where a sensible
  part exists:
  - Axial 1/4 W resistors, radial capacitors.
  - Level shifter **74AHCT125N (DIP-14)** instead of the SOT-23-5 single gate.
  - Fuse: PTC radial.
- The remaining SMD parts have large pads:
  - USB-C power receptacle GCT USB4125 (6 pins, THT shell).
  - AO3400A (SOT-23).
  - Qwiic JST-SH, 1 mm pitch. This is the hardest joint, it's optional, and
    the 2.54 mm I2C header runs in parallel.
- **Pluggable 3.5 mm screw terminals** (Phoenix MC 1,5 / 3.5 mm style) for
  the external connections. Blocks:

  | Block | Pins |
  | --- | --- |
  | Buttons | DI1, DI2, GND |
  | DI3 | 3V3, DI3, GND |
  | DI4 | 3V3, DI4, GND |
  | AI1 | 3V3, AI1, GND |
  | AI2 | 3V3, AI2, GND |
  | DO | +5V, DO1, +5V, DO2 |
  | LED strip | +5V, DIN, GND |

  That's 22 positions, about 80 mm of board edge.
- **No ambient light sensor.** Night dimming stays time-based.
- The display is landscape.

## Layout notes (2026-10-31)

- Carrier 101 x 64 mm. The ESP32 runs front to back along the left edge, with
  its USB-C at the back and the antenna at the front-left (no copper pour
  there).
- Back edge: power USB-C, LED, DO, AI1, AI2 terminals. **Right edge:** DI4,
  DI3, buttons. This keeps the board at 101 mm instead of about 127 mm, but
  the case gets cable openings on the back and the right side.
- Front: Qwiic and the 1x5 I2C header (next to the sensor chamber). UEXT in
  the middle.
- Mounting holes (GND-plated, M3): (31.5, 18), (31.5, 52.5), (44, 40),
  (95, 58), measured from the back-left corner.

## Status and test prints (2026-10-31)

**Routing.** Freerouting couldn't be used: downloading and running the jar
was blocked. `scripts/route.py` is a small A* grid router of our own: 0.125
mm grid, top layer horizontal and bottom layer vertical by preference,
per-net widths. Power is 0.8 mm (VBUS, +5V), 0.6 mm (DO outputs, ESP_5V) and
0.5 mm (+3V3); signals are 0.25 mm. Power tracks narrow to 0.3 mm only within
1.5 mm of the fine-pitch USB-C and Qwiic pads. SMD GND pads get an escape
via, and GND vias stitch the two pours together. The traces work but aren't
pretty (staircase segments). `scripts/build.sh` runs the whole chain in
about 1 minute.

DRC warnings left (no errors):
- Silkscreen overlaps (cosmetic).
- 4 thermal reliefs with one spoke on one layer. Those pads connect on the
  other layer; `starved_thermal` is set to warning in the `.kicad_pro`.

**Case.** 107 x 99.5 x 78 mm (W x D x H), 4 printed parts, no supports:

| STL (`../openscad/EnlightenedDisplay/out/`) | Print | Purpose |
| --- | --- | --- |
| `fit_frame.stl` | 98 x 62 x 6 mm, face down, ~30 min | display pocket, window, 4 screw holes |
| `pcb_dummy.stl` | 101 x 64 x 11 mm, flat | carrier outline with socket pin holes, hole pattern and edge connector blocks |
| `shell.stl` | upside down on its flat top | shell |
| `base.stl` | flat | base plate with standoffs and countersunk holes |
| `cage.stl` | partition on the bed | sensor chamber wall and roof |

Regenerate with `python3 tools/check.py --bed <mm>`. It writes the STLs to
`out/` and fails if parts collide or need support.

**Test-print order:**
1. Fit frame: put the display in. The panel must not touch the window edge
   (0.6 mm gap) and the 4 holes must line up.
2. PCB dummy: push the ESP32 board's soldered header pins into the two hole
   rows and check that the 4 holes and the board edges match.
3. Shell + base + cage with the dummy inside: openings at the back and right
   versus the connector blocks.

**Screws:**
- Carrier and base: 4x M3 x 20 countersunk, from below through base,
  standoff and PCB into the columns.
- Front bosses: 2x M3 x 8 countersunk.
- Display: 4x M3 x 6 pan head into the front wall (2.5 mm pilot holes,
  self-tapping).

**Assumptions to check on the real parts:**
- `panelOffset` / `visibleOffset` (where the panel and its visible area sit
  on the display PCB) are 0 = centred. Measure.
- `lcdHeader`: the UEXT box header is assumed near the lower long edge,
  right of centre, in landscape (from the Rev B board file). If the display
  is mounted the other way round, the firmware needs `DisplayRotation` 3
  instead of 1.
- Dev board: assumed 11 mm above the carrier (socket 8.5 + header spacer
  2.5), USB-C centred across its width.
- Plug sizes: USB-C overmold 12.4 x 6.6, MC 1,5 plugs 11 mm high.
