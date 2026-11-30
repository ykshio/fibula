// fibula 有線版ケース：ユニバーサル基板版（秋月 100517 を割った約 22.9 × 53.8 mm の基板）
//
// 出力例:
//   openscad -D 'part="tray"' -o stl/universal-tray.stl fibula_case_universal.scad
//   openscad -D 'part="lid"'  -o stl/universal-lid.stl  fibula_case_universal.scad
//
// variant = 1 … 案1（全部立て実装、約 22.9 × 53.8 mm、21 行目で割る）
// variant = 2 … 案2（XIAO の下に抵抗2本、約 22.9 × 48.7 mm、19 行目で割る）
// 部品の位置は fibula 基板レイアウトの layout.py / layout2.py と同じ。

include <fibula_case_defaults.scad>

variant = 1;
P  = 2.54;
R  = variant == 2 ? 14 : 16;  // DIP キットのピン列の行

// ---------- 基板 ----------
bw = 22.86;                   // 左右の辺から A・H 列の中心まで各 2.54
bl = 2.98 + (R + 4) * P;      // 上辺から 1 行目まで 2.98、R+5 行目の中心で割る（53.78 / 48.70）
bt = 1.6;                     // 仮定：秋月のガラエポ基板の一般的な厚さ

// 穴の位置（A..H 列, 1..20 行）
function cx(i) = P + i * P;               // 列 A=0 … H=7
function ry(r) = 2.98 + (r - 1) * P;      // 行

// ---------- 載っている部品の高さ（仮定を含む） ----------
xiao_so = 2.54;   // ピンヘッダの黒い樹脂の厚さ（XIAO 基板の下面まで）
xiao_t  = 1.0;    // 仮定：XIAO の基板厚
dip_so  = 2.54;   // DIP キットもピンヘッダで浮かせて実装（じか付けなら 0）
dip_t   = 1.6;    // 仮定：DIP キットの基板厚
usbc_w = 8.94; usbc_h = 3.26; usbc_len = 7.35;   // USB-C レセプタクルの外形（一般値）
xiao_usb_over = 1.4;          // XIAO 基板から USB-C が出る量（Seeed OPL フットプリントの値）
dip_over = 0.4;               // DIP キットが基板の下辺から出る量（配置図から）
dip_usb_over = 1.1;           // DIP キットの辺から USB-C が出る量（秋月の図から読み取り）
tall_h = 13.0;                // 立てた 100µF・ヒューズの高さの目安

xiao_x0 = cx(0) - 1.27; xiao_y0 = ry(1) - 2.88;   // XIAO 外形 17.78 × 21
dip_y1 = bl + dip_over; dip_y0 = dip_y1 - 15;     // DIP キット 20 × 15
dip_x0 = cx(3) - 10;

// ---------- ケース ----------
bottom_clear = 2.0;           // はんだ面の配線と足（足は 1.5 mm 以下に切る）
top_clear    = tall_h + 0.3;

usb_a = [cx(3), xiao_so + xiao_t + usbc_h / 2, xiao_y0 - xiao_usb_over];
usb_b = [cx(3), dip_so + dip_t + usbc_h / 2, dip_y1 + dip_usb_over];

ledges = [[-1, 0, 0.9, bl], [bw - 0.9, 0, bw + 1, bl]];       // 左右の端 0.9 mm に載せる
stops0 = [[-1, -6, 4.5, -gap], [16, -6, bw + 1, -gap],          // 前後のずれ止め（USB の左右）
          [-1, bl + gap, 4.5, bl + 6], [16, bl + gap, bw + 1, bl + 6]];
stops = [for (s = stops0) [s[0], s[1], s[2], s[3], 1.2]];   // 基板上面から 1.2 mm

// ふたから基板の端を押さえる柱（部品のない帯だけ）

pillars = variant == 2 ?
          [[-1, 4, 0.85, 16], [21.6, 4, bw + 1, 16],       // XIAO の左右
           [-1, 22, 0.6, 33],                              // 左・R7/R8 の外側
           [21.2, 31, bw + 1, bl - 1.5]]                   // 右・ヒューズの下〜DIP キットの横
        : [[-1, 4, 0.85, 16], [21.6, 4, bw + 1, 16],       // XIAO の左右
           [-1, 22, 0.6, 36],                              // 左・R7/R8 の外側
           [21.6, 31, bw + 1, 37],                         // 右・ヒューズの下
           [21.2, 42, bw + 1, bl - 1.5]];                  // 右・DIP キットの横

lip_cuts = [[19, 20, bw + 2, 31.5]]; // 右の壁際に立つヒューズをよける
bosses = [];
window = [cx(3) - 7, xiao_y0 + 0.5, cx(3) + 7, xiao_y0 + 7.9];  // XIAO の USB 側（ボタンと LED）


// ---------- 中の部品（目安） ----------
module res_body(c, r) { translate([cx(c), ry(r), zt()]) cylinder(r = 1.2, h = 10); }
module ghost() {
    color("#2e6b4f") {
        difference() {   // 基板
            box(0, 0, zb(), bw, bl, zt());
        }
    }
    // XIAO
    color("#1f3d33") box(xiao_x0, xiao_y0, zt() + xiao_so, xiao_x0 + 17.78, xiao_y0 + 21, zt() + xiao_so + xiao_t);
    color("#b0b0b0") translate([cx(3) - usbc_w / 2, usb_a[2], zt() + xiao_so + xiao_t])
        cube([usbc_w, usbc_len, usbc_h]);
    // ピンヘッダの樹脂
    color("#222") for (c = [0, 6]) box(cx(c) - 1.25, ry(1) - 1.27, zt(), cx(c) + 1.25, ry(7) + 1.27, zt() + xiao_so);
    // DIP キット
    color("#2b4f8c") box(dip_x0, dip_y0, zt() + dip_so, dip_x0 + 20, dip_y1, zt() + dip_so + dip_t);
    color("#b0b0b0") translate([cx(3) - usbc_w / 2, usb_b[2] - usbc_len, zt() + dip_so + dip_t])
        cube([usbc_w, usbc_len, usbc_h]);
    color("#222") {
        box(cx(0) - 1.27, ry(R) - 1.25, zt(), cx(6) + 1.27, ry(R) + 1.25, zt() + dip_so);
        for (c = [0, 6]) box(cx(c) - 1.25, ry(R + 3) - 1.27, zt(), cx(c) + 1.25, ry(R + 4) + 1.27, zt() + dip_so);
    }
    // 100µF（案1: C11–D11 の間、案2: C10 の上に立てる）
    color("#33405a") translate(variant == 2 ? [cx(2), ry(10), zt()] : [(cx(2) + cx(3)) / 2, ry(11), zt()])
        cylinder(d = 6.3, h = 12);
    // ヒューズ（H9–H11、立てる）
    color("#d9a531") box(cx(7) - 1.5, ry(10) - 3.7, zt(), cx(7) + 1.5, ry(10) + 3.7, zt() + tall_h);
    // 抵抗（立てる）
    color("#e7dcc0") {
        if (variant == 2) {
            res_body(4, 9); res_body(5, 12); res_body(4, 11); res_body(3, 12);
            res_body(0, 10); res_body(0, 12);
            box(cx(3) - 1.2, ry(1.5), zt(), cx(3) + 1.2, ry(4.5), zt() + 2.3);   // R5（寝かせる）
            box(cx(2) - 1.2, ry(4.5), zt(), cx(2) + 1.2, ry(7.5), zt() + 2.3);   // R6（寝かせる）
        } else {
            res_body(4, 10); res_body(5, 12); res_body(4, 13); res_body(5, 14);
            res_body(1, 13); res_body(2, 14); res_body(0, 10); res_body(0, 12);
        }
    }
    // はんだ面の配線・足（下に 2 mm）
    color("#999", 0.6) box(1.6, 1.0, zb() - 2.0, bw - 1.6, bl - 1.0, zb());
}

include <fibula_case_lib.scad>

render_part();
