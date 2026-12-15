# fibula

親指シフト対応の USB キーボード中継機（ハードウェア版 Karabiner）。
キーボードと Mac / iPad の間に挟むと、Karabiner-Elements と同じキー変換をハードウェアだけで行う。iPad のように Karabiner が入らない機器でも、いつもの配列で打てる。

```
キーボード ──USB──> [USB-C DIP] ──D+/D−──> XIAO RP2040 ──USB-C──> Mac / iPad
                                            ├ PIO-USB でキーボードを受ける（ホスト）
                                            ├ 変換して HID キーボードとして送る（デバイス）
                                            └ 設定用の USB ドライブ「FIBULA」も見せる
```

## できること（M1・有線版、2026-11 時点で実機確認済み）

- キーボードの入力を中継（HHKB Professional Hybrid Type-S で確認。Mac・iPad とも可）
- `karabiner.json` から変換した設定でのキー変換
  - キーの単純な入れ替え（例：右手側を2列ずらす oz2 配列）
  - 2キーの同時押し（親指シフト / NICOLA、shioシフト）
  - 修飾キー付きのルール（例：Ctrl+H → Backspace）
- 設定ファイルの差し替えは USB ドライブに保存するだけ（iPad の「ファイル」アプリでも可）。約1.5秒で反映
- iPad の Caps Lock 状態をキーボードの LED に返す

## 使い方

1. **設定ファイルを作る**：Web UI（`web/index.html`、GitHub Pages で公開）で `karabiner.json` を読み込み、プロファイルを選んで `config.txt` をダウンロード
   - 手元なら `node tools/karabiner2fibula.mjs karabiner.json <プロファイル番号> [--device 04fe:0022] > config.txt` でも同じものができる
2. fibula を Mac か iPad につなぐと **FIBULA** というドライブが出る。そこに `config.txt` を上書き保存
3. 日本語入力を **かなキー** でオンにする（英数キーでオフ）

### 本体 LED

| 表示 | 意味 |
|---|---|
| 青がゆっくり点滅 | キーボード待ち |
| 緑の点灯 | キーボード接続中・英数モード |
| 青の点灯 | キーボード接続中・かなモード（親指シフトのルールが効く） |
| 赤が一瞬光る | キー入力を受けた |
| 赤が速く点滅 | CPU クロックの設定ミス（ビルド設定を確認） |

別に赤い電源 LED が常に点いている。

### かなモードについて（重要）

fibula は OS の入力モードを知ることができない。そのため、**通したかなキー（lang1）でかなモード、英数キー（lang2）で英数モード** と自分で覚えている。地球儀キー・Ctrl+Space・マウスで入力モードを切り替えるとずれるので、LED を見て、ずれていたらかな / 英数キーを1回押す。

## Karabiner から再現できないもの

| Karabiner の機能 | fibula |
|---|---|
| アプリごとの条件（`frontmost_application_if`） | どのアプリが前面かはハードからわからないので、スキップ（Web UI で「常に適用」も選べる）。`_unless` は常に適用 |
| 入力ソース条件（`input_source_if`） | 日本語入力の条件だけ、上の「かなモード」で代用 |
| Apple の fn キーへの変換 | 普通の HID キーボードとしては送れないのでスキップ |
| `to_delayed_action`、3キー以上の同時押し、`simultaneous_options`、`shell_command`、メディアキー出力など | 未対応（スキップ・注意の一覧に出る） |
| 同時押しルールの `to_if_alone` など | 無視（同時押しは `to` だけ） |

Mac 向けに Option+キーで記号を出すルールは、iPad で同じ記号になるとは限らない。記号は OS 側のキーボード配列が JIS である前提。

## config.txt の書式（fibula 2）

Web UI が作るので手で書く必要はないが、ファームウェアが読むのはこれだけ。数字は USB HID のキーコード（16進）。行頭の空白は無視される。

```
fibula 2                      # 先頭に必須（旧形式 fibula 1 は読まない。Web UI で作り直す）
threshold 35                  # 同時押しの判定時間（ms）
alone_timeout 1000            # to_if_alone の制限時間（ms）
held_threshold 500            # to_if_held_down までの時間（ms）
kana_on 90 / kana_off 91      # かなモード（変数 v0）を切り替えるキー
debug 1                       # 打鍵ログをシリアルに出す（省略可）
device 1 04fe 0022            # キーボード 1（vid pid、ffff は何でも）。末尾に ignore で変換しない
remap * 39 e0                 # 全キーボード：caps_lock → left_control
remap 1 39 39                 # キーボード 1 だけ：caps_lock はそのまま（全体の設定を上書き）
rule - * e0                   # ルール：<必須の修飾> <あってもよい修飾> <キー>[+<キー>]
 if v1=1 d!2                  #   条件：変数 v1 が 1、キーボード 2 ではない（v1!0 で「0 でない」）
 param sim 40 alone 200       #   このルールだけの時間設定
 to 01:00                     #   押したとき（最後のキーは押している間ずっと押す。norepeat で1回だけ）
 alone 29                     #   単独で押して離したとき（to_if_alone）
 held 02:00                   #   長押ししたとき（to_if_held_down）
 up v1=0                      #   離したとき（to_after_key_up）
```

- 修飾は C（Ctrl）S（Shift）A（Alt/Option）G（Cmd）。左右は区別しない。`-` はなし、`*` は何でも
- 出力は `kk` か `mm:kk`（mm は HID の修飾バイト。01 = 左 Ctrl、02 = 左 Shift、04 = 左 Option、08 = 左 Cmd）。`v3=1` は変数の設定
- ルールは上から順に見て、最初に合ったものを使う（Karabiner と同じ）。処理の順番は「remap → rule」。ルールの修飾キー判定には、ほかのルールが出している修飾キーも含む（Karabiner と同じ）
- エンジンのテスト：`c++ -std=c++17 tests/keymap_test.cpp -o /tmp/t && /tmp/t tests/features.txt`

## ファームウェア

| ファイル | 中身 |
|---|---|
| `firmware/blink/` | 書き込み確認用。本体の RGB LED を 赤→緑→青 と0.5秒ずつ点灯する |
| `firmware/passthrough/` | 有線版の本体。`passthrough.ino`（USB の中継）、`config_drive.h`（FIBULA ドライブ） |
| `firmware/wireless/` | 無線版の本体（XIAO ESP32S3、試作中） |
| `firmware/libraries/fibula_core/` | 有線・無線共通の変換エンジン `keymap.h` |

構成は arduino-pico コア（earlephilhower）＋ Adafruit TinyUSB ＋ Pico-PIO-USB。
Adafruit が「PIO-USB でキーボードを受けて本体 USB から HID として出す」公式サンプルをこの構成で出していて、実績が一番多いため。

- core1：キーボード側の USB ホスト（PIO-USB）。生のレポートを core0 に渡すだけ
- core0：iPad 側の USB デバイス、変換エンジン、FIBULA ドライブ、LED

### UF2 の入手（ローカル環境なしで OK）

GitHub の **Actions** → `build` の実行 → **Artifacts** の `fibula-uf2` をダウンロード（要ログイン）。`fibula-blink.uf2` と `fibula-passthrough.uf2` が入っている。

### 書き込み

1. XIAO の **B**（BOOT）ボタンを押したまま USB-C で Mac につなぐ（つないだままなら「B を押したまま R を押して離す」）
2. `RPI-RP2` ドライブに UF2 をドラッグ＆ドロップ

書き換えても FIBULA の中身（config.txt）は残る。

### 手元でビルド・書き込み（Mac）

```sh
brew install arduino-cli
tools/fw.sh setup                 # CI と同じ版のコアとライブラリを入れる
tools/fw.sh flash passthrough     # ビルドして書き込み（動いている fibula なら B ボタン不要）
tools/fw.sh log 10                # シリアルログを10秒表示
```

ビルド設定（`tools/fw.sh` と CI で同じ）：ボード Seeed XIAO RP2040、USB Stack **Adafruit TinyUSB**、CPU **120 MHz**（PIO-USB は 12 MHz の倍数が必要）、Flash **2MB（FS 256KB）**。ライブラリ Pico PIO USB 0.7.3、コア arduino-pico 6.4.0。

## 配線（M1 有線版）

ピン番号は arduino-pico のボード定義（`variants/seeed_xiao_rp2040/pins_arduino.h`）で確認した。

| XIAO の刻印 | GPIO | 用途 |
|---|---|---|
| D7（RX） | GP1 | キーボード D+ |
| D8（SCK） | GP2 | キーボード D− |
| 5V | – | キーボードへの 5V（ポリスイッチ経由） |
| GND | – | 共通 GND |

PIO-USB は「D− = D+ の次の GPIO」が条件。GP1 / GP2 はこれを満たしている。（当初は D6/D7 = GP0/GP1 だったが、ブレッドボード組み立て時に D7/D8 に変更）

### USB-C DIP（秋月 113080）との接続

```
XIAO D7 (GP1) ──[22Ω]──┬── DIP D+
                        └─[22kΩ]── GND
XIAO D8 (GP2) ──[22Ω]──┬── DIP D−
                        └─[22kΩ]── GND

XIAO 5V ──[MF-R050]──┬── DIP VBUS
                      ├─[100µF]── GND   （電解コンデンサ。− 側の帯を GND に）
                      ├─[47kΩ]─[10kΩ]── DIP CC1
                      └─[47kΩ]─[10kΩ]── DIP CC2

XIAO GND ──────────── DIP GND（2本とも）
```

- 22kΩ のプルダウンは DIP 側（22Ω とコネクタの間）に置く。USB 規格のホスト側プルダウンは 14.25〜24.8kΩ なので 22kΩ で規格内。
- **CC の抵抗は CC1 と CC2 に1組ずつ、計2組（4本）**。1組を CC1・CC2 で共有しないこと。
  - 5V への 56kΩ プルアップは、USB Type-C 規格の「電源側（ソース）が Default USB Power を名乗る Rp」の値そのもの。今回の計画は方向として正しい。47k+10k=57k は 56k±20% の範囲内。
  - キーボード側は CC に 5.1kΩ（Rd）を持っているので、挿すと片方の CC が約 0.41V（= 5V × 5.1 / (57 + 5.1)）になる。テスターでの確認に使える。
  - 規格どおりにするなら「キーボードを検出してから VBUS を出す」必要があるが、この回路は VBUS を常に出している。キーボード相手ならほぼ問題にならないが、厳密には規格外。

## わかっている制約・リスク

- **XIAO 5V ピンの電流上限は未確認**。キーボードの電流は Mac / iPad のポートから XIAO を通って流れる。テスターでの実測はまだ。ポリスイッチ MF-R050 は 0.5A 保持・1A で遮断
- **ブートプロトコルで受けている**ので、同時押しは 6 キー（＋修飾キー）まで。メディアキーや独自インターフェースのキーは通らない
- 設定ファイルを保存している瞬間は、フラッシュ書き込みのためキーボード側の処理が一瞬止まる（実用上は問題なかった）
- ハブ内蔵キーボード、iPad のスリープ解除（リモートウェイクアップ）は未確認
- iPad にはキーボードのほかに、シリアル（デバッグログ用）と USB ドライブとしても見える
- 回路はブレッドボード上。USB Type-C 規格上は「キーボードを検出してから VBUS を出す」べきだが、常時出している

## 無線版（試作中）

```
Bluetooth キーボード ──BLE──> XIAO ESP32S3 ──USB-C（給電＋USB キーボード）──> Mac / iPad
```

- 部品は XIAO ESP32S3 と付属アンテナだけ（はんだ付け不要）。**アンテナは必ずつなぐ**
- 動作確認：HHKB Professional HYBRID Type-S → Mac
- ペアリング：キーボードをペアリングモードにすると自動で接続。パスキーを求められたらキーボードで `123456` と Enter。以後は自動で再接続
- 変換エンジンは有線版と共通（`firmware/libraries/fibula_core`）。設定ドライブ FIBULA も有線版と同じ使い方（左 Ctrl + 左 Shift + Esc で表示、取り出すと非表示）。表示中は XIAO のオレンジ LED が速く点滅
- 設定はフラッシュの FAT 領域（1MB、`firmware/wireless/partitions.csv`）に入る。ブロックサイズは 4096 バイト（Mac では確認済み、iPad は未確認）
- HHKB はブートプロトコルだと数キーで送信が止まるため、レポートプロトコルで受けている。8 バイトの入力レポートだけを使うので、それ以外の形式のキーボードは未対応
- **Apple Magic Keyboard（0x0321）は無線では使えない見込み**。BLE のスキャンに出てこず、Mac 側の表示も Bluetooth Low Energy ではなく Bluetooth（Classic と判断）。ESP32-S3 は BLE 専用。使うなら有線版に USB でつなぐ（未確認）
- 調査用のシリアルコマンド：`d` で受信レポートと、スキャンで見えた名前付きの機器をログに出す（もう一度で停止）。`c` でペアリング情報を消す
- ビルド：`arduino-cli compile --fqbn esp32:esp32:XIAO_ESP32S3:USBMode=default,CDCOnBoot=default --libraries firmware/libraries firmware/wireless`（NimBLE-Arduino 2.6.0）

## 次の段階

- 無線版：iPad での確認、かなモードの表示、config.txt v2 の実機確認
- 有線版：config.txt v2 対応ファームウェアの実機確認、小型化（発注用基板は `hardware/fibula-m1/`）、消費電力の実測
