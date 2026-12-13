"""
Front-panel mockups, round 2: 6" x 5" (152.4 x 127 mm) envelope, 4.0" MSP4031 display,
four keys / encoders under the screen that line up with four tiles on the screen.

Run:  python3 panel_mockups_v2.py   (writes ../front-panel/mockups/v2-*.svg and *.png)
"""
import os
import subprocess

from panel_mockups import (ACT_DX, ACT_H, ACT_W, AIR, AMBER, BG, BLUE, BT, DEFS, DIM, ET, GREEN, HEAT, INK, MOD_H,
                           MOD_W, OUT, PANEL, RED, ROR, SP, button, curve, display, dim_line, knob, led, rect, text,
                           wrap_svg)

ENV_W, ENV_H = 152.4, 127.0
TILE = 120                         # px: 480 / 4, so each tile sits over one key
PURPLE = "#b07cff"


# ------------------------------------------------------------------ screen v2 (480 x 320 px)
def tile(i, label, value, sub, col, pct, sel, y=232, h=86):
    x = i * TILE
    g = [rect(x + 3, y, TILE - 6, h, "#2a2f38" if sel else "#1b1e24", 7, col if sel else "#2b2f36", 2.5 if sel else 1)]
    if pct is not None:
        g.append(rect(x + 9, y + h - 12, (TILE - 18) * pct / 100, 5, col, 2.5))
        g.append(rect(x + 9, y + h - 12, TILE - 18, 5, "none", 2.5, "#3a3f48", 0.8))
    g += [text(x + 11, y + 19, label, 12, col, weight=700),
          text(x + 11, y + 52, value, 27 if len(value) < 6 else 21, INK, weight=700),
          text(x + 11, y + 66, sub, 10, DIM)]
    if sel:
        g.append(text(x + TILE - 11, y + 19, "◉", 12, col, "end"))
    return "\n".join(g)


def top_bar(phase, phase_col, right):
    return "\n".join([rect(0, 0, 480, 26, "#1d2026"),
                      rect(6, 4, 88, 18, phase_col, 9), text(50, 17.5, phase, 11, "#151515", "middle", 700),
                      text(102, 18, "Medium (City+)", 12, DIM),
                      text(474, 19, right, 16, INK, "end", 700)])


def roast_v2(sel=0, tiles=None):
    tiles = tiles or [("HEAT", "62%", "auto · PID", HEAT, 62), ("AIR", "35%", "exhaust fan", AIR, 35),
                      ("DRUM", "100%", "relay: on", DIM, 100), ("CONV", "40%", "push: next ▸", PURPLE, 40)]
    g = [rect(0, 0, 480, 320, BG), top_bar("ROASTING", BT, "07:42"),
         text(330, 18, "DTR 6%   USB ● BLE", 11, DIM, "end")]
    # readouts (left column)
    x0 = 8
    g += [text(x0, 44, "BEAN", 10, DIM), text(x0, 78, "196.4°", 32, BT, weight=700),
          text(x0, 93, "B1 195.9 · B2 196.9", 10, DIM),
          text(x0, 110, "ENV", 10, DIM), text(x0, 130, "231°", 20, ET, weight=600),
          text(x0, 146, "RoR", 10, DIM), text(x0, 166, "9.8 ↘", 20, ROR, weight=600),
          text(x0, 182, "TARGET", 10, DIM), text(x0, 199, "198° +1.6", 15, SP)]
    # chart
    cx, cy, cw, ch = 124, 32, 352, 166
    g.append(rect(cx, cy, cw, ch, "#181b20", 6))
    for k in range(1, 4):
        g.append(f'<line x1="{cx}" y1="{cy + ch * k / 4:.1f}" x2="{cx + cw}" y2="{cy + ch * k / 4:.1f}" stroke="#262a31"/>')
    sx, sy, ox, oy = cw / 720, ch / 250, cx, cy + ch
    plan = [(0, 200), (60, 110), (180, 150), (300, 175), (420, 190), (540, 203), (660, 214), (720, 218)]
    bt = [(0, 200), (30, 140), (60, 105), (120, 128), (180, 150), (240, 164), (300, 176), (360, 186), (420, 191), (462, 196)]
    et = [(0, 240), (60, 205), (120, 215), (240, 226), (360, 230), (462, 231)]
    ror = [(60, 60), (120, 75), (180, 55), (240, 42), (300, 33), (360, 26), (420, 20), (462, 19)]
    g += [f'<polyline points="{curve(plan, sx, sy, ox, oy)}" fill="none" stroke="{SP}" stroke-width="2" stroke-dasharray="6 5"/>',
          f'<polyline points="{curve(et, sx, sy, ox, oy)}" fill="none" stroke="{ET}" stroke-width="2.5"/>',
          f'<polyline points="{curve(ror, sx, sy, ox, oy)}" fill="none" stroke="{ROR}" stroke-width="1.5" opacity="0.8"/>',
          f'<polyline points="{curve(bt, sx, sy, ox, oy)}" fill="none" stroke="{BT}" stroke-width="3"/>',
          f'<line x1="{ox + 462 * sx:.1f}" y1="{cy}" x2="{ox + 462 * sx:.1f}" y2="{cy + ch}" stroke="#fff" stroke-opacity="0.25"/>']
    for t, lab in ((60, "TP"), (250, "DE"), (440, "FC")):
        x = ox + t * sx
        g += [f'<line x1="{x:.1f}" y1="{cy + ch - 12}" x2="{x:.1f}" y2="{cy + ch}" stroke="{AMBER}" stroke-width="1.5"/>',
              text(x + 3, cy + ch - 3, lab, 9, AMBER)]
    # phase strip: drying / Maillard / development
    py, total = 203, 720
    segs = [(0, 250, "#3d8b5a", "DRY 4:10"), (250, 462, "#b5793a", "MAILLARD 3:32"), (462, 720, "#2b2f36", "DEV —")]
    for a, b, col, lab in segs:
        x1, x2 = cx + a / total * cw, cx + b / total * cw
        g += [rect(x1, py, x2 - x1 - 1, 22, col, 3), text(x1 + 5, py + 15, lab, 10, INK, weight=600)]
    g.append(text(8, py + 15, "FC ~0:40", 11, AMBER, weight=600))
    for i, tl in enumerate(tiles):
        g.append(tile(i, *tl, sel=i == sel))
    return "\n".join(g)


def idle_v2():
    tiles = [("PROFILE", "Medium", "turn: choose", BLUE, None), ("PREHEAT", "190°", "push: start", GREEN, None),
             ("MANUAL", "off", "push: on", AMBER, None), ("MENU", "≡", "settings, logs", DIM, None)]
    g = [rect(0, 0, 480, 320, BG), top_bar("READY", GREEN, "--:--"),
         text(8, 50, "Medium (City+)", 20, INK, weight=700),
         text(8, 70, "Charge 200° · drop 218° · 11:30 · 8 points", 12, DIM),
         text(8, 106, "BEAN 24.1°   ENV 25.8°   board 31°", 13, INK),
         text(8, 128, "Last roast: 2026-12-11 · 11:42 · drop 217.6°", 12, DIM)]
    cx, cy, cw, ch = 8, 140, 464, 84
    g.append(rect(cx, cy, cw, ch, "#181b20", 6))
    plan = [(0, 200), (60, 110), (180, 150), (300, 175), (420, 190), (540, 203), (660, 214), (720, 218)]
    g.append(f'<polyline points="{curve(plan, cw / 720, ch / 250, cx, cy + ch)}" fill="none" stroke="{SP}" stroke-width="2" stroke-dasharray="6 5"/>')
    for i, tl in enumerate(tiles):
        g.append(tile(i, *tl, sel=i == 0))
    return "\n".join(g)


def more_v2():
    """Key 4 pressed again: a short list of the extra outputs; the knob picks one, it then lives on tile 4."""
    g = [roast_v2(sel=3), rect(244, 40, 230, 186, "#14161a", 8, PURPLE, 2),
         text(256, 60, "TILE 4", 11, PURPLE, weight=700), text(462, 60, "turn · push", 10, DIM, "end")]
    items = [("Convection fan", "40%"), ("Cooling fan", "auto"), ("Stirrer", "auto"), ("Light", "70%"),
             ("Eject", "closed"), ("Target offset", "+1.6°")]
    for k, (a, b) in enumerate(items):
        y = 70 + k * 25
        sel = k == 0
        g += [rect(250, y, 218, 22, "#2a2f38" if sel else "none", 4),
              text(258, y + 16, a, 13, INK, weight=600 if sel else 400), text(460, y + 16, b, 12, DIM, "end")]
    return "\n".join(g)


# ------------------------------------------------------------------ panel sheet with the 6" x 5" envelope
def sheet(title, subtitle, parts, notes, ph=ENV_H):
    m = 14
    W, H = ENV_W + 2 * m + 4, ENV_H + 2 * m + 14 + 5.2 * len(notes)
    g = [DEFS, rect(0, 0, W, H, "#0e0f11"),
         text(m, 8, title, 5, INK, weight=700), text(m, 12.5, subtitle, 3, DIM),
         f'<g transform="translate({m + 2},{m + 2})">',
         rect(0, 0, ENV_W, ENV_H, "none", 2, "#c9a227", 0.35, 'stroke-dasharray="2 1.5"'),
         rect(0, 0, ENV_W, ph, PANEL, 3, "#3a3e46", 0.5), *parts,
         dim_line(0, ENV_H + 5, ENV_W, ENV_H + 5, "152.4 mm (6\")", 6.5),
         dim_line(-5, 0, -5, ENV_H, "127 mm (5\")"), '</g>']
    for k, n in enumerate(notes):
        g.append(text(m, m + ENV_H + 20 + k * 5.2, n, 3, INK if k == 0 else DIM))
    return wrap_svg("\n".join(g), W, H, scale=5)


MX, MY = 6.0, 6.0                                     # display module position on the panel
KEY_Y = MY + MOD_H + 14                               # row under the screen
TILE_X = [MX + ACT_DX + ACT_W / 8 * (2 * k + 1) for k in range(4)]   # centers of the 4 screen tiles
COL_X = (MX + MOD_W + ENV_W) / 2                      # right column center
FOOT_Y = 116                                          # bottom strip


def foot(extra=()):
    """Bottom strip: status LEDs, front USB-C (panel-mount extension to the board), name plate."""
    g = [led(14, FOOT_Y, HEAT, "HEAT"), led(28, FOOT_Y, RED, "ALARM"),
         rect(44, FOOT_Y - 2.5, 9, 3.5, "#0b0c0e", 1.7, "#555b65", 0.4), text(48.5, FOOT_Y + 5.5, "USB-C", 2.6, DIM, "middle"),
         text(96, FOOT_Y + 1.5, "HOTTOP · CUSTOM", 3.6, "#5d626b", "middle", 700)]
    return [*g, *extra]


def keys(labels, encoders=False, d=12):
    g = []
    for x, (lab, sub, col) in zip(TILE_X, labels):
        if encoders:
            g.append(knob(x, KEY_Y, lab, sub, col, d=13))
        else:
            g.append(button(x, KEY_Y, lab, sub, "#4a4f58", d=d))
            g.append(f'<circle cx="{x}" cy="{KEY_Y}" r="{d / 2 + 1.6}" fill="none" stroke="{col}" stroke-width="0.5"/>')
    return g


def panel_d():
    parts = [display(MX, MY, roast_v2(sel=0)),
             *keys([("HEAT", "", HEAT), ("AIR", "", AIR), ("DRUM", "", DIM), ("MORE", "", PURPLE)]),
             knob(COL_X, 28, "ADJUST", "push: OK / auto-man", AMBER, d=28),
             button(COL_X, 64, "START", "", GREEN, d=13, led=True),
             button(COL_X, 87, "MARK", "", BLUE, d=13),
             button(COL_X, 110, "STOP", "", RED, d=13),
             *foot()]
    notes = ["D · Select keys + ADJUST knob  (fits J16: 7 buttons + 1 encoder; 1 LED line used as an input)",
             "Press a key: that tile is outlined and the big ADJUST knob changes it. Default after START: HEAT.",
             "MORE: press again to pick what tile 4 shows (convection, cooling fan, stirrer, light, eject, target offset).",
             "Idle screen: the same keys become PROFILE / PREHEAT / MANUAL / MENU (soft keys).",
             "START: Preheat > Charge > Drop. MARK: TP / dry end / first crack / second crack. STOP; hold 1 s = heat off now.",
             "Panel needs ~127 mm only because of the bottom strip; without it the panel is 152 x 100 mm."]
    return sheet("D - select keys + ADJUST knob", "6\" x 5\" envelope (dashed gold). 4.0\" MSP4031, 1:1 mm. Keys line up with the screen tiles.",
                 parts, notes)


def panel_e():
    parts = [display(MX, MY, roast_v2(sel=-1)),
             *keys([("HEAT", "auto/man", HEAT), ("AIR", "↔ conv", AIR), ("DRUM", "↔ stir", DIM),
                    ("MORE", "next", PURPLE)], encoders=True),
             button(COL_X, 22, "START", "next step", GREEN, d=14, led=True),
             button(COL_X, 50, "MARK", "event", BLUE, d=14),
             button(COL_X, 84, "STOP", "hold: e-stop", RED, d=18),
             *foot()]
    notes = ["E · Four encoders, direct  (needs the 7 LED pins of J16 as inputs, or a small panel I/O board)",
             "Each knob changes its own value at once: heat, air, drum, and tile 4. No select step: fastest for live changes.",
             "Push: alternate function (HEAT auto/manual, AIR <-> convection, DRUM <-> stirrer, MORE: next item).",
             "Menu: hold MARK; knob 4 scrolls, push opens, STOP goes back.",
             "15 inputs: 4 x (A, B, push) + 3 buttons. J16 has 3 direct + 6 TCA9555 inputs; the 7 LED lines can be",
             "re-used as TCA9555 inputs (LEDs move to the screen), or the panel gets its own TCA9555 on the J7 I2C cable."]
    return sheet("E - four encoders (direct control)", "6\" x 5\" envelope. Knobs 15 mm on a 20.9 mm pitch (same as the screen tiles).",
                 parts, notes)


def panel_f():
    parts = [display(MX, MY, roast_v2(sel=0)),
             *keys([("HEAT", "", HEAT), ("AIR", "", AIR), ("DRUM", "", DIM), ("MORE", "", PURPLE)], encoders=True),
             knob(COL_X, 28, "ADJUST", "fine / menu", AMBER, d=28),
             button(COL_X, 64, "START", "", GREEN, d=13, led=True),
             button(COL_X, 87, "MARK", "", BLUE, d=13),
             button(COL_X, 110, "STOP", "", RED, d=13),
             *foot()]
    notes = ["F · Four encoders + ADJUST (both ways of working)  (needs a TCA9555 on the panel, I2C from J7)",
             "Turn a small knob: change that value at once (coarse, 5 % steps). Push it: select it for ADJUST (fine, 1 % steps).",
             "ADJUST also runs the menu and the profile list, so the small knobs never change meaning.",
             "18 inputs: more than J16 has. The panel board carries its own TCA9555 (+ the 4 knobs) on the I2C cable (J7);",
             "J16 keeps ADJUST, START, MARK, STOP and the LEDs. Most parts, most capable."]
    return sheet("F - four encoders + ADJUST knob", "6\" x 5\" envelope. Coarse on the small knobs, fine on ADJUST.", parts, notes)


def panel_g():
    """Knob under the screen, keys in a 2 x 2 block: the screen moves to the top-center, more room for hands."""
    gx = ENV_W / 2 - MOD_W / 2
    parts = [display(gx, MY, roast_v2(sel=1))]
    y = MY + MOD_H + 10
    parts += [knob(ENV_W / 2, y + 22, "ADJUST", "push: OK", AMBER, d=30),
              button(22, y + 10, "HEAT", "", "#4a4f58", d=12), button(44, y + 10, "AIR", "", "#4a4f58", d=12),
              button(22, y + 34, "DRUM", "", "#4a4f58", d=12), button(44, y + 34, "MORE", "", "#4a4f58", d=12),
              button(ENV_W - 44, y + 6, "START", "", GREEN, d=12, led=True), button(ENV_W - 22, y + 6, "MARK", "", BLUE, d=12),
              button(ENV_W - 33, y + 30, "STOP", "hold: e-stop", RED, d=15),
              led(10, 8, HEAT, "HEAT"), led(ENV_W - 10, 8, RED, "ALARM")]
    for x, yy, c in ((22, y + 10, HEAT), (44, y + 10, AIR), (22, y + 34, DIM), (44, y + 34, PURPLE)):
        parts.append(f'<circle cx="{x}" cy="{yy}" r="7.6" fill="none" stroke="{c}" stroke-width="0.5"/>')
    notes = ["G · Centered screen, ADJUST in the middle  (fits J16: 7 buttons + 1 encoder; 1 LED line used as an input)",
             "Same behavior as D. Left hand selects (2 x 2 block), right hand turns; START / MARK / STOP on the right.",
             "Keys do not line up with the screen tiles, so the tiles get the same colors as the key rings.",
             "Uses the full 127 mm height; nothing in the bottom strip."]
    return sheet("G - centered screen, ADJUST below", "6\" x 5\" envelope. 4.0\" MSP4031, 1:1 mm.", parts, notes)


# ------------------------------------------------------------------ E2 / E3: compact encoder panels (no bottom strip)
E_KNOBS = [("HEAT", "auto/man", HEAT), ("AIR", "↔ conv", AIR), ("DRUM", "↔ stir", DIM), ("MORE", "next", PURPLE)]


def flame(cx, cy, col, s=1.0):
    return (f'<path transform="translate({cx},{cy}) scale({s})" d="M0,-2.6 C1.6,-1 2,0.2 1.4,1.4 C1,2.3 -1,2.3 -1.4,1.4 '
            f'C-1.9,0.4 -1.2,-0.4 -0.6,-1 C-0.5,-0.2 0,0.1 0.3,-0.2 C0.6,-0.8 0.3,-1.6 0,-2.6 Z" fill="{col}"/>')


def bell(cx, cy, col, s=1.0):
    return (f'<g transform="translate({cx},{cy}) scale({s})"><path d="M-1.7,1.2 L-1.7,-0.3 C-1.7,-1.6 -0.9,-2.3 0,-2.3 '
            f'C0.9,-2.3 1.7,-1.6 1.7,-0.3 L1.7,1.2 L2.3,1.8 L-2.3,1.8 Z" fill="{col}"/>'
            f'<circle cx="0" cy="2.4" r="0.55" fill="{col}"/></g>')


def usb_icon(cx, cy, col, s=1.0):
    return (f'<g transform="translate({cx},{cy}) scale({s})" stroke="{col}" stroke-width="0.35" fill="none">'
            f'<line x1="0" y1="2.2" x2="0" y2="-2"/><path d="M-0.7,-1.3 L0,-2.3 L0.7,-1.3"/>'
            f'<path d="M0,0.8 L-1.2,-0.2 L-1.2,-0.8"/><path d="M0,0.2 L1.2,-0.6 L1.2,-1.1"/></g>')


def icon_led(cx, cy, col, icon, side=False):
    ix, iy = (cx + 5.5, cy) if side else (cx, cy + 6)
    return (f'<circle cx="{cx}" cy="{cy}" r="1.6" fill="{col}"/><circle cx="{cx}" cy="{cy}" r="2.8" fill="{col}" opacity="0.18"/>'
            + icon(ix, iy, DIM))


def usb_port_v(cx, cy, side=False):
    """USB-C receptacle turned 90 degrees (panel-mount extension to the board's J3)."""
    ix, iy = (cx + 5.5, cy) if side else (cx, cy + 8)
    return rect(cx - 1.75, cy - 4.5, 3.5, 9, "#0b0c0e", 1.7, "#555b65", 0.4) + usb_icon(ix, iy, DIM)


def spread_knobs(center, pitch, y, d=13):
    return [knob(center + (k - 1.5) * pitch, y, lab, sub, col, d=d) for k, (lab, sub, col) in enumerate(E_KNOBS)]


def panel_e2():
    ph = 102
    mx = 16.0                                       # screen moved right; left column holds LEDs + USB
    ky = MY + MOD_H + 12
    center = mx + ACT_DX + ACT_W / 2
    col_x = (mx + MOD_W + ENV_W) / 2
    parts = [display(mx, MY, roast_v2(sel=-1)),
             icon_led(7.5, 12, HEAT, flame), icon_led(7.5, 30, RED, bell),
             usb_port_v(7.5, ky),
             *spread_knobs(center, 26.0, ky),
             button(col_x, 20, "START", "next step", GREEN, d=14, led=True),
             button(col_x, 46, "MARK", "event", BLUE, d=14),
             button(col_x, ky, "STOP", "hold: e-stop", RED, d=18)]
    notes = ["E2 · Four encoders, status column on the left",
             "Screen moved 10 mm right. HEAT (flame) and ALARM (bell) LEDs stacked on the left;",
             "USB-C turned 90 degrees below them, level with the encoder row.",
             "Encoders on a 26 mm pitch, centered on the screen. No bottom strip: panel 152 x 102 mm.",
             "Encoders no longer sit exactly under the 4 screen tiles (20.9 mm pitch); the tile colors match the knob rings.",
             "Inputs as E: 15 (needs the J16 LED lines as inputs, or a small panel I/O board). The 2 LEDs use 2 of those lines."]
    return sheet("E2 - four encoders, status column left", "6\" x 5\" envelope (dashed gold); panel 152.4 x 102 mm. 4.0\" MSP4031, 1:1 mm.",
                 parts, notes, ph=ph)


def panel_e3():
    ph = 102
    mx = 8.0
    ky = MY + MOD_H + 12
    col_x = (mx + MOD_W + ENV_W) / 2
    center = mx + ACT_DX + ACT_W / 2 + 2
    sx = center + 1.5 * 25.5 + 13.5                 # status column between the encoders and the right column
    parts = [display(mx, MY, roast_v2(sel=-1)),
             *spread_knobs(center, 25.5, ky),
             icon_led(sx, ky - 6, HEAT, flame, side=True), icon_led(sx, ky + 3, RED, bell, side=True),
             usb_port_v(sx, ky + 15, side=True),
             button(col_x, 20, "START", "next step", GREEN, d=14, led=True),
             button(col_x, 46, "MARK", "event", BLUE, d=14),
             button(col_x, ky, "STOP", "hold: e-stop", RED, d=18)]
    notes = ["E3 · Four encoders, status column between the knobs and STOP",
             "HEAT and ALARM LEDs and the USB-C port stacked in the gap right of the encoders (icons beside them).",
             "The screen moves 2 mm right only.",
             "Encoders on a 25.5 mm pitch. No bottom strip: panel 152 x 102 mm.",
             "Inputs as E: 15 (needs the J16 LED lines as inputs, or a small panel I/O board)."]
    return sheet("E3 - four encoders, status column right", "6\" x 5\" envelope (dashed gold); panel 152.4 x 102 mm. 4.0\" MSP4031, 1:1 mm.",
                 parts, notes, ph=ph)


def screens_v2():
    s = 0.62
    w = 480 * s
    body = [rect(0, 0, 3 * w + 64, 300, "#0e0f11"),
            text(16, 22, "Screens v2 (480 x 320 px at 62 %): four tiles at the bottom = the four keys / knobs", 14, INK, weight=700)]
    for k, (svg, cap) in enumerate(((roast_v2(sel=0), "Roasting: HEAT selected (outlined) for the ADJUST knob"),
                                    (more_v2(), "MORE pressed: choose what tile 4 controls"),
                                    (idle_v2(), "Idle: the keys become soft keys"))):
        x = 16 + k * (w + 16)
        body += [f'<g transform="translate({x},36) scale({s})">{svg}</g>', text(x, 254, cap, 11, DIM)]
    body.append(text(16, 280, "Chart is 352 px wide (was 322); phase strip shows drying / Maillard / development times; "
                              "readouts stay on the left.", 11, DIM))
    return wrap_svg("\n".join(body), 3 * w + 64, 300, scale=2)


def main():
    os.makedirs(OUT, exist_ok=True)
    files = {"v2-panel-d-select-adjust": panel_d(), "v2-panel-e-four-encoders": panel_e(),
             "v2-panel-e2-status-left": panel_e2(), "v2-panel-e3-status-right": panel_e3(),
             "v2-panel-f-encoders-adjust": panel_f(), "v2-panel-g-centered": panel_g(), "v2-screens": screens_v2()}
    for name, svg in files.items():
        p = os.path.join(OUT, name + ".svg")
        open(p, "w").write(svg)
        subprocess.run(["rsvg-convert", "-o", p[:-4] + ".png", p], check=True)
    print("written to", os.path.abspath(OUT))


if __name__ == "__main__":
    main()
