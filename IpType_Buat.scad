// =========================================================
// Parametrik IP Tipi Buat / Elektronik Kutusu (OpenSCAD)
// Teknik çizim ölçülerine göre uyarlanmıştır (birim: mm)
// =========================================================

/* [Parça Seçimi] */
part = "both";              // "both", "box", "lid"
enable_knockouts = true;    // Yan duvar kabartma/knockout halkaları
knockout_through = false;   // true: delik aç, false: 0.8mm zayıflatılmış zar bırak

/* [Dış ve Montaj Ölçüleri] */
outer_l = 220.0;            // Dış uzunluk (Y ekseni)
outer_w = 120.0;            // Dış genişlik (X ekseni)
outer_h = 80.0;             // Toplam yükseklik (kutu + kapak)
body_h  = 66.0;             // Alt gövde kademe yüksekliği
lid_h   = outer_h - body_h; // Kapak yüksekliği (14 mm)

wall_t  = 3.2;              // Duvar kalınlığı
floor_t = 3.0;              // Taban kalınlığı
corner_r = 8.0;             // Dış köşe yuvarlatma yarıçapı

/* [Montaj Delikleri (Çizim: 175.00 x 75.00)] */
mount_y = 175.0;
mount_x = 75.0;
mount_hole_d = 5.2;         // Montaj vida deliği
mount_boss_d = 12.0;

/* [Kapak & Köşe Vidaları] */
corner_hole_d = 4.2;        // M4 geçiş deliği
corner_post_d = 9.5;
corner_inset     = 5.5;     // Kapak köşe kulelerinin kenar mesafesi
box_corner_inset_x = 7.5;   // Kutu köşe kulelerinin X ekseni kenar mesafesi
box_corner_inset_y = 7.2;   // Kutu köşe kulelerinin Y ekseni kenar mesafesi
box_post_drop    = 6.0;     // Kutu kulelerinin üstten kısaltılma payı (mm)
lid_post_drop    = 1.0;     // Kapak kulelerinin kısaltılma payı (mm)
lid_lip_h     = 4.0;        // Kapağın kutu içine giren dudağı
lid_tol       = 0.35;       // 3D baskı toleransı
gasket_w      = 2.2;        // Conta kanalı genişliği
gasket_d      = 1.4;        // Conta kanalı derinliği

$fn = 64;

// Yardımcı: Yuvarlatılmış dikdörtgen prizma (tabanı z=0)
module rbox(w, l, h, r) {
    hull() {
        for (sx = [-1, 1]) for (sy = [-1, 1]) {
            translate([sx*(w/2 - r), sy*(l/2 - r), 0])
                cylinder(h=h, r=r);
        }
    }
}

// Yardımcı: 2D yuvarlatılmış dikdörtgen
module rrect2d(w, l, r) {
    hull() {
        for (sx = [-1, 1]) for (sy = [-1, 1]) {
            translate([sx*(w/2 - r), sy*(l/2 - r), 0])
                circle(r=r);
        }
    }
}

module knockouts() {
    skin_t = 0.8;
    // Uzun kenarlar (X = +-outer_w/2): 4 adet kabartma/knockout
    y_positions = [-66, -22, 22, 66];
    r_outer = 12.5;
    r_inner = 9.5;
    for (sx = [-1, 1]) {
        for (yy = y_positions) {
            translate([sx*(outer_w/2 - wall_t - 0.5), yy, floor_t + 26])
                rotate([0, sx*90, 0]) {
                    difference() {
                        cylinder(h=wall_t + 1.2, r=r_outer);
                        translate([0,0,-0.1]) cylinder(h=wall_t + 1.4, r=r_inner);
                    }
                    if (knockout_through) {
                        translate([0,0,-0.2]) cylinder(h=wall_t + 2.0, r=r_inner - 0.4);
                    } else {
                        translate([0,0, wall_t - skin_t]) cylinder(h=skin_t + 0.6, r=r_inner);
                    }
                }
        }
    }

    // Kısa kenarlar (Y = +-outer_l/2): 2 adet kabartma/knockout
    x_positions = [-26, 26];
    for (sy = [-1, 1]) {
        for (xx = x_positions) {
            translate([xx, sy*(outer_l/2 - wall_t - 0.5), floor_t + 26])
                rotate([-sy*90, 0, 0]) {
                    difference() {
                        cylinder(h=wall_t + 1.2, r=r_outer);
                        translate([0,0,-0.1]) cylinder(h=wall_t + 1.4, r=r_inner);
                    }
                    if (knockout_through) {
                        translate([0,0,-0.2]) cylinder(h=wall_t + 2.0, r=r_inner - 0.4);
                    } else {
                        translate([0,0, wall_t - skin_t]) cylinder(h=skin_t + 0.6, r=r_inner);
                    }
                }
        }
    }
}

module box_body() {
    inner_w = outer_w - 2*wall_t;
    inner_l = outer_l - 2*wall_t;
    inner_r = max(1.0, corner_r - wall_t);
    box_post_h = max(4.0, (body_h - floor_t) - box_post_drop);

    difference() {
        union() {
            // Ana dış gövde
            difference() {
                rbox(outer_w, outer_l, body_h, corner_r);
                translate([0, 0, floor_t])
                    rbox(inner_w, inner_l, body_h - floor_t + 1, inner_r);
            }

            // Köşe vida kolonları (kapaktakilere göre alçaltılmış)
            for (sx = [-1, 1]) for (sy = [-1, 1]) {
                translate([sx*(outer_w/2 - box_corner_inset_x), sy*(outer_l/2 - box_corner_inset_y), floor_t])
                    cylinder(h=box_post_h, d=corner_post_d);
            }

            // Taban montaj kulakları (175 x 75 mm)
            for (sx = [-1, 1]) for (sy = [-1, 1]) {
                translate([sx*mount_x/2, sy*mount_y/2, floor_t - 0.1])
                    cylinder(h=5.0, d=mount_boss_d);
            }

            // İç PCB / ray destek dişleri
            for (sx = [-1, 1]) for (sy = [-60, 0, 60]) {
                translate([sx*(inner_w/2 - 5.5), sy, floor_t - 0.1])
                    cube([5.5, 4.0, 12.0], center=false);
            }

            // Yan duvar knockout halkaları
            if (enable_knockouts) knockouts();
        }

        // Köşe vida delikleri (kule tepesinden aşağı doğru açılır)
        for (sx = [-1, 1]) for (sy = [-1, 1]) {
            translate([sx*(outer_w/2 - box_corner_inset_x), sy*(outer_l/2 - box_corner_inset_y), floor_t + box_post_h - 14])
                cylinder(h=16, d=corner_hole_d);
        }

        // Taban montaj delikleri
        for (sx = [-1, 1]) for (sy = [-1, 1]) {
            translate([sx*mount_x/2, sy*mount_y/2, -1])
                cylinder(h=floor_t + 10, d=mount_hole_d);
        }
    }
}

module box_lid() {
    inner_w = outer_w - 2*wall_t - 2*lid_tol;
    inner_l = outer_l - 2*wall_t - 2*lid_tol;
    inner_r = max(1.0, corner_r - wall_t);
    lid_post_h = max(2.0, (lid_h - 3.1) - lid_post_drop);

    difference() {
        union() {
            // Kapak üst plakası
            rbox(outer_w, outer_l, 3.2, corner_r);

            // Kutu içine giren sızdırmazlık dudağı
            translate([0, 0, 3.1])
                difference() {
                    rbox(inner_w, inner_l, lid_lip_h, inner_r);
                    translate([0, 0, -0.5])
                        rbox(inner_w - 2*wall_t, inner_l - 2*wall_t, lid_lip_h + 2, max(1.0, inner_r - wall_t));
                }

            // Köşe vida kuleleri (alçaltılmış)
            for (sx = [-1, 1]) for (sy = [-1, 1]) {
                translate([sx*(outer_w/2 - corner_inset), sy*(outer_l/2 - corner_inset), 3.1])
                    cylinder(h=lid_post_h, d=corner_post_d);
            }
        }

        // Conta kanalı
        translate([0, 0, 3.2 - gasket_d])
            linear_extrude(height=gasket_d + 0.5)
                difference() {
                    offset(delta = gasket_w/2) rrect2d(outer_w - 2*wall_t - 1.5, outer_l - 2*wall_t - 1.5, inner_r);
                    offset(delta = -gasket_w/2) rrect2d(outer_w - 2*wall_t - 1.5, outer_l - 2*wall_t - 1.5, inner_r);
                }

        // Köşe vida geçiş delikleri
        for (sx = [-1, 1]) for (sy = [-1, 1]) {
            translate([sx*(outer_w/2 - corner_inset), sy*(outer_l/2 - corner_inset), -1])
                cylinder(h=3.2 + lid_post_h + 2, d=corner_hole_d);
        }
    }
}

if (part == "box") {
    box_body();
} else if (part == "lid") {
    box_lid();
} else {
    box_body();
    translate([outer_w + 25, 0, 0])
        box_lid();
}