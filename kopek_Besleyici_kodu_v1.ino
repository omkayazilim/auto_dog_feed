#include <Wire.h>
#include <Preferences.h>

#define DS3231_ADDR 0x68

// --- PIN TANIMLARI ---
const int PIN_SDA  = 4;
const int PIN_SCL  = 5;
const int PIN_RPWM = 6; // İleri
const int PIN_LPWM = 7; // Geri
const int PIN_EN   = 3; // R_EN ve L_EN birleşik

// Helezon ters yöne dönüyorsa true yapın
const bool YON_TERS = false;

const int pinIleri = YON_TERS ? PIN_LPWM : PIN_RPWM;
const int pinGeri  = YON_TERS ? PIN_RPWM : PIN_LPWM;

// --- GÜNLÜK BESLEME SAATLERİ (Varsayılan) ---
struct Ogun {
  int saat;
  int dakika;
};

Ogun ogunler[2] = {
  { 8,  30 },  // 1. öğün: 08:30
  { 18, 30 }   // 2. öğün: 18:30
};
const int OGUN_SAYISI = 2;

// --- KALICI AYARLAR (Varsayılan Değerler) ---
Preferences prefs;
int motorHizi               = 220;    // 0 - 255
unsigned long beslemeMs     = 40000;  // Öğün başına toplam ileri dönüş (ms)
unsigned long geriMs        = 1200;   // Sıkışma önleme geri darbe (ms)
uint32_t sonBeslemeAnahtari = 0;      // YYYYMMDD*10 + ogunIndex

unsigned long sonDurumLogMs = 0;
bool motorCalisiyor = false;

struct TarihSaat {
  int yil, ay, gun, saat, dakika, saniye;
};

// --- BCD DÖNÜŞÜMLERİ ---
uint8_t decToBcd(int val) { return (uint8_t)((val / 10 * 16) + (val % 10)); }
int bcdToDec(uint8_t val) { return (val / 16 * 10) + (val % 16); }

// --- DS3231 FONKSİYONLARI ---
bool ds3231BagliMi() {
  Wire.beginTransmission(DS3231_ADDR);
  return (Wire.endTransmission() == 0);
}

void rtcSaatAyarla(int yil, int ay, int gun, int saat, int dakika, int saniye) {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(0x00);
  Wire.write(decToBcd(saniye));
  Wire.write(decToBcd(dakika));
  Wire.write(decToBcd(saat));
  Wire.write(decToBcd(1));
  Wire.write(decToBcd(gun));
  Wire.write(decToBcd(ay));
  Wire.write(decToBcd(yil - 2000));
  Wire.endTransmission();
}

TarihSaat rtcOku(bool &ok) {
  TarihSaat t = {2000, 1, 1, 0, 0, 0};
  ok = false;
  if (!ds3231BagliMi()) return t;

  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(0x00);
  Wire.endTransmission();
  Wire.requestFrom(DS3231_ADDR, 7);
  if (Wire.available() < 7) return t;

  t.saniye = bcdToDec(Wire.read() & 0x7F);
  t.dakika = bcdToDec(Wire.read() & 0x7F);
  t.saat   = bcdToDec(Wire.read() & 0x3F);
  Wire.read();
  t.gun    = bcdToDec(Wire.read() & 0x3F);
  t.ay     = bcdToDec(Wire.read() & 0x1F);
  t.yil    = bcdToDec(Wire.read()) + 2000;
  ok = true;
  return t;
}

float rtcSicaklikOku() {
  Wire.beginTransmission(DS3231_ADDR);
  Wire.write(0x11);
  Wire.endTransmission();
  Wire.requestFrom(DS3231_ADDR, 2);
  if (Wire.available() >= 2) {
    int8_t msb = (int8_t)Wire.read();
    uint8_t lsb = Wire.read();
    return msb + ((lsb >> 6) * 0.25f);
  }
  return 0.0f;
}

// --- KALICI HAFIZA ---
void ayarlariYukle() {
  prefs.begin("mamalik", true);
  motorHizi          = prefs.getInt("hiz", motorHizi);
  beslemeMs          = prefs.getULong("bes_ms", beslemeMs);
  geriMs             = prefs.getULong("geri_ms", geriMs);
  sonBeslemeAnahtari = prefs.getUInt("son_key", 0);
  ogunler[0].saat    = prefs.getInt("o1_sa", ogunler[0].saat);
  ogunler[0].dakika  = prefs.getInt("o1_dk", ogunler[0].dakika);
  ogunler[1].saat    = prefs.getInt("o2_sa", ogunler[1].saat);
  ogunler[1].dakika  = prefs.getInt("o2_dk", ogunler[1].dakika);
  prefs.end();
}

void ayarlariKaydet() {
  prefs.begin("mamalik", false);
  prefs.putInt("hiz", motorHizi);
  prefs.putULong("bes_ms", beslemeMs);
  prefs.putULong("geri_ms", geriMs);
  prefs.putUInt("son_key", sonBeslemeAnahtari);
  prefs.putInt("o1_sa", ogunler[0].saat);
  prefs.putInt("o1_dk", ogunler[0].dakika);
  prefs.putInt("o2_sa", ogunler[1].saat);
  prefs.putInt("o2_dk", ogunler[1].dakika);
  prefs.end();
}

void ayarlariYazdir() {
  Serial.println("--- KAYITLI AYARLAR ---");
  Serial.printf("Hız: %d/255 | Besleme: %lu ms | Geri darbe: %lu ms\n",
                motorHizi, beslemeMs, geriMs);
  Serial.printf("Öğün 1 (o1): %02d:%02d | Öğün 2 (o2): %02d:%02d\n",
                ogunler[0].saat, ogunler[0].dakika,
                ogunler[1].saat, ogunler[1].dakika);
  Serial.printf("Son öğün anahtarı: %lu\n", (unsigned long)sonBeslemeAnahtari);
}

void saatiYazdir() {
  bool ok;
  TarihSaat now = rtcOku(ok);
  if (!ok) {
    Serial.println("[HATA] DS3231 okunamadı!");
    return;
  }
  Serial.printf("[ZAMAN] %04d-%02d-%02d %02d:%02d:%02d | Sıcaklık: %.2f C\n",
                now.yil, now.ay, now.gun, now.saat, now.dakika, now.saniye,
                rtcSicaklikOku());
}

// --- MOTOR KONTROL ---
void motorDurdur() {
  analogWrite(PIN_RPWM, 0);
  analogWrite(PIN_LPWM, 0);
  digitalWrite(PIN_EN, LOW);
  motorCalisiyor = false;
}

void yumusakSur(int pwmPin, unsigned long sureMs) {
  if (sureMs == 0) return;
  motorCalisiyor = true;
  digitalWrite(PIN_EN, HIGH);

  for (int h = 0; h <= motorHizi; h += 15) {
    analogWrite(pwmPin, h);
    delay(20);
  }
  analogWrite(pwmPin, motorHizi);

  delay(sureMs);

  for (int h = motorHizi; h >= 0; h -= 25) {
    analogWrite(pwmPin, h);
    delay(15);
  }
  motorDurdur();
}

void beslemeYap() {
  Serial.printf("[BESLEME] Başladı (İleri: %lu ms, Geri darbe: %lu ms, Hız: %d)\n",
                beslemeMs, geriMs, motorHizi);

  unsigned long ilkKisim   = beslemeMs / 2;
  unsigned long kalanKisim = beslemeMs - ilkKisim;

  yumusakSur(pinIleri, ilkKisim);
  delay(400);

  if (geriMs > 0) {
    Serial.println("[BESLEME] Sıkışma önleme geri darbe...");
    yumusakSur(pinGeri, geriMs);
    delay(400);
  }

  yumusakSur(pinIleri, kalanKisim);
  Serial.println("[BESLEME] Tamamlandı.");
}

// --- ÖĞÜN SAATİ GÜNCELLEME (o1 HH:MM veya o2 HH:MM) ---
void ogunSaatiGuncelle(int index, String saatMetni) {
  if (saatMetni.length() < 5 || saatMetni.charAt(2) != ':') {
    Serial.printf("[HATA] Format hatalı! Örnek: o%d 09:30\n", index + 1);
    return;
  }
  int sa = saatMetni.substring(0, 2).toInt();
  int dk = saatMetni.substring(3, 5).toInt();
  if (sa < 0 || sa > 23 || dk < 0 || dk > 59) {
    Serial.println("[HATA] Geçersiz saat (00:00 - 23:59 arası olmalı).");
    return;
  }
  ogunler[index].saat = sa;
  ogunler[index].dakika = dk;
  sonBeslemeAnahtari = 0; // Yeni saatte hemen test edebilmek için kilidi sıfırla
  ayarlariKaydet();
  Serial.printf("[AYAR] Öğün %d güncellendi ve kaydedildi: %02d:%02d\n",
                index + 1, sa, dk);
}

// --- SERİ PORT KOMUTLARI ---
void komutIsle() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();

  if (cmd == "t") {
    beslemeYap();
  } else if (cmd == "g") {
    Serial.println("[TEST] 2 saniye geri dönüş...");
    yumusakSur(pinGeri, 2000);
  } else if (cmd == "s") {
    motorDurdur();
    Serial.println("[DUR] Motor durduruldu.");
  } else if (cmd == "x") {
    sonBeslemeAnahtari = 0;
    ayarlariKaydet();
    Serial.println("[KİLİT] Günlük öğün kilidi sıfırlandı.");
  } else if (cmd == "z") {
    saatiYazdir();
  } else if (cmd == "d") {
    ayarlariYazdir();
  } else if (cmd.startsWith("o1 ")) {
    ogunSaatiGuncelle(0, cmd.substring(3));
  } else if (cmd.startsWith("o2 ")) {
    ogunSaatiGuncelle(1, cmd.substring(3));
  } else if (cmd.startsWith("k ")) {
    int sn = constrain(cmd.substring(2).toInt(), 1, 60);
    Serial.printf("[KALİBRASYON] %d saniye düz ileri dönüş...\n", sn);
    yumusakSur(pinIleri, (unsigned long)sn * 1000UL);
    Serial.println("[KALİBRASYON] Bitti. Dökülen mamayı tartıp 'ms XXXXX' ile kaydedin.");
  } else if (cmd.startsWith("ms ")) {
    long val = cmd.substring(3).toInt();
    beslemeMs = (unsigned long)constrain(val, 1000L, 120000L);
    ayarlariKaydet();
    Serial.printf("[AYAR] Besleme süresi kaydedildi: %lu ms\n", beslemeMs);
  } else if (cmd.startsWith("gms ")) {
    long val = cmd.substring(4).toInt();
    geriMs = (unsigned long)constrain(val, 0L, 10000L);
    ayarlariKaydet();
    Serial.printf("[AYAR] Geri darbe süresi kaydedildi: %lu ms\n", geriMs);
  } else if (cmd.startsWith("h ")) {
    int val = cmd.substring(2).toInt();
    motorHizi = constrain(val, 80, 255);
    ayarlariKaydet();
    Serial.printf("[AYAR] Motor hızı kaydedildi: %d/255\n", motorHizi);
  } else if (cmd.startsWith("a ") && cmd.length() >= 21) {
    int y = cmd.substring(2, 6).toInt();
    int m = cmd.substring(7, 9).toInt();
    int d = cmd.substring(10, 12).toInt();
    int H = cmd.substring(13, 15).toInt();
    int M = cmd.substring(16, 18).toInt();
    int S = cmd.substring(19, 21).toInt();
    rtcSaatAyarla(y, m, d, H, M, S);
    sonBeslemeAnahtari = 0;
    ayarlariKaydet();
    Serial.println("[RTC] Saat güncellendi ve günlük öğün kilidi sıfırlandı.");
    saatiYazdir();
  } else {
    Serial.println("Komutlar: o1 HH:MM | o2 HH:MM | t | x | k <sn> | g | s | z | d | ms <deger> | gms <deger> | h <80-255> | a YYYY-MM-DD HH:MM:SS");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);

  pinMode(PIN_RPWM, OUTPUT);
  pinMode(PIN_LPWM, OUTPUT);
  pinMode(PIN_EN, OUTPUT);
  motorDurdur();

  Wire.begin(PIN_SDA, PIN_SCL);
  ayarlariYukle();

  Serial.println("=== OTOMATİK KÖPEK BESLEME SİSTEMİ HAZIR ===");
  ayarlariYazdir();
  saatiYazdir();
  Serial.println("Komutlar: o1 HH:MM | o2 HH:MM | t | x | k <sn> | g | s | z | d | ms <deger> | gms <deger> | h <80-255> | a YYYY-MM-DD HH:MM:SS");
}

void loop() {
  komutIsle();

  bool ok;
  TarihSaat now = rtcOku(ok);
  if (ok && !motorCalisiyor) {
    uint32_t bugunKod = (uint32_t)now.yil * 10000UL + (uint32_t)now.ay * 100UL + (uint32_t)now.gun;
    for (int i = 0; i < OGUN_SAYISI; i++) {
      if (now.saat == ogunler[i].saat && now.dakika == ogunler[i].dakika) {
        uint32_t key = bugunKod * 10UL + (uint32_t)i;
        if (sonBeslemeAnahtari != key) {
          sonBeslemeAnahtari = key;
          ayarlariKaydet();
          Serial.printf("[ZAMANLAYICI] Öğün %d tetiklendi (%02d:%02d)\n",
                        i + 1, ogunler[i].saat, ogunler[i].dakika);
          beslemeYap();
        }
      }
    }
  }

  if (millis() - sonDurumLogMs >= 10000) {
    sonDurumLogMs = millis();
    saatiYazdir();
  }

  delay(100);
}