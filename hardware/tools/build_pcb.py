"""
Build the Rev A PCB from the schematic netlist: outline, placement, net classes,
isolation slots, hand-routed mains/heater copper and a keep-out that stops the
autorouter from putting low-voltage tracks in the mains area.

Run with KiCad's Python:  /usr/bin/python3 build_pcb.py
Then: route.sh (Freerouting) -> finish_pcb.py (pours, DRC, fab outputs).
"""
import json
import os
import sys

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from sexpr import parse, find, find_all  # noqa: E402

PRJ = os.path.join(HERE, "..", "roaster-controller")
NET = os.path.join(PRJ, "roaster-controller.net")
PCB = os.path.join(PRJ, "roaster-controller.kicad_pcb")
PRO = os.path.join(PRJ, "roaster-controller.kicad_pro")
FPDIR = "/usr/share/kicad/footprints"

W, H = 120.65, 114.3          # 4.75" x 4.5"
OX, OY = 100.0, 100.0         # board origin on the KiCad canvas
MAINS_Y = 57.0                # everything below this line is mains (hazardous)

mm = pcbnew.FromMM


def P(x, y):
    return pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))


# ----------------------------------------------------------------- netlist
tree = parse(open(NET).read())
comps = {}
for c in find_all(find(tree, "components"), "comp"):
    ref = find(c, "ref")[1]
    sp = find(c, "sheetpath")
    comps[ref] = dict(value=find(c, "value")[1], fp=find(c, "footprint")[1],
                      path=find(sp, "tstamps")[1] + find(c, "tstamps")[1],
                      sheetname=find(sp, "names")[1])
pin_net = {}
for n in find_all(find(tree, "nets"), "net"):
    name = find(n, "name")[1]
    for node in find_all(n, "node"):
        pin_net[(find(node, "ref")[1], find(node, "pin")[1])] = name


def short(net):
    return net.rsplit("/", 1)[-1]


# ----------------------------------------------------------------- net classes
CLASSES = [
    # name, track, clearance, via_d, via_drill
    ("Default", 0.25, 0.2, 0.6, 0.3),
    ("Power", 0.5, 0.2, 0.8, 0.4),
    ("Mains", 2.0, 1.5, 1.2, 0.6),
    ("Heater", 3.0, 1.5, 1.6, 0.8),
]
PATTERNS = [
    ("Heater", "*HEAT_L_IN"), ("Heater", "*HEAT_L_F"), ("Heater", "*HEAT_OUT"),
    ("Mains", "AC_*"), ("Mains", "*/AC_*"), ("Mains", "*/PE"), ("Mains", "*/OPTO_MT2"), ("Mains", "*/TRIAC_G"),
    ("Power", "GND"), ("Power", "+12V"), ("Power", "+5V"), ("Power", "+3V3"), ("Power", "VBUS"),
    ("Power", "*/+5V_BUCK"), ("Power", "*/BUCK_SW"), ("Power", "*_COIL"),
    ("Power", "*/EXH_[PN]"), ("Power", "*/COOL_[PN]"), ("Power", "*/AUX_[PN]"), ("Power", "*/BUZ_[PN]"),
]


def write_project_rules():
    pro = json.load(open(PRO)) if os.path.exists(PRO) else {}
    base = {"bus_width": 12, "diff_pair_gap": 0.25, "diff_pair_via_gap": 0.25, "diff_pair_width": 0.2,
            "line_style": 0, "microvia_diameter": 0.3, "microvia_drill": 0.1,
            "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)",
            "tuning_profile": "", "wire_width": 6}
    classes = []
    for i, (n, tw, cl, vd, vdr) in enumerate(CLASSES):
        c = dict(base, name=n, track_width=tw, clearance=cl, via_diameter=vd, via_drill=vdr,
                 priority=2147483647 if n == "Default" else i)
        classes.append(c)
    pro["net_settings"] = {"classes": classes, "meta": {"version": 5}, "net_colors": None,
                           "netclass_assignments": None,
                           "netclass_patterns": [{"netclass": c, "pattern": p} for c, p in PATTERNS]}
    ds = pro.setdefault("board", {}).setdefault("design_settings", {})
    ds["rules"] = {"min_clearance": 0.15, "min_track_width": 0.15, "min_via_diameter": 0.6,
                   "min_through_hole_diameter": 0.2, "min_hole_to_hole": 0.25, "min_hole_clearance": 0.15,
                   "min_copper_edge_clearance": 0.4, "min_via_annular_width": 0.13, "min_silk_clearance": 0.0,
                   "min_text_height": 0.8, "min_text_thickness": 0.12, "max_error": 0.005,
                   "allow_blind_buried_vias": False, "allow_microvias": False, "min_connection": 0.0,
                   "min_groove_width": 0.0, "min_resolved_spokes": 2, "solder_mask_to_copper_clearance": 0.0,
                   "use_height_for_length_calcs": True, "min_microvia_diameter": 0.2, "min_microvia_drill": 0.1,
                   "min_via_annulus": 0.13}
    sev = ds.setdefault("rule_severities", {})
    sev.update({"silk_overlap": "ignore", "silk_over_copper": "ignore", "silk_edge_clearance": "ignore",
                "text_height": "ignore", "lib_footprint_issues": "ignore", "lib_footprint_mismatch": "ignore",
                "courtyards_overlap": "warning", "footprint_type_mismatch": "ignore",
                "starved_thermal": "warning", "track_width": "error"})
    json.dump(pro, open(PRO, "w"), indent=2)


# custom DRC rules: reinforced isolation between mains and low-voltage copper
DRU = """(version 1)
(rule "mains_to_selv"
  (condition "(A.NetClass == 'Mains' || A.NetClass == 'Heater') && B.NetClass != 'Mains' && B.NetClass != 'Heater' && B.Net != '' && !B.memberOfFootprint('U9')")
  (constraint clearance (min 3.0mm)))
(rule "triac_area"
  (condition "A.intersectsCourtyard('Q10') || A.intersectsCourtyard('R62')")
  (constraint clearance (min 0.5mm)))
(rule "opto_pins"
  (condition "A.NetClass == 'Mains' && B.memberOfFootprint('U9')")
  (constraint clearance (min 0.8mm)))
(rule "neckdown"
  (condition "A.Type == 'Track'")
  (constraint track_width (min 0.15mm)))
"""


# ----------------------------------------------------------------- placement plan
# (ref, x, y, rotation) -- x/y are the CENTER of the courtyard box, in board mm.
BIG = [
    # mains zone ---------------------------------------------------------------
    ("J11", 9.0, 108.5, 0), ("J8", 27.0, 108.5, 0), ("J9", 45.0, 108.5, 0), ("J10", 63.0, 108.5, 0),
    ("J1", 85.0, 108.5, 0),
    ("Q10", 2.45, 64.0, 90),          # tab flush with the left board edge
    ("F5", 10.0, 80.0, 90), ("R61", 17.0, 72.0, 90), ("R62", 6.9, 64.0, 270),
    ("K1", 30.5, 70.0, 0), ("K2", 48.5, 70.0, 0), ("K3", 66.5, 70.0, 0),
    ("F1", 80.0, 86.0, 90), ("RV1", 68.0, 94.0, 0), ("J18", 104.0, 108.5, 0),
    ("PS1", 106.0, 74.0, 90),
    ("H1", 116.5, 109.5, 0), ("H4", 116.5, 44.0, 0), ("J19", 116.5, 36.0, 90),
    # isolation boundary --------------------------------------------------------
    ("U9", 14.0, 52.5, 270),
    # low-voltage zone -----------------------------------------------------------
    ("U3", 60.0, None, 0),                       # y set from module edge below
    ("J2", 26.0, None, 180),
    ("J12", 90.5, 4.0, 0), ("J13", 99.0, 4.0, 0), ("J14", 107.5, 4.0, 0), ("J17", 116.0, 4.0, 0),
    ("J4", 115.5, 16.5, 90), ("J5", 115.5, 27.0, 90),
    ("J16", 5.5, 27.0, 0), ("J15", 14.5, 27.0, 0),
    ("H2", 4.0, 4.0, 0), ("H3", 4.0, 50.0, 0),
    ("BZ1", 87.0, 21.0, 0),
    ("J7", 83.5, 9.5, 90), ("J3", 80.0, 13.8, 90), ("J6", 76.0, 21.0, 0),
    ("SW1", 42.5, 12.0, 0), ("SW2", 42.5, 20.0, 0),
    ("TP1", 37.0, 25.0, 0), ("TP2", 40.0, 25.0, 0), ("TP3", 43.0, 25.0, 0), ("TP4", 46.0, 25.0, 0),
]

# fixed ICs in the low-voltage area (x, y center, rotation)
FIXED_IC = [
    ("U6", 103.5, 17.0, 0), ("U7", 103.5, 27.5, 0), ("U8", 25.0, 27.0, 0),
    ("U1", 97.0, 41.0, 0), ("L1", 104.5, 41.0, 0), ("U2", 76.0, 41.0, 0),
]
RAILS = {"GND", "+3V3", "+5V", "+12V", "VBUS"}
# parts whose nets are only rails: place next to this pad
HINTS = {
    "C12": ("U3", "2"), "C13": ("U3", "2"), "C14": ("U3", "2"), "C16": ("U4", "5"), "C17": ("J2", "A4"),
    "C19": ("U6", "4"), "C22": ("U7", "4"), "C31": ("U8", "24"), "C2": ("U1", "3"), "C3": ("U1", "3"),
    "C4": ("U1", "3"), "C8": ("U2", "1"), "C9": ("U2", "1"), "C10": ("U2", "3"), "C11": ("U2", "3"),
    "C1": ("PS1", "4"), "D1": ("PS1", "4"), "C30": ("J15", "1"), "R1": ("PS1", "4"), "D4": ("U2", "1"),
    "R2": ("U2", "3"),
}
SELV_BOX = (0.6, 0.6, W - 0.6, 56.2)
NO_GO = [(8.5, 51.5, 20.0, 57.5)]       # mains side of the opto-triac
GAP = 0.45                                # courtyard inflation per side (mm)


def load_fp(fpid):
    lib, name = fpid.split(":", 1)
    return pcbnew.FootprintLoad(os.path.join(FPDIR, lib + ".pretty"), name)


def crt_box(fp):
    c = fp.GetCourtyard(pcbnew.F_CrtYd)
    return c.BBox() if c.OutlineCount() else fp.GetBoundingBox(False)


def place_center(fp, x, y, rot):
    fp.SetOrientationDegrees(rot)
    fp.SetPosition(P(0, 0))
    bb = crt_box(fp)
    cx, cy = bb.GetCenter().x, bb.GetCenter().y
    fp.SetPosition(pcbnew.VECTOR2I(mm(OX + x) - (cx - mm(OX)), mm(OY + y) - (cy - mm(OY))))


def rects_of(fps, refs):
    out = []
    for r in refs:
        bb = crt_box(fps[r])
        out.append((bb.GetLeft() / 1e6 - OX, bb.GetTop() / 1e6 - OY, bb.GetRight() / 1e6 - OX, bb.GetBottom() / 1e6 - OY))
    return out


def overlap(a, b, g=0.0):
    return not (a[2] + g <= b[0] or b[2] + g <= a[0] or a[3] + g <= b[1] or b[3] + g <= a[1])


def place_small(board, fps, placed):
    """Greedy connectivity-driven placement of the remaining (small) parts."""
    import math
    obst = rects_of(fps, placed)
    todo = [r for r in fps if r not in placed]

    def pad_xy(p):
        q = p.GetPosition(); return (q.x / 1e6 - OX, q.y / 1e6 - OY)

    def targets(ref):
        """For each pad of ref: list of positions of same-net pads on placed parts."""
        fp, res = fps[ref], {}
        for p in fp.Pads():
            n = p.GetNetname()
            if not n or short(n) in RAILS or n.startswith("unconnected"):
                continue
            pts = []
            for r2 in placed:
                for p2 in fps[r2].Pads():
                    if p2.GetNetname() == n:
                        pts.append(pad_xy(p2))
            if pts:
                res[p.GetNumber()] = pts
        if not res and ref in HINTS:
            r2, num = HINTS[ref]
            q = pad_xy(fps[r2].FindPadByNumber(num))
            res = {p.GetNumber(): [q] for p in fp.Pads()}
        return res

    while todo:
        scored = sorted(todo, key=lambda r: -sum(len(v) for v in targets(r).values()))
        ref = scored[0]
        fp = fps[ref]
        tg = targets(ref)
        if tg:
            allp = [q for v in tg.values() for q in v]
            tx, ty = sum(q[0] for q in allp) / len(allp), sum(q[1] for q in allp) / len(allp)
        else:
            tx, ty = 45.0, 40.0
        tx = min(max(tx, SELV_BOX[0] + 2), SELV_BOX[2] - 2); ty = min(max(ty, SELV_BOX[1] + 2), SELV_BOX[3] - 2)
        best = None
        for rot in (0, 90, 180, 270):
            fp.SetOrientationDegrees(rot); fp.SetPosition(P(0, 0))
            bb = crt_box(fp)
            w, h = bb.GetWidth() / 1e6, bb.GetHeight() / 1e6
            # spiral search
            found = None
            for ring in range(0, 160):
                step = 0.5
                cands = [(0, 0)] if ring == 0 else [(dx * step, dy * step) for dx in range(-ring, ring + 1)
                                                    for dy in (-ring, ring)] + \
                        [(dx * step, dy * step) for dy in range(-ring + 1, ring) for dx in (-ring, ring)]
                cands.sort(key=lambda c: c[0] ** 2 + c[1] ** 2)
                for dx, dy in cands:
                    cx, cy = tx + dx, ty + dy
                    rc = (cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2)
                    if rc[0] < SELV_BOX[0] or rc[1] < SELV_BOX[1] or rc[2] > SELV_BOX[2] or rc[3] > SELV_BOX[3]:
                        continue
                    if any(overlap(rc, ng) for ng in NO_GO):
                        continue
                    if any(overlap(rc, o, 2 * GAP) for o in obst):
                        continue
                    found = (cx, cy)
                    break
                if found:
                    break
            if not found:
                continue
            place_center(fp, found[0], found[1], rot)
            cost = 0.0
            for p in fp.Pads():
                if p.GetNumber() in tg:
                    px, py = pad_xy(p)
                    cost += min(math.hypot(px - q[0], py - q[1]) for q in tg[p.GetNumber()])
            cost += 0.3 * math.hypot(found[0] - tx, found[1] - ty)
            if best is None or cost < best[0]:
                best = (cost, found, rot)
        if best is None:
            print("COULD NOT PLACE", ref); todo.remove(ref); continue
        place_center(fp, best[1][0], best[1][1], best[2])
        obst.append(rects_of(fps, [ref])[0])
        placed.add(ref)
        todo.remove(ref)


def add_gnd_zone(board, net, layer, name="GND"):
    z = pcbnew.ZONE(board)
    z.SetNet(net); z.SetLayer(layer); z.SetZoneName(name + "_" + board.GetLayerName(layer))
    z.SetLocalClearance(mm(0.3)); z.SetMinThickness(mm(0.25))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(mm(0.3)); z.SetThermalReliefSpokeWidth(mm(0.4))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    o = z.Outline(); o.NewOutline()
    # low-voltage area; stays 3 mm away from the mains region (y >= 57.4) and around the opto
    for x, y in [(0.3, 0.3), (W - 0.3, 0.3), (W - 0.3, 47.0), (91.0, 47.0), (91.0, 54.4),
                 (19.5, 54.4), (19.5, 49.5), (8.0, 49.5), (8.0, 54.4), (0.3, 54.4)]:
        o.Append(mm(OX + x), mm(OY + y))
    board.Add(z)
    return z


def write_rules():
    write_project_rules()
    open(os.path.join(PRJ, "roaster-controller.kicad_dru"), "w").write(DRU)


def main():
    write_rules()
    board = pcbnew.NewBoard(PCB)
    board.SetCopperLayerCount(2)
    ds = board.GetDesignSettings()

    nets = {}
    for name in sorted(set(pin_net.values())):
        ni = pcbnew.NETINFO_ITEM(board, name)
        board.Add(ni)
        nets[name] = ni

    fps = {}
    for ref, c in sorted(comps.items()):
        if ref.startswith("#"):
            continue
        fp = load_fp(c["fp"])
        fp.SetReference(ref)
        fp.SetValue(c["value"])
        fp.SetFPIDAsString(c["fp"])
        fp.SetPath(pcbnew.KIID_PATH(c["path"]))
        fp.SetSheetname(c["sheetname"])
        board.Add(fp)
        fps[ref] = fp
        for pad in fp.Pads():
            n = pin_net.get((ref, pad.GetNumber()))
            if n:
                pad.SetNet(nets[n])
        # small reference text on fab, keep silk refs readable
        fp.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.8), mm(0.8)))
        fp.Reference().SetTextThickness(mm(0.12))

    # --- big parts
    for ref, x, y, rot in BIG:
        fp = fps[ref]
        if ref == "U3":   # module body top edge on board edge: body +-12.75 around origin
            fp.SetOrientationDegrees(0)
            fp.SetPosition(P(x, 12.75))
            continue
        if ref == "J2":   # USB-C: "PCB Edge" line is 3.1 mm from origin, flipped to the top edge
            fp.SetOrientationDegrees(180)
            fp.SetPosition(P(x, 3.1))
            continue
        place_center(fp, x, y, rot)
    # K4 (G5NB): coil pin A1 at (90, 59.5), contacts running down
    k4 = fps["K4"]; k4.SetOrientationDegrees(270); k4.SetPosition(P(0, 0))
    a1 = k4.FindPadByNumber("A1").GetPosition()
    k4.SetPosition(pcbnew.VECTOR2I(mm(OX + 90.0) - (a1.x - mm(OX)), mm(OY + 59.5) - (a1.y - mm(OY))))

    # --- fixed ICs
    for ref, x, y, rot in FIXED_IC:
        place_center(fps[ref], x, y, rot)
    placed = {r for r, *_ in BIG} | {r for r, *_ in FIXED_IC} | {"K4"}
    place_small(board, fps, placed)
    missing = [r for r in fps if r not in placed]
    if missing:
        print("UNPLACED:", missing)

    # --- outline (rounded corners r=2)
    r = 2.0
    def seg(a, b, layer=pcbnew.Edge_Cuts, w=0.1):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(P(*a)); s.SetEnd(P(*b)); s.SetLayer(layer); s.SetWidth(mm(w))
        board.Add(s)
    def arc(c, start, angle):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_ARC)
        s.SetCenter(P(*c)); s.SetStart(P(*start)); s.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(angle, pcbnew.DEGREES_T))
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1))
        board.Add(s)
    seg((r, 0), (W - r, 0)); seg((W, r), (W, H - r)); seg((W - r, H), (r, H)); seg((0, H - r), (0, r))
    arc((r, r), (0, r), 90); arc((W - r, r), (W - r, 0), 90)
    arc((W - r, H - r), (W, H - r), 90); arc((r, H - r), (r, H), 90)

    # --- isolation slots (1.2 mm milled), mains below MAINS_Y
    def slot(x0, y0, x1, y1, wdt=1.2):
        """Oval slot from (x0,y0) to (x1,y1) as an Edge.Cuts outline."""
        import math
        dx, dy = x1 - x0, y1 - y0
        L = math.hypot(dx, dy); ux, uy = dx / L, dy / L; nx, ny = -uy * wdt / 2, ux * wdt / 2
        seg((x0 + nx, y0 + ny), (x1 + nx, y1 + ny)); seg((x0 - nx, y0 - ny), (x1 - nx, y1 - ny))
        a1 = pcbnew.PCB_SHAPE(board); a1.SetShape(pcbnew.SHAPE_T_ARC); a1.SetLayer(pcbnew.Edge_Cuts); a1.SetWidth(mm(0.1))
        a1.SetCenter(P(x1, y1)); a1.SetStart(P(x1 + nx, y1 + ny)); a1.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(-180, pcbnew.DEGREES_T)); board.Add(a1)
        a2 = pcbnew.PCB_SHAPE(board); a2.SetShape(pcbnew.SHAPE_T_ARC); a2.SetLayer(pcbnew.Edge_Cuts); a2.SetWidth(mm(0.1))
        a2.SetCenter(P(x0, y0)); a2.SetStart(P(x0 - nx, y0 - ny)); a2.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(-180, pcbnew.DEGREES_T)); board.Add(a2)
    def poly_cut(pts):
        sh = pcbnew.PCB_SHAPE(board); sh.SetShape(pcbnew.SHAPE_T_POLY); sh.SetLayer(pcbnew.Edge_Cuts)
        sh.SetWidth(mm(0.1)); sh.SetFilled(False)
        sh.SetPolyPoints([P(x, y) for x, y in pts]); board.Add(sh)

    # U-shaped slot around each relay COM pin (opens downward, where the AC_L feed enters)
    for k in ("K1", "K2", "K3"):
        c = fps[k].FindPadByNumber("1").GetPosition()
        cx, cy = c.x / 1e6 - OX, c.y / 1e6 - OY
        t, w = 1.2, 3.0
        poly_cut([(cx - w - t / 2, cy + 4.7), (cx - w - t / 2, cy - 3.1), (cx + w + t / 2, cy - 3.1),
                  (cx + w + t / 2, cy + 4.7), (cx + w - t / 2, cy + 4.7), (cx + w - t / 2, cy - 1.9),
                  (cx - w + t / 2, cy - 1.9), (cx - w + t / 2, cy + 4.7)])
    # slot under the opto-triac, between LED side and triac side
    u = fps["U9"]
    y1 = u.FindPadByNumber("1").GetPosition().y / 1e6 - OY
    y4 = u.FindPadByNumber("4").GetPosition().y / 1e6 - OY
    ym = (y1 + y4) / 2
    poly_cut([(10.0, ym - 0.4), (18.0, ym - 0.4), (18.0, ym + 0.4), (10.0, ym + 0.4)])

    # ---- hand-routed mains / heater copper
    netcode = {short(n): ni for n, ni in nets.items()}
    def pad(ref, num):
        q = fps[ref].FindPadByNumber(num).GetPosition()
        return (q.x / 1e6 - OX, q.y / 1e6 - OY)
    def track(net, layer, width, pts):
        for a, b in zip(pts, pts[1:]):
            t = pcbnew.PCB_TRACK(board)
            t.SetStart(P(*a)); t.SetEnd(P(*b)); t.SetWidth(mm(width)); t.SetLayer(layer)
            t.SetNet(netcode[net]); t.SetLocked(True); board.Add(t)
    def via(net, xy, d=1.2, drill=0.6):
        v = pcbnew.PCB_VIA(board); v.SetPosition(P(*xy)); v.SetWidth(mm(d)); v.SetDrill(mm(drill))
        v.SetNet(netcode[net]); v.SetLocked(True); board.Add(v)
    F, B = pcbnew.F_Cu, pcbnew.B_Cu
    q1, q2, q3 = pad("Q10", "1"), pad("Q10", "2"), pad("Q10", "3")
    f5a, f5b = pad("F5", "1"), pad("F5", "2")           # F5 pin 1 = lower clip (HEAT_L_IN), pin 2 = upper (HEAT_L_F)
    f5lo = max((p.GetPosition().y for p in fps["F5"].Pads() if p.GetNumber() == "1")) / 1e6 - OY
    f5hi = min((p.GetPosition().y for p in fps["F5"].Pads() if p.GetNumber() == "2")) / 1e6 - OY
    f5x = f5a[0]
    j11o, j11i = pad("J11", "1"), pad("J11", "2")
    r62g, r62o = pad("R62", "1"), pad("R62", "2")
    # HEAT_OUT: triac A1 -> left edge -> J11.1 (both layers), R62 via F.Cu
    for L in (F, B):
        track("HEAT_OUT", L, 1.8, [q1, (q1[0], q1[1] + 2.5)])
        track("HEAT_OUT", L, 3.0, [(q1[0], q1[1] + 2.5), (q1[0], j11o[1] - 5.0), (j11o[0], j11o[1] - 2.0), j11o])
    track("HEAT_OUT", F, 0.8, [r62o, (r62o[0], q1[1]), q1])
    # HEAT_L_F: triac A2 -> F5 upper clip (B.Cu only, passes under R62), R61
    track("HEAT_L_F", B, 1.6, [q2, (q2[0] + 3.0, q2[1])])
    track("HEAT_L_F", B, 3.0, [(q2[0] + 3.0, q2[1]), (f5x, q2[1] + 1.5), (f5x, f5hi)])
    track("HEAT_L_F", F, 1.0, [(f5x, f5b[1] if f5b[1] > f5hi else f5hi), pad("R61", "1")])
    # HEAT_L_IN: J11.2 -> F5 lower clip (both layers)
    for L in (F, B):
        track("HEAT_L_IN", L, 3.0, [j11i, (j11i[0], f5lo + 3.0), (f5x, f5lo)])
    # gate and opto
    u4, u6 = pad("U9", "4"), pad("U9", "6")
    track("TRIAC_G", F, 0.6, [q3, (r62g[0], q3[1]), r62g])
    track("TRIAC_G", F, 0.6, [u4, (u4[0], q3[1] - 2.5), (r62g[0], q3[1] - 2.5), (r62g[0], q3[1])])
    r61b = pad("R61", "2")
    track("OPTO_MT2", F, 0.6, [u6, (r61b[0], u6[1] + 1.5), r61b])
    # relay outputs straight down to terminals (F.Cu), COM feeds from below (B.Cu)
    for k, j in (("K1", "J8"), ("K2", "J9"), ("K3", "J10")):
        o, t = pad(k, "3"), pad(j, "1")
        net = short(pin_net[(j, "1")])
        track(net, F, 2.0, [o, (o[0], t[1] - 4.0), t])
        com = pad(k, "1")
        track("AC_L", B, 2.0, [com, (com[0], 84.5)])
    f1lo = max((p.GetPosition().y for p in fps["F1"].Pads() if p.GetNumber() == "1")) / 1e6 - OY
    f1 = [p.GetPosition() for p in fps["F1"].Pads() if p.GetNumber() == "2"]
    f1b = max(f1, key=lambda v: v.y); f1b = (f1b.x / 1e6 - OX, f1b.y / 1e6 - OY)
    rv1, rv2 = pad("RV1", "1"), pad("RV1", "2")
    ps1, ps2 = pad("PS1", "1"), pad("PS1", "2")
    k4c, k4o = pad("K4", "14"), pad("K4", "13")        # 14 = COM (AC_L), 13 = output (AC_AUX)
    xbus = 90.5
    track("AC_L", B, 2.0, [(pad("K1", "1")[0], 84.5), (xbus, 84.5), (xbus, ps1[1]), ps1])
    for q in (f1b, rv1, k4c):
        track("AC_L", B, 2.0, [(q[0], 84.5), q])
    # AC_L_IN: J1.1 straight up to F1 lower clip (F.Cu)
    j1l, j1n, j1pe = pad("J1", "1"), pad("J1", "2"), pad("J1", "3")
    track("AC_L_IN", F, 2.0, [j1l, (j1l[0], f1lo)])
    track("AC_L_IN", F, 2.0, [(j1l[0], f1lo), (pad("F1", "1")[0], f1lo)])
    # AC_N bus on B.Cu
    yb = 101.8
    xs = [pad(j, "2")[0] for j in ("J8", "J9", "J10")] + [j1n[0]]
    track("AC_N", B, 2.0, [(min(xs), yb), (ps2[0], yb), ps2])
    for j in ("J8", "J9", "J10", "J1", "J18"):
        q = pad(j, "2"); track("AC_N", B, 2.0, [q, (q[0], yb)])
    track("AC_N", B, 2.0, [rv2, (rv2[0], yb)])
    # K4 output -> J18.1 (F.Cu), clear of the COM pin
    j18 = pad("J18", "1")
    track("AC_AUX", F, 2.0, [k4o, (k4o[0] + 3.7, k4o[1] + 3.2), (k4o[0] + 3.7, 101.0), (j18[0], 101.0), j18])
    # PE: J1.3 -> H1 (B.Cu, below the terminal pads)
    h1 = fps["H1"].GetPosition(); h1 = (h1.x / 1e6 - OX, h1.y / 1e6 - OY)
    track("PE", B, 1.5, [j1pe, (j1pe[0], 112.6), (h1[0] - 3.9, 112.6), (h1[0] - 2.5, h1[1] + 1.7)])
    # relay coil stubs up into the low-voltage area for the autorouter
    # coil (-) stubs on F.Cu; coil (+12V) pins joined by a B.Cu bus just inside the low-voltage side
    for k, coil, vcc in (("K1", "2", "5"), ("K2", "2", "5"), ("K3", "2", "5"), ("K4", "A2", "A1")):
        q = pad(k, coil); track(short(pin_net[(k, coil)]), F, 0.6, [q, (q[0], 55.2)])
        q = pad(k, vcc); track("+12V", B, 0.8, [q, (q[0], 56.0)])
    xs12 = [pad(k, n)[0] for k, n in (("K1", "5"), ("K2", "5"), ("K3", "5"), ("K4", "A1"))]
    track("+12V", B, 0.8, [(min(xs12), 56.0), (max(xs12), 56.0)])

    # ---- autorouter keep-out over the mains area (removed again by finish_pcb.py)
    ko = pcbnew.ZONE(board)
    ko.SetIsRuleArea(True); ko.SetDoNotAllowTracks(True); ko.SetDoNotAllowVias(True)
    ko.SetDoNotAllowPads(False); ko.SetDoNotAllowFootprints(False); ko.SetDoNotAllowZoneFills(False)
    ko.SetLayerSet(pcbnew.LSET.AllCuMask()); ko.SetZoneName("MAINS_KEEPOUT")
    outline = ko.Outline(); outline.NewOutline()
    for x, y in [(0, 57.4), (8.5, 57.4), (8.5, 50.9), (19.5, 50.9), (19.5, 57.4), (W, 57.4), (W, H), (0, H)]:
        outline.Append(mm(OX + x), mm(OY + y))
    board.Add(ko)

    # ---- GND pour on B.Cu over the low-voltage area (autorouter uses it as a plane)
    add_gnd_zone(board, nets["GND"], pcbnew.B_Cu)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(PCB, board)
    print("placed", len(fps), "footprints ->", PCB)


if __name__ == "__main__":
    main()
