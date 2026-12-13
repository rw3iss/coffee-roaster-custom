# Front panel board E2 (rev P1)

Bare 2-layer board for the chosen front panel layout E2: 4 knobs, START / MARK / STOP, HEAT and ALARM LEDs,
a window for the 4.0" display and a slot for a panel-mount USB-C cable. Order it bare from JLCPCB and
hand-solder everything (no assembly service needed). It connects to the LITE board with one 2×10 ribbon (J1 → LITE J16).

![3D top](../images/panel-3d-top.png)

| | |
|---|---|
| Size | 152.4 × 114 mm. The visible panel is the top 152.4 × 102 mm; the strip below holds J1. |
| Display window | 108.8 × 61.9 mm: the MSP4031 module board (108.0 × 60.9 mm) sits in it. |
| USB-C slot | 3.8 × 9.6 mm, vertical, left column, level with the knobs. For a panel-mount USB-C extension cable to LITE J3. |
| Front side | 4 × EC11 encoders, 3 × 12 mm tactile buttons, 2 × 5 mm LEDs, labels on the silkscreen. |
| Back side | J1 (2×10 IDC), 2 LED resistors, 7 capacitors (1206, easy to hand-solder). |
| Results | ERC 0. DRC 0 errors, 0 unconnected; 1 warning (`starved_thermal` on J1 pin 2, F.Cu; the B.Cu pour connects it). |

## Order at JLCPCB

1. Upload `fab/roaster-panel-gerbers.zip`. 2 layers, 1.6 mm, any color (black + white silkscreen looks good if the
   board is also the faceplate). The board has internal cut-outs (window and slot): JLCPCB routes them at no extra cost.
2. No PCB assembly. "Remove order number": "Specify a location" (`JLCJLCJLCJLC` on the back strip).

## Parts (hand-solder)

| Ref | Qty | Part |
|---|---|---|
| ENC1–ENC4 | 4 | EC11 rotary encoder with push switch, vertical, 20 mm shaft (e.g. Alps EC11E18244A5), + 4 knobs (6 mm D shaft) |
| SW1–SW3 | 3 | 12 × 12 mm tactile switch (through-hole) + round caps: green START, blue MARK, red STOP |
| D1, D2 | 2 | 5 mm LED: orange (HEAT), red (ALARM) |
| R1, R2 | 2 | 330 Ω, 1206 |
| C1–C6 | 6 | 10 nF, 1206 (knob filters) |
| C7 | 1 | 100 nF, 1206 |
| J1 | 1 | 2×10 shrouded IDC box header, 2.54 mm (on the BACK side) |
| — | 1 | 2×10 IDC ribbon cable, length to suit, pin 1 to pin 1 |
| — | 1 | Panel-mount USB-C extension cable (female panel end, male end to LITE J3) |
| H1–H4 | 4 | M3 screws + standoffs |

## Wiring (J1 = LITE J16, same pin numbers)

| J1 pin | Signal | Part |
|---|---|---|
| 1 | +3V3 | LED anodes (through R1, R2), C7 |
| 2, 20 | GND | knob commons, buttons |
| 3, 4, 5 | ENC_A, ENC_B, ENC_SW | ENC1 HEAT: A, B, push |
| 6, 7, 8 | PNL0, PNL1, PNL2 | ENC2 AIR: A, B, push |
| 9, 10, 11 | PNL3, PNL4, PNL5 | ENC3 DRUM: A, B, push |
| 12, 13, 14 | PNL6, PNL7, PNL8 | ENC4 MORE: A, B, push |
| 15, 16, 17 | PNL9, PNL10, PNL11 | SW1 START, SW2 MARK, SW3 STOP |
| 18, 19 | PNL12, PNL13 | D1 HEAT, D2 ALARM (cathodes) |

The pull-ups are on the LITE board. Holding the HEAT knob down at power-on starts download mode (it shares IO0).

## Mounting

- Two ways to use it:
  - **Behind a faceplate:** cut the faceplate with `faceplate-template.svg` (1:1, the top 102 mm). It has the
    display glass opening, 7.5 mm holes for the knob bushings, 13 mm holes for the button caps, 5.3 mm holes for
    the LEDs and the USB-C slot. Space the board so the button caps come through the faceplate.
  - **As the faceplate:** the silkscreen labels are on the front.
- The display module sits in the window and keeps its own 14-wire cable to LITE J15.
- **Before ordering, check the display:** measure your module (108.0 × 60.9 mm for the LCDwiki MSP4031; some
  resellers list 108.04 × 61.74 mm, which also fits). The glass opening in the template assumes the active area
  starts 6 mm from the module's left edge; check this on the LCDwiki size drawing.

## Regenerating

```
cd ../tools
python3 panel_design.py                    # schematic
./export_sch.sh roaster-panel              # ERC, PDF, netlist, BOM
/usr/bin/python3 build_panel.py place      # board + routing/roaster-panel.dsn
java -jar freerouting-2.6.0.jar -de routing/roaster-panel.dsn -do routing/roaster-panel.ses -mp 60 -mt 1 --gui.enabled=false
/usr/bin/python3 build_panel.py finish     # routes, pours, labels, fab/, faceplate-template.svg
```
