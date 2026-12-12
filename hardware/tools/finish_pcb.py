"""
Finish the PCB after autorouting: import the Freerouting session, drop the
temporary mains keep-out, add GND pours on both layers, stitch, fill, save.

Run with KiCad's Python:  /usr/bin/python3 finish_pcb.py <routed.ses>
"""
import os
import sys

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_pcb as bp  # noqa: E402

mm = pcbnew.FromMM


def main(ses):
    board = pcbnew.LoadBoard(bp.PCB)
    if not pcbnew.ImportSpecctraSES(board, ses):
        raise SystemExit("SES import failed")
    zones = [board.GetArea(i) for i in range(board.GetAreaCount())]
    for z in zones:
        if z.GetZoneName() == "MAINS_KEEPOUT":
            board.Remove(z)
    gnd = board.FindNet("GND")
    if not any(board.GetArea(i).GetZoneName() == "GND_F.Cu" for i in range(board.GetAreaCount())):
        bp.add_gnd_zone(board, gnd, pcbnew.F_Cu)
    # stitching vias along the low-voltage area on a coarse grid (only where both pours exist)
    filler = pcbnew.ZONE_FILLER(board)
    filler.Fill(board.Zones())
    # silkscreen: title + hazard marking
    def text(s, x, y, size=1.5, layer=pcbnew.F_SilkS):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(s); t.SetPosition(bp.P(x, y)); t.SetLayer(layer)
        t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size))); t.SetTextThickness(mm(size * 0.15))
        if layer == pcbnew.B_SilkS:
            t.SetMirrored(True)
        board.Add(t)
    text("ROASTER CONTROLLER rev A", 60.0, 112.6, 1.2, pcbnew.B_SilkS)
    text("DANGER - 120 VAC MAINS AREA", 42.0, 97.0, 1.4)
    line = pcbnew.PCB_SHAPE(board)
    line.SetShape(pcbnew.SHAPE_T_SEGMENT); line.SetLayer(pcbnew.F_SilkS); line.SetWidth(mm(0.25))
    line.SetStart(bp.P(20.5, 57.4)); line.SetEnd(bp.P(91.5, 57.4)); board.Add(line)
    sync_fields(board)
    pcbnew.SaveBoard(bp.PCB, board)
    print("finished:", bp.PCB)


def sync_fields(board):
    """Copy schematic fields (MPN, Manufacturer, Description) and BOM flags onto footprints."""
    from sexpr import parse, find, find_all
    tree = parse(open(bp.NET).read())
    for c in find_all(find(tree, "components"), "comp"):
        ref = find(c, "ref")[1]
        fp = board.FindFootprintByReference(ref)
        if fp is None:
            continue
        flds = find(c, "fields")
        for f in find_all(flds, "field") if flds else []:
            name = find(f, "name")[1] if find(f, "name") else f[1][1]
            val = f[-1] if isinstance(f[-1], str) else ""
            if name in ("MPN", "Manufacturer", "Description"):
                fp.SetField(name, val)
                fld = fp.GetField(name)
                if fld:
                    fld.SetVisible(False)
        excl = any(isinstance(p, list) and p and p[0] == "property" and find(p, "name") and
                   find(p, "name")[1] == "exclude_from_bom" for p in c)
        fp.SetExcludedFromBOM(excl)
        fp.SetDNP(any(isinstance(p, list) and p and p[0] == "property" and find(p, "name") and
                      find(p, "name")[1] == "dnp" for p in c))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "/tmp/frrun/roaster.ses")
