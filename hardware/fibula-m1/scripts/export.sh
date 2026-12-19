#!/usr/bin/env bash
# Regenerate everything: schematic, board, DRC, JLCPCB files, pictures.
# Needs KiCad 10 (macOS app) and rsvg-convert. On Linux set KICAD_CLI, KICAD_PYTHON and FPLIB.
set -euo pipefail
cd "$(dirname "$0")/.."
APP=/Applications/KiCad/KiCad.app/Contents
CLI=${KICAD_CLI:-$APP/MacOS/kicad-cli}
PY=${KICAD_PYTHON:-$APP/Frameworks/Python.framework/Versions/Current/bin/python3}
export PYTHONDONTWRITEBYTECODE=1
N=fibula-m1; PCB=$N.kicad_pcb; SCH=$N.kicad_sch; OUT=production; GB=$OUT/gerber
rm -rf "$OUT" docs; mkdir -p "$GB" docs

"$PY" scripts/gen_sch.py
"$PY" scripts/gen_pcb.py
"$CLI" pcb drc --severity-all --units mm -o "$OUT/drc-report.txt" "$PCB" >/dev/null
grep -E "^\*\* Found|^\[" "$OUT/drc-report.txt"

"$CLI" sch export pdf -o docs/schematic.pdf "$SCH" >/dev/null
"$CLI" sch export svg -o docs "$SCH" >/dev/null
rsvg-convert -z 2 -b white docs/$N.svg -o docs/schematic.png 2>/dev/null && rm docs/$N.svg
"$CLI" sch export netlist -o "$OUT/$N.net" "$SCH" >/dev/null
"$PY" scripts/check_netlist.py "$OUT/$N.net" 2>/dev/null | tee "$OUT/netlist-check.txt"

"$CLI" pcb export gerbers -o "$GB/" -l F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts \
  --subtract-soldermask "$PCB" >/dev/null
"$CLI" pcb export drill -o "$GB/" --format excellon --excellon-units mm \
  --excellon-separate-th --excellon-oval-format route "$PCB" >/dev/null
(cd "$GB" && zip -q -r ../$N-gerber.zip .)
"$CLI" pcb export pos -o "$OUT/kicad-pos-top.csv" --side front --format csv --units mm "$PCB" >/dev/null
python3 scripts/jlc_bom_cpl.py "$OUT/kicad-pos-top.csv" "$OUT"

for side in top bottom; do
  if [ $side = top ]; then L=F.Cu,F.Mask,F.SilkS,F.Fab,Edge.Cuts; M=""; else L=B.Cu,B.Mask,B.SilkS,Edge.Cuts; M="--mirror"; fi
  "$CLI" pcb export svg --mode-single -o docs/pcb-$side.svg -l $L $M --exclude-drawing-sheet --page-size-mode 2 "$PCB" >/dev/null
  rsvg-convert -z 12 -b white docs/pcb-$side.svg -o docs/pcb-$side.png 2>/dev/null && rm docs/pcb-$side.svg
  "$CLI" pcb render --side $side --quality high --background opaque -w 1000 -h 1300 -o docs/render-$side.png "$PCB" >/dev/null
done
echo done
