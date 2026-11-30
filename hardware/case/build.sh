#!/usr/bin/env bash
# STL・プレビュー画像・干渉チェックをまとめて作り直す。OpenSCAD 2021.01 以降が必要。
# プレビュー画像は画面のない環境では xvfb-run を使う（無ければ画像だけ飛ばす）。
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p stl docs
tmp=$(mktemp -d)
# ファイル : 追加の -D : 出力名
VARIANTS=("universal:variant=1:universal" "pcb:xiao_so=2.54:pcb" "pcb:xiao_so=0:pcb-direct")
# 案2（48.7 mm）が要るときは "universal:variant=2:universal-b" を足す
run() { openscad "$@" 2>"$tmp/log" || { cat "$tmp/log"; exit 1; }
        if grep -E "WARNING|ERROR" "$tmp/log"; then echo "!! warnings above ($*)"; exit 1; fi; }
for v in "${VARIANTS[@]}"; do
  IFS=: read -r f var name <<<"$v"
  for p in tray lid; do
    run -D "part=\"$p\"" -D "$var" -o "stl/$name-$p.stl" "fibula_case_$f.scad"
  done
  for p in clash_tray clash_lid; do
    # 重なりが無いと空のオブジェクトになり、openscad は STL を出さない（それで正常）
    openscad -D "part=\"$p\"" -D "$var" -o "$tmp/$name-$p.stl" "fibula_case_$f.scad" 2>/dev/null || true
    python3 check_clash.py "$tmp/$name-$p.stl" "$name $p"
  done
  python3 dims.py "stl/$name-tray.stl" "stl/$name-lid.stl" "$name"
done
if command -v xvfb-run >/dev/null; then
  for v in "${VARIANTS[@]}"; do
    IFS=: read -r f var name <<<"$v"
    for p in assembly exploded; do
      xvfb-run -a openscad -q -D "part=\"$p\"" -D "$var" --imgsize=1200,900 --viewall --autocenter \
        --camera=0,0,0,62,0,32,0 --colorscheme=Tomorrow -o "docs/$name-$p.png" "fibula_case_$f.scad"
    done
    xvfb-run -a openscad -q -D 'part="lid"' -D "$var" --imgsize=900,700 --viewall --autocenter \
      --camera=0,0,0,40,0,210,0 --colorscheme=Tomorrow -o "docs/$name-lid-inside.png" "fibula_case_$f.scad"
  done
fi
rm -rf "$tmp"
