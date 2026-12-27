#include <Wire.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>

#define DS3231_ADDR 0x68

// --- WI-FI VE MQTT AYARLARI ---
const char* WIFI_SSID     = "NODEMCU24";
const char* WIFI_PASS     = "20962096";

// EMQX Cloud Serverless (TLS / Port 8883)
const char* mqtt_server   = "i0640661.aka.eu-central-1.emqxsl.com";
const int   mqtt_port     = 8883;
const char* mqtt_user     = "omka";
const char* mqtt_pass     = "2096";
const char* MQTT_CLIENTID = "esp32c3_kopek_mamalik_01";
const char* TOPIC_LOG     = "mamalik/log";       // Tüm log ve ayar cevapları
const char* TOPIC_KOMUT   = "mamalik/komut";     // Tüm komutlar (Seri Port ile birebir aynı)

WiFiClientSecure wifiClient;
PubSubClient mqtt(wifiClient);
unsigned long sonMqttDenemeMs = 0;

// --- PIN TANIMLARI ---
const int PIN_SDA   = 4;
const int PIN_SCL   = 5;
const int PIN_RPWM  = 6; // İleri
const int PIN_LPWM  = 7; // Geri
const int PIN_EN    = 3; // R_EN ve L_EN birleşik
const int PIN_BUTON = 9; // Dahili BOOT butonu (veya GPIO 9 - GND arası harici buton)
const int PIN_PIL   = 1; // ADC1_CH1 — 100k / 22k voltaj bölücü orta ucu

// --- 3S2P 18650 PİL AYARLARI ---
const float R1_OHM       = 100000.0f;                 // Pil+ <-> GPIO 1
const float R2_OHM       = 22000.0f;                  // GPIO 1 <-> GND
const float VOLTAJ_CARPAN = (R1_OHM + R2_OHM) / R2_OHM; // 5.545
const float PIL_UYARI_V  = 10.2f;                     // Düşük pil uyarı eşiği (3.4V/hücre)
const float PIL_MIN_V    = 9.6f;                      // %0 kabul edilen alt sınır
const float PIL_MAX_V    = 12.6f;                     // %100 tam dolu sınır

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
unsigned long beslemeMs     = 60000;  // Varsayılan 1 dakika (60000 ms)
unsigned long geriMs        = 1200;   // Sıkışma önleme geri darbe (ms)
float pilKalibrasyon        = 1.00f;  // Multimetre ince ayar çarpanı (vkal komut ile değişir)
uint32_t sonBeslemeAnahtari = 0;      // YYYYMMDD*10 + ogunIndex

unsigned long sonDurumLogMs   = 0;
unsigned long sonOnlineLogMs  = 0;
unsigned long sonPilUyariMs   = 0;
unsigned long sonButonMs      = 0;
bool motorCalisiyor = false;
bool acilDurdurIstendi = false;

struct TarihSaat {
  int yil, ay, gun, saat, dakika, saniye;
};

// İleri bildirim
void komutIsle(String cmd, const char* kaynak);

// --- BCD DÖNÜŞÜMLERİ ---
uint8_t decToBcd(int val) { return (uint8_t)((val / 10 * 16) + (val % 10)); }
int bcdToDec(uint8_t val) { return (val / 16 * 10) + (val % 16); }

// --- PİL VOLTAJ OKUMA ---
float pilVoltajOku() {
  uint32_t toplamMv = 0;
  for (int i = 0; i < 16; i++) {
    toplamMv += analogReadMilliVolts(PIN_PIL);
    delay(2);
  }
  float vPin = (toplamMv / 16.0f) / 1000.0f;
  return vPin * VOLTAJ_CARPAN * pilKalibrasyon;
}

int pilYuzdeHesapla(float v) {
  if (v <= 5.0f) return 0; // Direnç bağlı değilse
  int yuzde = (int)((v - PIL_MIN_V) / (PIL_MAX_V - PIL_MIN_V) * 100.0f);
  return constrain(yuzde, 0, 100);
}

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
  pilKalibrasyon     = prefs.getFloat("vkal", pilKalibrasyon);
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
  prefs.putFloat("vkal", pilKalibrasyon);
  prefs.putUInt("son_key", sonBeslemeAnahtari);
  prefs.putInt("o1_sa", ogunler[0].saat);
  prefs.putInt("o1_dk", ogunler[0].dakika);
  prefs.putInt("o2_sa", ogunler[1].saat);
  prefs.putInt("o2_dk", ogunler[1].dakika);
  prefs.end();
}

void ayarlariYazdir() {
  float vPil = pilVoltajOku();
  Serial.println("--- KAYITLI AYARLAR ---");
  Serial.printf("Hız: %d/255 | Besleme: %lu ms | Geri darbe: %lu ms\n",
                motorHizi, beslemeMs, geriMs);
  Serial.printf("Öğün 1 (o1): %02d:%02d | Öğün 2 (o2): %02d:%02d\n",
                ogunler[0].saat, ogunler[0].dakika,
                ogunler[1].saat, ogunler[1].dakika);
  Serial.printf("Pil: %.2f V (%%%d) | vkal: %.3f | Wi-Fi: %s | MQTT: %s\n",
                vPil, pilYuzdeHesapla(vPil), pilKalibrasyon,
                (WiFi.status() == WL_CONNECTED) ? "Bagli" : "Yok",
                mqtt.connected() ? "Bagli" : "Yok");
}

void saatiYazdir() {
  bool ok;
  TarihSaat now = rtcOku(ok);
  float vPil = pilVoltajOku();
  if (!ok) {
    Serial.println("[HATA] DS3231 okunamadı!");
    return;
  }
  Serial.printf("[ZAMAN] %04d-%02d-%02d %02d:%02d:%02d | Sıcaklık: %.2f C | Pil: %.2f V (%%%d)\n",
                now.yil, now.ay, now.gun, now.saat, now.dakika, now.saniye,
                rtcSicaklikOku(), vPil, pilYuzdeHesapla(vPil));
}

// --- MQTT LOG GÖNDERME ---
void mqttLogGonder(const char* olay) {
  if (!mqtt.connected()) {
    Serial.println("[MQTT] Bağlı değil, log gönderilemedi.");
    return;
  }

  bool ok;
  TarihSaat now = rtcOku(ok);
  float sicaklik = ok ? rtcSicaklikOku() : 0.0f;
  float vPil = pilVoltajOku();
  int pilYuzde = pilYuzdeHesapla(vPil);

  char zamanStr[24];
  if (ok) {
    snprintf(zamanStr, sizeof(zamanStr), "%04d-%02d-%02d %02d:%02d:%02d",
             now.yil, now.ay, now.gun, now.saat, now.dakika, now.saniye);
  } else {
    snprintf(zamanStr, sizeof(zamanStr), "RTC_HATA");
  }

  char payload[340];
  snprintf(payload, sizeof(payload),
           "{\"olay\":\"%s\",\"zaman\":\"%s\",\"pil_v\":%.2f,\"pil_yuzde\":%d,\"besleme_ms\":%lu,\"geri_ms\":%lu,\"hiz\":%d,\"o1\":\"%02d:%02d\",\"o2\":\"%02d:%02d\",\"sicaklik_c\":%.1f,\"rssi\":%d}",
           olay, zamanStr, vPil, pilYuzde, beslemeMs, geriMs, motorHizi,
           ogunler[0].saat, ogunler[0].dakika,
           ogunler[1].saat, ogunler[1].dakika,
           sicaklik, WiFi.RSSI());

  if (mqtt.publish(TOPIC_LOG, payload)) {
    Serial.printf("[MQTT] Log gönderildi -> %s\n", payload);
  } else {
    Serial.println("[MQTT] Log gönderimi başarısız!");
  }
}

// --- DÜŞÜK PİL KONTROLÜ ---
void pilKontrolEt() {
  float vPil = pilVoltajOku();
  // Voltaj bölücü bağlıysa (>5V) ve uyarı eşiğinin altındaysa 10 dk'da bir uyar
  if (vPil > 5.0f && vPil < PIL_UYARI_V) {
    if (sonPilUyariMs == 0 || millis() - sonPilUyariMs >= 600000UL) {
      sonPilUyariMs = millis();
      Serial.printf("[UYARI] Düşük pil: %.2f V!\n", vPil);
      mqttLogGonder("dusuk_pil_uyari");
    }
  }
}

// --- MOTOR KONTROL ---
void motorDurdur() {
  analogWrite(PIN_RPWM, 0);
  analogWrite(PIN_LPWM, 0);
  digitalWrite(PIN_EN, LOW);
  motorCalisiyor = false;
}

void akilliBekle(unsigned long sureMs) {
  unsigned long baslangic = millis();
  while (millis() - baslangic < sureMs) {
    if (mqtt.connected()) mqtt.loop();

    if (Serial.available()) {
      String cmd = Serial.readStringUntil('\n');
      cmd.trim();
      if (cmd == "s") {
        acilDurdurIstendi = true;
        motorDurdur();
        Serial.println("[ACİL DUR] Motor durduruldu.");
        return;
      }
    }
    if (acilDurdurIstendi) return;
    delay(20);
  }
}

void yumusakSur(int pwmPin, unsigned long sureMs) {
  if (sureMs == 0 || acilDurdurIstendi) return;
  motorCalisiyor = true;
  digitalWrite(PIN_EN, HIGH);

  for (int h = 0; h <= motorHizi; h += 15) {
    if (acilDurdurIstendi) { motorDurdur(); return; }
    analogWrite(pwmPin, h);
    delay(20);
  }
  analogWrite(pwmPin, motorHizi);

  akilliBekle(sureMs);
  if (acilDurdurIstendi) { motorDurdur(); return; }

  for (int h = motorHizi; h >= 0; h -= 25) {
    analogWrite(pwmPin, h);
    delay(15);
  }
  motorDurdur();
}

void beslemeYap(const char* kaynak) {
  acilDurdurIstendi = false;
  Serial.printf("[BESLEME] Başladı (%s | İleri: %lu ms, Geri: %lu ms, Hız: %d)\n",
                kaynak, beslemeMs, geriMs, motorHizi);

  mqttLogGonder((String(kaynak) + "_basladi").c_str());

  unsigned long ilkKisim   = beslemeMs / 2;
  unsigned long kalanKisim = beslemeMs - ilkKisim;

  yumusakSur(pinIleri, ilkKisim);
  if (!acilDurdurIstendi) akilliBekle(400);

  if (!acilDurdurIstendi && geriMs > 0) {
    Serial.println("[BESLEME] Sıkışma önleme geri darbe...");
    yumusakSur(pinGeri, geriMs);
    if (!acilDurdurIstendi) akilliBekle(400);
  }

  if (!acilDurdurIstendi) {
    yumusakSur(pinIleri, kalanKisim);
  }

  if (acilDurdurIstendi) {
    Serial.println("[BESLEME] Acil durdurma ile kesildi.");
    mqttLogGonder((String(kaynak) + "_acil_durduruldu").c_str());
  } else {
    Serial.println("[BESLEME] Tamamlandı.");
    mqttLogGonder((String(kaynak) + "_bitti").c_str());
  }
}

// --- MQTT BAĞLANTI (EMQX Cloud TLS) ---
void mqttCallback(char* topic, byte* message, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)message[i];
  }
  msg.trim();
  Serial.printf("[MQTT] Komut alındı (%s): %s\n", topic, msg.c_str());

  if (motorCalisiyor) {
    if (msg == "s") {
      acilDurdurIstendi = true;
      motorDurdur();
    }
    return;
  }

  komutIsle(msg, "mqtt");
}

void baglantiKontrolEt() {
  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - sonMqttDenemeMs >= 15000) {
      sonMqttDenemeMs = millis();
      Serial.println("[WIFI] Yeniden bağlanılıyor...");
      WiFi.begin(WIFI_SSID, WIFI_PASS);
    }
    return;
  }

  if (!mqtt.connected()) {
    if (millis() - sonMqttDenemeMs >= 15000) {
      sonMqttDenemeMs = millis();
      Serial.print("[MQTT] EMQX Cloud'a bağlanılıyor... ");
      bool baglandi;
      if (strlen(mqtt_user) > 0) {
        baglandi = mqtt.connect(MQTT_CLIENTID, mqtt_user, mqtt_pass);
      } else {
        baglandi = mqtt.connect(MQTT_CLIENTID);
      }

      if (baglandi) {
        Serial.println("BAĞLANDI!");
        mqtt.subscribe(TOPIC_KOMUT);
        mqttLogGonder("sistem_basladi");
        sonOnlineLogMs = millis();
      } else {
        Serial.printf("HATA (rc=%d)\n", mqtt.state());
      }
    }
  } else {
    mqtt.loop();
  }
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
  sonBeslemeAnahtari = 0;
  ayarlariKaydet();
  Serial.printf("[AYAR] Öğün %d güncellendi ve kaydedildi: %02d:%02d\n",
                index + 1, sa, dk);
}

// --- ORTAK KOMUT İŞLEYİCİ (Hem Seri Port hem MQTT) ---
void komutIsle(String cmd, const char* kaynak) {
  cmd.trim();
  if (cmd.length() == 0) return;

  bool mqttCevap = true;

  if (cmd == "t" || cmd == "besle") {
    beslemeYap(strcmp(kaynak, "mqtt") == 0 ? "manuel_mqtt" : "manuel_serial");
    mqttCevap = false;
  } else if (cmd == "g") {
    Serial.println("[TEST] 2 saniye geri dönüş...");
    acilDurdurIstendi = false;
    yumusakSur(pinGeri, 2000);
  } else if (cmd == "s") {
    acilDurdurIstendi = true;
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
  } else if (cmd == "m") {
    mqttLogGonder("manuel_log");
    mqttCevap = false;
  } else if (cmd.startsWith("o1 ")) {
    ogunSaatiGuncelle(0, cmd.substring(3));
  } else if (cmd.startsWith("o2 ")) {
    ogunSaatiGuncelle(1, cmd.substring(3));
  } else if (cmd.startsWith("k ")) {
    int sn = constrain(cmd.substring(2).toInt(), 1, 60);
    Serial.printf("[KALİBRASYON] %d saniye düz ileri dönüş...\n", sn);
    acilDurdurIstendi = false;
    yumusakSur(pinIleri, (unsigned long)sn * 1000UL);
    Serial.println("[KALİBRASYON] Bitti. Dökülen mamayı tartıp 'ms XXXXX' ile kaydedin.");
  } else if (cmd.startsWith("ms ")) {
    long val = cmd.substring(3).toInt();
    beslemeMs = (unsigned long)constrain(val, 1000L, 180000L);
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
  } else if (cmd.startsWith("vkal ")) {
    float val = cmd.substring(5).toFloat();
    if (val >= 0.7f && val <= 1.3f) {
      pilKalibrasyon = val;
      ayarlariKaydet();
      Serial.printf("[AYAR] Pil kalibrasyon çarpanı kaydedildi: %.3f\n", pilKalibrasyon);
    } else {
      Serial.println("[HATA] vkal 0.70 ile 1.30 arasında olmalı.");
    }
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
    Serial.println("Komutlar: t/besle | o1 HH:MM | o2 HH:MM | ms <deger> | gms <deger> | h <80-255> | vkal <1.00> | x | z | d | m | g | s | k <sn> | a YYYY-MM-DD HH:MM:SS");
  }

  if (mqttCevap && strcmp(kaynak, "mqtt") == 0) {
    mqttLogGonder(("komut:" + cmd).c_str());
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);

  pinMode(PIN_RPWM, OUTPUT);
  pinMode(PIN_LPWM, OUTPUT);
  pinMode(PIN_EN, OUTPUT);
  pinMode(PIN_BUTON, INPUT_PULLUP);
  analogSetPinAttenuation(PIN_PIL, ADC_11db); // ~2.5-3.1V ölçüm aralığı
  motorDurdur();

  Wire.begin(PIN_SDA, PIN_SCL);
  ayarlariYukle();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  wifiClient.setInsecure();
  mqtt.setServer(mqtt_server, mqtt_port);
  mqtt.setCallback(mqttCallback);
  mqtt.setBufferSize(512);

  Serial.println("=== OTOMATİK KÖPEK BESLEME SİSTEMİ (PIL + MQTT) HAZIR ===");
  ayarlariYazdir();
  saatiYazdir();
}

void loop() {
  baglantiKontrolEt();

  if (Serial.available()) {
    komutIsle(Serial.readStringUntil('\n'), "serial");
  }

  // Fiziksel manuel besleme butonu (GPIO 9 - dahili BOOT veya harici buton)
  if (digitalRead(PIN_BUTON) == LOW && !motorCalisiyor && (millis() - sonButonMs > 1500)) {
    delay(60);
    if (digitalRead(PIN_BUTON) == LOW) {
      sonButonMs = millis();
      Serial.println("[BUTON] Manuel besleme tetiklendi!");
      beslemeYap("manuel_buton");
    }
  }

  // DS3231 otomatik öğün kontrolü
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
          beslemeYap(i == 0 ? "ogun_1" : "ogun_2");
        }
      }
    }
  }

  // Seri port durum logu + düşük pil kontrolü (10 sn)
  if (millis() - sonDurumLogMs >= 10000) {
    sonDurumLogMs = millis();
    saatiYazdir();
    if (!motorCalisiyor) pilKontrolEt(); // Motor anlık akım çekişindeki voltaj düşüşünü es geç
  }

  // MQTT online heartbeat logu (60 sn)
  if (millis() - sonOnlineLogMs >= 60000) {
    sonOnlineLogMs = millis();
    mqttLogGonder("online");
  }

  delay(50);
}