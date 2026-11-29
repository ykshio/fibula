#!/usr/bin/env python3
"""Build fibula-m1.kicad_pcb with KiCad 7's pcbnew Python API.

Placement and routing are written out by hand below, in mm. Nets come
from design.py, the same file gen_sch.py reads.

Layout (seen from the top):
  - top side: XIAO RP2040 (hand-soldered, headers or castellated edge),
    its USB-C sticks out of the top edge toward the iPad/Mac.
  - bottom side: every SMD part, so JLCPCB can assemble one side only.
    The keyboard USB-C (J1) opens out of the bottom edge.
  - both copper layers are flooded with GND.
"""
import os
import sys

import pcbnew
from pcbnew import VECTOR2I, FromMM, ToMM

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from design import PROJECT, PARTS, NETS  # noqa: E402

PRJ = os.path.dirname(HERE)
FPLIB = "/usr/share/kicad/footprints"

OX, OY = 100.0, 100.0          # board top-left corner on the page
W, L = 20.4, 28.75             # board outline
X = W / 2                      # centre line
XIAO_Y = 10.55                 # XIAO centre (its body top sits on the top edge)
J1_Y = L - 3.15                # J1 origin: receptacle front sticks out 0.5 mm

SIG, PWR, VBUSW = 0.2, 0.5, 0.4
VIA_D, VIA_DRILL = 0.6, 0.3


def P(x, y):
    return VECTOR2I(FromMM(OX + x), FromMM(OY + y))


board = pcbnew.BOARD()
nets = {}
for name in NETS:
    ni = pcbnew.NETINFO_ITEM(board, name)
    board.Add(ni)
    nets[name] = ni


def load_fp(fpid):
    lib, name = fpid.split(":")
    path = os.path.join(PRJ, "fibula.pretty") if lib == "fibula" else os.path.join(FPLIB, lib + ".pretty")
    fp = pcbnew.FootprintLoad(path, name)
    if fp is None:
        raise SystemExit("footprint not found: " + fpid)
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    return fp


fps = {}


def place(ref, x, y, rot=0, bottom=False):
    lib_id, value, fpid, lcsc, mpn, desc = PARTS[ref]
    fp = load_fp(fpid)
    fp.SetReference(ref)
    fp.SetValue(value)
    board.Add(fp)
    fp.SetPosition(P(x, y))
    if rot:
        fp.SetOrientationDegrees(rot)
    if bottom:
        fp.Flip(fp.GetPosition(), True)
    for pad in fp.Pads():
        num = pad.GetNumber()
        for n, pins in NETS.items():
            if (ref, num) in pins:
                pad.SetNet(nets[n])
    fps[ref] = fp
    return fp


def pad_xy(ref, num):
    """Centre of a pad, in board-local mm (relative to the top-left corner).

    U1 has a through-hole and an edge pad per pin; the through-hole one is used.
    """
    want = pcbnew.PAD_ATTRIB_PTH if ref == "U1" else pcbnew.PAD_ATTRIB_SMD
    for pad in fps[ref].Pads():
        if pad.GetNumber() == num and pad.GetAttribute() == want:
            p = pad.GetPosition()
            return (round(ToMM(p.x) - OX, 4), round(ToMM(p.y) - OY, 4))
    raise KeyError((ref, num))


def track(points, net, width=SIG, layer=pcbnew.B_Cu):
    for (x1, y1), (x2, y2) in zip(points, points[1:]):
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(P(x1, y1))
        t.SetEnd(P(x2, y2))
        t.SetWidth(FromMM(width))
        t.SetLayer(layer)
        t.SetNet(nets[net])
        board.Add(t)


def via(x, y, net):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(P(x, y))
    v.SetDrill(FromMM(VIA_DRILL))
    v.SetWidth(FromMM(VIA_D))
    v.SetViaType(pcbnew.VIATYPE_THROUGH)
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu)
    v.SetNet(nets[net])
    board.Add(v)


def edge_line(x1, y1, x2, y2):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(P(x1, y1))
    s.SetEnd(P(x2, y2))
    s.SetLayer(pcbnew.Edge_Cuts)
    s.SetWidth(FromMM(0.1))
    board.Add(s)


def edge_arc(cx, cy, sx, sy, deg):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(pcbnew.SHAPE_T_ARC)
    s.SetCenter(P(cx, cy))
    s.SetStart(P(sx, sy))
    s.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(deg, pcbnew.DEGREES_T), True)
    s.SetLayer(pcbnew.Edge_Cuts)
    s.SetWidth(FromMM(0.1))
    board.Add(s)


def text(s, x, y, layer, size=1.0, thick=0.15, mirror=False):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(s)
    t.SetPosition(P(x, y))
    t.SetLayer(layer)
    t.SetTextSize(VECTOR2I(FromMM(size), FromMM(size)))
    t.SetTextThickness(FromMM(thick))
    if mirror:
        t.SetMirrored(True)
    board.Add(t)


# ---------------------------------------------------------------- settings
ds = board.GetDesignSettings()
ds.m_TrackMinWidth = FromMM(0.15)
ds.m_ViasMinSize = FromMM(0.5)
ds.m_ViasMinAnnularWidth = FromMM(0.13)
ds.m_MinThroughDrill = FromMM(0.3)
ds.m_CopperEdgeClearance = FromMM(0.3)
ds.m_HoleClearance = FromMM(0.25)
ds.m_HoleToHoleMin = FromMM(0.5)
ds.m_MinClearance = FromMM(0.15)
ds.m_SilkClearance = FromMM(0.0)
nc = ds.m_NetSettings.m_DefaultNetClass
nc.SetClearance(FromMM(0.15))
nc.SetTrackWidth(FromMM(SIG))
nc.SetViaDiameter(FromMM(VIA_D))
nc.SetViaDrill(FromMM(VIA_DRILL))

# ---------------------------------------------------------------- outline
R = 1.0  # corner radius
edge_line(R, 0, W - R, 0)
edge_line(W, R, W, L - R)
edge_line(W - R, L, R, L)
edge_line(0, L - R, 0, R)
edge_arc(R, R, 0, R, 90)
edge_arc(W - R, R, W - R, 0, 90)
edge_arc(W - R, L - R, W, L - R, 90)
edge_arc(R, L - R, R, L, 90)

# ---------------------------------------------------------------- placement
place("U1", X, XIAO_Y)                       # top side
place("J1", X, J1_Y, bottom=True)

yr = pad_xy("J1", "A5")[1]                   # J1 signal pad centre row
u = yr - 0.725                               # top end of the J1 pads (toward the XIAO)
yD7 = pad_xy("U1", "8")[1]
yD8 = pad_xy("U1", "9")[1]
y5V = pad_xy("U1", "14")[1]

yR = u - 4.11                                # CC resistor centres (vertical)
place("R5", X + 1.75, yR, rot=90, bottom=True)   # CC1 (right side of J1 seen from top)
place("R6", X - 1.75, yR, rot=90, bottom=True)   # CC2
place("R1", X + 5.1, yD7, bottom=True)       # D+ series, pad 1 toward XIAO D7
place("R2", X + 5.1, yD8, bottom=True)       # D- series, pad 1 toward XIAO D8
place("R3", X - 5.1, yD7, bottom=True)       # D+ pull-down
place("R4", X - 5.1, yD8, bottom=True)       # D- pull-down
place("F1", X + 4.4, y5V, bottom=True)       # pad 1 toward XIAO 5V
place("C1", X, 8.0, bottom=True)             # pad 1 (+) on the right

# CC resistors: make sure pad 1 (CC) is the one nearer to J1
for ref in ("R5", "R6"):
    if pad_xy(ref, "1")[1] < pad_xy(ref, "2")[1]:
        fps[ref].SetOrientationDegrees(fps[ref].GetOrientationDegrees() + 180)
yV = pad_xy("R5", "2")[1]                    # VBUS bus row on the bottom layer

for hx in (2.2, W - 2.2):
    h = load_fp("MountingHole:MountingHole_2.2mm_M2")
    h.SetReference("H1" if hx < X else "H2")
    h.SetValue("M2")
    h.Reference().SetVisible(False)
    h.Value().SetVisible(False)
    board.Add(h)
    h.SetPosition(P(hx, L - 3.25))


def rx(dx):
    return X + dx


def ry(dy):
    return u + dy


B, F = pcbnew.B_Cu, pcbnew.F_Cu

# ---------------------------------------------------------------- J1 fan-out (bottom)
# pad columns seen from the top (J1 is on the bottom, so mirrored):
#  -3.25 GND  -2.45 VBUS  -1.75 CC2  -1.25 SBU1  -0.75 D+  -0.25 D-
#  +0.25 D+   +0.75 D-    +1.25 CC1  +1.75 SBU2  +2.45 VBUS +3.25 GND
for side in (-1, 1):
    gx = pad_xy("J1", "A12" if side < 0 else "A1")
    track([gx, (gx[0], ry(-0.2)), (rx(side * 4.3), ry(-0.4))], "GND", 0.3)
    via(rx(side * 4.3), ry(-0.4), "GND")
    vb = pad_xy("J1", "A9" if side < 0 else "A4")
    track([vb, (vb[0], ry(-1.0)), (rx(side * 3.1), ry(-1.65)), (rx(side * 3.1), yV)], "VBUS_KB", VBUSW)

track([(rx(-3.1), yV), (rx(3.1), yV)], "VBUS_KB", PWR)
cc2 = pad_xy("J1", "B5")
track([cc2, (cc2[0], pad_xy("R6", "1")[1])], "CC2")
cc1 = pad_xy("J1", "A5")
track([cc1, (cc1[0], ry(-0.3)), (rx(1.75), ry(-0.8)), (rx(1.75), pad_xy("R5", "1")[1])], "CC1")

# D-: A7 and B7 join on the bottom, enclosing the D+ via from A6
a7 = pad_xy("J1", "A7")
b7 = pad_xy("J1", "B7")
track([a7, (a7[0], ry(-2.0)), (rx(1.15), ry(-2.0))], "USB_DM")
track([b7, (b7[0], ry(-0.3)), (rx(1.15), ry(-0.7)), (rx(1.15), ry(-2.0))], "USB_DM")
track([(rx(0.45), ry(-2.0)), (rx(0.45), ry(-2.6))], "USB_DM")
via(rx(0.45), ry(-2.6), "USB_DM")
# D+: A6 and B6 each drop to the top layer
a6 = pad_xy("J1", "A6")
b6 = pad_xy("J1", "B6")
track([a6, (a6[0], ry(-0.5)), (rx(0.45), ry(-1.2))], "USB_DP")
via(rx(0.45), ry(-1.2), "USB_DP")
track([b6, (b6[0], ry(-0.4)), (rx(-0.95), ry(-1.1))], "USB_DP")
via(rx(-0.95), ry(-1.1), "USB_DP")

# ---------------------------------------------------------------- top-layer D+/D- runs
track([(rx(-0.95), ry(-1.1)), (rx(0.45), ry(-1.2))], "USB_DP", SIG, F)
r1c = pad_xy("R1", "2")
r3c = pad_xy("R3", "1")
r2c = pad_xy("R2", "2")
r4c = pad_xy("R4", "1")
yv1 = ry(-1.35)
yv2 = (r1c[1] - 0.7 + r2c[1] + 0.7) / 2      # halfway between the R1 and R2 rows
track([(rx(0.45), ry(-1.2)), (r1c[0], yv1)], "USB_DP", SIG, F)
via(r1c[0], yv1, "USB_DP")
track([(r1c[0], yv1), r1c], "USB_DP")
track([(rx(-0.95), ry(-1.1)), (r3c[0], yv1)], "USB_DP", SIG, F)
via(r3c[0], yv1, "USB_DP")
track([(r3c[0], yv1), r3c], "USB_DP")

track([(rx(0.45), ry(-2.6)), (r2c[0], yv2)], "USB_DM", SIG, F)
via(r2c[0], yv2, "USB_DM")
track([(r2c[0], yv2), r2c], "USB_DM")
track([(rx(0.45), ry(-2.6)), (r4c[0], yv2)], "USB_DM", SIG, F)
via(r4c[0], yv2, "USB_DM")
track([(r4c[0], yv2), r4c], "USB_DM")

# series resistors to the XIAO pins
track([pad_xy("R1", "1"), pad_xy("U1", "8")], "USB_DP_MCU")
track([pad_xy("R2", "1"), pad_xy("U1", "9")], "USB_DM_MCU")

# pull-down ground ends: via next to each
for ref in ("R3", "R4"):
    gx, gy = pad_xy(ref, "2")
    via(gx, gy + (1.25 if ref == "R3" else -1.25), "GND")
    track([(gx, gy), (gx, gy + (1.25 if ref == "R3" else -1.25))], "GND", 0.3)

# ---------------------------------------------------------------- power
f1a = pad_xy("F1", "1")
f1b = pad_xy("F1", "2")
track([f1a, pad_xy("U1", "14")], "+5V", PWR)
c1p = pad_xy("C1", "1")
track([f1b, (f1b[0], c1p[1])], "VBUS_KB", PWR)
track([(rx(3.1), c1p[1]), (rx(3.1), yV)], "VBUS_KB", PWR)
c1n = pad_xy("C1", "2")
via(c1n[0] - 2.5, c1n[1], "GND")
track([c1n, (c1n[0] - 2.5, c1n[1])], "GND", PWR)

# GND stitching
for (sx, sy) in [(rx(-4.3), 2.0), (rx(4.3), 6.0), (rx(-4.3), 13.0), (rx(4.3), 12.6),
                 (rx(0), 13.3), (rx(-5.5), 23.4), (rx(5.5), 23.4)]:
    via(sx, sy, "GND")

# ---------------------------------------------------------------- zones
for layer in (F, B):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(nets["GND"])
    z.SetLocalClearance(FromMM(0.25))
    z.SetMinThickness(FromMM(0.2))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(FromMM(0.3))
    z.SetThermalReliefSpokeWidth(FromMM(0.4))
    ol = z.Outline()
    ol.NewOutline()
    for (x, y) in [(0, 0), (W, 0), (W, L), (0, L)]:
        ol.Append(FromMM(OX + x), FromMM(OY + y))
    board.Add(z)

# ---------------------------------------------------------------- silkscreen
text("fibula M1  rev A", X, L - 4.2, pcbnew.F_SilkS, 0.9, 0.15)
text("KEYBOARD", X, L - 1.2, pcbnew.F_SilkS, 0.8, 0.12)
# The bottom side is packed, so reference designators go on the fab layer
# (they show in the assembly drawing) instead of the silkscreen.
for ref, fp in fps.items():
    fp.Reference().SetTextSize(VECTOR2I(FromMM(0.8), FromMM(0.8)))
    fp.Reference().SetTextThickness(FromMM(0.12))
    fp.Reference().SetLayer(pcbnew.F_Fab if ref == "U1" else pcbnew.B_Fab)
    fp.Reference().SetPosition(fp.GetPosition())
    fp.Value().SetVisible(False)
# J1's outline line along its front face would run past the board edge
for item in list(fps["J1"].GraphicalItems()):
    if item.GetLayer() == pcbnew.B_SilkS and max(ToMM(item.GetStart().y), ToMM(item.GetEnd().y)) > OY + L - 0.3:
        fps["J1"].Remove(item)

out = os.path.join(PRJ, PROJECT + ".kicad_pcb")
pcbnew.SaveBoard(out, board)

# zone filling needs a board loaded together with its project
board = pcbnew.LoadBoard(out)
pcbnew.ZONE_FILLER(board).Fill(board.Zones())
pcbnew.SaveBoard(out, board)
print("wrote", out, "u=%.3f yV=%.3f" % (u, yV))
