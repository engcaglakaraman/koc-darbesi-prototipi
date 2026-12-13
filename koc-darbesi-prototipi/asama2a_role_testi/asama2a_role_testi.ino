// Aşama 2a: Röle testi (adaptörsüz, pompa ve vana bağlı değil)
// Röle modülü: VCC -> ESP32 3V3, JD-VCC -> ESP32 VIN (5 V), GND -> GND
//              IN1 -> GPIO25 (ileride pompa), IN2 -> GPIO26 (ileride vana)
// Bu modüller LOW ile çeker: LOW = röle açık, HIGH = röle kapalı

const int ROLE_POMPA = 25;
const int ROLE_VANA  = 26;

void roleYaz(int pin, bool acik) {
  digitalWrite(pin, acik ? LOW : HIGH);
}

void setup() {
  Serial.begin(115200);
  // Açılışta röleler kapalı kalsın
  digitalWrite(ROLE_POMPA, HIGH);
  digitalWrite(ROLE_VANA, HIGH);
  pinMode(ROLE_POMPA, OUTPUT);
  pinMode(ROLE_VANA, OUTPUT);
  Serial.println("Role testi basladi");
}

void loop() {
  Serial.println("Role 1 (pompa) ACIK");
  roleYaz(ROLE_POMPA, true);
  delay(2000);
  roleYaz(ROLE_POMPA, false);
  Serial.println("Role 1 (pompa) KAPALI");
  delay(1000);

  Serial.println("Role 2 (vana) ACIK");
  roleYaz(ROLE_VANA, true);
  delay(2000);
  roleYaz(ROLE_VANA, false);
  Serial.println("Role 2 (vana) KAPALI");
  delay(1000);
}
