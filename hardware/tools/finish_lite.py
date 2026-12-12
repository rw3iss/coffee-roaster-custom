"""
Finish the LITE PCB after autorouting: import the Freerouting session, add the
F.Cu GND pour, silkscreen, copy schematic fields (MPN, LCSC, ...) onto the
footprints, set the fab origin, fill zones.

Run with KiCad's Python:  /usr/bin/python3 finish_lite.py [routing/roaster-lite.ses]
"""
import os
import sys

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_lite as bl  # noqa: E402
from sexpr import parse, find, find_all  # noqa: E402

mm = pcbnew.FromMM
FIELDS = ("MPN", "Manufacturer", "Description", "LCSC")


def sync_fields(board):
    tree = parse(open(bl.NET).read())
    for c in find_all(find(tree, "components"), "comp"):
        fp = board.FindFootprintByReference(find(c, "ref")[1])
        if fp is None:
            continue
        flds = find(c, "fields")
        for f in find_all(flds, "field") if flds else []:
            name = find(f, "name")[1] if find(f, "name") else f[1][1]
            val = f[-1] if isinstance(f[-1], str) else ""
            if name in FIELDS:
                fp.SetField(name, val)
                fld = fp.GetField(name)
                if fld:
                    fld.SetVisible(False)

        def flag(n):
            return any(isinstance(p, list) and p and p[0] == "property" and find(p, "name") and
                       find(p, "name")[1] == n for p in c)
        fp.SetExcludedFromBOM(flag("exclude_from_bom"))
        fp.SetDNP(flag("dnp"))


def stitch(board, pitch=4.0, d=0.6, drill=0.3):
    """GND stitching vias wherever both GND pours have room, so the two planes act as one."""
    gnd = board.FindNet("GND")
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    zf = [board.GetArea(i) for i in range(board.GetAreaCount()) if board.GetArea(i).GetNetname() == "GND"]
    polys = [z.GetFilledPolysList(z.GetLayer()) for z in zf]
    holes = [p.GetPosition() for fp in board.GetFootprints() for p in fp.Pads()] + \
            [t.GetPosition() for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T]
    r = d / 2 + 0.35
    n = 0
    y = 2.0
    while y < bl.H - 1.5:
        x = 2.0
        while x < bl.W - 1.5:
            pts = [bl.P(x + dx, y + dy) for dx, dy in ((0, 0), (r, 0), (-r, 0), (0, r), (0, -r),
                                                         (r * .7, r * .7), (-r * .7, r * .7), (r * .7, -r * .7), (-r * .7, -r * .7))]
            c = bl.P(x, y)
            if all((h.x - c.x) ** 2 + (h.y - c.y) ** 2 > mm(1.6) ** 2 for h in holes) and all(all(pl.Contains(pcbnew.VECTOR2I(p)) for p in pts) for pl in polys):
                v = pcbnew.PCB_VIA(board); v.SetPosition(bl.P(x, y)); v.SetWidth(mm(d)); v.SetDrill(mm(drill))
                v.SetNet(gnd); board.Add(v); n += 1
            x += pitch
        y += pitch
    # make sure every pour island has at least one via to the other layer
    vias = [t.GetPosition() for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T and t.GetNetname() == "GND"]
    for li, pl in enumerate(polys):
        other = polys[1 - li]
        for k in range(pl.OutlineCount()):
            ol = pl.Outline(k)
            if any(ol.PointInside(v) for v in vias):
                continue
            bb = ol.BBox()
            done = False
            yy = bb.GetTop() + mm(0.6)
            while yy < bb.GetBottom() and not done:
                xx = bb.GetLeft() + mm(0.6)
                while xx < bb.GetRight() and not done:
                    c = pcbnew.VECTOR2I(int(xx), int(yy))
                    ring = [pcbnew.VECTOR2I(int(xx + dx * mm(d / 2 + 0.05)), int(yy + dy * mm(d / 2 + 0.05)))
                            for dx, dy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1), (.7, .7), (-.7, .7), (.7, -.7), (-.7, -.7))]
                    if all(ol.PointInside(q) and other.Contains(q) for q in ring) and \
                            all((h.x - c.x) ** 2 + (h.y - c.y) ** 2 > mm(0.95) ** 2 for h in holes + vias):
                        v = pcbnew.PCB_VIA(board); v.SetPosition(c); v.SetWidth(mm(d)); v.SetDrill(mm(drill))
                        v.SetNet(gnd); board.Add(v); vias.append(c); n += 1; done = True
                    xx += mm(0.25)
                yy += mm(0.25)
    print("stitching vias:", n)


def prune(board):
    """Remove autorouter leftovers: non-GND vias on one layer only, then dangling track stubs (repeat)."""
    pads = [p for fp in board.GetFootprints() for p in fp.Pads()]
    for _ in range(10):
        items = list(board.GetTracks())
        tracks = [t for t in items if t.Type() != pcbnew.PCB_VIA_T]
        vias = [t for t in items if t.Type() == pcbnew.PCB_VIA_T]
        removed = 0

        def near(q, p, r):
            return (q.x - p.x) ** 2 + (q.y - p.y) ** 2 <= r * r
        for v in vias:
            if v.GetNetname() == "GND":
                continue
            p, r = v.GetPosition(), v.GetWidth(pcbnew.F_Cu) / 2
            layers = {t.GetLayer() for t in tracks if t.GetNetCode() == v.GetNetCode()
                      and (near(t.GetStart(), p, r) or near(t.GetEnd(), p, r))}
            if len(layers) < 2 and not any(pd.GetNetCode() == v.GetNetCode() and pd.HitTest(p) for pd in pads):
                board.Remove(v); removed += 1
        vias = [v for v in vias if v.GetParent()]
        for t in tracks:
            for e in (t.GetStart(), t.GetEnd()):
                hit = any(pd.GetNetCode() == t.GetNetCode() and pd.IsOnLayer(t.GetLayer()) and pd.HitTest(e) for pd in pads) or \
                    any(v.GetNetCode() == t.GetNetCode() and near(e, v.GetPosition(), v.GetWidth(pcbnew.F_Cu) / 2) for v in vias) or \
                    any(o is not t and o.GetNetCode() == t.GetNetCode() and o.GetLayer() == t.GetLayer() and
                        (near(e, o.GetStart(), t.GetWidth() / 2) or near(e, o.GetEnd(), t.GetWidth() / 2) or o.HitTest(e))
                        for o in tracks)
                if not hit:
                    board.Remove(t); removed += 1
                    break
        if not removed:
            return


def main(ses):
    board = pcbnew.LoadBoard(bl.PCB)
    # GND pins of the panel header sit between tracks: connect them solid to the pours
    for fp in board.GetFootprints():
        if fp.GetReference() == "J16":
            for pad in fp.Pads():
                if pad.GetNetname() == "GND":
                    pad.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
    if not pcbnew.ImportSpecctraSES(board, ses):
        raise SystemExit("SES import failed")
    pcbnew.SaveBoard(bl.PCB, board)
    board = pcbnew.LoadBoard(bl.PCB)          # fresh load: SWIG wrappers go stale after the SES import
    if not any(board.GetArea(i).GetZoneName() == "GND_F.Cu" for i in range(board.GetAreaCount())):
        bl.add_gnd_zone(board, board.FindNet("GND"), pcbnew.F_Cu)
    stitch(board)
    for t in list(board.GetTracks()):
        if t.Type() != pcbnew.PCB_VIA_T and t.GetStart() == t.GetEnd():
            board.Remove(t)
    prune(board)

    def text(s, x, y, size=1.2, layer=pcbnew.F_SilkS):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(s); t.SetPosition(bl.P(x, y)); t.SetLayer(layer)
        t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size))); t.SetTextThickness(mm(size * 0.15))
        if layer == pcbnew.B_SilkS:
            t.SetMirrored(True)
        board.Add(t)
    text("ROASTER CONTROLLER LITE  rev L1  -  12 V ONLY, NO MAINS", bl.W / 2, bl.H / 2, 1.5, pcbnew.B_SilkS)
    text("JLCJLCJLCJLC", bl.W / 2, bl.H / 2 + 3.0, 1.0, pcbnew.B_SilkS)   # JLCPCB order-number position
    sync_fields(board)
    ds = board.GetDesignSettings()
    ds.SetAuxOrigin(bl.P(0, bl.H)); ds.SetGridOrigin(bl.P(0, bl.H))
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    pcbnew.SaveBoard(bl.PCB, board)
    print("finished:", bl.PCB)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "routing", bl.NAME + ".ses"))
