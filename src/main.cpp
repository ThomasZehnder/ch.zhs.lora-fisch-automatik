#include <Arduino.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include "config.h"
#include "credentials.h"
#include "hw.h"
#include "net.h"

// Bleibt über Deep-Sleep erhalten
RTC_DATA_ATTR uint32_t rtcTiltCount = 0;

namespace {

Telemetry tel;
char loraStatus[12] = "-";

uint32_t lastSensorMs = 0;
uint32_t lastTelemetryMs = 0;
uint32_t lastTiltMs = 0;
bool haveTiltThisSession = false;
bool tiltPrev = false;
bool webActive = false;  // WLAN und Webfrontend laufen

// Wartet, bis der Neigungsschalter losgelassen ist (sonst weckt ext0 sofort wieder)
void waitTiltReleased() {
  uint32_t t0 = millis();
  while (hw::tiltLow() && millis() - t0 < 10000) delay(10);
}

[[noreturn]] void goSleep() {
  if (webActive) {
    // WLAN wird jetzt ausgeschaltet: kurzer LED-Impuls als Bestätigung
    digitalWrite(PIN_LED, LOW);  // Active LOW
    delay(250);
  }
  hw::shutdownForSleep();
  net::stop();
  waitTiltReleased();

  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_TILT, 0);  // wecken bei LOW
  esp_sleep_enable_timer_wakeup(AUTO_INTERVAL_US);        // wecken nach 1 min
  Serial.println("Deep-Sleep");
  Serial.flush();
  esp_deep_sleep_start();
  while (true) {}  // nie erreicht
}

// Messwerte per LoRa senden (ohne Servo)
void sendLoraReport() {
  hw::loraNormal();
  hw::readTelemetry(tel);

  char msg[96];
  snprintf(msg, sizeof(msg), "T:%.1f,%.1f,V:%.2f,E:%lu",
           isnan(tel.tempAir) ? -127.0f : tel.tempAir,
           isnan(tel.tempWater) ? -127.0f : tel.tempWater,
           isnan(tel.vbat) ? 0.0f : tel.vbat,
           (unsigned long)rtcTiltCount);
  bool ok = hw::loraSend(msg);
  strlcpy(loraStatus, ok ? "ok" : "fehler", sizeof(loraStatus));
  Serial.printf("LoRa: %s (%s)\n", loraStatus, msg);

  hw::loraSleep();
}

// Automatik-Zyklus: Servo-Sequenz und LoRa-Senden (Timer und Neigung im Deep-Sleep)
void runAutoCycle() {
  hw::servoSequence();
  sendLoraReport();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  hw::initPins();
  hw::initSensors();
  Serial2.begin(LORA_BAUD, SERIAL_8N1, PIN_LORA_RX, PIN_LORA_TX);

  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  if (cause == ESP_SLEEP_WAKEUP_TIMER) {
    // Minütlicher Zyklus: Messung, Servo-Sequenz, LoRa-Senden
    Serial.println("Timer: Messung und Senden");
    runAutoCycle();
    goSleep();
  }

  if (cause == ESP_SLEEP_WAKEUP_EXT0) {
    // Neigungs-Ereignis: kein WLAN, nur Automatik-Zyklus.
    // Der Aufwachgrund LOW ist das Ereignis. Ein kurzes Anschlagen ist daher
    // auch dann gültig, wenn der Schalter schon wieder losgelassen hat.
    rtcTiltCount++;
    Serial.println("Neigungs-Ereignis");
    digitalWrite(PIN_LED, LOW);  // LED an beim Aufwachen
    sendLoraReport();  // kein Servo-Zyklus bei Neigung
    delay(250); //minimum 250ms LED ansteuern
    digitalWrite(PIN_LED, HIGH); // LED aus nach dem LoRa-Senden
    goSleep();
  }

  // Kaltstart: einmalige WLAN-Suche (30 s), bei Erfolg Wartungsmodus
  Serial.println("Kaltstart: WLAN-Suche");
  if (!net::connect(WIFI_SSID, WIFI_PASSWORD, WIFI_SCAN_TIMEOUT_MS) || !net::begin()) {
    goSleep();
  }

  webActive = true;
  hw::readTelemetry(tel);
  lastSensorMs = lastTelemetryMs = millis();
  tiltPrev = hw::tiltLow();
}

void loop() {
  hw::servoUpdate();
  net::loop();

  // LED-Takt bei aktivem WLAN: 250 ms ein, 750 ms aus (Active LOW)
  if (webActive) {
    digitalWrite(PIN_LED, (millis() % 1000) < 250 ? LOW : HIGH);
  }

  // Neigungs-Ereignis in der Wartung: zählen und Messwerte per LoRa senden.
  // Kein Servo-Zyklus (der läuft nur beim Timer).
  bool low = hw::tiltLow();
  if (low && !tiltPrev && millis() - lastTiltMs > TILT_DEBOUNCE_MS) {
    rtcTiltCount++;
    lastTiltMs = millis();
    haveTiltThisSession = true;
    Serial.println("Neigungs-Ereignis (Wartung)");
    sendLoraReport();
  }
  tiltPrev = low;

  if (millis() - lastSensorMs >= SENSOR_MS) {
    hw::readTelemetry(tel);
    lastSensorMs = millis();
  }

  if (millis() - lastTelemetryMs >= TELEMETRY_MS) {
    int32_t tiltLastS = haveTiltThisSession ? (int32_t)((millis() - lastTiltMs) / 1000) : -1;
    net::broadcast(tel, rtcTiltCount, tiltLastS, loraStatus);
    lastTelemetryMs = millis();
  }

  // Servo-Zyklus aus dem Manuell-Modus (blockiert ca. 1.7 s)
  if (net::takeServoCycleRequest()) {
    Serial.println("Servo-Zyklus (manuell)");
    hw::servoSequence();
  }

  // Jigging-Zyklus aus dem Manuell-Modus (läuft ca. 38 s, nicht blockierend)
  if (net::takeJigCycleRequest()) {
    Serial.println("Jigging-Zyklus (manuell)");
    hw::jigStart();
  }

  // Benutzer hat „WLAN aus“ gewählt
  if (net::shutdownRequested()) {
    Serial.println("WLAN durch Benutzer ausgeschaltet");
    goSleep();
  }

  // Keine Bedienung über Timeout: zurück in den Deep-Sleep
  if (net::idleMs() > WEB_INACTIVITY_MS) {
    Serial.println("Inaktivität, Wartung beendet");
    goSleep();
  }
}
