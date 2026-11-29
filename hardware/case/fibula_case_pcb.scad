// fibula 有線版ケース：発注基板版（hardware/fibula-m1、20.4 × 28.75 mm、M2 穴 2 つ）
//
// 出力例:
//   openscad -D 'part="tray"' -o stl/pcb-tray.stl fibula_case_pcb.scad
//   openscad -D 'part="lid"'  -o stl/pcb-lid.stl  fibula_case_pcb.scad
//
// XIAO をピンヘッダで挿す（xiao_so = 2.54）前提。キャスタレーションで基板にじか付けするなら
// xiao_so = 0 にすると、天井と XIAO 側の開口が下がる。

include <fibula_case_defaults.scad>

// ---------- 基板（fibula-m1.kicad_pcb の値。原点を基板左上の角に移した） ----------
bw = 20.4;
bl = 28.75;
bt = 1.6;
holes = [[2.2, 25.5], [18.2, 25.5]];   // M2 用 φ2.2

// ---------- 載っている部品（KiCad の配置 + 一般値） ----------
xiao_so = 2.54;   // ピンヘッダの樹脂（キャスタレーションでじか付けなら 0）
xiao_t  = 1.0;    // 仮定：XIAO の基板厚
xiao_cx = 10.2;   // XIAO 中心（KiCad 110.2）
xiao_y0 = 0;      // XIAO 外形の USB 側の辺（基板の上辺と一致）
usbc_w = 8.94; usbc_h = 3.26; usbc_len = 7.35;
xiao_usb_over = 1.4;          // Seeed OPL フットプリントの USB 外形
j1_front = bl + 0.5;          // J1（裏面）の前面。README のとおり下辺から 0.5 mm 出る
c1_h = 5.8;                   // 100µF 6.3 × 5.4 の実装高さ（座を含む目安）
pin_out = 4.4;                // 仮定：ピンヘッダの足が裏へ出る長さ（切ればもっと短い）

// ---------- ケース ----------
bottom_clear = c1_h + 0.5;    // 裏面の 100µF が一番背が高い
top_clear    = max(xiao_so + xiao_t + usbc_h, xiao_so + xiao_t + usbc_h / 2 + usb_open_h / 2) + 0.7;

usb_a = [xiao_cx, xiao_so + xiao_t + usbc_h / 2, xiao_y0 - xiao_usb_over];
usb_b = [10.2, -(bt + usbc_h / 2), j1_front];     // 裏面のレセプタクル

bosses = holes;               // 底からのボス。M2 タッピングで基板ごと留める
ledges = [[-1, 1, 1.1, 12], [bw - 1.1, 1, bw + 1, 12]];   // XIAO 側は左右の端で支える
stops = [[-1, -6, 4.5, -gap, 1.0], [15.9, -6, bw + 1, -gap, 1.0],
         [-1, bl + gap, 4.5, bl + 6, 1.0], [15.9, bl + gap, bw + 1, bl + 6, 1.0]];
pillars = [];
lip_cuts = [];
window = [xiao_cx - 7, xiao_y0 + 0.5, xiao_cx + 7, xiao_y0 + 7.9];

// ---------- 中の部品（目安） ----------
module ghost() {
    color("#2e6b4f") difference() {
        box(0, 0, zb(), bw, bl, zt());
        for (h = holes) translate([h[0], h[1], zb() - 1]) cylinder(d = 2.2, h = bt + 2);
    }
    // XIAO
    color("#1f3d33") box(xiao_cx - 8.9, xiao_y0, zt() + xiao_so, xiao_cx + 8.9, xiao_y0 + 20.975,
                         zt() + xiao_so + xiao_t);
    color("#b0b0b0") translate([xiao_cx - usbc_w / 2, usb_a[2], zt() + xiao_so + xiao_t])
        cube([usbc_w, usbc_len, usbc_h]);
    if (xiao_so > 0) color("#222") {
        for (dx = [-7.62, 7.62]) {
            box(xiao_cx + dx - 1.25, 2.93 - 1.27, zt(), xiao_cx + dx + 1.25, 18.17 + 1.27, zt() + xiao_so);
            for (k = [0 : 6]) translate([xiao_cx + dx, 2.93 + k * 2.54, zb() - pin_out])
                cylinder(d = 0.9, h = pin_out);
        }
    }
    // 裏面
    color("#33405a") box(10.2 - 3.3, 8 - 3.3, zb() - c1_h, 10.2 + 3.3, 8 + 3.3, zb());          // C1
    color("#b0b0b0") box(10.2 - usbc_w / 2, j1_front - usbc_len, zb() - usbc_h, 10.2 + usbc_w / 2, j1_front, zb()); // J1
    color("#d9a531") box(14.6 - 1.6, 2.93 - 0.8, zb() - 0.8, 14.6 + 1.6, 2.93 + 0.8, zb());    // F1
    color("#222") for (p = [[8.45, 16.72], [11.95, 16.72]]) box(p[0] - 0.65, p[1] - 1.0, zb() - 0.6, p[0] + 0.65, p[1] + 1.0, zb());
    color("#222") for (p = [[5.1, 18.17], [5.1, 15.63], [15.3, 18.17], [15.3, 15.63]])
        box(p[0] - 1.0, p[1] - 0.65, zb() - 0.6, p[0] + 1.0, p[1] + 0.65, zb());
    // M2 ネジ（なべ頭の目安 φ3.8 × 1.5）
    color("#777") for (h = holes) {
        translate([h[0], h[1], zt()]) cylinder(d = 3.8, h = 1.5);
    }
}

include <fibula_case_lib.scad>

render_part();
