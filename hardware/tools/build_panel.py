"""
Front panel board (E2): outline with the display window, fixed placement, GND pours, DSN for Freerouting;
then (finish) import the routes, pours, silkscreen, fab files and the 1:1 faceplate template.

Run with KiCad's Python:
  /usr/bin/python3 build_panel.py place                  -> board + routing/roaster-panel.dsn
  java -jar freerouting.jar -de routing/roaster-panel.dsn -do routing/roaster-panel.ses -mp 60 -mt 1 --gui.enabled=false
  /usr/bin/python3 build_panel.py finish                 -> routes, pours, fab/, faceplate-template.svg
"""
import os
import shutil
import subprocess
import sys
import zipfile

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from sexpr import parse, find, find_all  # noqa: E402

NAME = "roaster-panel"
PRJ = os.path.join(HERE, "..", NAME)
NET = os.path.join(PRJ, NAME + ".net")
PCB = os.path.join(PRJ, NAME + ".kicad_pcb")
PRO = os.path.join(PRJ, NAME + ".kicad_pro")
DSN = os.path.join(HERE, "routing", NAME + ".dsn")
SES = os.path.join(HERE, "routing", NAME + ".ses")
FAB = os.path.join(PRJ, "fab")
FPDIR = "/usr/share/kicad/footprints"

W, H = 152.4, 114.0           # visible panel 152.4 x 102; the strip below (y > 102) holds the IDC header
FACE_H = 102.0
OX, OY = 100.0, 100.0
mm = pcbnew.FromMM

MOD_X, MOD_Y, MOD_W, MOD_H = 16.0, 6.0, 108.0, 60.88      # display module (LCDwiki MSP4031)
WIN = (MOD_X - 0.4, MOD_Y - 0.4, MOD_X + MOD_W + 0.4, MOD_Y + MOD_H + 0.6)   # window: module + clearance
KY = MOD_Y + MOD_H + 12                                    # knob row
KNOB_X = [MOD_X + 6 + 83.52 / 2 + (k - 1.5) * 26.0 for k in range(4)]
COL_X = (MOD_X + MOD_W + W) / 2
LEFT_X = 7.5
USB = (LEFT_X, KY, 3.8, 9.6)                               # panel-mount USB-C slot: center x, y, w, h

# (ref, x, y, rot, back): x/y = part center (encoders: shaft; buttons: body; LEDs: lens)
FIXED = [("ENC1", KNOB_X[0], KY, 0, False), ("ENC2", KNOB_X[1], KY, 0, False),
         ("ENC3", KNOB_X[2], KY, 0, False), ("ENC4", KNOB_X[3], KY, 0, False),
         ("SW1", COL_X, 20, 0, False), ("SW2", COL_X, 46, 0, False), ("SW3", COL_X, KY, 0, False),
         ("D1", LEFT_X, 12, 90, False), ("D2", LEFT_X, 30, 90, False),
         ("J1", W / 2, 108.5, 90, True),
         ("R1", LEFT_X, 19, 90, True), ("R2", LEFT_X, 37, 90, True), ("C7", LEFT_X, 46, 90, True),
         ("H1", 3.5, 3.5, 0, False), ("H2", W - 3.5, 3.5, 0, False),
         ("H3", 3.5, H - 3.5, 0, False), ("H4", W - 3.5, H - 3.5, 0, False)]
CAP_AT = {"PNL0": 1, "PNL1": 1, "PNL3": 2, "PNL4": 2, "PNL6": 3, "PNL7": 3}   # filter cap -> knob index


def P(x, y):
    return pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))


def xy(v):
    return (v.x / 1e6 - OX, v.y / 1e6 - OY)


def load_netlist():
    tree = parse(open(NET).read())
    comps, pin_net = {}, {}
    for c in find_all(find(tree, "components"), "comp"):
        sp = find(c, "sheetpath")
        comps[find(c, "ref")[1]] = dict(value=find(c, "value")[1], fp=find(c, "footprint")[1],
                                        path=find(sp, "tstamps")[1] + find(c, "tstamps")[1],
                                        sheetname=find(sp, "names")[1])
    for n in find_all(find(tree, "nets"), "net"):
        for node in find_all(n, "node"):
            pin_net[(find(node, "ref")[1], find(node, "pin")[1])] = find(n, "name")[1]
    return comps, pin_net


def anchor(fp):
    """The point that should land on the FIXED coordinate."""
    ref = fp.GetReference()
    pads = list(fp.Pads())
    if ref.startswith("ENC"):
        mp = [p for p in pads if p.GetNumber() == "MP"]
        a, b = mp[0].GetPosition(), mp[1].GetPosition()
        return pcbnew.VECTOR2I((a.x + b.x) // 2, (a.y + b.y) // 2)
    if ref.startswith(("SW", "D", "R", "C")):
        xs = [p.GetPosition().x for p in pads]
        ys = [p.GetPosition().y for p in pads]
        return pcbnew.VECTOR2I((min(xs) + max(xs)) // 2, (min(ys) + max(ys)) // 2)
    bb = fp.GetCourtyard(pcbnew.F_CrtYd if not fp.IsFlipped() else pcbnew.B_CrtYd)
    return bb.BBox().GetCenter() if bb.OutlineCount() else fp.GetPosition()


def place(fp, x, y, rot, back):
    if back and not fp.IsFlipped():
        fp.Flip(fp.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
    fp.SetOrientationDegrees(rot)
    fp.SetPosition(P(0, 0))
    a = anchor(fp)
    fp.SetPosition(pcbnew.VECTOR2I(mm(OX + x) - (a.x - mm(OX)), mm(OY + y) - (a.y - mm(OY))))


def edge_rect(board, x1, y1, x2, y2, r=0.0, layer=pcbnew.Edge_Cuts, width=0.1):
    def seg(a, b):
        s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(P(*a)); s.SetEnd(P(*b)); s.SetLayer(layer); s.SetWidth(mm(width)); board.Add(s)

    def arc(c, start):
        s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_ARC)
        s.SetCenter(P(*c)); s.SetStart(P(*start)); s.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(90, pcbnew.DEGREES_T))
        s.SetLayer(layer); s.SetWidth(mm(width)); board.Add(s)
    if r <= 0:
        for a, b in (((x1, y1), (x2, y1)), ((x2, y1), (x2, y2)), ((x2, y2), (x1, y2)), ((x1, y2), (x1, y1))):
            seg(a, b)
        return
    seg((x1 + r, y1), (x2 - r, y1)); seg((x2, y1 + r), (x2, y2 - r)); seg((x2 - r, y2), (x1 + r, y2)); seg((x1, y2 - r), (x1, y1 + r))
    arc((x1 + r, y1 + r), (x1, y1 + r)); arc((x2 - r, y1 + r), (x2 - r, y1)); arc((x2 - r, y2 - r), (x2, y2 - r)); arc((x1 + r, y2 - r), (x1 + r, y2))


def circle(board, x, y, d, layer, width=0.15):
    s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_CIRCLE)
    s.SetCenter(P(x, y)); s.SetEnd(P(x + d / 2, y)); s.SetLayer(layer); s.SetWidth(mm(width)); board.Add(s)


def keepout(board, x1, y1, x2, y2):
    """No tracks, vias or pour near a cut-out (both layers)."""
    z = pcbnew.ZONE(board)
    z.SetIsRuleArea(True)
    z.SetDoNotAllowTracks(True); z.SetDoNotAllowVias(True); z.SetDoNotAllowZoneFills(True)
    z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
    ls = pcbnew.LSET(); ls.AddLayer(pcbnew.F_Cu); ls.AddLayer(pcbnew.B_Cu); z.SetLayerSet(ls)
    o = z.Outline(); o.NewOutline()
    for x, y in ((x1, y1), (x2, y1), (x2, y2), (x1, y2)):
        o.Append(mm(OX + x), mm(OY + y))
    board.Add(z)


def sync_fields(board):
    tree = parse(open(NET).read())
    for c in find_all(find(tree, "components"), "comp"):
        fp = board.FindFootprintByReference(find(c, "ref")[1])
        if fp is None:
            continue
        desc = find(c, "description")
        if desc:
            fp.SetField("Description", desc[1])
        flds = find(c, "fields")
        for f in find_all(flds, "field") if flds else []:
            name = find(f, "name")[1] if find(f, "name") else f[1][1]
            if name in ("MPN", "Manufacturer"):
                fp.SetField(name, f[-1] if isinstance(f[-1], str) else "")
                fld = fp.GetField(name)
                if fld:
                    fld.SetVisible(False)


def gnd_zone(board, net, layer):
    z = pcbnew.ZONE(board)
    z.SetNet(net); z.SetLayer(layer); z.SetZoneName("GND_" + board.GetLayerName(layer))
    z.SetLocalClearance(mm(0.3)); z.SetMinThickness(mm(0.25))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)
    z.SetThermalReliefGap(mm(0.4)); z.SetThermalReliefSpokeWidth(mm(0.5))
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    o = z.Outline(); o.NewOutline()
    for x, y in [(0.4, 0.4), (W - 0.4, 0.4), (W - 0.4, H - 0.4), (0.4, H - 0.4)]:
        o.Append(mm(OX + x), mm(OY + y))
    board.Add(z)


def write_rules():
    import json
    pro = json.load(open(PRO)) if os.path.exists(PRO) else {}
    base = {"bus_width": 12, "diff_pair_gap": 0.25, "diff_pair_via_gap": 0.25, "diff_pair_width": 0.2,
            "line_style": 0, "microvia_diameter": 0.3, "microvia_drill": 0.1, "pcb_color": "rgba(0, 0, 0, 0.000)",
            "schematic_color": "rgba(0, 0, 0, 0.000)", "tuning_profile": "", "wire_width": 6}
    pro["net_settings"] = {
        "classes": [dict(base, name="Default", track_width=0.3, clearance=0.25, via_diameter=0.8, via_drill=0.4,
                         priority=2147483647),
                    dict(base, name="Power", track_width=0.5, clearance=0.25, via_diameter=0.8, via_drill=0.4, priority=0)],
        "meta": {"version": 5}, "net_colors": None, "netclass_assignments": None,
        "netclass_patterns": [{"netclass": "Power", "pattern": p} for p in ("GND", "+3V3")]}
    ds = pro.setdefault("board", {}).setdefault("design_settings", {})
    ds["rules"] = {"min_clearance": 0.2, "min_track_width": 0.2, "min_via_diameter": 0.6,
                   "min_through_hole_diameter": 0.3, "min_hole_to_hole": 0.25, "min_hole_clearance": 0.2,
                   "min_copper_edge_clearance": 0.3, "min_via_annular_width": 0.13, "min_silk_clearance": 0.0,
                   "min_text_height": 0.8, "min_text_thickness": 0.12, "max_error": 0.005,
                   "allow_blind_buried_vias": False, "allow_microvias": False, "min_connection": 0.0,
                   "min_groove_width": 0.0, "min_resolved_spokes": 2, "solder_mask_to_copper_clearance": 0.0,
                   "use_height_for_length_calcs": True, "min_microvia_diameter": 0.2, "min_microvia_drill": 0.1,
                   "min_via_annulus": 0.13}
    sev = ds.setdefault("rule_severities", {})
    sev.update({"silk_overlap": "ignore", "silk_over_copper": "ignore", "silk_edge_clearance": "ignore",
                "text_height": "ignore", "lib_footprint_issues": "ignore", "lib_footprint_mismatch": "ignore",
                "courtyards_overlap": "warning", "footprint_type_mismatch": "ignore", "starved_thermal": "warning"})
    json.dump(pro, open(PRO, "w"), indent=2)


def do_place():
    write_rules()
    comps, pin_net = load_netlist()
    board = pcbnew.NewBoard(PCB)
    board.SetCopperLayerCount(2)
    nets = {}
    for name in sorted(set(pin_net.values())):
        ni = pcbnew.NETINFO_ITEM(board, name); board.Add(ni); nets[name] = ni
    fps = {}
    for ref, c in sorted(comps.items()):
        if ref.startswith("#"):
            continue
        lib, nm = c["fp"].split(":", 1)
        fp = pcbnew.FootprintLoad(os.path.join(FPDIR, lib + ".pretty"), nm)
        fp.SetReference(ref); fp.SetValue(c["value"]); fp.SetFPIDAsString(c["fp"])
        fp.SetPath(pcbnew.KIID_PATH(c["path"])); fp.SetSheetname(c["sheetname"])
        board.Add(fp); fps[ref] = fp
        for pad in fp.Pads():
            n = pin_net.get((ref, pad.GetNumber()))
            if n:
                pad.SetNet(nets[n])
        fp.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.9), mm(0.9)))
        fp.Reference().SetTextThickness(mm(0.13))
    for ref, x, y, rot, back in FIXED:
        place(fps[ref], x, y, rot, back)
    # knob A/B filter caps: back side, just below each knob
    slot = {}
    for ref in sorted(r for r in fps if r.startswith("C") and r != "C7"):
        net = fps[ref].FindPadByNumber("1").GetNetname().rsplit("/", 1)[-1]
        k = CAP_AT[net]
        i = slot.get(k, 0); slot[k] = i + 1
        place(fps[ref], KNOB_X[k] - 3 + 6 * i, KY + 13, 0, True)

    edge_rect(board, 0, 0, W, H, r=3.0)
    edge_rect(board, *WIN, r=1.0)                       # display window
    ux, uy, uw, uh = USB
    edge_rect(board, ux - uw / 2, uy - uh / 2, ux + uw / 2, uy + uh / 2, r=uw / 2 - 0.01)   # USB-C slot
    keepout(board, WIN[0] - 0.7, WIN[1] - 0.7, WIN[2] + 0.7, WIN[3] + 0.7)
    keepout(board, ux - uw / 2 - 0.7, uy - uh / 2 - 0.7, ux + uw / 2 + 0.7, uy + uh / 2 + 0.7)
    gnd_zone(board, nets["GND"], pcbnew.B_Cu)
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(PCB, board)
    os.makedirs(os.path.dirname(DSN), exist_ok=True)
    pcbnew.ExportSpecctraDSN(board, DSN)
    print("placed", len(fps), "->", PCB, "| DSN:", DSN)


def text(board, s, x, y, size, layer=pcbnew.F_SilkS, bold=False):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s); t.SetPosition(P(x, y)); t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size))); t.SetTextThickness(mm(size * (0.2 if bold else 0.14)))
    if layer in (pcbnew.B_SilkS,):
        t.SetMirrored(True)
    board.Add(t)


def faceplate(board):
    """User.Drawings: 1:1 cut-outs for the roaster's faceplate (exported to faceplate-template.svg)."""
    L = pcbnew.Dwgs_User
    edge_rect(board, 0, 0, W, FACE_H, r=3.0, layer=L, width=0.2)
    edge_rect(board, MOD_X + 6, MOD_Y + (MOD_H - 55.68) / 2, MOD_X + 6 + 83.52, MOD_Y + (MOD_H + 55.68) / 2, r=1.0,
              layer=L, width=0.2)                          # glass active area (verify the offset on your module)
    for x in KNOB_X:
        circle(board, x, KY, 7.5, L, 0.2)                  # EC11 bushing M7
    for y in (20, 46, KY):
        circle(board, COL_X, y, 13.0, L, 0.2)              # 12 mm button caps
    for y in (12, 30):
        circle(board, LEFT_X, y, 5.3, L, 0.2)              # 5 mm LEDs
    ux, uy, uw, uh = USB
    edge_rect(board, ux - uw / 2, uy - uh / 2, ux + uw / 2, uy + uh / 2, r=uw / 2 - 0.01, layer=L, width=0.2)
    for x, y in ((3.5, 3.5), (W - 3.5, 3.5)):
        circle(board, x, y, 3.2, L, 0.2)


def do_finish():
    board = pcbnew.LoadBoard(PCB)
    if not pcbnew.ImportSpecctraSES(board, SES):
        raise SystemExit("SES import failed")
    pcbnew.SaveBoard(PCB, board)
    board = pcbnew.LoadBoard(PCB)
    gnd_zone(board, board.FindNet("GND"), pcbnew.F_Cu)
    # labels on the front silkscreen (the panel can double as a faceplate)
    for x, lab in zip(KNOB_X, ("HEAT", "AIR", "DRUM", "MORE")):
        text(board, lab, x, KY - 9.5, 2.0, bold=True)
    for y, lab in ((20, "START"), (46, "MARK"), (KY, "STOP")):
        text(board, lab, COL_X, y + 9.5, 2.0, bold=True)
    text(board, "HEAT", LEFT_X, 17.5, 1.0); text(board, "ALARM", LEFT_X, 35.5, 1.0)
    text(board, "USB-C", LEFT_X, KY + 7.5, 1.0)
    text(board, "ROASTER FRONT PANEL E2  rev P1", W / 2, 104.5, 1.2, pcbnew.B_SilkS)
    text(board, "J1 -> LITE J16 (pin 1 to pin 1)", W / 2, 112.0, 1.0, pcbnew.B_SilkS)
    text(board, "JLCJLCJLCJLC", 30, 110.5, 1.0, pcbnew.B_SilkS)
    faceplate(board)
    sync_fields(board)
    ds = board.GetDesignSettings()
    ds.SetAuxOrigin(P(0, H)); ds.SetGridOrigin(P(0, H))
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(PCB, board)
    fab()
    print("finished:", PCB)


def run(*a):
    subprocess.run(["kicad-cli", *a], check=True, stdout=subprocess.DEVNULL)


def fab():
    shutil.rmtree(FAB, ignore_errors=True)
    ger = os.path.join(FAB, "gerbers")
    os.makedirs(ger)
    run("pcb", "export", "gerbers", "--layers", "F.Cu,B.Cu,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts",
        "--subtract-soldermask", "--use-drill-file-origin", "-o", ger + "/", PCB)
    run("pcb", "export", "drill", "--format", "excellon", "--excellon-units", "mm", "--drill-origin", "plot",
        "--excellon-separate-th", "-o", ger + "/", PCB)
    with zipfile.ZipFile(os.path.join(FAB, NAME + "-gerbers.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(ger)):
            z.write(os.path.join(ger, f), f)
    run("pcb", "export", "svg", "--layers", "User.Drawings", "--mode-single", "--fit-page-to-board",
        "--exclude-drawing-sheet", "--black-and-white", "--drill-shape-opt", "0",
        "-o", os.path.join(PRJ, "faceplate-template.svg"), PCB)


if __name__ == "__main__":
    {"place": do_place, "finish": do_finish}[sys.argv[1] if len(sys.argv) > 1 else "place"]()
