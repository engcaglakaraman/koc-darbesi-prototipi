// Aşama 1: Basınç sensörünü okuma (DFRobot SEN0257, 0-1.6 MPa, 0.5-4.5 V)
// Bağlantı:
//   Sensör kırmızı  -> ESP32 VIN (USB'den gelen 5 V)
//   Sensör siyah    -> ESP32 GND
//   Sensör sarı     -> 10 kΩ -> GPIO34
//   GPIO34          -> 20 kΩ (iki tane 10 kΩ seri) -> GND
// Gerilim bölücü: ESP32 gerilimi = sensör gerilimi x 20 / 30

const int BASINC_PIN = 34;
const float BOLUCU_ORANI = 30.0 / 20.0;  // (10k + 20k) / 20k
const int ORNEK_SAYISI = 20;             // hareketli ortalama için

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(BASINC_PIN, ADC_11db);  // 0-3.3 V aralığı
  delay(500);
  Serial.println("Basinc sensoru okumasi basladi");
}

void loop() {
  // Birkaç ölçümün ortalamasını al (gürültüyü azaltır)
  long toplam_mV = 0;
  for (int i = 0; i < ORNEK_SAYISI; i++) {
    toplam_mV += analogReadMilliVolts(BASINC_PIN);
    delayMicroseconds(200);
  }
  float pin_V = (toplam_mV / (float)ORNEK_SAYISI) / 1000.0;

  // Sensörün gerçek çıkış gerilimi
  float sensor_V = pin_V * BOLUCU_ORANI;

  // 0.5 V = 0 bar, 4.5 V = 16 bar  ->  her 1 V = 4 bar
  float basinc_bar = (sensor_V - 0.5) * 4.0;
  if (basinc_bar < 0) basinc_bar = 0;

  Serial.print("Sensor gerilimi: ");
  Serial.print(sensor_V, 3);
  Serial.print(" V   Basinc: ");
  Serial.print(basinc_bar, 2);
  Serial.println(" bar");

  delay(200);
}
