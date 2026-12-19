#!/usr/bin/env python3
"""Check that the schematic netlist and the board both match design.py."""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from design import NETS
import pcbnew
PRJ = os.path.dirname(HERE)


def parse(text):
    st = [[]]
    for t in re.findall(r'"(?:[^"\\]|\\.)*"|[()]|[^\s()]+', text):
        if t == "(":
            st.append([])
        elif t == ")":
            x = st.pop()
            st[-1].append(x)
        else:
            st[-1].append(t.strip('"'))
    return st[0][0]


def kids(n, k):
    return [c for c in n if isinstance(c, list) and c and c[0] == k]


sch = {}
for net in kids(kids(parse(open(sys.argv[1]).read()), "nets")[0], "net"):
    name = kids(net, "name")[0][1]
    if not name.startswith("unconnected"):
        sch[name.lstrip("/")] = {(kids(n, "ref")[0][1], kids(n, "pin")[0][1]) for n in kids(net, "node")}
b = pcbnew.LoadBoard(os.path.join(PRJ, "fibula-m1.kicad_pcb"))
pcb = {}
for fp in b.GetFootprints():
    for pad in fp.Pads():
        n = pad.GetNetname()
        if n and not n.startswith("unconnected"):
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
