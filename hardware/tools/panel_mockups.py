"""
Front-panel 2D mockups (4.0" MSP4031 display, landscape) and on-screen layouts.

Run:  python3 panel_mockups.py   (writes ../front-panel/mockups/*.svg and *.png; needs rsvg-convert)
All panel drawings are 1:1 in mm. Screen drawings use the display's 480 x 320 px.
"""
import math
import os
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "front-panel", "mockups")

FONT = "Inter, DejaVu Sans, sans-serif"
# MSP4031: module 108.0 x 60.88 mm, active area 83.52 x 55.68 mm (LCDwiki). Verify the hole/offsets on the size drawing.
MOD_W, MOD_H = 108.0, 60.88
ACT_W, ACT_H = 83.52, 55.68
ACT_DX = 6.0                       # active area offset from the module's left edge (header side on the right)

BG, PANEL, INK, DIM = "#14161a", "#23262c", "#e8e6e3", "#8a8f98"
BT, ET, SP, ROR, HEAT, AIR = "#ff8a3d", "#4fb3ff", "#8a8f98", "#c58bff", "#ff5d4f", "#53d18a"
GREEN, BLUE, RED, AMBER = "#2fae66", "#3b82f6", "#e0453a", "#f2b233"


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def text(x, y, s, size, fill=INK, anchor="start", weight=400, extra=""):
    return (f'<text x="{x:.2f}" y="{y:.2f}" font-family="{FONT}" font-size="{size}" fill="{fill}" '
            f'text-anchor="{anchor}" font-weight="{weight}" {extra}>{esc(s)}</text>')


def rect(x, y, w, h, fill, r=0, stroke=None, sw=0.0, extra=""):
    st = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ""
    return f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" rx="{r}" fill="{fill}"{st} {extra}/>'


# ------------------------------------------------------------------ screen (480 x 320 px)
def curve(pts, sx, sy, ox, oy):
    return " ".join(f"{ox + t * sx:.1f},{oy - v * sy:.1f}" for t, v in pts)


def roast_screen(soft=None, focus="HEAT"):
    """Main roast screen. soft = 4 soft-key labels drawn along the bottom edge (layout C)."""
    g = [rect(0, 0, 480, 320, BG)]
    # top bar
    g += [rect(0, 0, 480, 30, "#1d2026"),
          rect(8, 6, 92, 18, BT, 9), text(54, 19.5, "ROASTING", 11, "#1a1a1a", "middle", 700),
          text(110, 20, "Medium (City+)", 13, DIM),
          text(472, 21, "07:42", 18, INK, "end", 700),
          text(400, 20, "USB ● BLE", 11, DIM, "end")]
    # readouts column
    x0 = 10
    g += [text(x0, 56, "BEAN", 11, DIM), text(x0, 92, "196.4°", 34, BT, weight=700),
          text(x0, 108, "B1 195.9  B2 196.9", 10, DIM),
          text(x0, 132, "ENV", 11, DIM), text(x0, 156, "231°", 24, ET, weight=600),
          text(x0, 180, "RoR", 11, DIM), text(x0, 204, "9.8°/min", 20, ROR, weight=600),
          text(x0, 226, "TARGET", 11, DIM), text(x0, 244, "198° (+1.6)", 15, SP)]
    # chart
    cx, cy, cw, ch = 150, 40, 322, 200 if not soft else 196
    g += [rect(cx, cy, cw, ch, "#181b20", 6)]
    for i in range(1, 4):
        g.append(f'<line x1="{cx}" y1="{cy + ch * i / 4:.1f}" x2="{cx + cw}" y2="{cy + ch * i / 4:.1f}" stroke="#262a31" stroke-width="1"/>')
    sx, sy, ox, oy = cw / 720, ch / 250, cx, cy + ch
    plan = [(0, 200), (60, 110), (180, 150), (300, 175), (420, 190), (540, 203), (660, 214), (720, 218)]
    bt = [(0, 200), (30, 140), (60, 105), (120, 128), (180, 150), (240, 164), (300, 176), (360, 186), (420, 191), (462, 196)]
    et = [(0, 240), (60, 205), (120, 215), (240, 226), (360, 230), (462, 231)]
    ror = [(60, 60), (120, 75), (180, 55), (240, 42), (300, 33), (360, 26), (420, 20), (462, 19)]
    g += [f'<polyline points="{curve(plan, sx, sy, ox, oy)}" fill="none" stroke="{SP}" stroke-width="2" stroke-dasharray="6 5"/>',
          f'<polyline points="{curve(et, sx, sy, ox, oy)}" fill="none" stroke="{ET}" stroke-width="2.5"/>',
          f'<polyline points="{curve(ror, sx, sy, ox, oy)}" fill="none" stroke="{ROR}" stroke-width="1.5" opacity="0.8"/>',
          f'<polyline points="{curve(bt, sx, sy, ox, oy)}" fill="none" stroke="{BT}" stroke-width="3"/>',
          f'<line x1="{ox + 462 * sx:.1f}" y1="{cy}" x2="{ox + 462 * sx:.1f}" y2="{cy + ch}" stroke="#ffffff" stroke-opacity="0.25"/>']
    for t, lab in ((60, "TP"), (300, "DRY"), (440, "FC")):
        x = ox + t * sx
        g += [f'<line x1="{x:.1f}" y1="{cy + ch - 14}" x2="{x:.1f}" y2="{cy + ch}" stroke="{AMBER}" stroke-width="1.5"/>',
              text(x + 3, cy + ch - 4, lab, 9, AMBER)]
    g.append(text(cx + cw - 6, cy + 14, "plan ─ ─   BT ━   ET ━   RoR ─", 9, DIM, "end"))
    # output bars (the knob that is in focus is outlined)
    by = 254 if soft else 262
    bars = [("HEAT", 62, HEAT, "auto"), ("AIR", 35, AIR, "manual"), ("DRUM", 100, DIM, "")]
    bw = 150
    for i, (lab, pct, col, mode) in enumerate(bars):
        x = 10 + i * (bw + 8)
        hot = lab == focus
        g += [rect(x, by, bw, 26 if not soft else 22, "#1d2026", 5, col if hot else None, 2 if hot else 0),
              rect(x + 2, by + 2, (bw - 4) * pct / 100, (22 if not soft else 18), col, 4, extra='opacity="0.35"'),
              text(x + 8, by + (18 if not soft else 16), lab, 12, INK, weight=700),
              text(x + bw - 8, by + (18 if not soft else 16), f"{pct}%" + (f"  {mode}" if mode else ""), 12, INK, "end")]
    if soft:
        kw = 480 / 4
        for i, lab in enumerate(soft):
            col = {"DROP": AMBER, "MARK": BLUE}.get(lab.split()[0], INK)
            g += [rect(i * kw + 3, 286, kw - 6, 30, "#262a31", 5),
                  text(i * kw + kw / 2, 306, lab, 13, col, "middle", 700)]
    else:
        g.append(text(10, 308, "Notice: first crack expected in ~0:40", 11, AMBER))
    return "\n".join(g)


def menu_screen():
    g = [rect(0, 0, 480, 320, BG), rect(0, 0, 480, 30, "#1d2026"),
         text(12, 21, "MENU", 14, INK, weight=700), text(468, 21, "turn: select  ·  push: open  ·  STOP: back", 11, DIM, "end")]
    items = [("Profile", "Medium (City+)"), ("Manual mode", "off"), ("Drum speed", "100%"), ("Convection fan", "40%"),
             ("Light", "auto"), ("Cooling", "fan 100%, stir on"), ("Eject", "—"), ("Bean probe", "average"),
             ("Settings", "units, PID, safety")]
    for i, (a, b) in enumerate(items):
        y = 38 + i * 30
        sel = i == 2
        g += [rect(8, y, 464, 26, "#2a3a55" if sel else "#1a1d22", 5, BLUE if sel else None, 1.5 if sel else 0),
              text(20, y + 18, a, 14, INK, weight=600 if sel else 400), text(460, y + 18, b, 13, DIM, "end")]
    return "\n".join(g)


def wrap_svg(body, w, h, scale=1.0, bg=None):
    b = rect(0, 0, w, h, bg) if bg else ""
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w * scale:.0f}" height="{h * scale:.0f}" '
            f'viewBox="0 0 {w} {h}">{b}{body}</svg>\n')


# ------------------------------------------------------------------ panel parts (mm)
def knob(cx, cy, label, sub, col, d=24):
    r = d / 2
    g = [f'<circle cx="{cx}" cy="{cy}" r="{r + 2.5}" fill="none" stroke="{col}" stroke-width="0.8" opacity="0.7"/>',
         f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="#30343b" stroke="#4a4f58" stroke-width="0.6"/>']
    for k in range(24):
        a = k * math.pi / 12
        g.append(f'<line x1="{cx + (r - 1.6) * math.cos(a):.2f}" y1="{cy + (r - 1.6) * math.sin(a):.2f}" '
                 f'x2="{cx + r * math.cos(a):.2f}" y2="{cy + r * math.sin(a):.2f}" stroke="#555b65" stroke-width="0.5"/>')
    g += [f'<line x1="{cx}" y1="{cy - r + 2}" x2="{cx}" y2="{cy - r + 7}" stroke="{INK}" stroke-width="1.2" stroke-linecap="round"/>',
          text(cx, cy + r + 6.5, label, 4.2, INK, "middle", 700),
          text(cx, cy + r + 11, sub, 2.8, DIM, "middle")]
    return "\n".join(g)


def button(cx, cy, label, sub, col, d=12, led=False):
    g = [f'<circle cx="{cx}" cy="{cy}" r="{d / 2 + 1.2}" fill="#1b1d21"/>',
         f'<circle cx="{cx}" cy="{cy}" r="{d / 2}" fill="{col}"/>',
         f'<circle cx="{cx}" cy="{cy}" r="{d / 2 - 1.2}" fill="#ffffff" opacity="0.08"/>',
         text(cx, cy + d / 2 + 5.5, label, 3.6, INK, "middle", 700),
         text(cx, cy + d / 2 + 9.5, sub, 2.6, DIM, "middle")]
    if led:
        g.append(f'<circle cx="{cx + d / 2 + 2.5}" cy="{cy - d / 2}" r="1.1" fill="{col}" stroke="#000" stroke-width="0.2"/>')
    return "\n".join(g)


def led(cx, cy, col, label):
    return (f'<circle cx="{cx}" cy="{cy}" r="1.6" fill="{col}"/>'
            f'<circle cx="{cx}" cy="{cy}" r="2.8" fill="{col}" opacity="0.18"/>' + text(cx, cy + 5.5, label, 2.6, DIM, "middle"))


def display(x, y, screen_svg):
    """Module outline (dashed, behind the panel) + bezel cut-out + screen image."""
    ax, ay = x + ACT_DX, y + (MOD_H - ACT_H) / 2
    s = ACT_W / 480
    return "\n".join([
        rect(x, y, MOD_W, MOD_H, "none", 1, "#5a5f68", 0.3, 'stroke-dasharray="1.5 1"'),
        rect(ax - 1.5, ay - 1.5, ACT_W + 3, ACT_H + 3, "#0b0c0e", 1.5),
        f'<g transform="translate({ax:.2f},{ay:.2f}) scale({s:.5f})">{screen_svg}</g>',
    ])


def dim_line(x1, y1, x2, y2, label, off=0):
    horiz = abs(y2 - y1) < 1e-6
    g = [f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{DIM}" stroke-width="0.25" '
         f'marker-start="url(#a)" marker-end="url(#a)"/>']
    if horiz:
        g.append(text((x1 + x2) / 2, y1 - 1.2 + off, label, 3, DIM, "middle"))
    else:
        g.append(text(x1 - 1.5, (y1 + y2) / 2, label, 3, DIM, "middle",
                      extra=f'transform="rotate(-90 {x1 - 1.5} {(y1 + y2) / 2})"'))
    return "\n".join(g)


DEFS = ('<defs><marker id="a" viewBox="0 0 6 6" refX="3" refY="3" markerWidth="4" markerHeight="4" orient="auto-start-reverse">'
        f'<path d="M0,0 L6,3 L0,6 z" fill="{DIM}"/></marker></defs>')


def panel_sheet(title, subtitle, pw, ph, parts, notes):
    m = 14
    W, H = pw + 2 * m, ph + 2 * m + 12 + 6 * len(notes)
    g = [DEFS, rect(0, 0, W, H, "#0e0f11"),
         text(m, 8, title, 5, INK, weight=700), text(m, 12.5, subtitle, 3, DIM),
         f'<g transform="translate({m},{m + 2})">', rect(0, 0, pw, ph, PANEL, 3, "#3a3e46", 0.5), *parts,
         dim_line(0, ph + 5, pw, ph + 5, f"{pw:g} mm", 6.5), dim_line(-5, 0, -5, ph, f"{ph:g} mm"), '</g>']
    for i, n in enumerate(notes):
        g.append(text(m, m + ph + 18 + i * 6, n, 3.2, INK if i == 0 else DIM))
    return wrap_svg("\n".join(g), W, H, scale=5)


# ------------------------------------------------------------------ the three layouts
def layout_a():
    pw, ph = 192, 80
    parts = [display(8, (ph - MOD_H) / 2, roast_screen(focus="HEAT")),
             knob(140, 24, "HEAT", "push: auto / manual", HEAT, d=22),
             knob(173, 24, "AIR", "push: drum / conv.", AIR, d=22),
             led(126, 8, HEAT, "HEAT"),
             button(136, 61, "START", "next step", GREEN, led=True),
             button(158, 61, "MARK", "hold: menu", BLUE),
             button(180, 61, "STOP", "hold: e-stop", RED),
             led(185, 8, RED, "ALARM")]
    notes = ["A · Two knobs + three buttons (recommended)",
             "HEAT knob: heat % (manual) or target offset (auto). Push toggles auto / manual.",
             "AIR knob: exhaust fan %. Push switches it to drum % or convection % (bar outline on screen shows which).",
             "START steps the roast: Preheat > Charge > Drop (drop opens the eject and starts cooling).",
             "MARK: dry end / first crack / second crack. Hold: menu (turn AIR to select, push to open, STOP to go back).",
             "STOP: end the roast and cool. Hold 1 s: heat off at once (master relay open).",
             "Fits J16 as is: 3 buttons + encoder 2 (A, B, push) on the 6 button inputs; encoder 1 on ENC_A/B/SW."]
    return panel_sheet("Front panel A - two knobs", "4.0\" MSP4031 (480 x 320), 1:1 mm. Dashed: display module outline behind the panel.",
                       pw, ph, parts, notes)


def layout_b():
    pw, ph = 172, 80
    parts = [display(8, (ph - MOD_H) / 2, roast_screen(focus="HEAT")),
             knob(145, 24, "ADJUST", "push: heat > air > drum", AMBER, d=26),
             led(126, 7, HEAT, "HEAT"), led(164, 7, RED, "ALARM"),
             button(129, 62, "START", "next step", GREEN, led=True),
             button(146, 62, "MARK", "events", BLUE, d=9),
             button(163, 62, "STOP", "hold: e-stop", RED)]
    notes = ["B · One knob (smallest, cheapest)",
             "ADJUST changes the value outlined on screen. Push cycles HEAT > AIR > DRUM (> CONV if fitted).",
             "Double-push: menu. START steps the roast; MARK for events; STOP, hold for e-stop.",
             "Slower than A while roasting: changing heat and then air needs a push between them.",
             "Fits J16: 3 buttons + 1 encoder."]
    return panel_sheet("Front panel B - one knob", "4.0\" MSP4031 (480 x 320), 1:1 mm.", pw, ph, parts, notes)


def layout_c():
    pw, ph = 150, 96
    dx = (pw - 30 - MOD_W) / 2 + 2
    soft = ["CHARGE", "MARK FC", "AIR", "MENU"]
    parts = [display(dx, 6, roast_screen(soft=soft, focus="HEAT"))]
    ax = dx + ACT_DX
    kw = ACT_W / 4
    for i, lab in enumerate(soft):
        parts.append(button(ax + kw * i + kw / 2, 79, f"F{i + 1}", "", "#4a4f58", d=9))
    parts += [knob(pw - 15, 28, "HEAT", "push: auto/man.", HEAT, d=22),
              button(pw - 15, 70, "STOP", "hold: e-stop", RED, d=13),
              led(pw - 23, 6, HEAT, "HEAT"), led(pw - 8, 6, RED, "ALARM")]
    notes = ["C · Soft keys (most flexible)",
             "Four keys under the screen; the screen shows what each one does now",
             "(Preheat / Charge / Drop, Mark, Air, Menu ...).",
             "One HEAT knob for the fast control; air and drum through F3 + knob.",
             "STOP is always a fixed hardware key.",
             "Needs the most firmware work, but new features never need new buttons.",
             "Fits J16: 5 buttons + 1 encoder."]
    return panel_sheet("Front panel C - soft keys", "4.0\" MSP4031 (480 x 320), 1:1 mm.", pw, ph, parts, notes)


def screens_sheet():
    s = 0.75
    body = [rect(0, 0, 760, 300, "#0e0f11"),
            text(16, 22, "On-screen layouts (480 x 320 px, shown at 75 %)", 15, INK, weight=700),
            f'<g transform="translate(16,40) scale({s})">{roast_screen(focus="HEAT")}</g>',
            f'<g transform="translate({16 + 480 * s + 20},40) scale({s})">{menu_screen()}</g>',
            text(16, 290, "Roast: outlined bar = what the knob changes now. Menu: AIR / ADJUST knob selects, push opens, STOP goes back.", 11, DIM)]
    return wrap_svg("\n".join(body), 760, 300, scale=2)


def main():
    os.makedirs(OUT, exist_ok=True)
    files = {"panel-a-two-knobs": layout_a(), "panel-b-one-knob": layout_b(), "panel-c-soft-keys": layout_c(),
             "screens": screens_sheet()}
    for name, svg in files.items():
        p = os.path.join(OUT, name + ".svg")
        open(p, "w").write(svg)
        subprocess.run(["rsvg-convert", "-o", p[:-4] + ".png", p], check=True)
    print("written to", os.path.abspath(OUT))


if __name__ == "__main__":
    main()
