# Hardware: Rev A schematic + PCB (and LITE)

Controller board for a Hottop KN-8828 drum roaster with the OEM board removed.
KiCad 10 project: `roaster-controller/roaster-controller.kicad_pro`.

There are two board versions:

| Version | Folder | Summary |
|---|---|---|
| Rev A (full) | `roaster-controller/` | Everything on one 4.75" × 4.5" board: mains PSU, 4 relays, heater triac. PCBWay, ~$300–400 for 2. |
| LITE (rev L3) | [`roaster-lite/`](roaster-lite/README.md) | 100 × 90 mm, 12 V only. External 12 V supply, relay module, master relay, SSR(s), ADS1118 + MCP9600 (3 probes), heater 2 output, optional convection / DC drum / DC stirrer PWM, I2S speaker amplifier, 4-knob panel bus (E2), 5 V or 12 V relay module (JP1). JLCPCB SMT, ~$70–100 for 2. |
| Front panel board E2 (rev P1) | [`roaster-panel/`](roaster-panel/README.md) | Bare 2-layer board, hand-soldered: 4 knobs, 3 buttons, 2 LEDs, display window, USB-C slot; ribbon to LITE J16. Faceplate template included. |
| Front panel mockups | [`front-panel/`](front-panel/README.md) | 2D layout options; E2 chosen. |

This file documents Rev A. See `roaster-lite/README.md` for the LITE board.

| File | What |
|---|---|
| `roaster-controller/roaster-controller.pdf` | All 8 sheets as a PDF (read this first) |
| `roaster-controller/*.kicad_sch` | Schematic (root + 7 sheets) |
| `roaster-controller/roaster-controller-bom.csv` | BOM grouped by value/footprint, with MPNs |
| `roaster-controller/roaster-controller.net` | Netlist |
| `roaster-controller/erc-report.txt` | KiCad ERC: 0 violations |
| `roaster-controller/roaster-controller.kicad_pcb` | PCB, 120.65 x 114.3 mm (4.75" x 4.5"), 2 layers, fully routed |
| `roaster-controller/drc-report.txt` | KiCad DRC: 0 errors, 0 unconnected (4 warnings, see below) |
| `roaster-controller/fab/roaster-controller-gerbers.zip` | Gerbers + drill files for PCBWay |
| `roaster-controller/fab/roaster-controller-bom-pcbway.csv` | Assembly BOM in PCBWay column format |
| `roaster-controller/fab/roaster-controller-cpl-top.csv` | Pick-and-place (top side, origin = bottom-left corner) |
| `images/` | PCB renders (3D top/bottom, copper layout) |
| `tools/` | Scripts that generated the schematic and the PCB (see "Regenerating"); `lite_*.py`, `build_lite.py`, `finish_lite.py`, `fab_lite.py` build the LITE board |

ERC is clean (`kicad-cli sch erc`), every part has a footprint from the stock KiCad
libraries, and every symbol pin maps to a footprint pad.

## Decisions

**MCU: ESP32-S3-WROOM-1-N16R8 instead of the Arduino Mega.**
The Mega + shield stack is the biggest thing in the box and cannot be assembled by
PCBWay as one board. The ESP32-S3 module solders flat onto the PCB, has Wi-Fi + BLE
(the `coffee-controller` web app already targets Web Bluetooth), native USB for
flashing, 16 MB flash for roast profiles (no SD card needed), and 8 MB PSRAM for a
graphics framebuffer.

**What changes from the current build**

| Now | Rev A | Why |
|---|---|---|
| Arduino Mega 2560 | ESP32-S3 module on the PCB | Compact, wireless, assembled by PCBWay |
| 3.5" HX8357 parallel shield | 3.5" ST7796S **SPI** TFT + FT6336U capacitive touch (LCDwiki MSP3521 or similar) | Parallel shield needs ~20 pins at 5 V and plugs onto a Mega only |
| MAX6675 module, 1 probe | 2x MAX31855K on the board (BT + ET) | 14-bit, fault detection, 3.3 V, Artisan-style BT/ET |
| Relay module board | 3x Omron G5LE relays on the board | One board, fused, with flyback + LEDs |
| Heater on a relay, bang-bang | On-board zero-cross triac (BTA24 + MOC3063), time-proportional/PID | Relays wear out under fast heater switching; ~$5 instead of a $50+ external SSR |
| 9 buttons + pot direct to MCU | 6 buttons + encoder + 7 LEDs over a 2x10 ribbon via TCA9555 | Saves pins, adds button LEDs |
| Separate 5 V/12 V supplies | On-board MEAN WELL IRM-20-12 → 5 V buck → 3.3 V LDO | One mains cord in, everything else on the board |

## Sheets

1. **Power** — J1 mains in (L/N/PE) → F1 T2A → MOV → IRM-20-12 (12 V, 1.67 A) →
   AP63205 buck (5 V, 2 A) → AP7361C LDO (3.3 V, 1 A). USB-C VBUS and the buck
   are diode-OR'd onto +5 V, so the logic runs from USB for flashing (motors,
   fans and heater stay off with no mains).
2. **MCU** — ESP32-S3, USB-C with ESD, RESET/BOOT buttons, TPS3823 watchdog
   (1.6 s, enabled by solder jumper JP1), UART0 header.
3. **Sensors** — 2x MAX31855K with ferrites + 10 nF filter, Qwiic I2C
   connector, 8-pin expansion header (spare IO3/IO48 for a PDM mic).
4. **AC Outputs** — K1 drum motor, K2 cooling stir motor, K3 eject solenoid
   (switched L to screw terminals), plus **K4 spare output** (Omron G5NB, 5 A, J18)
   driven by TCA9555 P17. Uses: smoke filter, afterburner, external exhaust, lamp.
5. **Heater** — J11 (pin 2: L in from the Hottop thermal cut-off; pin 1: out to heater) →
   F5 15 A fuse → BTA24-600BW triac (25 A, insulated tab). The triac stands at the left
   board edge; bolt its tab (thermal pad) to an aluminum bracket or the chassis, ≤ 3.5 K/W.
   Fired by a MOC3063 zero-cross opto-triac (5 kV isolation). The opto LED is driven
   from 12 V through two MOSFETs in series: HEAT_CMD **and** DRUM_CMD must both be on
   (hardware drum interlock, same rule the OEM board used). The triac dissipates
   ~10 W at 11 A. The heater tracks are 3 mm wide with the solder mask opened (see PCB).
   **Heater current sense:** a clip-on current transformer (CT) on one heater wire plugs
   into J19. The board biases it at 1.65 V and feeds IO3 (ADC). The CT gives the isolation,
   so no mains copper goes to the sensor. Fit R66 (100 Ω burden) only for a
   current-output CT; leave it empty for a voltage-output CT such as SCT-013-020.
6. **DC Outputs** — exhaust fan, cooling fan, chamber light: 12 V low-side PWM,
   each with a 1.1 A polyfuse and Schottky flyback. Magnetic buzzer.
7. **User Interface** — 14-pin display header, TCA9555 (0x20) for 6 buttons,
   encoder push, chaff-tray switch and 7 panel LEDs; encoder A/B go direct to the
   MCU with RC filters; 2x10 IDC front-panel connector.

## GPIO map (ESP32-S3)

| GPIO | Net | GPIO | Net | GPIO | Net |
|---|---|---|---|---|---|
| 0 | BOOT | 12 | TFT_SCK | 39 | TC_SCK |
| 1 | I2C_SDA | 13 | TFT_MISO | 40 | TC_MISO |
| 2 | I2C_SCL | 14 | TFT_RST + CTP_RST | 41 | TC_CS_BT |
| 3 | HEAT_ISENSE (CT, ADC) | 15 | FAN_EXH_PWM | 42 | TC_CS_ET |
| 4 | HEAT_CMD | 16 | FAN_COOL_PWM | 43 | U0TXD |
| 5 | DRUM_CMD | 17 | AUX_PWM (light) | 44 | U0RXD |
| 6 | COOLM_CMD | 18 | ENC_A | 45 | BUZZER (strap, pulled low) |
| 7 | EJECT_CMD | 19/20 | USB D-/D+ | 46 | WDI (strap, pulled low) |
| 8 | CTP_INT | 21 | TFT_BL (PWM) | 47 | IOX_INT |
| 9 | TFT_DC | 35–37 | reserved (PSRAM) | 48 | EXP_IO48 (spare) |
| 10 | TFT_CS | 38 | ENC_B | | |
| 11 | TFT_MOSI | | | | |

TCA9555: P00–P07 = START, HEAT, DRUM, FAN, COOL, EJECT, ENC_SW, CHAFF_SW (inputs,
10 k pull-ups). P10–P16 = matching LEDs + ALARM (sink, 330 Ω). P17 = AUXAC_CMD (K4 relay).

## Off-board wiring

```
MAINS L ──┬─ J1.1 (board, fused T2A) ── PSU + K1/K2/K3 COM
          └─ Hottop thermal cut-off ── J11.2 → F5 → triac → J11.1 ── HEATER ── MAINS N
MAINS N ──── J1.2 + heater return + J8/J9/J10/J18 pin 2
CT (J19) ── clipped around ONE heater wire (not both)
PE      ──── J1.3 → H1 (chassis bond) + chassis + triac bracket
```

Use 14 AWG, 105 °C wire for the heater loop.

## Parts not on the PCB (buy separately)

- Display: 3.5" 480x320 ST7796S SPI, capacitive touch (LCDwiki MSP3521 or similar).
- 2x K-type **ungrounded** probes (BT: thin bean probe; ET: air probe).
- Front panel: 6 tact buttons, EC11 encoder with push, 7 LEDs, 2x10 IDC ribbon cable.
- JST XH 2-pin housings for the fans/light/chaff switch.
- Heater CT: YHDC SCT-013-020 (20 A : 1 V, clip-on). Cut the 3.5 mm plug and crimp a JST XH 2-pin housing.
- Triac heatsink: aluminum L-bracket (≥ 50 x 50 x 3 mm) or the chassis wall, thermal pad, M3 screw.

## Verify before ordering

Confirmed by owner (2026-12-12):

- [x] Hottop exhaust and cooling fans are 12 VDC.
- [x] The eject actuator is a 120 VAC solenoid.
- [x] The thermocouple probes are ungrounded.

Still open:

- [ ] The display header order matches J15, and its VCC accepts 5 V (MSP3521 does; if not, move J15.1 to +3V3).
- [ ] Drum motor + cooling motor + solenoid + K4 load draw < 2 A total (F1). Each fan/light draws < 1.1 A (F2–F4). Measure with a clamp meter at 120 VAC; if the total is 2–4 A, change F1 to a 4 A slow-blow 5×20 mm fuse (the 2 mm mains traces on 1 oz copper carry 4 A).

## Firmware notes for this board

- Feed the watchdog: toggle WDI (IO46) at least every 1 s, then close JP1.
- Heater: time-proportional PID on HEAT_CMD (1–2 s window; the triac switches at zero-cross). It does nothing unless DRUM_CMD is high.
- IO45 and IO46 are strapping pins; leave them low until boot completes.
- Heater current: sample IO3 at ≥ 2 kHz, compute RMS. Alarm and stop the drum if current flows with HEAT_CMD off (shorted triac), or no current flows with it on (open element).
- K4: set TCA9555 P17 as output; high = relay on.

## Board changes for the optional features

The firmware (`../firmware`) supports these features; what each board needs:

| Feature | Rev A / LITE now | Change |
|---|---|---|
| Third thermocouple (second bean probe) | Rev A: 2 channels. LITE L2: 3 channels (ADS1118 bean 1 + env, MCP9600 U6 bean 2 on J18) | Rev A: plug an MCP9600 board (I2C 0x60) into J6 (Qwiic); the firmware finds it at start-up. LITE: none. |
| Drum and cooling stirrer speed | Rev A: relays (on / off). LITE L2: relays + DC PWM channels J20 (drum, IO48) and J21 (stirrer, IO46) | The Hottop's motors are fixed-speed AC gear motors. For speed control, fit 12 V DC gear motors on J20 / J21. The firmware sends % to them (`hello.caps.drumSpeed`, `coolMotorSpeed`) and still drives DRUM_CMD for the heater interlock. Rev A: an external MOSFET module. |
| Convection fan (inside the chamber) | Rev A: PWM on the expansion header IO48. LITE L2: J19 (IO42), own MOSFET channel | Rev A: an external 12 V MOSFET module. LITE: none. |
| Window light dimming | PWM channel already (Rev A J14 / LITE J14) | None. |
| Memory for a larger UI and many profiles | ESP32-S3-WROOM-1-N16R8 on both boards: 16 MB flash, 8 MB PSRAM | **None needed.** The firmware with LVGL is ~1.2 MB; two 4 MB app slots allow over-the-air updates; LittleFS has 7.9 MB for profiles and the last 50 roast logs. |
| LITE shared SPI bus | The display and the ADS1118 share SCK / MOSI / MISO | The firmware locks the bus per transfer. If the display shows glitches on real hardware, the next revision gives the ADS1118 its own SCK / MISO pins. |

## PCB

![3D top](images/pcb-3d-top.png)

**Layout.** Top half = low voltage (ESP32 with antenna at the top edge, USB-C,
display + front-panel headers on the left, fan/light/chaff JSTs top right,
thermocouple terminals on the right edge, 5 V / 3.3 V supplies in the middle).
Bottom half = mains: relays, fuses, MOV, PSU, and all screw terminals along the
bottom edge so mains wires never cross the low-voltage side (J11 heater, J8–J10 + J18 loads, J1 mains in). The triac sits on
the left edge for an off-board heatsink.

**Isolation.**
- Mains copper is ≥ 3 mm from any low-voltage copper (custom DRC rule `mains_to_selv`).
- GND pours stop at y = 54.4 mm; the silkscreen marks the mains area.
- Milled slots: a U-slot around each relay COM pin, and a slot under the opto-triac between its LED and triac sides.
- The isolated PSU and the opto-triac are the only parts that bridge the two areas.

**Routing.**
- All mains and heater copper is routed by hand (locked tracks):
  - AC_L bus (B.Cu) feeds the relay COMs from below.
  - Relay outputs (F.Cu) go straight down to their terminals.
  - AC_N bus (B.Cu) runs along the terminal row.
  - Heater loop: 3 mm on both layers where possible.
- The low-voltage side was autorouted with Freerouting 2.6, with a keep-out over the mains area, then cleaned up.
- GND pours are on both layers.

**Order settings (PCBWay).**

| Setting | Value |
|---|---|
| Layers | 2 |
| Thickness | 1.6 mm FR-4 |
| Copper | 1 oz outer |
| Min track / space | 0.15 mm (6 mil); neck-downs at fine-pitch pins |
| Min drill | 0.2 mm (ESP32 thermal vias) |
| Surface finish | HASL lead-free or ENIG |
| Milled slots | Yes (Edge.Cuts) |
| Assembly | Top side only. THT parts (relays, PSU, terminals, fuse clips, triac, headers, MOV, C1) can be PCBWay THT assembly or hand-soldered. |

**Heater tracks.** 11 A is a lot for 1 oz copper. The heater tracks have their
solder mask opened: flood them with solder or solder a length of 14 AWG
bus wire along them. Or order 2 oz copper, but first check PCBWay's 2 oz
minimum spacing against the 0.5 mm-pitch USB-C pads.

**DRC warnings left (not errors).**
- 4× `starved_thermal`: GND pads where the pour reaches with fewer than 2 spokes. These pads also connect by tracks.

**Review before ordering.**
- Do a human review pass in KiCad, especially:
  - creepage around the relays and the opto-triac
  - heater track routing
  - the 3D fit against the Hottop chassis and mounting holes
- The CPL uses footprint origins. THT parts and some rotations may need fixing in PCBWay's placement viewer.

## Regenerating

```
cd tools
python3 roaster_design.py          # schematic from data
./export_sch.sh                    # ERC, PDF, netlist, BOM
/usr/bin/python3 build_pcb.py      # board: placement, slots, hand-routed mains, keep-out, GND plane
# autoroute: export DSN, run Freerouting 2.6 (Java 25): -mp 60 -mt 1 --gui.enabled=false
#   if nets stay unrouted, run repair_route.py on the result and route again; keep the .ses in tools/routing/
/usr/bin/python3 finish_pcb.py tools/routing/roaster-controller.ses
/usr/bin/python3 patch_pcb.py      # post-route fixes, mask openings, fab origin
/usr/bin/python3 fab_outputs.py    # gerbers zip, drill, CPL, PCBWay BOM
```

## Editing

Open `roaster-controller.kicad_pro` in KiCad 10 and edit there. The KiCad files
are the source of truth now. The scripts rebuild everything from scratch and
overwrite manual edits; autorouting results also change between runs.
