"""
Write JLCPCB manufacturing files for the LITE board into roaster-lite/fab/:
- Gerbers + Excellon drill, zipped (upload this for the bare PCB)
- BOM and CPL for "SMT assembly, top side" — SMD parts only; through-hole parts are hand-soldered
- a list of the hand-solder parts

Run with KiCad's Python: /usr/bin/python3 fab_lite.py
"""
import csv
import os
import shutil
import subprocess
import zipfile
from collections import OrderedDict

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
NAME = "roaster-lite"
PRJ = os.path.join(HERE, "..", NAME)
PCB = os.path.join(PRJ, NAME + ".kicad_pcb")
FAB = os.path.join(PRJ, "fab")
GER = os.path.join(FAB, "gerbers")


def run(*args):
    subprocess.run(["kicad-cli", *args], check=True, stdout=subprocess.DEVNULL)


def main():
    shutil.rmtree(FAB, ignore_errors=True)
    os.makedirs(GER)
    run("pcb", "export", "gerbers", "--layers",
        "F.Cu,B.Cu,F.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts",
        "--subtract-soldermask", "--use-drill-file-origin", "-o", GER + "/", PCB)
    run("pcb", "export", "drill", "--format", "excellon", "--excellon-units", "mm",
        "--drill-origin", "plot", "--excellon-separate-th", "-o", GER + "/", PCB)
    with zipfile.ZipFile(os.path.join(FAB, NAME + "-gerbers.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(GER)):
            z.write(os.path.join(GER, f), f)

    board = pcbnew.LoadBoard(PCB)
    org = board.GetDesignSettings().GetAuxOrigin()
    cpl, bom, hand = [], OrderedDict(), OrderedDict()
    for fp in sorted(board.GetFootprints(), key=lambda f: (f.GetReference()[0], int("0" + "".join(c for c in f.GetReference() if c.isdigit())))):
        ref = fp.GetReference()
        if fp.IsExcludedFromBOM() or ref.startswith(("H", "TP", "JP", "#")):   # JP = solder jumpers (copper only)
            continue
        get = lambda n: fp.GetFieldText(n) if fp.HasField(n) else ""
        fpname = fp.GetFPID().GetLibItemName().wx_str()
        tht = not any(p.GetAttribute() == pcbnew.PAD_ATTRIB_SMD for p in fp.Pads())   # mixed parts (USB-C) go to SMT
        if fp.IsDNP():
            continue
        if tht:
            hand.setdefault((fp.GetValue(), fpname), []).append(ref)
            continue
        pos = fp.GetPosition()
        cpl.append([ref, f"{(pos.x - org.x) / 1e6:.3f}mm", f"{-(pos.y - org.y) / 1e6:.3f}mm", "Top",
                    f"{fp.GetOrientationDegrees() % 360:.0f}"])
        key = (fp.GetValue(), fpname, get("LCSC"))
        bom.setdefault(key, []).append(ref)

    with open(os.path.join(FAB, NAME + "-cpl-jlcpcb.csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"]); w.writerows(cpl)
    with open(os.path.join(FAB, NAME + "-bom-jlcpcb.csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (val, fpn, lcsc), refs in bom.items():
            w.writerow([val, ",".join(refs), fpn, lcsc])
    with open(os.path.join(FAB, NAME + "-hand-solder.csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(["Designator", "Qty", "Value", "Footprint"])
        for (val, fpn), refs in hand.items():
            w.writerow([",".join(refs), len(refs), val, fpn])
    missing = [r for (v, fpn, l), refs in bom.items() if not l for r in refs]
    print("fab ->", os.path.abspath(FAB), "| SMD parts:", len(cpl), "| BOM lines:", len(bom),
          "| hand-solder:", sum(len(v) for v in hand.values()), "| missing LCSC:", missing)


if __name__ == "__main__":
    main()
