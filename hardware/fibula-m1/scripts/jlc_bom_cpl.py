#!/usr/bin/env python3
"""Turn KiCad's position file into JLCPCB's BOM and CPL (placement) CSVs.

usage: jlc_bom_cpl.py kicad-pos-top.csv OUTDIR
Only parts with an LCSC number are written; U1 (XIAO) is hand-soldered.
"""
import csv
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from design import PARTS  # noqa: E402

# JLCPCB's part origin differs from KiCad's for some footprints: extra (x, y) in mm, KiCad position file axes.
# J1: measured from the JLCPCB placement preview (2026-12-20); check the preview again when ordering.
OFFSET = {"J1": (0.0, 1.3)}

pos_path, outdir = sys.argv[1], sys.argv[2]
rows = list(csv.DictReader(open(pos_path, newline="")))

cpl = []
for r in rows:
    ref = r["Ref"]
    if ref not in PARTS or not PARTS[ref][3]:
        continue
    dx, dy = OFFSET.get(ref, (0.0, 0.0))
    cpl.append([ref, "%.4fmm" % (float(r["PosX"]) + dx), "%.4fmm" % (float(r["PosY"]) + dy),
                "Bottom" if r["Side"].lower().startswith("b") else "Top", "%g" % float(r["Rot"])])
cpl.sort(key=lambda x: (x[0][0], int(x[0][1:])))
with open(os.path.join(outdir, "fibula-m1-cpl.csv"), "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
    w.writerows(cpl)

groups = {}
for ref, (lib_id, value, fp, lcsc, mpn, desc) in PARTS.items():
    if not lcsc:
        continue
    groups.setdefault((value, fp.split(":")[1], lcsc, mpn), []).append(ref)
with open(os.path.join(outdir, "fibula-m1-bom.csv"), "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #", "MPN", "Qty"])
    for (value, fp, lcsc, mpn), refs in sorted(groups.items(), key=lambda kv: kv[1][0]):
        w.writerow([value, ",".join(sorted(refs)), fp, lcsc, mpn, len(refs)])
print("BOM/CPL:", len(cpl), "placements")
