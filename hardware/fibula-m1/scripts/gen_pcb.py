#!/usr/bin/env python3
"""Build fibula-m1.kicad_pcb with KiCad 7's pcbnew Python API.

Placement and routing are written out by hand below, in mm. Nets come
from design.py, the same file gen_sch.py reads.

Layout (rev B, everything on the top side):
  - XIAO RP2040 soldered flat on its castellated edge, USB-C out of the top edge.
  - the keyboard USB-C (J1) right behind it, out of the bottom edge, so the two
    ports differ in height only by the XIAO's board thickness.
  - the other parts sit left and right of J1.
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
FPLIB = os.environ.get("FPLIB", "/Applications/KiCad/KiCad.app/Contents/SharedSupport/footprints")

OX, OY = 100.0, 100.0          # board top-left corner on the page
W, L = 20.4, 29.2             # board outline
X = W / 2                      # centre line
XIAO_Y = 10.55                 # XIAO centre (its body top sits on the top edge)
J1_Y = L - 2.45                # J1 origin: receptacle front sticks out 1.2 mm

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
        if ref == "J1" and pad.GetNumber() == "SH":
            pad.SetNumber("S1")      # newer KiCad libraries call the shell SH; the schematic uses S1
        num = pad.GetNumber()
        for n, pins in NETS.items():
            if (ref, num) in pins:
                pad.SetNet(nets[n])
    missing = {p for pins in NETS.values() for r, p in pins if r == ref} - {p.GetNumber() for p in fp.Pads()}
    if missing:
        raise SystemExit("%s: no pad for pins %s" % (ref, sorted(missing)))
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
ds.m_MinResolvedSpokes = 1
nc = ds.m_NetSettings.GetDefaultNetclass()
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
place("U1", X, XIAO_Y)
place("J1", X, J1_Y)
place("C1", 2.8, 25.6, rot=-90)      # + toward the XIAO
place("F1", 16.75, 25.5, rot=90)      # pad 1 (5V) toward the keyboard edge
yR = 22.2
place("R4", 16.0, yR, rot=-90)       # D- pull-down, pad 1 up
place("R2", 17.0, yR, rot=-90)       # D- series, pad 1 (MCU) up
place("R1", 18.0, yR, rot=-90)       # D+ series, pad 1 (MCU) up
place("R3", 19.0, yR, rot=-90)       # D+ pull-down, pad 1 up
place("R5", 4.35, yR, rot=-90)        # CC1, pad 1 up, pad 2 (VBUS) toward C1
place("R6", 3.3, yR, rot=-90)        # CC2

B, F = pcbnew.B_Cu, pcbnew.F_Cu
u = pad_xy("J1", "A5")[1] - 0.725    # top end of the J1 pads


def px(num):
    return pad_xy("J1", num)[0]


# ---------------------------------------------------------------- D+ / D-
# D-: B7 and A7 join on top around the D+ via of A6, then run right on the top layer
yj = u - 2.0
track([(px("B7"), u), (px("B7"), u - 0.3), (9.05, u - 0.7), (9.05, yj), (15.8, yj), (16.0, yj + 0.2), pad_xy("R4", "1")], "USB_DM", SIG, F)
track([(px("A7"), u), (px("A7"), yj)], "USB_DM", SIG, F)
track([pad_xy("R4", "1"), pad_xy("R2", "2")], "USB_DM", SIG, F)
track([pad_xy("U1", "9"), (16.6, 16.85), (16.6, 21.0), pad_xy("R2", "1")], "USB_DM_MCU", SIG, F)
# D+: A6 and B6 go down, join and run right on the bottom layer
track([(px("A6"), u), (px("A6"), u - 0.5), (9.75, u - 1.2)], "USB_DP", SIG, F)
via(9.75, u - 1.2, "USB_DP")
track([(px("B6"), u), (px("B6"), u - 0.4), (11.15, u - 1.1)], "USB_DP", SIG, F)
via(11.15, u - 1.1, "USB_DP")
track([(9.75, u - 1.2), (11.15, u - 1.1), (11.9, 20.1), (18.3, 20.1), (18.5, 20.3)], "USB_DP", SIG, B)
via(18.5, 20.3, "USB_DP")
track([(18.5, 20.3), (19.0, 20.8), pad_xy("R3", "1")], "USB_DP", SIG, F)
track([pad_xy("R3", "1"), pad_xy("R1", "2")], "USB_DP", SIG, F)
track([pad_xy("U1", "8"), (17.82, 20.8), pad_xy("R1", "1")], "USB_DP_MCU", SIG, F)

# ---------------------------------------------------------------- CC1 / CC2 (to the left, bottom layer)
track([(px("A5"), u), (px("A5"), u - 0.3), (8.45, u - 0.8), (8.35, 20.8)], "CC1", SIG, F)
via(8.35, 20.8, "CC1")
track([(8.35, 20.8), (8.35, 21.25), (7.9, 21.7), (5.05, 21.7), (4.35, 21.0), (4.35, 20.7)], "CC1", SIG, B)
via(4.35, 20.7, "CC1")
track([(4.35, 20.7), pad_xy("R5", "1")], "CC1", SIG, F)
track([(px("B5"), u), (12.05, 21.3)], "CC2", SIG, F)
via(12.05, 21.3, "CC2")
track([(12.05, 21.3), (11.15, 22.2), (3.8, 22.2), (3.3, 21.7), (3.3, 20.7)], "CC2", SIG, B)
via(3.3, 20.7, "CC2")
track([(3.3, 20.7), pad_xy("R6", "1")], "CC2", SIG, F)

# ---------------------------------------------------------------- power
yT = 25.8                            # VBUS trunk on the bottom, between J1's shell legs
track([pad_xy("U1", "14"), (19.4, 4.5), (19.4, 26.5), (18.55, 27.35), (18.3, 27.35)], "+5V", 0.6, B)
track([(19.4, 26.5), (18.3, 26.5)], "+5V", 0.5, B)
for y in (26.5, 27.35):
    via(18.3, y, "+5V")
    track([(18.3, y), pad_xy("F1", "1")], "+5V", PWR, F)
f2 = pad_xy("F1", "2")
for x in (16.35, 17.15):
    via(x, 25.2, "VBUS_KB")
    track([f2, (x, 25.2)], "VBUS_KB", PWR, F)
    track([(x, 25.2), (15.5, yT)], "VBUS_KB", PWR, B)
track([(15.5, yT), (5.3, yT)], "VBUS_KB", 0.8, B)
c1p = pad_xy("C1", "1")
for y in (24.5, 25.3):
    via(4.75, y, "VBUS_KB")
    track([(4.75, y), c1p], "VBUS_KB", PWR, F)
track([(5.3, yT), (4.75, 25.3), (4.75, 24.5)], "VBUS_KB", PWR, B)
for num, vx in (("A4", 8.3), ("A9", 12.1)):
    track([pad_xy("J1", num), (px(num), u + 1.6), (vx, u + 2.05)], "VBUS_KB", 0.28, F)
    via(vx, u + 2.05, "VBUS_KB")
    track([(vx, u + 2.05), (vx, yT)], "VBUS_KB", 0.4, B)
track([pad_xy("R5", "2"), pad_xy("R6", "2")], "VBUS_KB", 0.3, F)
track([pad_xy("R6", "2"), (pad_xy("R6", "2")[0], c1p[1])], "VBUS_KB", 0.3, F)

for pad, sx in (("A1", -1), ("A12", 1)):
    track([pad_xy("J1", pad), (X + sx * 4.32, 23.3)], "GND", 0.4, F)

track([pad_xy("R4", "2"), (X + 4.32, 23.2)], "GND", 0.3, F)   # boxed in by tracks, so tie it to the shell leg

# GND stitching
for (sx, sy) in [(5.9, 2.0), (14.5, 2.0), (10.2, 6.0), (5.5, 9.0), (14.9, 9.0), (10.2, 12.0), (5.5, 15.5),
                 (14.9, 15.5), (10.2, 18.6), (13.5, 19.1), (6.2, 20.8), (14.2, 21.4), (1.2, 20.6), (1.0, 22.6),
                 (10.2, 27.6), (10.2, 24.4), (14.9, 18.2), (0.9, 28.2), (16.0, 28.4), (13.2, 20.9)]:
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
text("fibula M1 rev B", X, 14.0, pcbnew.B_SilkS, 1.1, 0.18, mirror=True)
text("+", 0.75, 24.2, pcbnew.F_SilkS, 0.8, 0.15)
text("Mac / iPad", X, 1.6, pcbnew.B_SilkS, 1.0, 0.15, mirror=True)
text("KEYBOARD", X, L - 1.3, pcbnew.B_SilkS, 1.0, 0.15, mirror=True)
for ref, fp in fps.items():
    fp.Reference().SetLayer(pcbnew.F_Fab)
    fp.Reference().SetTextSize(VECTOR2I(FromMM(0.5), FromMM(0.5)))
    fp.Reference().SetTextThickness(FromMM(0.08))
    fp.Reference().SetPosition(fp.GetPosition())
    fp.Value().SetVisible(False)
for item in list(fps["J1"].GraphicalItems()):
    if item.GetLayer() == pcbnew.F_SilkS and max(ToMM(item.GetStart().y), ToMM(item.GetEnd().y)) > OY + L - 0.3:
        fps["J1"].Remove(item)

out = os.path.join(PRJ, PROJECT + ".kicad_pcb")
pcbnew.SaveBoard(out, board)

# zone filling needs a board loaded together with its project
board = pcbnew.LoadBoard(out)
pcbnew.ZONE_FILLER(board).Fill(board.Zones())
pcbnew.SaveBoard(out, board)
print("wrote", out, "u=%.3f" % u)
