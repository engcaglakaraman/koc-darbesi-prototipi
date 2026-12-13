// ===== Koç Darbesi Prototipi - Aşama 3 (Blynk uygulamalı) =====
// Gizli bilgiler (Blynk token, Wi-Fi) secrets.h dosyasında durur.
// secrets_example.h dosyasını secrets.h adıyla kopyalayıp kendi bilgilerini yaz.
// secrets.h .gitignore ile GitHub'a yüklenmez.
#include "secrets.h"

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>

// ---------- Pinler ----------
const int BASINC_PIN = 34;   // basınç sensörü (gerilim bölücü ile)
const int AKIS_PIN   = 27;   // akış sensörü sarı kablo (gerilim bölücü ile)
const int ROLE_POMPA = 25;   // röle 1
const int ROLE_VANA  = 26;   // röle 2

// ---------- Ayarlar ----------
const float BOLUCU_ORANI   = 30.0 / 20.0; // (10k + 20k) / 20k
const float DARBE_ESIGI    = 0.3;         // bar: vana kapanınca bu kadar artış = koç darbesi
const float GUVENLIK_LIMIT = 4.0;         // bar: bunu geçerse pompa durur (hortum için güvenli sınır)
const int   OLCUM_SAYISI   = 1500;        // 1 ms aralıkla 1,5 saniye kayıt
const int   POMPA_GECIKME  = 300;         // ms: vana kapandıktan sonra pompa bu kadar daha çalışır
const float OLCUM_LIMIT    = 3.5;         // bar: ölçüm sırasında bunu geçerse pompa hemen durur

// ---------- Durum ----------
bool pompaAcik = false;
bool vanaAcik  = false;
volatile uint32_t akisDarbe = 0;
float sonAkis = 0;
bool darbeIstegi = false;
unsigned long vanaKapanmaZamani = 0;
float kayit[OLCUM_SAYISI];

BlynkTimer timer;

// ---------- Yardımcılar ----------
void IRAM_ATTR akisSayac() { akisDarbe++; }

void roleYaz(int pin, bool acik) { digitalWrite(pin, acik ? LOW : HIGH); } // röle LOW ile çeker

float basincOku(int n) {
  long toplam = 0;
  for (int i = 0; i < n; i++) toplam += analogReadMilliVolts(BASINC_PIN);
  float sensorV = (toplam / (float)n) / 1000.0 * BOLUCU_ORANI;
  float bar = (sensorV - 0.5) * 4.0;
  return bar < 0 ? 0 : bar;
}

void pompaYaz(bool acik) {
  pompaAcik = acik;
  roleYaz(ROLE_POMPA, acik);
  Blynk.virtualWrite(V2, acik ? 1 : 0);
  Serial.println(acik ? "Pompa ACIK" : "Pompa KAPALI");
}

void vanaYaz(bool acik) {
  vanaAcik = acik;
  roleYaz(ROLE_VANA, acik);
  Blynk.virtualWrite(V3, acik ? 1 : 0);
  if (!acik) vanaKapanmaZamani = millis();
  Serial.println(acik ? "Vana ACIK" : "Vana KAPALI");
}

// ---------- Koç darbesi ölçümü ----------
void darbeOlc() {
  // 1) Kapanmadan önceki normal basınç
  float onceki = 0;
  for (int i = 0; i < 50; i++) { onceki += basincOku(4); delay(1); }
  onceki /= 50;

  // 2) Vanayı aniden kapat, AYNI ANDA pompayı durdur, 1 ms aralıkla kaydet
  vanaYaz(false);
  unsigned long t0 = micros();
  for (int i = 0; i < OLCUM_SAYISI; i++) {
    kayit[i] = basincOku(4);
    // Pompa kısa bir süre daha çalışır (gerçek sulama hattındaki gibi), sonra durur.
    // Basınç güvenlik sınırını geçerse beklemeden durur.
    if (pompaAcik && (i >= POMPA_GECIKME || kayit[i] > OLCUM_LIMIT)) {
      roleYaz(ROLE_POMPA, false); pompaAcik = false;
    }
    while (micros() - t0 < (unsigned long)(i + 1) * 1000) { }
  }
  Blynk.virtualWrite(V2, 0);
  Serial.println("Pompa KAPALI");


  // 4) Tepe değeri bul
  float tepe = onceki; int tepeMs = 0;
  for (int i = 0; i < OLCUM_SAYISI; i++) if (kayit[i] > tepe) { tepe = kayit[i]; tepeMs = i; }
  float artis = tepe - onceki;

  // 5) Seri monitöre CSV olarak yaz (grafik için kopyalanacak)
  Serial.println("---- DARBE KAYDI BASLADI ----");
  Serial.println("zaman_ms,basinc_bar");
  for (int i = 0; i < OLCUM_SAYISI; i++) { Serial.print(i); Serial.print(','); Serial.println(kayit[i], 3); }
  Serial.println("---- DARBE KAYDI BITTI ----");
  Serial.print("Onceki basinc: "); Serial.print(onceki, 2);
  Serial.print(" bar | Tepe: ");   Serial.print(tepe, 2);
  Serial.print(" bar ("); Serial.print(tepeMs); Serial.print(" ms) | Artis: ");
  Serial.print(artis, 2); Serial.print(" bar | Akis: "); Serial.print(sonAkis, 2); Serial.println(" L/dk");

  // 3) Hapsolan basıncı boşalt: pompa kapalıyken vanayı tekrar aç
  delay(500);
  vanaYaz(true);
  Serial.println("Basinc bosaltildi: vana tekrar acildi (pompa kapali)");

  // 6) Uygulamaya gönder, gerekirse bildirim at
  Blynk.virtualWrite(V4, tepe);
  if (artis >= DARBE_ESIGI) {
    String mesaj = "Koc darbesi! Basinc " + String(onceki, 2) + " -> " + String(tepe, 2) +
                   " bar (+" + String(artis, 2) + " bar)";
    Blynk.logEvent("koc_darbesi", mesaj);
    Serial.println("BILDIRIM GONDERILDI: " + mesaj);
  }
}

// ---------- Periyodik görevler ----------
void basincGonder() {
  float p = basincOku(20);
  Blynk.virtualWrite(V0, p);
  if (p > GUVENLIK_LIMIT && pompaAcik) {            // güvenlik
    pompaYaz(false);
    Blynk.logEvent("koc_darbesi", "Guvenlik: basinc " + String(p, 2) + " bar, pompa durduruldu");
  }
  if (pompaAcik && !vanaAcik && millis() - vanaKapanmaZamani > 3000) {
    pompaYaz(false);                                 // vana kapalıyken pompayı koru
  }
}

void akisGonder() {
  noInterrupts(); uint32_t d = akisDarbe; akisDarbe = 0; interrupts();
  sonAkis = d / 7.5;                                 // YF-S201: Hz = 7,5 x L/dk
  Blynk.virtualWrite(V1, sonAkis);
}

// ---------- Uygulamadan gelen komutlar ----------
BLYNK_WRITE(V2) { pompaYaz(param.asInt() == 1); }
BLYNK_WRITE(V3) {
  int v = param.asInt();
  if (v == 1) vanaYaz(true);
  else if (vanaAcik) darbeIstegi = true;             // kapatma = ölçümlü kapatma
}
BLYNK_CONNECTED() {
  Blynk.virtualWrite(V2, pompaAcik ? 1 : 0);
  Blynk.virtualWrite(V3, vanaAcik ? 1 : 0);
}

// ---------- Otomatik test ----------
void otomatikTest() {
  Serial.println("Otomatik test: vana aciliyor, pompa calisiyor, 5 sn bekleniyor...");
  vanaYaz(true);
  pompaYaz(true);
  unsigned long t = millis();
  while (millis() - t < 5000) { Blynk.run(); timer.run(); }
  darbeOlc();
}

void setup() {
  Serial.begin(115200);
  digitalWrite(ROLE_POMPA, HIGH); digitalWrite(ROLE_VANA, HIGH); // açılışta kapalı başla
  pinMode(ROLE_POMPA, OUTPUT); pinMode(ROLE_VANA, OUTPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(BASINC_PIN, ADC_11db);
  pinMode(AKIS_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(AKIS_PIN), akisSayac, FALLING);

  Serial.println("Wi-Fi ve Blynk'e baglaniliyor...");
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  Serial.println("Baglandi. Komutlar: p=pompa, v=vana ac, k=vanayi kapat+olc, t=otomatik test");

  timer.setInterval(500L, basincGonder);
  timer.setInterval(1000L, akisGonder);
}

void loop() {
  Blynk.run();
  timer.run();

  if (darbeIstegi) { darbeIstegi = false; darbeOlc(); }

  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'p') pompaYaz(!pompaAcik);
    else if (c == 'v') vanaYaz(true);
    else if (c == 'k' && vanaAcik) darbeOlc();
    else if (c == 't') otomatikTest();
  }
}
