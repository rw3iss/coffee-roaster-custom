# Front panel: mockups

2D mockups for the front panel with the 4.0" MSP4031 display (ST7796S, 480 × 320, landscape).
Drawings are 1:1 in mm. The panel sizes are placeholders until the Hottop front opening is measured.
Regenerate: `python3 ../tools/panel_mockups.py` (needs `rsvg-convert`).

Display (LCDwiki MSP4031): module 108.0 × 60.88 mm, active area 83.52 × 55.68 mm, 14.8 mm deep.
Check the active-area offset and the mounting holes on the LCDwiki size drawing before you make a bezel.

## A · Two knobs + three buttons (recommended)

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
