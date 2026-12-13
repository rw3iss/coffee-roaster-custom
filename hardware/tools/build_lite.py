"""
Build the LITE PCB from its netlist: outline, net classes, placement, GND plane,
then export a Specctra DSN for Freerouting.

Run with KiCad's Python:  /usr/bin/python3 build_lite.py
Then: Freerouting -> finish_lite.py <ses> -> fab_lite.py
"""
import json
import math
import os
import sys

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from sexpr import parse, find, find_all  # noqa: E402

NAME = "roaster-lite"
PRJ = os.path.join(HERE, "..", NAME)
NET = os.path.join(PRJ, NAME + ".net")
PCB = os.path.join(PRJ, NAME + ".kicad_pcb")
PRO = os.path.join(PRJ, NAME + ".kicad_pro")
DSN = os.path.join(HERE, "routing", NAME + ".dsn")
FPDIR = "/usr/share/kicad/footprints"

W, H = 100.0, 90.0            # under 100 x 100 mm: lowest JLCPCB price tier
OX, OY = 100.0, 100.0
mm = pcbnew.FromMM


def P(x, y):
    return pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))


def xy(v):
    return (v.x / 1e6 - OX, v.y / 1e6 - OY)


# ----------------------------------------------------------------- netlist
tree = parse(open(NET).read())
comps = {}
for c in find_all(find(tree, "components"), "comp"):
    ref = find(c, "ref")[1]
    sp = find(c, "sheetpath")
    comps[ref] = dict(value=find(c, "value")[1], fp=find(c, "footprint")[1],
                      path=find(sp, "tstamps")[1] + find(c, "tstamps")[1], sheetname=find(sp, "names")[1])
pin_net = {}
for n in find_all(find(tree, "nets"), "net"):
    for node in find_all(n, "node"):
        pin_net[(find(node, "ref")[1], find(node, "pin")[1])] = find(n, "name")[1]


def short(net):
    return net.rsplit("/", 1)[-1]


# ----------------------------------------------------------------- rules
CLASSES = [("Default", 0.25, 0.2, 0.6, 0.3), ("Power", 0.5, 0.2, 0.8, 0.4)]
PATTERNS = [("Power", p) for p in ("GND", "+12V", "+5V", "+3V3", "VBUS", "*/+12V_IN", "*/+5V_BUCK", "*/BUCK_SW",
                                   "*/EXH_N", "*/COOL_N", "*/LIGHT_N", "*/SPK_P", "*/SPK_N", "*/HEAT_ILK",
                                   "*/CONV_N", "*/DRUMDC_N", "*/STIR_N")]
DRU = """(version 1)
(rule "neckdown"
  (condition "A.Type == 'Track'")
  (constraint track_width (min 0.15mm)))
"""


def write_rules():
    pro = json.load(open(PRO)) if os.path.exists(PRO) else {}
    base = {"bus_width": 12, "diff_pair_gap": 0.25, "diff_pair_via_gap": 0.25, "diff_pair_width": 0.2,
            "line_style": 0, "microvia_diameter": 0.3, "microvia_drill": 0.1,
            "pcb_color": "rgba(0, 0, 0, 0.000)", "schematic_color": "rgba(0, 0, 0, 0.000)",
            "tuning_profile": "", "wire_width": 6}
    pro["net_settings"] = {
        "classes": [dict(base, name=n, track_width=tw, clearance=cl, via_diameter=vd, via_drill=vdr,
                         priority=2147483647 if n == "Default" else i)
                    for i, (n, tw, cl, vd, vdr) in enumerate(CLASSES)],
        "meta": {"version": 5}, "net_colors": None, "netclass_assignments": None,
        "netclass_patterns": [{"netclass": c, "pattern": p} for c, p in PATTERNS]}
    ds = pro.setdefault("board", {}).setdefault("design_settings", {})
    # JLCPCB standard 2-layer capabilities: 0.127 mm track/space, 0.3 mm min drill (0.2 mm costs extra)
    ds["rules"] = {"min_clearance": 0.15, "min_track_width": 0.15, "min_via_diameter": 0.6,
                   "min_through_hole_diameter": 0.3, "min_hole_to_hole": 0.25, "min_hole_clearance": 0.15,
                   "min_copper_edge_clearance": 0.3, "min_via_annular_width": 0.13, "min_silk_clearance": 0.0,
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
    open(os.path.join(PRJ, NAME + ".kicad_dru"), "w").write(DRU)


# ----------------------------------------------------------------- placement plan
# (ref, x, y, rot): x/y = courtyard center in board mm (origin top-left)
FIXED = [
    ("J3", 29.5, None, 180),                            # USB-C on the top edge
    ("SW1", 42.5, 12.0, 0), ("SW2", 42.5, 20.0, 0),
    # left edge: front panel + display headers
    ("J16", 5.2, 40.0, 0), ("J15", 13.6, 40.0, 0),
    # right edge: thermocouples, CT, chaff, optional DC outputs
    ("J5", W - 4.3, 12.5, 90), ("J6", W - 4.3, 22.5, 90), ("J18", W - 4.3, 32.5, 90),
    ("J8", W - 3.6, 41.5, 90), ("J17", W - 3.6, 50.0, 90),
    ("J19", W - 3.6, 58.5, 90), ("J20", W - 3.6, 67.0, 90), ("J21", W - 3.6, 75.5, 90),
    # bottom edge, left -> right: power in, SSR, relay headers, fans/light
    ("J2", 7.6, H - 6.0, 0), ("J1", 21.5, H - 4.8, 0), ("J11", 35.5, H - 4.6, 0),
    ("J9", 49.8, H - 3.0, 90), ("J10", 62.6, H - 3.0, 90),
    ("J12", 71.8, H - 3.4, 0), ("J13", 80.2, H - 3.4, 0), ("J14", 88.6, H - 3.4, 0),
    ("J22", W - 17.0, 63.0, 0), ("C1", 47.5, H - 10.2, 0),
    ("J7", 75.0, 31.0, 90), ("U7", W - 17.0, 55.0, 0),
    ("H1", 3.5, 3.5, 0), ("H2", W - 3.6, 3.6, 0), ("H3", 3.6, H - 15.4, 0), ("H4", W - 3.5, H - 3.5, 0),
    # ICs
    ("U4", W - 15.0, 13.0, 0), ("U6", W - 13.5, 32.5, 0), ("U5", 27.0, 42.0, 0),
    ("U1", 22.0, H - 18.0, 0), ("L1", 30.0, H - 18.0, 0), ("U2", 39.5, H - 19.0, 0),
]
RAILS = {"GND", "+3V3", "+5V", "+12V", "VBUS"}
HINTS = {"C11": ("U3", "2"), "C12": ("U3", "2"), "C15": ("U4", "8"), "C21": ("U5", "24"),
         "C2": ("U1", "3"), "C3": ("U1", "3"), "C7": ("U2", "3"), "C8": ("U2", "3"), "C9": ("U2", "2"),
         "C10": ("U2", "2"), "C14": ("J3", "A4"), "C26": ("U7", "7"), "C27": ("U7", "7"), "C24": ("U6", "8"), "C20": ("J15", "1"), "R1": ("U2", "2")}
BOX = (0.6, 0.6, W - 0.6, H - 0.6)
GAP = 0.4


def load_fp(fpid):
    lib, name = fpid.split(":", 1)
    return pcbnew.FootprintLoad(os.path.join(FPDIR, lib + ".pretty"), name)


def crt_box(fp):
    c = fp.GetCourtyard(pcbnew.F_CrtYd)
    return c.BBox() if c.OutlineCount() else fp.GetBoundingBox(False)


def place_center(fp, x, y, rot):
    fp.SetOrientationDegrees(rot)
    fp.SetPosition(P(0, 0))
    c = crt_box(fp).GetCenter()
    fp.SetPosition(pcbnew.VECTOR2I(mm(OX + x) - (c.x - mm(OX)), mm(OY + y) - (c.y - mm(OY))))


def rect(fp):
    bb = crt_box(fp)
    return (bb.GetLeft() / 1e6 - OX, bb.GetTop() / 1e6 - OY, bb.GetRight() / 1e6 - OX, bb.GetBottom() / 1e6 - OY)


def overlap(a, b, g=0.0):
    return not (a[2] + g <= b[0] or b[2] + g <= a[0] or a[3] + g <= b[1] or b[3] + g <= a[1])


def place_small(fps, placed, keepouts):
    """Greedy connectivity-driven placement of the remaining small parts."""
    obst = [rect(fps[r]) for r in placed] + keepouts
    todo = [r for r in fps if r not in placed]

    def targets(ref):
        res = {}
        for p in fps[ref].Pads():
            n = p.GetNetname()
            if not n or short(n) in RAILS or n.startswith("unconnected"):
                continue
            pts = [xy(p2.GetPosition()) for r2 in placed for p2 in fps[r2].Pads() if p2.GetNetname() == n]
            if pts:
                res[p.GetNumber()] = pts
        if not res and ref in HINTS:
            r2, num = HINTS[ref]
            q = xy(fps[r2].FindPadByNumber(num).GetPosition())
            res = {p.GetNumber(): [q] for p in fps[ref].Pads()}
        return res

    while todo:
        ref = max(todo, key=lambda r: sum(len(v) for v in targets(r).values()))
        fp, tg = fps[ref], targets(ref)
        if tg:
            allp = [q for v in tg.values() for q in v]
            tx, ty = sum(q[0] for q in allp) / len(allp), sum(q[1] for q in allp) / len(allp)
        else:
            tx, ty = W / 2, H / 2
        best = None
        for rot in (0, 90, 180, 270):
            fp.SetOrientationDegrees(rot); fp.SetPosition(P(0, 0))
            bb = crt_box(fp)
            w, h = bb.GetWidth() / 1e6, bb.GetHeight() / 1e6
            found = None
            for ring in range(0, 200):
                s = 0.5
                cands = [(0, 0)] if ring == 0 else \
                    [(dx * s, dy * s) for dx in range(-ring, ring + 1) for dy in (-ring, ring)] + \
                    [(dx * s, dy * s) for dy in range(-ring + 1, ring) for dx in (-ring, ring)]
                cands.sort(key=lambda c: c[0] ** 2 + c[1] ** 2)
                for dx, dy in cands:
                    cx, cy = tx + dx, ty + dy
                    rc = (cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2)
                    if rc[0] < BOX[0] or rc[1] < BOX[1] or rc[2] > BOX[2] or rc[3] > BOX[3]:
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
            cost = sum(min(math.hypot(xy(p.GetPosition())[0] - q[0], xy(p.GetPosition())[1] - q[1]) for q in tg[p.GetNumber()])
                       for p in fp.Pads() if p.GetNumber() in tg)
            cost += 0.3 * math.hypot(found[0] - tx, found[1] - ty)
            if best is None or cost < best[0]:
                best = (cost, found, rot)
        if best is None:
            print("COULD NOT PLACE", ref)
        else:
            place_center(fp, best[1][0], best[1][1], best[2])
            obst.append(rect(fp))
            placed.add(ref)
        todo.remove(ref)


def add_gnd_zone(board, net, layer):
    z = pcbnew.ZONE(board)
    z.SetNet(net); z.SetLayer(layer); z.SetZoneName("GND_" + board.GetLayerName(layer))
    z.SetLocalClearance(mm(0.25)); z.SetMinThickness(mm(0.2))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)   # SMD pads solid, THT pads with spokes
    z.SetThermalReliefGap(mm(0.3)); z.SetThermalReliefSpokeWidth(mm(0.4))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    o = z.Outline(); o.NewOutline()
    for x, y in [(0.3, 0.3), (W - 0.3, 0.3), (W - 0.3, H - 0.3), (0.3, H - 0.3)]:
        o.Append(mm(OX + x), mm(OY + y))
    board.Add(z)
    return z


def outline(board):
    r = 2.0

    def seg(a, b):
        s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(P(*a)); s.SetEnd(P(*b)); s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); board.Add(s)

    def arc(c, start):
        s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_ARC)
        s.SetCenter(P(*c)); s.SetStart(P(*start)); s.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(90, pcbnew.DEGREES_T))
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); board.Add(s)
    seg((r, 0), (W - r, 0)); seg((W, r), (W, H - r)); seg((W - r, H), (r, H)); seg((0, H - r), (0, r))
    arc((r, r), (0, r)); arc((W - r, r), (W - r, 0)); arc((W - r, H - r), (W, H - r)); arc((r, H - r), (r, H))


def main():
    write_rules()
    board = pcbnew.NewBoard(PCB)
    board.SetCopperLayerCount(2)
    nets = {}
    for name in sorted(set(pin_net.values())):
        ni = pcbnew.NETINFO_ITEM(board, name); board.Add(ni); nets[name] = ni
    fps = {}
    for ref, c in sorted(comps.items()):
        if ref.startswith("#"):
            continue
        fp = load_fp(c["fp"])
        fp.SetReference(ref); fp.SetValue(c["value"]); fp.SetFPIDAsString(c["fp"])
        fp.SetPath(pcbnew.KIID_PATH(c["path"])); fp.SetSheetname(c["sheetname"])
        board.Add(fp); fps[ref] = fp
        for pad in fp.Pads():
            n = pin_net.get((ref, pad.GetNumber()))
            if n:
                pad.SetNet(nets[n])
        fp.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.8), mm(0.8)))
        fp.Reference().SetTextThickness(mm(0.12))

    # JLCPCB 2-layer minimum drill is 0.3 mm: open the module's 0.2 mm thermal vias to 0.3 mm
    for p in fps["U3"].Pads():
        if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH and p.GetDrillSize().x < mm(0.3):
            p.SetDrillSize(pcbnew.VECTOR2I(mm(0.3), mm(0.3)))
    u3 = fps["U3"]; u3.SetOrientationDegrees(0); u3.SetPosition(P(60.0, 12.75))   # antenna on the top edge
    for ref, x, y, rot in FIXED:
        if ref == "J3":
            fps[ref].SetOrientationDegrees(180); fps[ref].SetPosition(P(x, 3.1))   # "PCB edge" line on the edge
            continue
        place_center(fps[ref], x, y, rot)
    placed = {r for r, *_ in FIXED} | {"U3"}
    # keep small parts out of the antenna area and from under the display/panel ribbon plugs
    keepouts = [(49.0, 0.0, 71.0, 7.5)]
    place_small(fps, placed, keepouts)
    outline(board)

    # tie the ESP32 exposed pad to its GND pins 1 and 40 on F.Cu (locked), so the pad never ends up isolated
    def pad_xy(ref, num):
        return xy(max(fps[ref].Pads(), key=lambda p: (p.GetNumber() == num, p.GetSize().x)).GetPosition())
    ep, g1, g40 = pad_xy("U3", "41"), pad_xy("U3", "1"), pad_xy("U3", "40")
    for a, b in ((ep, (ep[0], g1[1])), ((ep[0], g1[1]), g1), ((ep[0], g1[1]), g40)):
        t = pcbnew.PCB_TRACK(board); t.SetStart(P(*a)); t.SetEnd(P(*b)); t.SetWidth(mm(0.5))
        t.SetLayer(pcbnew.F_Cu); t.SetNet(nets["GND"]); t.SetLocked(True); board.Add(t)

    add_gnd_zone(board, nets["GND"], pcbnew.B_Cu)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(PCB, board)
    os.makedirs(os.path.dirname(DSN), exist_ok=True)
    pcbnew.ExportSpecctraDSN(board, DSN)
    print("placed", len(placed), "of", len(fps), "->", PCB, "| DSN:", DSN)


if __name__ == "__main__":
    main()
