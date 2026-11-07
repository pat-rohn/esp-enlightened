# Bill of materials: enlightened-display carriers

Two carrier variants for the display device, both fit the same case:

- **PCB carrier** (`../kicad/enlightened-display`): full board with LED strip, DO, DI, AI and I2C.
- **Perfboard carrier** (`../kicad/enlightened-display-perfboard`): ESP32-S3, display, I2C and USB-C power only.

Background: [ENCLOSURE_WORKBOOK.md](ENCLOSURE_WORKBOOK.md).

## PCB carrier

Hand-soldered, mostly through-hole. The parts on the board are taken from
`../kicad/enlightened-display/out/fab/bom.csv`, which `scripts/export_fab.sh` exports from the schematic.
The off-board parts come from the enclosure workbook.

### On the board

| Qty | Ref | Value | Part / package | Note |
| --- | --- | --- | --- | --- |
| 2 | J1, J2 | 1x22 female socket | 2.54 mm, vertical, about 8.5 mm high | for the ESP32-S3 dev board |
| 1 | J3 | USB-C power receptacle | GCT USB4125 (6 pins, THT shell) | PWR 5 V / 3 A input |
| 1 | J4 | 3-pin terminal | Phoenix MC 1,5/3-G-3,5 (3.5 mm, horizontal) | LED strip: +5V, DIN, GND |
| 1 | J5 | 4-pin terminal | Phoenix MC 1,5/4-G-3,5 | DO: +5V, DO1, +5V, DO2 |
| 5 | J6–J10 | 3-pin terminal | Phoenix MC 1,5/3-G-3,5 | Buttons, DI3, DI4, AI1, AI2 |
| 1 | J11 | Qwiic / STEMMA QT | JST SM04B-SRSS-TB (SH 1.0 mm, SMD) | optional, J12 runs in parallel |
| 1 | J12 | 1x5 pin header | 2.54 mm, vertical | I2C: GND, 3V3, 5V, SDA, SCL |
| 1 | J13 | 2x5 box header (shrouded) | IDC 2.54 mm, vertical | UEXT to the display |
| 1 | U1 | 74AHCT125N | DIP-14 | LED data level shifter 3.3 → 5 V |
| 1 | – | 14-pin DIP socket | 7.62 mm | optional, for U1 |
| 2 | Q1, Q2 | AO3400A | SOT-23 N-MOSFET | DO1/DO2 low-side switches |
| 3 | D1–D3 | 1N5819 | DO-41 Schottky | D1 5 V OR diode, D2/D3 flyback |
| 1 | F1 | MF-RG300 | Bourns PTC, radial, 3 A hold | |
| 1 | C1 | 1000 µF 10 V | radial electrolytic, Ø10 mm, 5 mm pitch | bulk at the LED strip |
| 6 | C2–C5, C8, C9 | 100 nF | ceramic disc / MLCC, 5 mm pitch | |
| 2 | R1, R2 | 5.1 kΩ | axial 1/4 W | USB-C CC pull-downs |
| 3 | R3, R9, R11 | 10 kΩ | axial 1/4 W | |
| 1 | R4 | 330 Ω | axial 1/4 W | LED data series |
| 6 | R5, R7, R10, R12, R14, R16 | 100 Ω | axial 1/4 W | gate and input series |
| 2 | R6, R8 | 100 kΩ | axial 1/4 W | gate pull-downs |
| 4 | R13, R15, R21, R22 | 4.7 kΩ | axial 1/4 W | DI3/DI4 and I2C pull-ups |
| 2 | R17, R19 | 1 kΩ | axial 1/4 W | AI series |

Footprints left empty (DNP), only fit when needed:

| Qty | Ref | Value | When |
| --- | --- | --- | --- |
| 2 | C6, C7 | 100 nF | DI3/DI4 used for a slow button rather than OneWire/DHT |
| 2 | R18, R20 | 10 kΩ (choose for the divider) | AI1/AI2 sensor outputs up to 5 V |

### Off the board

| Qty | Item | Note |
| --- | --- | --- |
| 1 | PCB, 2 layers, 1.6 mm, 101 x 64 mm | Gerber zip in `../kicad/enlightened-display/out/fab/` (JLCPCB or Aisler) |
| 1 | Waveshare ESP32-S3-DEV-KIT-N8R8 | with 2x 1x22 male headers soldered on |
| 1 | Olimex MOD-LCD2.8RTP Rev B | with its UEXT ribbon cable; SJ2 change for dimming |
| 6 | Phoenix MC 1,5/3-ST-3,5 plug | mating plugs for J4, J6–J10 |
| 1 | Phoenix MC 1,5/4-ST-3,5 plug | mating plug for J5 |
| 1 | USB-C charger, 5 V / 3 A | for PWR (J3) |
| 4 | M3 x 20 countersunk screw | base plate, standoff, PCB, into the case columns |
| 2 | M3 x 8 countersunk screw | front bosses |
| 4 | M3 x 6 pan head screw | display into the front wall (self-tapping) |
| 6 | M3 heat-set insert | case columns and front bosses |
| – | PETG filament | shell, base, cage (and the fit-frame test print) |
| optional | Sensirion breakouts (SCD4x, SHT4x, SGP4x, SEN5x/6x), Qwiic cable | |
| optional | WS2812/SK6812 5 V LED strip | brightness capped for 3 A |

## Perfboard carrier

The cut-down variant: ESP32-S3, display, I2C sensors and USB-C power only
(no LED strip, DO, DI or AI). Parts from `../kicad/enlightened-display-perfboard/scripts/design.py`, wiring in
`../kicad/enlightened-display-perfboard/out/perfboard/wiring.md`. It fits the same case as the PCB.

### On the board

| Qty | Ref | Value | Part / package | Note |
| --- | --- | --- | --- | --- |
| 2 | J1, J2 | 1x22 female socket | 2.54 mm, vertical, about 8.5 mm high | for the ESP32-S3 dev board |
| 1 | J3 | 1x4 pin header | 2.54 mm | wires from the USB-C breakout: VCC, A5 (CC1), B5 (CC2), GND |
| 1 | J12 | 1x5 pin header | 2.54 mm, vertical | I2C: GND, 3V3, 5V, SDA, SCL |
| 1 | J13 | 2x5 box header (shrouded) | IDC 2.54 mm, vertical | UEXT to the display |
| 1 | D1 | 1N5819 | DO-41 Schottky | 5 V into the dev board's 5V pin |
| 2 | R1, R2 | 5.1 kΩ | axial 1/4 W | CC pull-downs (the breakout has none) |
| 2 | R21, R22 | 4.7 kΩ | axial 1/4 W | I2C pull-ups |

### Off the board

| Qty | Item | Note |
| --- | --- | --- |
| 1 | Perfboard, 2.54 mm, at least 40 x 24 holes | cut to 101 x 64 mm along hole gaps (e.g. from a 100 x 160 mm Eurocard) |
| 1 | USB-C breakout, bastelgarage.ch 422476 | sits in the shell's DO opening |
| 2 | M2.5 screw + nut, about 12 mm | breakout on the printed 4 mm spacers (Ø3.0 holes) |
| – | Insulated hookup wire (e.g. 0.25 mm² / AWG 24–26) | about 0.7 m in total, wires cross on the solder side |
| 1 | Waveshare ESP32-S3-DEV-KIT-N8R8 | with 2x 1x22 male headers soldered on |
| 1 | Olimex MOD-LCD2.8RTP Rev B | with its UEXT ribbon cable; SJ2 change for dimming |
| 1 | USB-C charger, 5 V / ≥ 1 A | no LED strip, so 1 A is enough |
| 4 | M3 x 20 countersunk screw | base plate, standoff, perfboard, into the case columns |
| 2 | M3 x 8 countersunk screw | front bosses |
| 4 | M3 x 6 pan head screw | display into the front wall (self-tapping) |
| 6 | M3 heat-set insert | case columns and front bosses |
| – | PETG filament | shell, base, cage, breakout spacers, drill template |
| optional | Sensirion breakouts (SCD4x, SHT4x, SGP4x, SEN5x/6x) | via J12 with loose wires or a Dupont cable |
