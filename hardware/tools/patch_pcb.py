"""Post-route touch-ups for the Rev A board (run after finish_pcb.py).
- relay coil stubs trimmed to where the autorouter joined them; zero-length tracks removed
- solder-mask opened over the 3 mm heater tracks (tin or add bus wire)
"""
import os
import sys

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_pcb as bp  # noqa: E402

mm = pcbnew.FromMM


def xy(v):
    return (round(v.x / 1e6 - bp.OX, 2), round(v.y / 1e6 - bp.OY, 2))


def main():
    bp.write_rules()
    b = pcbnew.LoadBoard(bp.PCB)
    # trim the hand-placed coil stubs to where the autorouter actually joined them
    tracks = [t for t in b.GetTracks() if t.Type() != pcbnew.PCB_VIA_T]
    for t in tracks:
        s, e = xy(t.GetStart()), xy(t.GetEnd())
        if s == e:
            b.Remove(t)
    for st in [t for t in tracks if t.IsLocked() and abs(xy(t.GetEnd())[1] - 55.2) < 0.01 and t.GetLayer() == pcbnew.F_Cu
               and xy(t.GetStart())[0] == xy(t.GetEnd())[0]]:
        x0, ytop = xy(st.GetEnd()); ybot = xy(st.GetStart())[1]
        joins = []
        for t in b.GetTracks():
            if t.IsLocked() or t.GetNetCode() != st.GetNetCode() or t.Type() == pcbnew.PCB_VIA_T:
                continue
            for q in (xy(t.GetStart()), xy(t.GetEnd())):
                if abs(q[0] - x0) < 0.01 and ytop - 0.01 <= q[1] <= ybot:
                    joins.append(q[1])
        for fp in b.GetFootprints():
            for pd in fp.Pads():
                if pd.GetNetCode() == st.GetNetCode():
                    q = xy(pd.GetPosition())
                    if abs(q[0] - x0) < 0.6 and ytop - 0.01 <= q[1] < ybot - 0.01:
                        joins.append(q[1] - 0.5)
        if joins and min(joins) > ytop + 0.01:
            st.SetEnd(bp.P(x0, min(joins)))
    # open the solder mask over the heater tracks so they can be tinned / reinforced with bus wire
    have = {(d.GetLayer(), xy(d.GetStart()), xy(d.GetEnd())) for d in b.GetDrawings()
            if d.GetLayer() in (pcbnew.F_Mask, pcbnew.B_Mask) and d.GetShape() == pcbnew.SHAPE_T_SEGMENT}
    for t in list(b.GetTracks()):
        if t.Type() == pcbnew.PCB_VIA_T or t.GetNetClassName() != "Heater" or t.GetWidth() < mm(2.9):
            continue
        layer = pcbnew.F_Mask if t.GetLayer() == pcbnew.F_Cu else pcbnew.B_Mask
        key = (layer, xy(t.GetStart()), xy(t.GetEnd()))
        if key in have:
            continue
        m = pcbnew.PCB_SHAPE(b); m.SetShape(pcbnew.SHAPE_T_SEGMENT); m.SetLayer(layer)
        m.SetStart(t.GetStart()); m.SetEnd(t.GetEnd()); m.SetWidth(t.GetWidth() - mm(0.2))
        b.Add(m)
    # fab origin at the bottom-left board corner (positive X/Y in CPL files)
    ds = b.GetDesignSettings()
    ds.SetAuxOrigin(bp.P(0, bp.H)); ds.SetGridOrigin(bp.P(0, bp.H))
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    pcbnew.SaveBoard(bp.PCB, b)
    print("patched")


if __name__ == "__main__":
    main()
