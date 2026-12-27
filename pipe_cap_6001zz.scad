// 75'lik Pimas Uc Kapagi - 6001ZZ (12x28x8 mm) Rulman Uyumlu (mm)
// - Braket baglantisi: 4x M4 (PCD 56.0 mm, 45 deg)
// - Rulman cebi: 6001ZZ (OD 28.0 mm, ID 12.0 mm, H 8.0 mm)

pipe_75_od      = 75.0;     // 75'lik PVC pimas dis capi
pipe_75_id      = 71.4;     // 75'lik PVC pimas ic capi
cap_fit_tol     = 0.4;      // Pimas boruya gecme payi

cap_socket_h    = 22.0;     // Pimas boruya gecme etek boyu
cap_wall_t      = 3.4;      // Etek duvar kalinligi
cap_face_t      = 12.5;     // 8 mm rulman + ~4.5 mm arka omuz/destek

cap_pcd         = 56.0;     // Motor L-braketi ile birebir ayni M4 eksen capi
cap_hole_d      = 4.4;      // M4 gecis deligi
ear_d           = 14.5;     // Vida kulagi / takviye capi

// 6001ZZ Rulman Olculeri (Bambu Lab P2S PETG toleransli)
b6001_od        = 28.35;    // 28.0 mm rulman icin sıkı/gecmeli cep (sıkıysa 28.5)
b6001_h         = 8.3;      // 8.0 mm rulman derinligi + 0.3 mm pay
b6001_pass_d    = 15.0;     // 12 mm ic bilezik/burc gecisi icin arka pencere

// Opsiyonel: Rulman ekseni motor ofsetiyle birebir eslesecekse 0.0 birakin
bearing_offset_x = 0.0;
bearing_offset_y = 0.0;

$fn = 96;

module pipe_cap_6001zz() {
    total_h = cap_socket_h + cap_face_t;

    difference() {
        union() {
            // Ana silindirik govde ve pimas gecme etegi
            cylinder(h = total_h, d = pipe_75_od + cap_fit_tol + cap_wall_t * 2);

            // 4x M4 kulak takviyeleri (56 mm PCD)
            for (i = [0 : 3]) {
                rotate([0, 0, i * 90 + 45])
                    translate([cap_pcd / 2, 0, cap_socket_h])
                        cylinder(h = cap_face_t, d = ear_d);
            }
        }

        // 1. 75'lik pimas borunun girecegi alt yuva
        translate([0, 0, -1])
            cylinder(h = cap_socket_h + 1, d = pipe_75_od + cap_fit_tol);

        // 2. 6001ZZ rulman cebi (on/dis yuzden 8.3 mm derinlik)
        translate([bearing_offset_x, bearing_offset_y, total_h - b6001_h])
            cylinder(h = b6001_h + 1, d = b6001_od);

        // 3. Mil/burc gecis penceresi (rulman dis bilezigine omuz birakir)
        translate([bearing_offset_x, bearing_offset_y, cap_socket_h - 1])
            cylinder(h = cap_face_t + 2, d = b6001_pass_d);

        // 4. 4x M4 braket baglanti delikleri (56 mm PCD)
        for (i = [0 : 3]) {
            rotate([0, 0, i * 90 + 45])
                translate([cap_pcd / 2, 0, cap_socket_h - 1])
                    cylinder(h = cap_face_t + 2, d = cap_hole_d);
        }
    }
}

pipe_cap_6001zz();