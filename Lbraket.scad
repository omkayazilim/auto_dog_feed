// 37 mm Eksantrik Mil (10.5 mm Ofset, 28.70 mm PCD) Acik Motor L-Braketi (mm)
// - Muhafaza ve arka kapak yok
// - 4x M4 (56.0 mm PCD) kapak delikleri: Rulman/helezon ekseninde sabit (0, brk_shaft_z)
// - 6x M3 (28.70 mm PCD) + mil cikis deligi: 10.5 mm ofsete gore hizali

motor_d           = 37.0;     // Motor govde capi
shaft_edge_dist   = 12.00;      // Saft merkezinin en yakin kenara uzakligi
shaft_offset_x    = motor_d / 2.0 - shaft_edge_dist; // 10.5 mm
shaft_offset_y    = 0.0;      // Dikey kayma varsa buradan girin

motor_pcd         = 30.00;    // Karsilikli 6x M3 vida delikleri eksen capi
motor_hole_d      = 5.0;      // M3 gecis deligi
boss_d            = 12.5;     // Saft cikis / kademe gecis deligi

brk_wall_t        = 6.0;      // Plaka kalinligi
brk_w             = 76.0;     // Braket genisligi
brk_base_len      = 58.0;     // Taban uzunlugu
brk_front_h       = 72.0;     // On dikey plaka yuksekligi
brk_shaft_z       = 38.0;     // Rulman/helezon merkez yuksekligi

cap_pcd           = 56.0;     // 75'lik pimas uc kapagi 4x M4 PCD (sabit eksen)
cap_hole_d        = 4.4;      // M4 gecis deligi
brk_base_d        = 4.6;      // Taban montaj delikleri (4x M4)
brk_gusset_t      = 5.5;      // Yan destek kaburgasi

$fn = 96;

module gusset_rib(len_y, h_z, t, wt) {
    hull() {
        translate([0, wt - 0.1, wt - 0.1])
            cube([t, 0.2, h_z - wt - 4.0]);
        translate([0, wt - 0.1, wt - 0.1])
            cube([t, len_y - wt - 4.0, 0.2]);
    }
}

module part_motor_bracket_open() {
    // Saft (0, brk_shaft_z) sabit; motor govdesi ofsetin ters yonunde kayar
    body_cx = -shaft_offset_x;
    body_cz = brk_shaft_z - shaft_offset_y;

    difference() {
        union() {
            // Alt taban plakasi
            translate([-brk_w / 2, 0, 0])
                cube([brk_w, brk_base_len, brk_wall_t]);

            // Dikey on plaka
            translate([-brk_w / 2, 0, 0])
                cube([brk_w, brk_wall_t, brk_front_h]);

            // Sol ve sag destek kaburgalari
            translate([-brk_w / 2, 0, 0])
                gusset_rib(brk_base_len, brk_front_h, brk_gusset_t, brk_wall_t);
            translate([brk_w / 2 - brk_gusset_t, 0, 0])
                gusset_rib(brk_base_len, brk_front_h, brk_gusset_t, brk_wall_t);
        }

        // 1. Saft cikis deligi (helezon/rulman ekseninde sabit)
        translate([0, -1, brk_shaft_z])
            rotate([-90, 0, 0])
                cylinder(h = brk_wall_t + 2.0, d = boss_d);

        // 2. 6x M3 motor baglanti delikleri (28.70 mm PCD, kayik eksende)
        for (i = [0 : 5]) {
            ang = i * 60 + 30;
            translate([
                body_cx + cos(ang) * (motor_pcd / 2),
                -1,
                body_cz + sin(ang) * (motor_pcd / 2)
            ])
                rotate([-90, 0, 0])
                    cylinder(h = brk_wall_t + 2.0, d = motor_hole_d);
        }

        // 3. 4x M4 pimas uc kapagi delikleri (56.0 mm PCD, sabit eksen)
        for (i = [0 : 3]) {
            ang = i * 90 + 45;
            translate([
                cos(ang) * (cap_pcd / 2),
                -1,
                brk_shaft_z + sin(ang) * (cap_pcd / 2)
            ])
                rotate([-90, 0, 0])
                    cylinder(h = brk_wall_t + 2.0, d = cap_hole_d);
        }

        // 4. Taban sabitleme delikleri (4x M4)
        for (sx = [-1, 1], sy = [20, brk_base_len - 10]) {
            translate([sx * (brk_w / 2 - 14), sy, -1])
                cylinder(h = brk_wall_t + 2.0, d = brk_base_d);
        }
    }
}

part_motor_bracket_open();