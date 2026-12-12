"""
Write PCBWay manufacturing files into roaster-controller/fab/:
Gerbers + drill (zipped), top-side CPL, assembly BOM.
Run with KiCad's Python: /usr/bin/python3 fab_outputs.py
"""
import csv
import os
import shutil
import subprocess
import zipfile
from collections import OrderedDict

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
PRJ = os.path.join(HERE, "..", "roaster-controller")
PCB = os.path.join(PRJ, "roaster-controller.kicad_pcb")
FAB = os.path.join(PRJ, "fab")
GER = os.path.join(FAB, "gerbers")


def run(*args):
    subprocess.run(["kicad-cli", *args], check=True, stdout=subprocess.DEVNULL)


def main():
    shutil.rmtree(FAB, ignore_errors=True)
    os.makedirs(GER)
    run("pcb", "export", "gerbers", "--layers",
        "F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts",
        "--subtract-soldermask", "--use-drill-file-origin", "-o", GER + "/", PCB)
    run("pcb", "export", "drill", "--format", "excellon", "--excellon-units", "mm",
        "--drill-origin", "plot", "--excellon-separate-th", "-o", GER + "/", PCB)
    zpath = os.path.join(FAB, "roaster-controller-gerbers.zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(GER)):
            z.write(os.path.join(GER, f), f)

    board = pcbnew.LoadBoard(PCB)
    org = board.GetDesignSettings().GetAuxOrigin()
    rows, bom = [], OrderedDict()
    for fp in sorted(board.GetFootprints(), key=lambda f: f.GetReference()):
        ref = fp.GetReference()
        if fp.IsExcludedFromBOM() or fp.IsDNP() or ref.startswith(("H", "TP", "#")):
            continue
        smd = not any(p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH for p in fp.Pads())
        pos = fp.GetPosition()
        x, y = (pos.x - org.x) / 1e6, -(pos.y - org.y) / 1e6
        rows.append([ref, f"{x:.3f}", f"{y:.3f}", "Top", f"{fp.GetOrientationDegrees() % 360:.1f}"])
        get = lambda n: fp.GetFieldText(n) if fp.HasField(n) else ""
        fpname = fp.GetFPID().GetLibItemName().wx_str()
        key = (fp.GetValue(), fpname, get("MPN"))
        e = bom.setdefault(key, dict(refs=[], value=fp.GetValue(), fp=fpname, mpn=get("MPN"),
                                     mfr=get("Manufacturer"), desc=get("Description"), smd=smd))
        e["refs"].append(ref)
    with open(os.path.join(FAB, "roaster-controller-cpl-top.csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"]); w.writerows(rows)
    with open(os.path.join(FAB, "roaster-controller-bom-pcbway.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Item #", "Designator", "Qty", "Manufacturer", "Mfg Part #", "Description / Value",
                    "Package/Footprint", "Type", "Your Instructions / Notes"])
        for i, e in enumerate(bom.values(), 1):
            note = "" if e["mpn"] else "Generic part OK (X7R/X5R caps, 1% thick-film resistors)"
            w.writerow([i, ",".join(e["refs"]), len(e["refs"]), e["mfr"], e["mpn"],
                        (e["value"] + (" - " + e["desc"] if e["desc"] else ""))[:120], e["fp"],
                        "SMD" if e["smd"] else "THT", note])
    print("fab outputs ->", os.path.abspath(FAB))


if __name__ == "__main__":
    main()
