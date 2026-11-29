# fibula

親指シフト対応の USB-C キーボード中継機（ハードウェア版 Karabiner）。
キーボードと iPad の間に挟み、キー入力を中継・変換する。

いまの段階（M1・有線版）は **キーをそのまま iPad に通す** ところまで。親指シフト変換は次の段階で入れる。

```
キーボード ──USB-C──> [USB-C DIP] ──D+/D−──> XIAO RP2040 (PIO-USBでホスト)
                                              XIAO RP2040 (本体USB-Cでデバイス) ──USB-C──> iPad
```

## ファームウェア

| ファイル | 中身 |
|---|---|
| `firmware/blink/` | 書き込み確認用。本体の RGB LED を 赤→緑→青 と0.5秒ずつ点灯する |
| `firmware/passthrough/` | キー素通し。キーボードの入力をそのまま iPad に送る。iPad 側の Caps Lock 状態はキーボードの LED に返す |

構成は arduino-pico コア（earlephilhower）＋ Adafruit TinyUSB ＋ Pico-PIO-USB。
この組み合わせを選んだのは、Adafruit が「PIO-USB でキーボードを受けて本体 USB から HID として出す」公式サンプル（`hid_remapper`）をこの構成で出していて、実績が一番多いから。arduino-cli で CI ビルドしやすく、iPad からでも UF2 を取れる。

### UF2 の入手（ローカル環境なしで OK）

1. GitHub の **Actions** タブ → いちばん上の `build` の実行を開く
2. 下の **Artifacts** にある `fibula-uf2` をダウンロード（zip。GitHub にログインが必要）
3. 展開すると `fibula-blink.uf2` と `fibula-passthrough.uf2` が入っている

### 書き込み

1. XIAO の **B**（BOOT）ボタンを押したまま USB-C で Mac につなぐ（つないだ後に離す）
   - つないだままなら「B を押したまま R（RESET）を押して離す」でも入れる
2. `RPI-RP2` というドライブが出る
3. UF2 ファイルをドラッグ＆ドロップ。自動で再起動して動き出す

iPad の「ファイル」アプリでも `RPI-RP2` が見えれば同じように書けるはずだが、未確認。確実なのは Mac。

### 手元でビルドする場合（Arduino IDE）

- ボードマネージャ URL: `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
- ボード: **Seeed XIAO RP2040**
- passthrough だけ次の設定が必須
  - Tools → USB Stack: **Adafruit TinyUSB**
  - Tools → CPU Speed: **120 MHz**（12 MHz の倍数でないと PIO-USB が動かない。既定の 200 MHz は不可）
- ライブラリ: **Pico PIO USB**（CI では 0.7.3、コアは arduino-pico 6.4.0。依存の Adafruit TinyUSB Library は入れず、コア同梱版を使う）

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

## 動作確認の手順

1. **blink** を書き込む → 本体の小さい LED が 赤→緑→青 と巡回すれば書き込み OK
   - 2色点灯・1色消灯のように逆に見えたら、LED のアクティブ Low の想定が違う。教えてほしい
2. **配線チェック（電源を入れる前）**: テスターの導通ブザーで XIAO 5V–GND、DIP VBUS–GND がつながっていないことを確認
3. **passthrough** を書き込み、キーボードを挿さずに Mac につなぐ
   - 青がゆっくり点滅 = キーボード待ち
   - 赤が速く点滅 = CPU クロック設定の間違い（CI の UF2 なら起きないはず）
   - テスターで DIP VBUS が 5V 前後、CC1/CC2 が 5V 前後（キーボードなし）なのを確認
4. キーボードを DIP につなぐ
   - 緑が点灯 = キーボード認識
   - キーを打つと赤が一瞬光り、Mac にそのまま入力される
   - Mac のターミナルで `ls /dev/tty.usbmodem*` → `screen /dev/tty.usbmodemXXXX 115200` でログが見える（VID/PID、プロトコル）
5. Mac で動いたら iPad につなぐ。Caps Lock を押してキーボードの LED が連動するかも見る

## わかっている制約・リスク

- **XIAO 5V ピンの電流上限は未確認**。5V ピンは本体 USB-C の VBUS 由来で、キーボードの電流は iPad のポートから XIAO を通って流れる。M2 でテスターの電流レンジで実測する予定。ポリスイッチ MF-R050 は 0.5A 保持・1A で遮断。
- **PIO-USB は CPU を 12 MHz の倍数で回す必要がある**。今回は 120 MHz（RP2040 の定格内でオーバークロックなし）。240 MHz にする必要は今はない。
- **ブートプロトコルで受けている**ので、同時押しは 6 キー（＋修飾キー）まで。メディアキー（音量など）や独自インターフェースのキーは通らない。キーボード内部で処理される Fn レイヤー（HHKB の Fn など）は普通のキーコードになるので通る。
- ブートプロトコルに対応しない一部のキーボードは動かない可能性がある（ログに `protocol=` が出るので判別できる）。
- マウス・トラックボール類は今は無視している。
- ハブ内蔵キーボードはハブ対応が有効になっているが未確認。
- iPad がスリープ中にキーで起こす（リモートウェイクアップ）処理は入れたが未確認。
- iPad には HID キーボードに加えてシリアル（CDC）デバイスとしても見える。デバッグログ用で、害はない。
- このリポジトリのコードは GitHub Actions でのビルドまでは確認しているが、実機ではまだ動かしていない。

## 次の段階

- `process_report()`（`firmware/passthrough/passthrough.ino`）に親指シフト変換を入れる
- 無線版（XIAO ESP32S3 + BLE）
