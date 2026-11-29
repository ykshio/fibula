#!/usr/bin/env python3
"""Write fibula-m1.kicad_sch (KiCad 7 format) from design.py.

Every used pin gets a short wire stub and a net label, unused pins get a
no-connect flag. Run from anywhere: python3 scripts/gen_sch.py
"""
import os
import re
import sys
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from design import PROJECT, PARTS, NETS, NO_CONNECT, pin_net  # noqa: E402

PRJ = os.path.dirname(HERE)
SYSLIB = "/usr/share/kicad/symbols"
NS = uuid.UUID("6f1b2a51-6a8e-4d0c-9a39-0f1b0a1a0001")


def uid(*parts):
    return str(uuid.uuid5(NS, "/".join(parts)))


ROOT = uid("root")


def extract_symbol(path, name):
    s = open(path, encoding="utf-8").read()
    i = s.find('(symbol "%s"' % name)
    if i < 0:
        raise SystemExit("symbol %s not in %s" % (name, path))
    depth, j, instr = 0, i, False
    while True:
        c = s[j]
        if c == '"' and s[j - 1] != "\\":
            instr = not instr
        elif not instr:
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
                if depth == 0:
                    break
        j += 1
    return s[i:j + 1]


def lib_symbol(lib_id):
    lib, name = lib_id.split(":")
    path = os.path.join(PRJ, "fibula.kicad_sym") if lib == "fibula" else os.path.join(SYSLIB, lib + ".kicad_sym")
    blk = extract_symbol(path, name)
    blk = blk.replace('(symbol "%s"' % name, '(symbol "%s"' % lib_id, 1)
    pins = []
    for m in re.finditer(r'\(pin \w+ \w+\s*\(at ([-\d.]+) ([-\d.]+) (\d+)\).*?\(number "([^"]+)"', blk, re.S):
        pins.append((m.group(4), float(m.group(1)), float(m.group(2)), int(m.group(3))))
    return blk, pins


# symbol placement on an A4 sheet (mm, KiCad schematic coordinates)
PLACE = {
    "U1": (58.42, 88.9),
    "R1": (101.6, 78.74), "R2": (114.3, 78.74),
    "R5": (134.62, 60.96), "R6": (147.32, 60.96),
    "R3": (134.62, 109.22), "R4": (147.32, 109.22),
    "F1": (101.6, 121.92), "C1": (114.3, 121.92),
    "J1": (190.5, 91.44),
}
OUT = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}
STUB = 2.54
FONT = "(effects (font (size 1.27 1.27))"


def fmt(v):
    return ("%.3f" % v).rstrip("0").rstrip(".")


def main():
    out = []
    out.append('(kicad_sch (version 20230121) (generator eeschema)')
    out.append('  (uuid %s)' % ROOT)
    out.append('  (paper "A4")')
    out.append('  (title_block (title "fibula M1 wired relay") (date "2026-11-29") (rev "A")'
               ' (comment 1 "XIAO RP2040 USB host (PIO-USB on GPIO1/GPIO2) -> keyboard USB-C")'
               ' (comment 2 "J1 is a source port: CC pulled up with Rp 56k, VBUS from XIAO 5V via F1"))')
    libs, pinmap = {}, {}
    for ref, (lib_id, *_rest) in PARTS.items():
        if lib_id not in libs:
            libs[lib_id], pinmap[lib_id] = lib_symbol(lib_id)
    out.append('  (lib_symbols')
    for blk in libs.values():
        out.append("    " + blk)
    out.append('  )')

    items = []
    seen_stub = set()
    for ref, (lib_id, value, fp, lcsc, mpn, desc) in PARTS.items():
        X, Y = PLACE[ref]
        props = [("Reference", ref, (X + 3.81, Y - 1.27), False),
                 ("Value", value, (X + 3.81, Y + 1.27), False),
                 ("Footprint", fp, (X, Y + 6), True),
                 ("Datasheet", "~", (X, Y + 8), True),
                 ("LCSC", lcsc, (X, Y + 10), True),
                 ("MPN", mpn, (X, Y + 12), True)]
        if ref in ("U1", "J1"):
            props[0] = ("Reference", ref, (X, Y - 27), False)
            props[1] = ("Value", value, (X, Y - 24.5), False)
        s = ['  (symbol (lib_id "%s") (at %s %s 0) (unit 1)' % (lib_id, fmt(X), fmt(Y)),
             '    (in_bom yes) (on_board yes) (dnp no)',
             '    (uuid %s)' % uid("sym", ref)]
        for name, val, (px, py), hide in props:
            just = "" if ref in ("U1", "J1") or name not in ("Reference", "Value") else " (justify left)"
            s.append('    (property "%s" "%s" (at %s %s 0) %s%s%s))' % (
                name, val, fmt(px), fmt(py), FONT, just, " hide" if hide else ""))
        for num, *_p in pinmap[lib_id]:
            s.append('    (pin "%s" (uuid %s))' % (num, uid("pin", ref, num)))
        s.append('    (instances (project "%s" (path "/%s" (reference "%s") (unit 1))))' % (PROJECT, ROOT, ref))
        s.append('  )')
        items.append("\n".join(s))

        for num, px, py, ang in pinmap[lib_id]:
            ex, ey = X + px, Y - py
            key = (round(ex, 2), round(ey, 2))
            if (ref, num) in NO_CONNECT:
                items.append('  (no_connect (at %s %s) (uuid %s))' % (fmt(ex), fmt(ey), uid("nc", ref, num)))
                continue
            net = pin_net(ref, num)
            if net is None:
                raise SystemExit("pin %s.%s has no net and no NC" % (ref, num))
            if key in seen_stub:
                continue   # stacked pins (USB-C VBUS/GND) share one stub
            seen_stub.add(key)
            dx, dy = OUT[ang]
            lx, ly = ex + dx * STUB, ey + dy * STUB
            items.append('  (wire (pts (xy %s %s) (xy %s %s)) (stroke (width 0) (type default)) (uuid %s))' % (
                fmt(ex), fmt(ey), fmt(lx), fmt(ly), uid("w", ref, num)))
            if (dx, dy) == (1, 0):
                a, j = 0, "left bottom"
            elif (dx, dy) == (-1, 0):
                a, j = 180, "right bottom"
            elif (dx, dy) == (0, -1):
                a, j = 90, "left bottom"
            else:
                a, j = 270, "right bottom"
            items.append('  (label "%s" (at %s %s %d) (fields_autoplaced) %s (justify %s)) (uuid %s))' % (
                net, fmt(lx), fmt(ly), a, FONT, j, uid("lbl", ref, num)))

    notes = [
        (25.4, 152.4, "U1 D7=GPIO1 is D+, D8=GPIO2 is D- (Pico-PIO-USB needs D- = D+ + 1)."),
        (25.4, 157.48, "J1 acts as a USB host port (source): Rp 56k on each CC to VBUS = Default USB power."),
        (25.4, 162.56, "R3/R4 15k are the USB 2.0 host pull-downs (breadboard used 22k; both work)."),
        (25.4, 167.64, "All SMD parts on the bottom side for one-side JLCPCB assembly; U1 hand-soldered on top."),
    ]
    for x, y, t in notes:
        items.append('  (text "%s" (at %s %s 0) %s (justify left bottom)) (uuid %s))' % (
            t, fmt(x), fmt(y), FONT, uid("txt", t)))

    out.extend(items)
    out.append('  (sheet_instances (path "/" (page "1")))')
    out.append(')')
    path = os.path.join(PRJ, PROJECT + ".kicad_sch")
    open(path, "w", encoding="utf-8").write("\n".join(out) + "\n")
    print("wrote", path)


if __name__ == "__main__":
    main()
