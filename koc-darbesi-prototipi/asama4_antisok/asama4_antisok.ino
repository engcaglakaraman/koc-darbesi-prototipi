// ===== Koç Darbesi Prototipi - Aşama 4 (anti-şok kapanış + kaçak algılama) =====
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
// Yumuşak (anti-şok) kapanış
const int   YUMUSAK_SAYISI = 2000;        // 1 ms aralıkla 2 saniye kayıt
const int   VANA_BEKLEME   = 1000;        // ms: pompa durduktan bu kadar sonra vana kapanır
// Kaçak / patlama algılama
const unsigned long OTURMA_SURESI = 3000; // ms: pompa açıldıktan sonra hattın oturması beklenir
const float KACAK_ORAN     = 0.30;        // normal basınç %30'dan fazla düşerse = kaçak
const float KACAK_MIN_NORMAL = 0.20;      // bar: normal basınç bunun altındaysa kontrol yapılmaz

// ---------- Durum ----------
bool pompaAcik = false;
bool vanaAcik  = false;
volatile uint32_t akisDarbe = 0;
float sonAkis = 0;
bool darbeIstegi = false;
unsigned long vanaKapanmaZamani = 0;
float kayit[YUMUSAK_SAYISI];   // iki ölçüm de bu diziyi kullanır
// kaçak algılama durumu
unsigned long hatBaslama = 0;   // pompa+vana açıldığı an
float normalToplam = 0; int normalSayac = 0;
float normalBasinc = 0; bool normalHazir = false;
int kacakSayac = 0;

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

void normalSifirla() {
  hatBaslama = millis(); normalToplam = 0; normalSayac = 0;
  normalBasinc = 0; normalHazir = false; kacakSayac = 0;
}

void pompaYaz(bool acik) {
  pompaAcik = acik;
  normalSifirla();
  roleYaz(ROLE_POMPA, acik);
  Blynk.virtualWrite(V2, acik ? 1 : 0);
  Serial.println(acik ? "Pompa ACIK" : "Pompa KAPALI");
}

void vanaYaz(bool acik) {
  vanaAcik = acik;
  roleYaz(ROLE_VANA, acik);
  Blynk.virtualWrite(V3, acik ? 1 : 0);
  if (!acik) vanaKapanmaZamani = millis();
  normalSifirla();
  Serial.println(acik ? "Vana ACIK" : "Vana KAPALI");
}

// ---------- Koç darbesi ölçümü ----------
void darbeOlc() {
  // 1) Kapanmadan önceki normal basınç
  float onceki = 0;
  for (int i = 0; i < 50; i++) { onceki += basincOku(4); delay(1); }
  onceki /= 50;

  // 2) Vanayı aniden kapat (pompa 0,3 sn daha çalışır), 1 ms aralıkla kaydet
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


// ---------- Yumuşak (anti-şok) kapanış ----------
// Önce pompa durur, su yavaşlar; 1 saniye sonra vana kapanır. Böylece darbe oluşmaz.
void yumusakKapat() {
  float onceki = 0;
  for (int i = 0; i < 50; i++) { onceki += basincOku(4); delay(1); }
  onceki /= 50;

  roleYaz(ROLE_POMPA, false); pompaAcik = false;          // 1) önce pompayı durdur
  unsigned long t0 = micros();
  for (int i = 0; i < YUMUSAK_SAYISI; i++) {
    kayit[i] = basincOku(4);
    if (i == VANA_BEKLEME) {                              // 2) sonra vanayı kapat
      roleYaz(ROLE_VANA, false); vanaAcik = false; vanaKapanmaZamani = millis();
    }
    while (micros() - t0 < (unsigned long)(i + 1) * 1000) { }
  }
  Blynk.virtualWrite(V2, 0); Blynk.virtualWrite(V3, 0);
  Serial.println("Pompa KAPALI, 1 sn sonra Vana KAPALI");

  float kapanis = 0;
  for (int i = VANA_BEKLEME - 20; i < VANA_BEKLEME; i++) kapanis += kayit[i];
  kapanis /= 20;
  float tepe = kapanis; int tepeMs = VANA_BEKLEME;
  for (int i = VANA_BEKLEME; i < YUMUSAK_SAYISI; i++) if (kayit[i] > tepe) { tepe = kayit[i]; tepeMs = i; }
  float artis = tepe - kapanis;

  Serial.println("---- YUMUSAK KAPANIS KAYDI BASLADI ----");
  Serial.println("zaman_ms,basinc_bar   (0 = pompa durdu, 1000 = vana kapandi)");
  for (int i = 0; i < YUMUSAK_SAYISI; i++) { Serial.print(i); Serial.print(','); Serial.println(kayit[i], 3); }
  Serial.println("---- YUMUSAK KAPANIS KAYDI BITTI ----");
  Serial.print("YUMUSAK | Pompa calisirken: "); Serial.print(onceki, 2);
  Serial.print(" bar | Vana kapanirken: "); Serial.print(kapanis, 2);
  Serial.print(" bar | Kapanistan sonra tepe: "); Serial.print(tepe, 2);
  Serial.print(" bar ("); Serial.print(tepeMs - VANA_BEKLEME); Serial.print(" ms) | Artis: ");
  Serial.print(artis, 2); Serial.print(" bar | Akis: "); Serial.print(sonAkis, 2); Serial.println(" L/dk");

  delay(500);
  vanaYaz(true);
  Serial.println("Vana tekrar acildi (pompa kapali)");
  Blynk.virtualWrite(V4, tepe);
  if (artis >= DARBE_ESIGI) {
    String mesaj = "Koc darbesi! Basinc " + String(kapanis, 2) + " -> " + String(tepe, 2) +
                   " bar (+" + String(artis, 2) + " bar)";
    Blynk.logEvent("koc_darbesi", mesaj);
    Serial.println("BILDIRIM GONDERILDI: " + mesaj);
  }
}

// ---------- Kaçak / patlama algılama ----------
// Pompa ve vana açıkken önce normal hat basıncı öğrenilir.
// Sonra basınç bunun %30'undan fazla düşerse hat kaçak/patlak sayılır.
void kacakTespit(float p) {
  String mesaj = "Kacak/patlama! Basinc " + String(normalBasinc, 2) + " -> " + String(p, 2) +
                 " bar dustu. Pompa durduruldu, hat kapatildi.";
  Serial.println("!!! KACAK / PATLAMA TESPIT EDILDI !!!");
  pompaYaz(false);          // önce pompa durur
  delay(1000);              // su yavaşlasın (darbe olmasın)
  vanaYaz(false);           // sonra hat kapanır
  Blynk.logEvent("kacak", mesaj);
  Serial.println("BILDIRIM GONDERILDI: " + mesaj);
}

void kacakKontrol(float p) {
  if (!(pompaAcik && vanaAcik)) return;
  if (millis() - hatBaslama < OTURMA_SURESI) return;          // hat otursun
  if (!normalHazir) {                                         // 2 sn boyunca normali öğren
    normalToplam += p; normalSayac++;
    if (normalSayac >= 4) {
      normalBasinc = normalToplam / normalSayac; normalHazir = true;
      Serial.print("Normal hat basinci ogrenildi: "); Serial.print(normalBasinc, 2); Serial.println(" bar");
    }
    return;
  }
  if (normalBasinc < KACAK_MIN_NORMAL) return;
  if (p < normalBasinc * (1.0 - KACAK_ORAN)) kacakSayac++; else kacakSayac = 0;
  if (kacakSayac >= 2) kacakTespit(p);                        // 1 sn boyunca düşük kaldıysa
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
  kacakKontrol(p);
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

void yumusakTest() {
  Serial.println("Yumusak test: vana aciliyor, pompa calisiyor, 5 sn bekleniyor...");
  vanaYaz(true);
  pompaYaz(true);
  unsigned long t = millis();
  while (millis() - t < 5000) { Blynk.run(); timer.run(); }
  if (pompaAcik && vanaAcik) yumusakKapat();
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
  Serial.println("Baglandi. Komutlar: p=pompa, v=vana ac, k=ani kapat+olc, t=ani otomatik test, y=yumusak kapat+olc, u=yumusak otomatik test");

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
    else if (c == 'y' && vanaAcik && pompaAcik) yumusakKapat();
    else if (c == 'u') yumusakTest();
  }
}
