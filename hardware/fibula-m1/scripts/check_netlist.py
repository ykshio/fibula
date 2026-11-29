#!/usr/bin/env python3
"""Check that the schematic netlist and the board both match design.py."""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from design import NETS
import pcbnew
PRJ = os.path.dirname(HERE)
s = open(sys.argv[1]).read()
sch = {}
for m in re.finditer(r'\(net \(code "?\d+"?\) \(name "([^"]+)"\)(.*?)\)\s*(?=\(net |\)\s*\)\s*$)', s, re.S):
    if not m.group(1).startswith("unconnected"):
        sch[m.group(1).lstrip("/")] = set(re.findall(r'\(node \(ref "([^"]+)"\) \(pin "([^"]+)"', m.group(2)))
b = pcbnew.LoadBoard(os.path.join(PRJ, "fibula-m1.kicad_pcb"))
pcb = {}
for fp in b.GetFootprints():
    for pad in fp.Pads():
        n = pad.GetNetname()
        if n:
            pcb.setdefault(n, set()).add((fp.GetReference(), pad.GetNumber()))
want = {k: set(v) for k, v in NETS.items()}
ok = True
for name, got in (("schematic", sch), ("board", pcb)):
    if got != want:
        ok = False
        for n in set(got) | set(want):
            if got.get(n) != want.get(n):
                print(name, "differs on", n, sorted(got.get(n, [])), sorted(want.get(n, [])))
print("netlist check:", "OK (schematic = board = design.py)" if ok else "FAILED")
sys.exit(0 if ok else 1)
