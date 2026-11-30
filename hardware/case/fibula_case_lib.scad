// fibula 有線版ケース 共通ライブラリ
//
// 座標（上から見た図、基板の部品面が上）:
//   x … 基板の左端が 0、右へ +
//   y … XIAO（iPad 側 USB-C）の辺が 0、キーボード側の辺へ +
//   z … ケース底面の外側が 0、上へ +
// 寸法の単位はすべて mm。
//
// このファイルは関数とモジュールだけを持つ。値は fibula_case_defaults.scad と各版のファイルにある。

// 各版のファイルが定義する値:
//   bw, bl, bt            基板の幅・長さ・厚さ
//   bottom_clear          基板の下の空間
//   top_clear             基板の上面から天井の内側まで
//   usb_a, usb_b          [x 中心, 基板上面からの z 中心（下面側なら負）, コネクタ前面の y]
//                         a が iPad 側（XIAO）、b がキーボード側
//   ledges   [[x0,y0,x1,y1], ...]           基板を下から支える棚
//   stops    [[x0,y0,x1,y1, 基板上面からの高さ], ...]  前後のずれ止め
//   pillars  [[x0,y0,x1,y1], ...]           ふたから基板を押さえる柱
//   bosses   [[x,y], ...]                   ネジ用ボス
//   lip_cuts [[x0,y0,x1,y1], ...]           ふたのリップを切り欠く範囲
//   window   [x0,y0,x1,y1] か []            ふたの窓（ボタンと LED）
//   module ghost()                          中の部品の目安（干渉チェックと完成図用）

// ======================================================================
// 計算で決まる値
// ======================================================================
function zb() = floor_t + bottom_clear;          // 基板の下面
function zt() = zb() + bt;                       // 基板の上面
function in_x0() = -gap;
function in_x1() = bw + gap;
function in_y0() = min(-gap, usb_a[2] - usb_margin);
function in_y1() = max(bl + gap, usb_b[2] + usb_margin);
function ht() = zt() + top_clear;                // トレイの高さ = 天井の内側
function htot() = ht() + roof_t;                 // 全高
function out_x0() = in_x0() - wall;
function out_x1() = in_x1() + wall;
function out_y0() = in_y0() - wall;
function out_y1() = in_y1() + wall;

module rrect(x0, y0, x1, y1, h, r) {
    rr = min(r, (x1 - x0) / 2 - 0.01, (y1 - y0) / 2 - 0.01);
    if (rr <= 0) translate([x0, y0, 0]) cube([x1 - x0, y1 - y0, h]);
    else hull() for (x = [x0 + rr, x1 - rr], y = [y0 + rr, y1 - rr])
        translate([x, y, 0]) cylinder(r = rr, h = h);
}

module box(x0, y0, z0, x1, y1, z1) {
    translate([x0, y0, z0]) cube([x1 - x0, y1 - y0, z1 - z0]);
}

// USB の開口（y 方向に壁を貫く角丸の四角）
module usb_hole(u, y_from, y_to) {
    zc = zt() + u[1];
    // 開口が天井や底にかかるときは、上（下）へ抜いて切り欠きにする。
    // ケースの高さをプラグの根元の大きさに合わせなくて済むので、薄くできる。
    up   = zc + usb_open_h / 2 > ht() - usb_notch_min ? 30 : 0;
    down = zc - usb_open_h / 2 < floor_t + usb_notch_min ? 30 : 0;
    translate([u[0], y_from, zc]) rotate([-90, 0, 0])
        linear_extrude(y_to - y_from)
            offset(r = usb_open_r) offset(delta = -usb_open_r)
                translate([0, (down - up) / 2])
                    square([usb_open_w, usb_open_h + up + down], center = true);
}

module usb_holes() {
    usb_hole(usb_a, out_y0() - 1, in_y0() + 0.01);
    usb_hole(usb_b, in_y1() - 0.01, out_y1() + 1);
}

// リップの出っ張りの位置（長辺の中央、リップ高さの中ほど）
function bump_len() = min(10, (in_y1() - in_y0()) * 0.3);
function bump_z() = ht() - lip_h / 2;
module bumps(r_extra = 0) {
    yc = (in_y0() + in_y1()) / 2;
    for (x = [in_x0(), in_x1()])
        translate([x, yc - (bump_len() + 2 * r_extra) / 2, bump_z()])
            rotate([-90, 0, 0]) cylinder(r = 0.6 + r_extra, h = bump_len() + 2 * r_extra);
}

// ======================================================================
// トレイ（下側）
// ======================================================================
module tray() {
    difference() {
        union() {
            difference() {
                translate([0, 0, 0])
                    rrect(out_x0(), out_y0(), out_x1(), out_y1(), ht(), corner_r);
                box(in_x0(), in_y0(), floor_t, in_x1(), in_y1(), ht() + 1);
            }
            // 棚
            for (l = ledges)
                box(max(l[0], in_x0() - 0.01), max(l[1], in_y0() - 0.01), floor_t - 0.01,
                    min(l[2], in_x1() + 0.01), min(l[3], in_y1() + 0.01), zb());
            // ずれ止め
            for (s = stops)
                box(max(s[0], in_x0() - 0.01), max(s[1], in_y0() - 0.01), floor_t - 0.01,
                    min(s[2], in_x1() + 0.01), min(s[3], in_y1() + 0.01), zt() + s[4]);
            // ネジ用ボス
            for (b = bosses)
                translate([b[0], b[1], floor_t - 0.01]) cylinder(d = boss_od, h = zb() - floor_t + 0.01);
        }
        usb_holes();
        // ボスの下穴（底は抜かない）
        for (b = bosses)
            translate([b[0], b[1], floor_t + 0.6]) cylinder(d = boss_pilot, h = 50);
        // ふたのクリック用の溝
        if (bump > 0) bumps(0.1);
        // ふたを外すための指かけ（長辺の片側、上端の切り欠き）
        translate([out_x1() - wall - 0.5, (in_y0() + in_y1()) / 2 - 4, ht() - 1.0])
            cube([wall + 1, 8, 2]);
    }
}

// ======================================================================
// ふた（上側）。印刷時は天板を下にする
// ======================================================================
module lid() {
    difference() {
        union() {
            // 天板
            translate([0, 0, ht()]) rrect(out_x0(), out_y0(), out_x1(), out_y1(), roof_t, corner_r);
            // リップ
            difference() {
                box(in_x0() + fit, in_y0() + fit, ht() - lip_h, in_x1() - fit, in_y1() - fit, ht() + 0.01);
                box(in_x0() + fit + lip_t, in_y0() + fit + lip_t, ht() - lip_h - 1,
                    in_x1() - fit - lip_t, in_y1() - fit - lip_t, ht() + 1);
                for (c = lip_cuts) box(c[0], c[1], ht() - lip_h - 1, c[2], c[3], ht() - 0.001);
                // USB-C の上ではリップを切る（コネクタが天板のすぐ下まで来るため）
                for (u = [[usb_a, in_y0() - 1, in_y0() + fit + lip_t + 0.5],
                          [usb_b, in_y1() - fit - lip_t - 0.5, in_y1() + 1]])
                    box(u[0][0] - usb_open_w / 2, u[1], ht() - lip_h - 1,
                        u[0][0] + usb_open_w / 2, u[2], ht() - 0.001);
            }
            if (bump > 0) intersection() {
                bumps(0);
                // リップの外側へ bump だけ出す
                box(in_x0() + fit - bump, in_y0(), ht() - lip_h, in_x1() - fit + bump, in_y1(), ht());
            }
            // 押さえの柱
            for (p = pillars)
                box(max(p[0], in_x0() + fit), max(p[1], in_y0() + fit), zt(),
                    min(p[2], in_x1() - fit), min(p[3], in_y1() - fit), ht() + 0.01);
        }
        usb_holes();
        if (len(window) == 4)
            translate([0, 0, ht() - 5]) rrect(window[0], window[1], window[2], window[3], roof_t + 6, 1.0);
        if (label != "")
            translate([(out_x0() + out_x1()) / 2, (out_y0() + out_y1()) / 2 + 6, htot() - label_depth])
                linear_extrude(label_depth + 1)
                    rotate(90) text(label, size = 4.2, halign = "center", valign = "center",
                                    font = "Liberation Sans:style=Bold");
    }
}

// ======================================================================
// 出力
// ======================================================================
module render_part() {
    if (part == "tray") tray();
    else if (part == "lid") translate([0, 0, htot()]) mirror([0, 0, 1]) lid();   // 天板を下に
    else if (part == "assembly") {
        color("#d8d8d0") tray();
        color("#9ab8c8", 0.55) lid();
        ghost();
    } else if (part == "exploded") {
        color("#d8d8d0") tray();
        color("#9ab8c8") translate([0, 0, 18]) lid();
        ghost();
    } else if (part == "clash_tray") intersection() { tray(); ghost(); }
    else if (part == "clash_lid") intersection() { lid(); ghost(); }
}
