# fibula M1（有線版）基板 rev B とケース

XIAO RP2040 を USB ホストにして、キーボードを USB-C でつなぐ中継基板。部品をすべて表に並べ、2つの USB-C の高さをほぼ揃えた。

![完成イメージ](docs/image-kb.jpg) ![分解図](docs/image-explode.jpg)

**基板もケースも、まだ実物では試していない。**

## 寸法

- 基板：20.4 × 29.2 mm、2層、1.6 mm 厚
- ケース：24.1 × 32.9 × 9.2 mm、ネジなし（ふたを押し込む）
- 2つの USB-C の高さの差：1.0 mm（XIAO の基板の厚さ分）

rev A（部品が裏面、ネジ穴あり）は git の履歴（a4ee885）にある。

## 回路

| 部品 | 値 | LCSC | 役割 |
|---|---|---|---|
| U1 | XIAO RP2040 | （自分で用意） | D7(GPIO1)=D+、D8(GPIO2)=D− |
| J1 | USB-C 16P | C165948 | キーボード側。シールドは GND |
| R1, R2 | 22Ω 0402 | C25092 | D+ / D− の直列抵抗 |
| R3, R4 | 15kΩ 0402 | C25756 | D+ / D− のプルダウン |
| R5, R6 | 56kΩ 0402 | C25796 | CC1 / CC2 のプルアップ |
| F1 | 500mA PTC 1206 | C163512 | 5V → キーボード VBUS の保護 |
| C1 | 100µF 10V タンタル B | C7196 | VBUS の平滑。**＋が XIAO 側** |

ユニバーサル基板で動いた回路との違いは、プルダウン 22k → 15k、CC 47k → 56k（どちらも USB の標準値）と、100µF の種類。

## 発注（JLCPCB）

1. `production/fibula-m1-gerber.zip` をアップロード（2層、1.6 mm）
2. PCB Assembly で **Top Side** を選び、`production/` の bom.csv と cpl.csv を渡す
3. 配置プレビューで向きを必ず確認する（JLC と KiCad で回転の基準が違う部品がある）
   - **C1：帯（＋）が XIAO 側**。逆だと発熱・発火のおそれがある
   - **J1：口が基板の外（KEYBOARD 側）**
   - 正しい向きは `docs/render-top.png` と `docs/image-board.jpg`
4. XIAO は届いてから、ピンヘッダを付けずに基板へ直接はんだ付けする

## ケース

`case/tray.stl` と `case/lid.stl`（天板が下）をそのまま印刷する。寸法は `case/fibula_case.scad`。
XIAO の基板の厚さ（1.0 mm）、ボタンと LED の穴の位置（写真から読み取り）は仮の値。

## 作り直し方

`bash scripts/export.sh`（KiCad 10 と rsvg-convert が必要）。部品とネットは `scripts/design.py`、配置と配線は `scripts/gen_pcb.py`。
DRC に残る警告1件は、J1 の基板外にはみ出すシルク線を消し、端子名を回路図に合わせたため。

XIAO のフットプリント寸法は Seeed Studio の OPL KiCad ライブラリ（CC BY-SA 4.0）による。
