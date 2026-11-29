#!/bin/bash
# fibula ローカル開発用: ビルド・書き込み・シリアルログ
#
#   tools/fw.sh setup                 arduino-cli のコアとライブラリを CI と同じ版で入れる
#   tools/fw.sh build  <blink|passthrough>
#   tools/fw.sh flash  <blink|passthrough>   ビルドして書き込む（BOOT ボタン不要の場合あり）
#   tools/fw.sh log    [秒数]               シリアルログを表示（省略時は Ctrl-C まで）
#
# 書き込み: RPI-RP2 が見えていればそこへコピー。見えなければシリアルポートを
# 1200bps で開閉してブートローダーに入れる（arduino-pico の機能）。
# どちらも無理なら B を押しながら挿し直す。
set -eu
cd "$(dirname "$0")/.."

CORE_VERSION="6.4.0"
PIO_USB_VERSION="0.7.3"
BOARD="rp2040:rp2040:seeed_xiao_rp2040"
VOL="/Volumes/RPI-RP2"

fqbn() {
  case "$1" in
    blink) echo "$BOARD" ;;
    passthrough) echo "$BOARD:freq=120,usbstack=tinyusb,flash=2097152_262144" ;;
    *) echo "unknown sketch: $1" >&2; exit 1 ;;
  esac
}

port() { ls /dev/cu.usbmodem* 2>/dev/null | head -1; }

cmd="${1:-}"
case "$cmd" in
  setup)
    arduino-cli config init 2>/dev/null || true
    arduino-cli config add board_manager.additional_urls \
      https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json
    arduino-cli core update-index
    arduino-cli core install "rp2040:rp2040@${CORE_VERSION}"
    arduino-cli lib update-index
    arduino-cli lib install --no-deps "Pico PIO USB@${PIO_USB_VERSION}"
    ;;
  build)
    s="${2:?sketch}"
    arduino-cli compile --fqbn "$(fqbn "$s")" --libraries firmware/libraries --warnings default --output-dir "build/$s" "firmware/$s"
    ;;
  flash)
    s="${2:?sketch}"
    "$0" build "$s"
    if [ ! -d "$VOL" ]; then
      p="$(port)"
      if [ -z "$p" ]; then
        echo "XIAO が見つからない。B を押したまま USB を挿し直して、もう一度実行して" >&2
        exit 1
      fi
      echo "1200bps touch: $p"
      stty -f "$p" 1200 || true
      for _ in $(seq 1 50); do [ -d "$VOL" ] && break; sleep 0.2; done
    fi
    [ -d "$VOL" ] || { echo "RPI-RP2 が出てこない。B を押したまま挿し直して" >&2; exit 1; }
    # マウント直後は書き込めないことがあるので数回やり直す
    for i in $(seq 1 10); do
      cp -X "build/$s/$s.ino.uf2" "$VOL/" 2>/dev/null && break
      [ "$i" = 10 ] && { echo "RPI-RP2 に書き込めない" >&2; exit 1; }
      sleep 0.5
    done
    echo "書き込み完了: $s"
    ;;
  log)
    secs="${2:-0}"
    for _ in $(seq 1 50); do [ -n "$(port)" ] && break; sleep 0.2; done
    p="$(port)"
    [ -n "$p" ] || { echo "シリアルポートが無い" >&2; exit 1; }
    echo "--- $p ---"
    stty -f "$p" 115200 raw -echo
    if [ "$secs" -gt 0 ]; then
      cat "$p" & pid=$!
      sleep "$secs"; kill "$pid" 2>/dev/null || true
    else
      exec cat "$p"
    fi
    ;;
  *)
    sed -n 2,10p "$0"; exit 1 ;;
esac
