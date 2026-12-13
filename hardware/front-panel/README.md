# Front panel: mockups

**Chosen: layout E2** (`mockups/v2-panel-e2-status-left.png`). Board: [`../roaster-panel/`](../roaster-panel/README.md). Wiring: `../roaster-lite/README.md`, "Front panel (J16)".

2D mockups for the front panel with the 4.0" MSP4031 display (ST7796S, 480 × 320, landscape).
Drawings are 1:1 in mm. The panel sizes are placeholders until the Hottop front opening is measured.
Regenerate: `python3 ../tools/panel_mockups.py` (round 1) and `python3 ../tools/panel_mockups_v2.py` (round 2). Needs `rsvg-convert`.

Display (LCDwiki MSP4031): module 108.0 × 60.88 mm, active area 83.52 × 55.68 mm, 14.8 mm deep.
Check the active-area offset and the mounting holes on the LCDwiki size drawing before you make a bezel.

## Round 2: 6" × 5" envelope (152.4 × 127 mm), four keys under the screen

The bottom of the screen has four tiles (120 px each). The four keys or knobs under the screen line up
with them (20.9 mm pitch). The selected tile is outlined; tile 4 (MORE) holds any extra output.
The chart is wider (352 px) and a phase strip shows drying / Maillard / development times.

![Screens v2](mockups/v2-screens.png)

| Layout | Under the screen | Right side | Inputs | Fits J16 as is |
|---|---|---|---|---|
| D | 4 select keys | ADJUST knob, START, MARK, STOP | 7 buttons + 1 encoder | Yes (one LED line used as an input) |
| E | 4 encoders (direct) | START, MARK, STOP | 4 encoders + 3 buttons = 15 | Only if the 7 LED lines become inputs |
| F | 4 encoders (coarse; push selects) | ADJUST (fine / menu), START, MARK, STOP | 18 | No: panel gets its own TCA9555 on the J7 I2C cable |
| E2 | 4 encoders, 26 mm pitch; screen 10 mm right; HEAT/ALARM LEDs + USB-C in a left column | START, MARK, STOP | 15 | As E |
| E3 | 4 encoders, 25.5 mm pitch; HEAT/ALARM LEDs + USB-C between the knobs and STOP | START, MARK, STOP | 15 | As E |
| G | 2 × 2 select keys left, ADJUST center | START, MARK, STOP | 7 buttons + 1 encoder | Yes (one LED line used as an input) |

![D](mockups/v2-panel-d-select-adjust.png)

![E](mockups/v2-panel-e-four-encoders.png)

![E2](mockups/v2-panel-e2-status-left.png)

![E3](mockups/v2-panel-e3-status-right.png)

E2 and E3 have no bottom strip: the panel is 152.4 × 102 mm.

![F](mockups/v2-panel-f-encoders-adjust.png)

![G](mockups/v2-panel-g-centered.png)

## Round 1

## A · Two knobs + three buttons

![A](mockups/panel-a-two-knobs.png)

## B · One knob

![B](mockups/panel-b-one-knob.png)

## C · Soft keys

![C](mockups/panel-c-soft-keys.png)

## Screens

![Screens](mockups/screens.png)

## Controls (layout A)

| Control | Turn / press | Push / hold |
|---|---|---|
| HEAT knob | Heat % (manual) or target offset (auto) | Push: auto ↔ manual |
| AIR knob | Exhaust fan % | Push: switch the knob to drum % / convection %. In the menu: select |
| START | Next step: Preheat › Charge › Drop (drop ejects and starts cooling) | — |
| MARK | Dry end, first crack, second crack (in order) | Hold: menu |
| STOP | End the roast and cool. In the menu: back | Hold 1 s: heat off now (master relay open) |
| LEDs | HEAT (heater on), ALARM | |

Less frequent items (profile, manual mode, light, cooling, eject, bean-probe mode, settings) are in the menu.

## Fit to the controller (J16, 2×10 IDC)

| Layout | Buttons | Encoders | J16 inputs used |
|---|---|---|---|
| A | 3 | 2 | Encoder 1 on ENC_A / ENC_B / ENC_SW; 3 buttons + encoder 2 (A, B, push) on the 6 TCA9555 button inputs |
| B | 3 | 1 | 3 of 6 button inputs |
| C | 5 | 1 | 5 of 6 button inputs |

No controller change is needed for any layout. Layout A needs a firmware change: encoder 2 is read
through the TCA9555 (interrupt on change), not directly from GPIOs.
