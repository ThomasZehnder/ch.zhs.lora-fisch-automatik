#include <Arduino.h>
#include <esp_mac.h>
#include "config.h"
#include "fleet.h"
#include "mlog.h"
#include "temps.h"
#include "web.h"
#include "../../shared/protocol.h"
#include "../../shared/e220.h"

namespace {

proto::Receiver loraRx;
uint8_t ownMac[6] = {0};
uint32_t lastTickMs = 0;
bool buttonPrev = true;   // Pull-Up: HIGH = nicht gedrückt
uint32_t buttonChangedMs = 0;
uint32_t lastDiagMs = 0;

const char* typeName(uint8_t t) {
  switch (t) {
    case proto::TELE:  return "TELE";
    case proto::ALARM: return "ALARM";
    case proto::ACK:   return "ACK";
    default:           return "?";
  }
}

// Eine Zeile je empfangenem Paket, damit man den Empfang im Monitor sieht
void logPacket(const proto::Packet& p, uint8_t rssi, uint32_t nowMs) {
  mlog::printf("[%8lu] RX %-5s Nr %u Seq %u %d dBm (am Slave %d dBm) MAC %02X:%02X:%02X:%02X:%02X:%02X\n",
                (unsigned long)nowMs, typeName(p.type), p.number, p.seq,
                proto::rssiDbm(rssi), proto::rssiDbm(p.rssi),
                p.mac[0], p.mac[1], p.mac[2], p.mac[3], p.mac[4], p.mac[5]);
}

// Zusammenfassung alle 10 s: Bytes, verworfene Bytes und die letzten verworfenen Werte
void printDiag(uint32_t nowMs) {
  const proto::Receiver::Stats& s = loraRx.stats();
  Serial.printf("[%8lu] LoRa-Diag: Bytes %lu, verworfen %lu, Pakete %lu (ohne RSSI %lu), AUX %s, M0 %d, M1 %d\n",
                (unsigned long)nowMs, (unsigned long)s.bytesIn, (unsigned long)s.bytesDropped,
                (unsigned long)s.packetsOk, (unsigned long)s.rssiMissing,
                digitalRead(PIN_LORA_AUX) == HIGH ? "frei" : "belegt",
                digitalRead(PIN_LORA_M0), digitalRead(PIN_LORA_M1));
  if (s.bytesDropped > 0) {
    Serial.print("  zuletzt verworfen (neueste zuerst):");
    for (size_t i = 0; i < loraRx.droppedKept(); i++) {
      uint8_t b = 0;
      if (loraRx.recentDropped(i, b)) Serial.printf(" %02X", b);
    }
    Serial.println();
  }
}

bool waitAux(uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (digitalRead(PIN_LORA_AUX) == LOW) {
    if (millis() - t0 > timeoutMs) return false;
    delay(1);
  }
  return true;
}

// Quittung an den Slave (Alarm und Telemetrie). Enthält die Feldstärke,
// mit der der Master das Paket empfangen hat.
void sendAck(const proto::Packet& alarm, uint8_t rssi) {
  proto::Packet a{};
  a.version = proto::VERSION;
  a.type = proto::ACK;
  memcpy(a.mac, ownMac, 6);
  a.number = alarm.number;
  a.seq = alarm.seq;
  a.rssi = rssi;
  proto::seal(a);
  if (!waitAux(LORA_AUX_TIMEOUT)) {
    mlog::printf("ACK nicht gesendet: LoRa belegt");
    return;
  }
  Serial2.write((const uint8_t*)&a, sizeof(a));
  Serial2.flush();
  // Im Logger nur Alarm-Quittungen, sonst füllen die Telemetrie-Quittungen die 20 Zeilen
  if (alarm.type == proto::ALARM) {
    mlog::printf("ACK an Slave %u (Seq %u)\n", alarm.number, alarm.seq);
  } else {
    Serial.printf("ACK an Slave %u (Seq %u)\n", alarm.number, alarm.seq);
  }
}

// Blaue LED: alle LED_PERIOD_MS für LED_ON_MS an (Active LOW). Nicht blockierend.
void updateLed(uint32_t nowMs) {
  bool on = (nowMs % LED_PERIOD_MS) < LED_ON_MS;
  digitalWrite(PIN_LED, on ? LOW : HIGH);
}

// Lastpuls: alle LOAD_PULSE_INTERVAL_MS für LOAD_PULSE_MS an. Nicht blockierend.
// Hält die Powerbank oberhalb ihrer Auto-Off-Schwelle.
void updateLoadPulse(uint32_t nowMs) {
  static uint32_t lastStartMs = 0;
  static bool on = false;
  if (!on && nowMs - lastStartMs >= LOAD_PULSE_INTERVAL_MS) {
    lastStartMs = nowMs;
    on = true;
    digitalWrite(PIN_LOAD_PULSE, HIGH);
  } else if (on && nowMs - lastStartMs >= LOAD_PULSE_MS) {
    on = false;
    digitalWrite(PIN_LOAD_PULSE, LOW);
  }
}

void handleButton(uint32_t nowMs) {
  bool pressed = digitalRead(PIN_ACK_BTN) == LOW;
  bool prev = buttonPrev;
  buttonPrev = !pressed;
  if (nowMs - buttonChangedMs < ACK_DEBOUNCE_MS) return;
  if (pressed && prev == HIGH) {  // Flanke: gedrückt
    buttonChangedMs = nowMs;
    fleet::ackAll();
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(PIN_SUMMER, OUTPUT);
  digitalWrite(PIN_SUMMER, LOW);
  pinMode(PIN_ACK_BTN, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);  // LED aus

  pinMode(PIN_LOAD_PULSE, OUTPUT);
  digitalWrite(PIN_LOAD_PULSE, LOW);

  pinMode(PIN_LORA_M0, OUTPUT);
  pinMode(PIN_LORA_M1, OUTPUT);
  pinMode(PIN_LORA_AUX, INPUT);
  digitalWrite(PIN_LORA_M0, LOW);
  digitalWrite(PIN_LORA_M1, LOW);
  Serial2.begin(LORA_BAUD, SERIAL_8N1, PIN_LORA_RX, PIN_LORA_TX);
  delay(100);  // wie e220_check: UART und Modul nach dem Start zur Ruhe kommen lassen
  // Modulkonfiguration prüfen, bei Abweichung Soll aus shared/e220.h schreiben
  e220::Result cfg = e220::ensureConfig(Serial2, {PIN_LORA_M0, PIN_LORA_M1, PIN_LORA_AUX});
  mlog::printf("E220: %s", cfg == e220::Result::Ok        ? "Konfiguration stimmt"
                           : cfg == e220::Result::Written ? "Konfiguration geschrieben"
                                                          : "FEHLER bei der Konfiguration");
  // Antworten aus dem Konfigurationsmodus dürfen nicht als Funkpakete gelesen werden
  while (Serial2.available()) Serial2.read();
  // Normalbetrieb: enterNormalMode wartet vor dem Wechsel, bis das Modul frei ist
  // (siehe shared/e220.h). Sonst bleibt es im Konfigurationsmodus und empfängt nichts.
  if (!e220::enterNormalMode({PIN_LORA_M0, PIN_LORA_M1, PIN_LORA_AUX})) {
    mlog::printf("E220: AUX bleibt LOW nach Wechsel in den Normalbetrieb");
  }

  temps::begin();

  esp_read_mac(ownMac, ESP_MAC_WIFI_STA);
  fleet::begin();
  web::begin();
  mlog::printf("Master bereit");
}

void loop() {
  uint32_t now = millis();

  // LoRa-Pakete der Slaves
  proto::Packet p;
  while (loraRx.poll(Serial2, p)) {
    uint8_t rssi = loraRx.lastRssi();
    logPacket(p, rssi, now);
    if (p.type != proto::ACK && fleet::onPacket(p, rssi, now)) {
      sendAck(p, rssi);
    }
  }

  web::loop(now);
  temps::loop(now);

  if (now - lastDiagMs >= 10000) {
    lastDiagMs = now;
    printDiag(now);
  }

  if (now - lastTickMs >= 1000) {
    lastTickMs = now;
    fleet::tick(now);
  }

  // Summer dauerhaft, solange ein Alarm offen ist
  digitalWrite(PIN_SUMMER, fleet::alarmOpen() ? HIGH : LOW);

  handleButton(now);
  updateLed(now);
  updateLoadPulse(now);
}
