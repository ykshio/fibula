// fibula M1 rev B ケース（部品をすべて表に並べた基板用、ネジなし）
// 座標: 上から見て Mac 側を手前(y=0)に置いた向き。x は基板図(KiCad)と左右が逆になる（x = bw - x_kicad）。
$fn = 48;
part = "tray";          // tray | lid | lid_print | clash_tray | clash_lid
bw = 20.4; bl = 29.2; bt = 1.6;
under = 1.0;            // 基板の下（USB-C の脚のはんだの分）
xiao_t = 1.0;           // XIAO の基板厚（仮定）
sh_w = 8.94; sh_h = 3.26;                 // USB-C の殻
over_a = 1.4; over_b = 1.2;               // 基板の端から出る量（a = Mac 側、実測 1.2〜1.4）
wall = 1.6; floor_t = 1.0; roof_t = 1.0; gap = 0.25; fit = 0.15; r = 2.0; c = 0.3;
zb = floor_t + under; zt = zb + bt;
ht = zt + xiao_t + sh_h + c; hm = ht + roof_t;
za = zt + xiao_t + sh_h / 2; zk = zt + sh_h / 2;   // 2つの口の中心の高さ
x0 = -gap; x1 = bw + gap; y0 = -gap; y1 = bl + gap; cx = bw / 2;
lip_h = 1.8; lip_t = 0.9; bump = 0.3;
btn = [[cx - 4.2, 19.0], [cx + 4.2, 19.0]];
led = [4.5, 1.6, 5.4];  // x, y の始め, y の終わり
module rr(a, b, d, e, h, q) translate([a + q, b + q, 0]) linear_extrude(h) offset(q) square([d - a - 2 * q, e - b - 2 * q]);
module bx(a, b, z, d, e, w) translate([a, b, z]) cube([d - a, e - b, w - z]);
module cap(z, ya, yb, g) translate([cx, ya, z]) rotate([-90, 0, 0]) linear_extrude(yb - ya)
    offset(1.25 + g) square([sh_w - 2.5, sh_h - 2.5], center = true);
// 殻の通り道：下は殻の形、上は開けて基板を上から落とせるようにする
module slot(z, ya, yb) { cap(z, ya, yb, c); bx(cx - sh_w / 2 - c, ya, z, cx + sh_w / 2 + c, yb, ht + 1); }
module bumps(e) for (x = [x0, x1]) for (y = [8, 22.5]) translate([x, y - 4 - e, ht - 1.0]) rotate([-90, 0, 0]) cylinder(r = 0.55 + e, h = 8 + 2 * e);
module tray() difference() {
    union() {
        difference() { rr(x0 - wall, y0 - wall, x1 + wall, y1 + wall, ht, r); bx(x0, y0, floor_t, x1, y1, ht + 1); }
        for (s = [[x0, 0.5, 1.0, 19.5], [bw - 1.0, 0.5, x1, 19.5], [x0, 24, 3.5, y1], [bw - 3.5, 24, x1, y1]]) bx(s[0], s[1], floor_t - .01, s[2], s[3], zb);
    }
    slot(za, y0 - wall - 1, y0 + .01); slot(zk, y1 - .01, y1 + wall + 1);
    bumps(0.1);
    bx(x1 + .6, 11.5, ht - .8, x1 + wall + 1, 18.5, ht + 1);      // 爪をかける切り欠き
}
module tongue(z, ya, yb) difference() {
    bx(cx - sh_w / 2 - c + .12, ya, z, cx + sh_w / 2 + c - .12, yb, ht + .01);
    cap(z, ya - 1, yb + 1, c);
}
module laptop() { difference() { square([5, 3.4], center = true); square([4, 2.4], center = true); } translate([0, -2.4]) square([7, .7], center = true); }
module kbd() difference() { square([8, 4], center = true); for (i = [-2.6:1.3:2.6], j = [.9]) translate([i, j]) square([.8, .8], center = true); translate([0, -.8]) square([4, .8], center = true); }
module lid() difference() {
    union() {
        translate([0, 0, ht]) rr(x0 - wall, y0 - wall, x1 + wall, y1 + wall, roof_t, r);
        difference() {
            bx(x0 + fit, y0 + fit, ht - lip_h, x1 - fit, y1 - fit, ht + .01);
            bx(x0 + fit + lip_t, y0 + fit + lip_t, 0, x1 - fit - lip_t, y1 - fit - lip_t, ht + 1);
            bx(cx - 5.2, y0 - 1, 0, cx + 5.2, 3, ht); bx(cx - 5.2, y1 - 3, 0, cx + 5.2, y1 + 1, ht);
        }
        intersection() { bumps(0); bx(x0 + fit - bump, 0, ht - lip_h, x1 - fit + bump, bl, ht); }
        tongue(za, y0 - wall, y0); tongue(zk, y1, y1 + wall);
        for (x = [1.0, bw - 1.0]) translate([x, 28.3, zt + .1]) cylinder(d = 1.5, h = ht - zt);   // 基板の押さえ
    }
    for (b = btn) translate([b[0], b[1], ht - 1]) cylinder(d = 3, h = 4);
    hull() for (y = [led[1] + .9, led[2] - .9]) translate([led[0], y, ht - 1]) cylinder(d = 1.8, h = 4);
    translate([0, 0, hm - .4]) linear_extrude(1) {
        translate([cx - .3, 4]) rotate(180) laptop();
        translate([cx, 26]) rotate(180) kbd();
        translate([cx, 12.3]) rotate(180) text("fibula", size = 4.4, halign = "center", valign = "center", font = "Helvetica:style=Bold");
    }
}
module ghost() {
    bx(0, 0, zb, bw, bl, zt);
    bx(cx - 8.9, 0, zt, cx + 8.9, 20.975, zt + xiao_t);
    cap(za, -over_a, 5.95, 0); cap(zk, bl + over_b - 7.35, bl + over_b, 0);
    bx(cx - 6, 6.7, zt, cx + 6, 17, zt + 2.6);
    bx(bw - 4.2, 23.85, zt, bw - 1.4, 27.35, zt + 2.1);       // C1
    bx(bw - 17.55, 23.9, zt, bw - 15.95, 27.1, zt + .8);      // F1
    for (x = [3.3, 4.35, 16, 17, 18, 19]) bx(bw - x - .32, 21.4, zt, bw - x + .32, 23, zt + .4);   // R
}
if (part == "tray") tray();
if (part == "lid") lid();
if (part == "lid_print") translate([0, 0, hm]) mirror([0, 0, 1]) mirror([1, 0, 0]) lid();
if (part == "clash_tray") intersection() { tray(); ghost(); }
if (part == "clash_lid") intersection() { lid(); ghost(); }
echo(size = [x1 - x0 + 2 * wall, y1 - y0 + 2 * wall, hm], port_diff = za - zk, zt = zt, ht = ht);
