#include <Arduino.h>
#include "config.h"

// Master-Grundgerüst: empfängt Pakete der Slaves über LoRa und gibt sie aus.
// Noch offen (siehe Master_Slave_Lora_Netzwerk.md): Zuordnung über MAC/JSON,
// Webfrontend, Alarm (Summer), Quittungen.
//
// Der Slave sendet ohne Zeilenende. Ein Paket gilt als vollständig,
// wenn danach eine kurze Pause (PACKET_GAP_MS) ohne neue Zeichen kommt.

namespace {

constexpr uint32_t PACKET_GAP_MS = 100;

String rxBuf;
uint32_t lastRxMs = 0;

void loraNormalMode() {
  digitalWrite(PIN_LORA_M0, LOW);
  digitalWrite(PIN_LORA_M1, LOW);
  delay(10);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LORA_M0, OUTPUT);
  pinMode(PIN_LORA_M1, OUTPUT);
  pinMode(PIN_LORA_AUX, INPUT);
  loraNormalMode();
  Serial2.begin(LORA_BAUD, SERIAL_8N1, PIN_LORA_RX, PIN_LORA_TX);
  Serial.println("Master gestartet, warte auf LoRa-Pakete");
}

void loop() {
  while (Serial2.available()) {
    rxBuf += (char)Serial2.read();
    lastRxMs = millis();
  }

  if (rxBuf.length() > 0 && millis() - lastRxMs >= PACKET_GAP_MS) {
    Serial.printf("[%lu ms] %s\n", (unsigned long)millis(), rxBuf.c_str());
    rxBuf = "";
  }
}
