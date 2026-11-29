#!/usr/bin/env python3
"""Run KiCad's DRC on the board and write the report next to it."""
import os, sys, pcbnew
PRJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
b = pcbnew.LoadBoard(os.path.join(PRJ, "fibula-m1.kicad_pcb"))
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(PRJ, "production", "drc-report.txt")
os.makedirs(os.path.dirname(out), exist_ok=True)
ok = pcbnew.WriteDRCReport(b, out, pcbnew.EDA_UNITS_MILLIMETRES, True)
print("report", out, ok)
