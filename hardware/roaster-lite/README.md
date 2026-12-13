# Roaster Controller LITE (rev L3)

Low-cost version of the Hottop KN-8828 controller. **No mains voltage on this
board.** It runs from an external 12 V supply and switches the mains loads
through ready-made modules. Built for **JLCPCB economic SMT assembly** (top side,
SMD only); you hand-solder the through-hole connectors.

![3D top](../images/lite-3d-top.png)

| | Rev A (`../roaster-controller`) | LITE (this folder) |
|---|---|---|
| Board | 120.65 × 114.3 mm, mains + low voltage | 100 × 90 mm, 12 V only |
| Power | On-board IRM-20-12 from 120 VAC | External 12 V ≥ 2.5 A supply |
| Mains loads | 4 on-board relays + on-board triac | Off-board 4-ch relay module + 30 A master relay + SSR(s) |
| Thermocouples | 2× MAX31855K (+ MCP9600 on J6) | ADS1118 (bean 1 + env) + optional MCP9600 (bean 2) |
| Heater | 1 (triac) | 1 + optional heater 2 (2 SSR outputs) |
| Flash | 16 MB (N16R8) | 16 MB (N16R8) |
| Optional DC outputs | — | Convection fan, DC drum motor, DC stirrer (12 V PWM) |
| Sound | Magnetic buzzer | I2S amplifier + 8 Ω 3 W speaker (tones and voice clips) |
| Front panel | 6 buttons, 1 knob, 7 LEDs | Panel bus: 4 knobs, 3 buttons, 2 LEDs (layout E2) |
| Est. cost, 2 boards | ~$300–400 (PCBWay) | ~$70–100 (JLCPCB) + modules |

## What is on the board

| Block | Parts | Notes |
|---|---|---|
| 12 V input | J1 (5.08 mm terminal) or J2 (5.5×2.1 jack, center +), D1 reverse protection, C1 220 µF | Use one input only. |
| 5 V / 3.3 V | AP63205 buck → 5 V; AMS1117-3.3 → 3.3 V; USB VBUS OR'd in by D3 | USB-C powers the logic for flashing. |
| MCU | ESP32-S3-WROOM-1-N16R8 (16 MB flash, 8 MB PSRAM), USB-C, RESET/BOOT buttons | Console and flashing over USB. IO43/IO44 (UART0) carry I2S audio. |
| Thermocouples | ADS1118 (U4), J5 = bean 1, J6 = env (ET), 100 Ω + 10 nF filter, 1 MΩ open-probe bias | Ungrounded K-type probes only. Cold junction = ADS1118 internal sensor. |
| Bean probe 2 (optional) | MCP9600 (U6, I2C 0x60), J18, 100 Ω + 100 nF filter, 1 MΩ open-probe bias | Firmware finds it at boot. Average both bean probes, or use one; both always show. Mark U6 DNP to save ~$9. |
| Heater current | J8 (clip-on CT, SCT-013-020) → IO3 | Detects a stuck SSR or a broken element. |
| Relay-module outputs | J9: VCC, GND, DRUM, COOLM, EJECT, AUX(spare) | Open drain, active = low. **Low-level-trigger** 4-ch module. VCC = **+5 V by default** (JP1 pads 1-2 bridged) for a 5 V module; for a **12 V module**, cut JP1 1-2 and bridge 2-3. |
| Master relay output | J10: +12V, GND, MASTER | A 12 V 30 A relay module (low-level trigger), or a bare 12 V relay coil (e.g. NT90, 40 A) between pin 1 and pin 3; the flyback diode is on the board. |
| SSR outputs | J11: 1 = +12V (both SSR +), 2 = SSR1 −, 3 = SSR2 − | Hardware interlock: heat only while DRUM_CMD is on. LEDs D11/D13 show each heater. |
| 12 V PWM | J12 exhaust fan, J13 cooling fan, J14 light (XH: 1 = +12V, 2 = switched −) | AO3400A low side + SS34 flyback. |
| Optional 12 V PWM | J19 convection fan (IO42), J20 DC drum motor (IO48), J21 DC cooling-tray stirrer (IO46) | Same circuit, ~2 A each. Add their current to the 12 V supply budget. |
| Speaker | MAX98357A I2S class-D amplifier (U7, 5 V, gain 12 dB) → J22, 8 Ω 3 W speaker | ~1.8 W. I2S on IO44 (BCLK), IO45 (LRCLK), IO43 (DIN). Speaker wires float: never connect either to GND. |
| Display | J15: 4.0" MSP4031 (ST7796S/U + FT6336U capacitive touch). The 3.5" MSP3521 has the same pinout. | Order: VCC GND CS RST DC SDI SCK LED SDO CTP_SCL CTP_RST CTP_SDA CTP_INT SD_CS. SDO and SD_CS are not connected. A resistive-touch (XPT2046) module shows the picture but its touch does not work. |
| Front panel | J16 panel bus (2×10 IDC) + TCA9555 (U5, 0x20); J17 chaff switch | See "Front panel (J16)" below. |
| I2C expansion | J7: +5V, +3V3, GND, SDA, SCL, GND | E.g. a third MCP9600 breakout at 0x61–0x67. |

GPIO and TCA9555 maps: see the root sheet of `roaster-lite.pdf`.
Differences from Rev A firmware map: SPI bus shared (IO11 MOSI, IO12 SCK, IO13 MISO = ADS1118 only),
TC_CS = IO41, HEAT2 = IO39, MASTER = IO40, CONV = IO42, DRUM DC = IO48, STIR DC = IO46. All GPIOs are used. The display's SDO pin is not connected. IO0 (BOOT) is also the knob 1 push switch.

## Front panel (J16)

J16 is a general panel bus: knob 1 on direct GPIOs plus 14 lines (PNL0–13) on the TCA9555. Each line has a 10 kΩ
pull-up on this board. Buttons and knob contacts switch to GND. LEDs: anode through a resistor (330 Ω–1 kΩ) to +3V3,
cathode to the line (the TCA9555 sinks it). The firmware maps the lines per panel layout.

| J16 pin | Signal | Layout E2 |
|---|---|---|
| 1 | +3V3 | |
| 2, 20 | GND | |
| 3, 4 | ENC_A, ENC_B (IO18, IO38) | Knob 1 HEAT: A, B |
| 5 | ENC_SW (IO0) | Knob 1 HEAT: push. Holding it at power-on starts download mode (same as BOOT). |
| 6, 7, 8 | PNL0, PNL1, PNL2 | Knob 2 AIR: A, B, push |
| 9, 10, 11 | PNL3, PNL4, PNL5 | Knob 3 DRUM: A, B, push |
| 12, 13, 14 | PNL6, PNL7, PNL8 | Knob 4 MORE: A, B, push |
| 15, 16, 17 | PNL9, PNL10, PNL11 | START, MARK, STOP |
| 18, 19 | PNL12, PNL13 | LED HEAT, LED ALARM (sink) |

Panel mockup: `../front-panel/mockups/v2-panel-e2-status-left.png`.

## Wiring (mains side, off-board)

```
MAINS L ─┬─ Hottop thermal cut-off ── master relay (30 A, NO) ──┬─ SSR1 (AC) ── heater 1 ── N
         │                                                      └─ SSR2 (AC) ── heater 2 ── N   (optional)
         └─ 4-ch relay module COMs (fused 5 A) ── NO1 drum, NO2 cooling motor, NO3 eject, NO4 spare ── loads ── N
            (10 A relays: drum motor, stirrer motor and eject solenoid are well below that)
CT clamp: around the wire after the master relay (both heater wires through it, same direction, if heater 2 is used)
12 V supply: separate 120 VAC → 12 V unit; its output to J1/J2.
```

- Heater loop: 14 AWG high-temperature wire. Motor/solenoid: 18 AWG.
- Add an inline 5 A fuse on the L feed to the relay module COMs.
- SSRs must be on a heatsink. Bond the heatsink and chassis to PE.

## Order at JLCPCB

1. Upload `fab/roaster-lite-gerbers.zip`.
   - 2 layers, 1.6 mm, 1 oz, any color, HASL lead-free.
   - Quantity 5 (minimum).
   - "Remove order number": choose "Specify a location" (the `JLCJLCJLCJLC` text on the bottom silkscreen).
2. Turn on **PCB Assembly**: Economic, **Top side**, quantity **2**.
3. Upload `fab/roaster-lite-bom-jlcpcb.csv` (BOM) and `fab/roaster-lite-cpl-jlcpcb.csv` (CPL).
4. In the part check, confirm all 31 lines match (LCSC numbers are filled in).
   - 8 extended parts (ESP32-S3 N16R8, ADS1118, MCP9600, MAX98357A, TCA9555, AP63205, inductor, USB-C): about $3 loading fee each.
   - To skip bean probe 2, remove the U6 (MCP9600) line: saves ~$9.40 + $3 per board.
   - If one is out of stock, pick an equivalent with the same footprint.
5. **Check the placement preview.** Rotations come straight from KiCad. Look at the transistors,
   the regulators, both TSSOP ICs, the ESP32 module and the USB-C connector. Rotate any part whose
   pin 1 marker does not match.
6. JLCPCB does not fit the through-hole parts. Solder them yourself: `fab/roaster-lite-hand-solder.csv`.

## Parts to buy separately

| Item | Qty | Notes |
|---|---|---|
| 12 V DC supply, ≥ 2.5 A | 1 | You have one. 5.5×2.1 mm plug (J2) or bare wires (J1). |
| 4-channel 5 V relay module, low-level trigger, opto-isolated (10 A relays) | 1 | You have one. Set the H/L jumper to L if it has one. A 12 V module also works: change JP1. |
| 12 V heater master relay: NT90 (40 A) bare relay, or a 30 A relay module | 1 | You have two NT90s. Mount the bare relay on a small carrier with screw terminals (mains). |
| SSR-40DA (DC 3–32 V in, 24–380 VAC out, zero-cross) + heatsink + thermal paste | 1 (2 for heater 2) | |
| YHDC SCT-013-020 clip-on CT (20 A : 1 V) | 1 | Cut the 3.5 mm plug, crimp a JST XH 2-pin housing. |
| Display: LCDwiki MSP4031 4.0" (ST7796S + FT6336U capacitive) | 1 | 14 female-female Dupont wires. |
| 8 Ω 3 W speaker | 1 | You have one. 2-pin JST XH housing on the leads. |
| K-type **ungrounded** probes | 2 (3 with bean probe 2) | Bean: 1.5–3 mm sheath; env: any ungrounded. |
| 12 V DC motors / fan (optional) | | Convection fan, DC drum gearmotor, DC stirrer. Only if you use J19–J21. |
| 5 A inline fuse holder + fuse | 1 | Relay-module COM feed. |
| Through-hole parts for the board (see `fab/roaster-lite-hand-solder.csv`) | | Below. |

Through-hole parts per board (LCSC or Amazon, generic is fine):

| Ref | Part |
|---|---|
| J1 | 2-pin 5.08 mm screw terminal (KF301-2P / DG301) |
| J2 | DC-005 5.5×2.1 mm barrel jack (optional) |
| J5, J6, J18 | 2-pin 3.5 mm screw terminal (KF350-2P / DG350) |
| J11 | 3-pin 3.5 mm screw terminal |
| J8, J12, J13, J14, J17, J19, J20, J21 | JST XH 2.54 mm 2-pin vertical header (B2B-XH-A) + housings/crimps |
| J7 | 1×6 2.54 mm pin header (optional) |
| J9 | 1×6 2.54 mm pin header |
| J10 | 1×3 2.54 mm pin header |
| J15 | 1×14 2.54 mm pin header |
| J16 | 2×10 2.54 mm shrouded IDC box header |
| C1 | 220 µF 25 V electrolytic, 8 mm, 3.5 mm pitch |
| J22 | JST XH 2.54 mm 2-pin vertical header (speaker) |
| — | 4× M3 standoffs + screws |

## Board results

- ERC: 0 violations. DRC: 0 errors, 0 unconnected, 0 schematic-parity issues;
  0 warnings. ERC: 1 warning (U7 exposed pad pin type; it is on GND as required).
- JLCPCB rules: 0.15 mm min track (0.127 mm allowed), 0.3 mm min drill. The ESP32
  module's thermal vias are opened from 0.2 mm to 0.3 mm in the board file.
- GND pours on both layers with stitching vias.

## Firmware notes

- Relay/SSR outputs are active-high on the ESP32 side (high = MOSFET on = module input pulled low = relay on).
- HEAT1/HEAT2 do nothing unless DRUM_CMD is high (hardware interlock).
- Open MASTER first, then stop the SSRs, at roast end or on any fault. Close MASTER only with the SSRs off.
- CT: sample IO3 at ≥ 2 kHz, RMS. Fault if current flows with all HEAT outputs off (stuck SSR → open MASTER, alarm, cool)
  or no current with a HEAT output on (open element / tripped cut-off).
- ADS1118: SPI mode 1, ≤ 4 MHz, ±0.256 V range, 128 SPS. Read AIN0–AIN1 (BT), AIN2–AIN3 (ET), and the internal
  temperature (TS_MODE) for the cold junction. Full-scale reading = open probe.
- Enable the ESP32 task and RTC watchdogs (this board has no external watchdog).
- IO45 (I2S LRCLK) and IO46 (stirrer) are strapping pins, held low by R95 and R50; do not drive them during reset.
- DC drum (J20): the firmware also drives DRUM_CMD with it, so the heater interlock still works.

## Regenerating

```
cd ../tools
python3 lite_design.py                     # schematic
./export_sch.sh roaster-lite               # ERC, PDF, netlist, BOM
/usr/bin/python3 build_lite.py             # board + DSN (tools/routing/roaster-lite.dsn)
java -jar freerouting-2.6.0.jar -de routing/roaster-lite.dsn -do routing/roaster-lite.ses -mp 100 -mt 1 --gui.enabled=false
/usr/bin/python3 finish_lite.py            # import routes, pours, stitching, fields
/usr/bin/python3 fab_lite.py               # gerbers zip, JLCPCB BOM + CPL, hand-solder list
```
