// 6 mm D-Şaft -> 6001ZZ (12 mm İç Çap) Rulman Burcu -> 4xM3 Helezon Flanşı (Tek Parça Kaplin)
flange_d          = 26.0;   // Helezon flanşı dış çapı
flange_h          = 6.0;    // Flanş kalınlığı
bolt_circle_d     = 16.0;   // 4x M3 delik eksen çapı (helezonla birebir aynı)
bolt_d            = 3.4;    // M3 vida geçiş deliği

hub_d             = 13.5;   // Setskur/insert göbeği dış çapı (12.95'ten biraz paylı)
hub_h             = 6.0;    // Setskur/insert için daha sağlam göbek yüksekliği
bearing_sleeve_d  = 11.90;  // 6001ZZ (12.0 mm iç çap) burcuna geçiş payı (sıkıysa 11.80)
bearing_sleeve_h  = 16.5;   // Tek 6001ZZ (8 mm) taşması / çift 6001ZZ (16 mm) için paylı boy

shaft_d           = 6.25;   // 6 mm motor mili toleransı
shaft_flat_dist   = 5.45;   // D-şaft düz kenar mesafesi
set_hole_d        = 0.0;    // 0: kapalı | 2.6: doğrudan M3 vida | 4.2: pirinç insert

// Birleşim Radyusu ve Pah Ayarları
flange_fillet_r   = 2.2;    // Flanş -> göbek birleşim radyusu
sleeve_fillet_r   = 0.9;    // Göbek -> 12 mm burç birleşim radyusu
sleeve_chamfer_h  = 0.8;    // Burç ucunda rulmana kolay girme pahi
bore_chamfer_h    = 0.5;    // Şaft giriş ağzında pah

$fn = 96;

module d_shaft_2d(d, flat_d) {
    intersection() {
        circle(d = d);
        translate([-d, -d/2])
            square([d + flat_d - d/2, d]);
    }
}

module fillet_transition(d_bot, d_top, r, h_extra = 0.0) {
    rotate_extrude($fn = 96) {
        r_inner = min(d_bot, d_top) / 2;
        translate([r_inner, 0])
            difference() {
                square([abs(d_bot - d_top) / 2 + r + h_extra, r]);
                translate([r, r])
                    circle(r = r, $fn = 48);
            }
    }
}

module coupler_with_6001zz_sleeve_filleted() {
    total_h = flange_h + hub_h + bearing_sleeve_h;

    difference() {
        union() {
            // 1. Helezona vidalanan 4 delikli alt flanş
            cylinder(h = flange_h, d = flange_d);

            // Flanş -> göbek birleşim radyusu / omuz pahi
            translate([0, 0, flange_h - 0.05])
                cylinder(h = flange_fillet_r + 0.1, d1 = flange_d - 1.5, d2 = hub_d + flange_fillet_r * 1.6);

            // 2. Göbek
            translate([0, 0, flange_h])
                cylinder(h = hub_h, d = hub_d);

            // Göbek -> 12 mm burç birleşim pahi / radyusu
            translate([0, 0, flange_h + hub_h - 0.05])
                cylinder(h = sleeve_fillet_r + 0.1, d1 = hub_d, d2 = bearing_sleeve_d + sleeve_fillet_r * 1.2);

            // 3. Rulman içine giren burç uzantısı
            translate([0, 0, flange_h + hub_h])
                cylinder(h = bearing_sleeve_h - sleeve_chamfer_h, d = bearing_sleeve_d);

            // Burç ucunda 45° montaj pahi
            translate([0, 0, total_h - sleeve_chamfer_h])
                cylinder(h = sleeve_chamfer_h, d1 = bearing_sleeve_d, d2 = bearing_sleeve_d - sleeve_chamfer_h * 1.6);
        }

        // Boydan boya 6 mm D-şaft yuvası
        translate([0, 0, -0.5])
            linear_extrude(height = total_h + 1.0)
                d_shaft_2d(shaft_d, shaft_flat_dist);

        // Alt ağızda şaft giriş pahi
        translate([0, 0, -0.05])
            cylinder(h = bore_chamfer_h + 0.1, d1 = shaft_d + bore_chamfer_h * 2.0, d2 = shaft_d);

        // Helezona bağlanan 4x M3 vida delikleri (PCD = 16 mm)
        for (a = [0, 90, 180, 270]) {
            rotate([0, 0, a])
                translate([bolt_circle_d / 2, 0, -1])
                    cylinder(h = flange_h + 2, d = bolt_d);
        }

        // Yan M3 setskur / insert deliği (aktifse)
        if (set_hole_d > 0) {
            translate([0, 0, flange_h + hub_h / 2])
                rotate([0, 90, 0])
                    cylinder(h = hub_d + 2, d = set_hole_d, center = true);
        }
    }
}

coupler_with_6001zz_sleeve_filleted();