#include <Arduino.h>

// Onboard-LED des LOLIN32 Lite liegt auf GPIO 22
// (bei Bedarf anpassen, falls eine andere Version verwendet wird)
constexpr uint8_t LED_PIN = 22;

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  Serial.println("LOLIN32 Lite gestartet");
}

void loop() {
  digitalWrite(LED_PIN, HIGH);
  delay(500);
  digitalWrite(LED_PIN, LOW);
  delay(500);
}
