#!/usr/bin/env bash
# Regenerate everything: schematic, board, DRC, JLCPCB files, pictures.
# Needs KiCad 7 (kicad-cli + pcbnew Python) and rsvg-convert.
set -euo pipefail
cd "$(dirname "$0")/.."
export KICAD7_FOOTPRINT_DIR=${KICAD7_FOOTPRINT_DIR:-/usr/share/kicad/footprints}
export KICAD7_SYMBOL_DIR=${KICAD7_SYMBOL_DIR:-/usr/share/kicad/symbols}

PCB=fibula-m1.kicad_pcb
SCH=fibula-m1.kicad_sch
OUT=production
GB=$OUT/gerber
rm -rf "$OUT" docs
mkdir -p "$GB" docs

python3 scripts/gen_sch.py
python3 scripts/gen_pcb.py
python3 scripts/drc.py "$OUT/drc-report.txt"

# schematic
kicad-cli sch export pdf -o docs/schematic.pdf "$SCH" >/dev/null
kicad-cli sch export svg -o docs "$SCH" >/dev/null
rsvg-convert -z 2 -b white docs/fibula-m1.svg -o docs/schematic.png && rm docs/fibula-m1.svg
kicad-cli sch export netlist -o "$OUT/fibula-m1.net" "$SCH" >/dev/null
python3 scripts/check_netlist.py "$OUT/fibula-m1.net" | tee "$OUT/netlist-check.txt"

# JLCPCB: Gerbers (Protel extensions) + Excellon drill, zipped together
kicad-cli pcb export gerbers -o "$GB/" \
  -l F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts \
  --subtract-soldermask "$PCB" >/dev/null
kicad-cli pcb export drill -o "$GB/" --format excellon --excellon-units mm \
  --excellon-separate-th --excellon-oval-format route "$PCB" >/dev/null
(cd "$GB" && zip -q -r ../fibula-m1-gerber.zip .)

# placement (bottom side) -> JLCPCB CPL, plus the BOM
kicad-cli pcb export pos -o "$OUT/kicad-pos-bottom.csv" --side back --format csv --units mm "$PCB" >/dev/null
python3 scripts/jlc_bom_cpl.py "$OUT/kicad-pos-bottom.csv" "$OUT"

# pictures
for side in top bottom; do
  if [ $side = top ]; then
    L=F.Cu,F.Mask,F.SilkS,F.Fab,Edge.Cuts; M=""
  else
    L=B.Cu,B.Mask,B.SilkS,B.Fab,Edge.Cuts; M="--mirror"
  fi
  kicad-cli pcb export svg -o docs/pcb-$side.svg -l $L $M --exclude-drawing-sheet --page-size-mode 2 "$PCB" >/dev/null
  rsvg-convert -z 12 -b white docs/pcb-$side.svg -o docs/pcb-$side.png && rm docs/pcb-$side.svg
done
kicad-cli pcb export pdf -o docs/assembly-bottom.pdf -l B.Fab,B.SilkS,Edge.Cuts --mirror "$PCB" >/dev/null
kicad-cli pcb export pdf -o docs/assembly-top.pdf -l F.Fab,F.SilkS,Edge.Cuts "$PCB" >/dev/null
echo "done"
