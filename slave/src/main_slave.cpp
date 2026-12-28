#include <Arduino.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <esp_mac.h>
#include <driver/rtc_io.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include "config.h"
#include "credentials.h"
#include "hw.h"
#include "net.h"
#include "params.h"
#include "powertest.h"
#include "slog.h"
#include "temps.h"
#include "../../shared/protocol.h"
#include "../../shared/devices.h"
#include "../../shared/e220.h"

// Bleibt über Deep-Sleep erhalten
RTC_DATA_ATTR uint32_t rtcTiltCount = 0;
// Neigungsschalter blieb beim Einschlafen geneigt: kein Wecken per Neigung mehr,
// der Zustand geht nur mit der Telemetrie an den Master. Wird im Timer-Aufwachen
// gelöscht, sobald der Schalter wieder frei (HIGH) ist.
RTC_DATA_ATTR bool rtcTiltHeld = false;
// Position im Jigging-Zyklus: 0 = Jigging, sonst nur Lastpuls
RTC_DATA_ATTR uint8_t rtcCycleStep = 0;
// Sequenznummer der LoRa-Pakete, über Deep-Sleep erhalten
RTC_DATA_ATTR uint16_t rtcSeq = 0;
// Feldstärke (RSSI-Rohwert) der letzten Quittung, über Deep-Sleep erhalten:
// am Slave gemessen bzw. vom Master in der Quittung mitgeliefert. 0 = unbekannt.
RTC_DATA_ATTR uint8_t rtcRssiSlave = proto::RSSI_NONE;
RTC_DATA_ATTR uint8_t rtcRssiMaster = proto::RSSI_NONE;

namespace {

constexpr uint32_t ALARM_RETRY_MS = 2000;  // Wartezeit auf Quittung je Versuch
constexpr uint8_t  ALARM_MAX_TRIES = 5;
// Telemetrie wird ebenfalls quittiert (ohne Wiederholung). Die Quittung liefert
// die Feldstärke in beide Richtungen.
constexpr uint32_t TELE_ACK_MS = 2000;
constexpr int64_t  MIN_SLEEP_US = 20000;  // kürzeste Schlafzeit

Telemetry tel;
char loraStatus[20] = "-";

// Quittung erhalten: Feldstärke in beide Richtungen merken
void noteAck(const proto::Packet& ack, uint8_t rssiHere) {
  rtcRssiSlave = rssiHere;
  rtcRssiMaster = ack.rssi;
  slog::out.printf("LoRa Feldstärke: am Slave %d dBm, am Master %d dBm\n",
                proto::rssiDbm(rtcRssiSlave), proto::rssiDbm(rtcRssiMaster));
}

// Keine Quittung: Feldstärke unbekannt
void noteNoAck() {
  rtcRssiSlave = proto::RSSI_NONE;
  rtcRssiMaster = proto::RSSI_NONE;
}

uint8_t ownMac[6] = {0};
uint8_t ownNumber = 0;  // 0 = MAC nicht in devices.json
proto::Receiver loraRx;

uint32_t lastSensorMs = 0;
uint32_t lastTelemetryMs = 0;
uint32_t lastTiltMs = 0;
volatile bool alarmRunning = false;  // Alarm-Task läuft
uint32_t lastLoraTeleMs = 0;
bool haveTiltThisSession = false;
bool webActive = false;  // WLAN und Webfrontend laufen

// Eindeutiger Hostname je Slave: mit Nummer aus devices.json, sonst mit MAC-Suffix
void makeHostname(char* out, size_t n) {
  if (ownNumber > 0) {
    snprintf(out, n, "fischautomatik-slave-%u", ownNumber);
  } else {
    snprintf(out, n, "fischautomatik-%02x%02x%02x", ownMac[3], ownMac[4], ownMac[5]);
  }
}

// Wartet, bis der Neigungsschalter losgelassen ist (sonst weckt ext0 sofort wieder)
void waitTiltReleased() {
  uint32_t t0 = millis();
  while (hw::tiltLow() && millis() - t0 < 10000) delay(10);
}

[[noreturn]] void goSleep() {
  if (webActive) {
    // WLAN wird jetzt ausgeschaltet: kurzer LED-Impuls als Bestätigung
    hw::setLed(true);
    delay(250);
  }
  powertest::endTest();  // Lasttest beenden, der Lastpuls-Takt läuft weiter
  hw::shutdownForSleep();
  net::stop();
  if (!rtcTiltHeld) waitTiltReleased();  // dauerhaft geneigt: nicht jedes Mal 10 s warten
  // Laufenden Lastpuls zu Ende führen, danach bleibt der Ausgang AUS
  while (!powertest::tryHalt()) delay(2);

  if (hw::tiltLow()) {
    // Schalter bleibt geneigt: ext0 würde sofort wieder wecken und erneut alarmieren.
    // Nur noch Timer-Aufwachen, dort wird auf das Loslassen geprüft.
    if (!rtcTiltHeld) slog::out.println("Neigungsschalter bleibt geneigt: Wecken per Neigung aus, Status nur mit Telemetrie");
    rtcTiltHeld = true;
  } else {
    if (rtcTiltHeld) slog::out.println("Neigungsschalter wieder frei: Wecken per Neigung ein");
    rtcTiltHeld = false;
    esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_TILT, 0);  // wecken bei LOW
  }
  // Schlafzeit so bemessen, dass das nächste Timer-Aufwachen ein Intervall nach dem
  // Beginn des letzten Lastpulses liegt. Pulsdauer und Wachzeit werden abgezogen.
  // Dazu kommt nur die Boot-Zeit des ESP32.
  const int64_t intervalUs = (int64_t)powertest::loadPulseIntervalMs() * 1000LL;
  const int64_t sinceLastPulseUs = powertest::sinceLastPulseUs();
  // Der nächste Puls kann gerade fällig sein: dann mit der Mindestzeit schlafen
  int64_t sleepUs = intervalUs - sinceLastPulseUs;
  if (sleepUs < MIN_SLEEP_US) sleepUs = MIN_SLEEP_US;
  esp_sleep_enable_timer_wakeup((uint64_t)sleepUs);
  slog::out.printf("Deep-Sleep: %lld ms (seit Beginn des letzten Pulses %lld ms)\n",
                (long long)(sleepUs / 1000), (long long)(sinceLastPulseUs / 1000));
  Serial.flush();
  esp_deep_sleep_start();
  while (true) {}  // nie erreicht
}

// Aufwachen je Jigging-Zyklus: 1 Jigging-Aufwachen plus JIG_PAUSE_MS / Intervall
// Lastpuls-Aufwachen. Ist das Intervall grösser als JIG_PAUSE_MS, gibt es keine
// Lastpuls-Aufwachen: jedes Aufwachen ist ein Jigging-Zyklus.
uint8_t cycleLength() {
  uint32_t interval = powertest::loadPulseIntervalMs();
  return (uint8_t)(JIG_PAUSE_MS / interval + 1);
}

int16_t toTenth(float t) {
  if (isnan(t)) return proto::TEMP_NONE;
  return (int16_t)lroundf(t * 10.0f);
}

proto::Packet makePacket(uint8_t type, uint8_t flags) {
  proto::Packet p{};
  p.version = proto::VERSION;
  p.type = type;
  memcpy(p.mac, ownMac, 6);
  p.number = ownNumber;
  p.seq = ++rtcSeq;
  p.tempAir = toTenth(tel.tempAir);
  p.tempWater = toTenth(tel.tempWater);
  p.tiltCount = rtcTiltCount;
  // Systemzeit läuft über den RTC-Timer auch im Deep Sleep weiter und startet
  // beim Einschalten bei 0 (kein NTP auf dem Slave) = Laufzeit seit dem Einschalten
  p.uptimeS = (uint32_t)time(nullptr);
  p.rssi = rtcRssiSlave;  // Feldstärke der letzten Quittung am Slave
  // Ankerschutz: Zustand beim Erstellen des Pakets
  p.flags = flags | proto::FLAG_ANCHOR_KNOWN | (hw::anchorClosed() ? proto::FLAG_ANCHOR : 0) |
            (hw::tiltLow() ? proto::FLAG_TILT_LOW : 0);
  proto::seal(p);
  return p;
}

// Wartet auf die Quittung des Masters für genau diese Sequenz
bool waitAck(uint16_t seq, uint32_t timeoutMs) {
  uint32_t t0 = millis();
  proto::Packet r;
  while (millis() - t0 < timeoutMs) {
    if (loraRx.poll(Serial2, r) && r.type == proto::ACK && r.number == ownNumber && r.seq == seq) {
      noteAck(r, loraRx.lastRssi());
      return true;
    }
    delay(1);
  }
  noteNoAck();
  return false;
}

// Telemetrie senden, Quittung abwarten (nur für die Feldstärke, ohne Wiederholung)
void sendTelemetry() {
  hw::loraNormal();
  temps::readBlocking(tel);
  proto::Packet p = makePacket(proto::TELE, 0);
  bool ok = hw::loraSend(&p, sizeof(p));
  if (!ok) {
    noteNoAck();
    strlcpy(loraStatus, "fehler", sizeof(loraStatus));
  } else {
    strlcpy(loraStatus, waitAck(p.seq, TELE_ACK_MS) ? "ok" : "keine Quittung", sizeof(loraStatus));
  }
  slog::out.printf("LoRa Telemetrie: %s (Seq %u, Nr %u)\n", loraStatus, p.seq, p.number);
  hw::loraSleep();
  lastLoraTeleMs = millis();
}

// ---------- Neigung per Interrupt ----------
// Die Neigung wird per Flanke erkannt, auch während die Firmware blockiert
// (Jigging im Timer-Aufwachen, Servo-Zyklus, Warten auf eine Quittung).
// Die ISR zählt nur; ausgewertet wird im Programm.
volatile uint32_t tiltEdges = 0;        // erkannte Neigungen (entprellt)
volatile uint32_t tiltLastEdgeMs = 0;   // Zeit der letzten gezählten Flanke
uint32_t tiltDebounceMs = TILT_DEBOUNCE_MS;

void IRAM_ATTR onTiltIsr() {
  const uint32_t now = millis();
  if (now - tiltLastEdgeMs >= tiltDebounceMs) {
    tiltEdges++;
    tiltLastEdgeMs = now;
  }
}

// Jigging stoppen: neue Neigung seit dem Aufwachen oder Schalter geneigt
// (auch dauerhaft geneigt: dann entfällt das Jigging)
bool jigStopOnTilt() {
  return tiltEdges != 0 || hw::tiltLow();
}

void attachTilt() {
  tiltLastEdgeMs = millis();
  attachInterrupt(digitalPinToInterrupt(PIN_TILT), onTiltIsr, FALLING);
}

// LoRa wird im Timer-Aufwachen von zwei Tasks genutzt (Telemetrie und Alarm)
SemaphoreHandle_t loraMutex = nullptr;

// Neigungsalarm senden, bis der Master quittiert oder die Versuche aufgebraucht sind
void sendAlarm() {
  hw::loraNormal();
  temps::readBlocking(tel);
  proto::Packet p = makePacket(proto::ALARM, proto::FLAG_TILT);
  bool acked = false;
  for (uint8_t attempt = 1; attempt <= ALARM_MAX_TRIES && !acked; attempt++) {
    hw::loraSend(&p, sizeof(p));
    acked = waitAck(p.seq, ALARM_RETRY_MS);
    slog::out.printf("LoRa Alarm Versuch %u/%u: %s\n", attempt, ALARM_MAX_TRIES, acked ? "quittiert" : "keine Quittung");
  }
  strlcpy(loraStatus, acked ? "ok" : "keine Quittung", sizeof(loraStatus));
  hw::loraSleep();
  lastLoraTeleMs = millis();
}

// Alarm im Deep-Sleep-Aufwachen als eigene Task
void alarmTask(void*) {
  sendAlarm();
  alarmRunning = false;
  vTaskDelete(nullptr);
}

void startAlarmTask() {
  alarmRunning = true;
  xTaskCreatePinnedToCore(alarmTask, "alarm", 4096, nullptr, 1, nullptr, 0);
}

// Timer-Aufwachen: Neigung während Lastpuls, Jigging und Telemetrie überwachen und
// sofort alarmieren. Läuft als eigene Task neben dem blockierenden Jigging.
volatile bool tiltWatchRun = false;
volatile bool tiltWatchDone = true;
volatile bool alarmSentThisWake = false;

void tiltWatchTask(void*) {
  uint32_t seen = 0;  // Neigungen seit dem Aufwachen (armTiltEarly) werden mitgenommen
  while (true) {
    const uint32_t e = tiltEdges;
    if (e != seen) {
      rtcTiltCount += e - seen;
      seen = e;
      slog::out.println("Neigungs-Ereignis (während Timer-Aufwachen)");
      xSemaphoreTake(loraMutex, portMAX_DELAY);
      sendAlarm();
      xSemaphoreGive(loraMutex);
      alarmSentThisWake = true;
      continue;  // Neigungen während des Alarms gleich nachsenden
    }
    if (!tiltWatchRun) break;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  tiltWatchDone = true;
  vTaskDelete(nullptr);
}

// Timer-Aufwachen: Neigung so früh wie möglich erfassen (nach hw::initPins).
// Alarmiert wird, sobald LoRa und Sensoren bereit sind (startTiltWatch).
void armTiltEarly() {
  tiltEdges = 0;
  attachTilt();
  // Schon geneigt: die Flanke lag in der Boot-Zeit, also als Ereignis zählen.
  // Ausnahme: der Schalter war schon beim Einschlafen geneigt (kein neues Ereignis).
  // Neue Ereignisse während der Wachzeit (Loslassen und erneut Neigen) zählt die ISR.
  if (hw::tiltLow()) {
    if (!rtcTiltHeld && tiltEdges == 0) tiltEdges = 1;
  } else {
    rtcTiltHeld = false;  // wieder frei: Wecken per Neigung beim Einschlafen wieder ein
  }
}

void startTiltWatch() {
  if (!loraMutex) loraMutex = xSemaphoreCreateMutex();
  tiltWatchRun = true;
  tiltWatchDone = false;
  xTaskCreatePinnedToCore(tiltWatchTask, "tiltwatch", 4096, nullptr, 1, nullptr, 0);
}

// Überwachung beenden; ein laufender Alarm wird abgeschlossen
void stopTiltWatch() {
  tiltWatchRun = false;
  while (!tiltWatchDone) delay(5);
  detachInterrupt(digitalPinToInterrupt(PIN_TILT));
}

// ---------- LoRa im Wartungsmodus: nicht blockierend ----------
// Die blockierenden Varianten oben würden die loop() mehrere Sekunden anhalten.
// Dann kommt keine Telemetrie über den WebSocket, und die Weboberfläche
// zeigt „getrennt“. Im Wartungsmodus läuft das Senden deshalb als Zustandsautomat.

enum class TxState : uint8_t { Idle, WakeWait, Settle, TxWait, AckWait };
TxState txState = TxState::Idle;
proto::Packet txPacket{};
bool txIsAlarm = false;
uint8_t txAttempt = 0;
uint32_t txT0 = 0;
bool alarmPending = false;  // Neigung erkannt, Alarm noch nicht gestartet

constexpr uint32_t LORA_SETTLE_MS = 5;   // Modul nach Sendebeginn
// Nach dem Wechsel aus dem Schlaf (M0 = M1 = HIGH) konfiguriert sich das Modul neu.
// AUX geht dabei erst nach kurzer Zeit auf LOW (Handbuch: steigende Flanke abwarten).
// Ohne Mindestwartezeit wird AUX noch als HIGH gelesen, und das Paket geht verloren.
constexpr uint32_t LORA_WAKE_MS = 100;

bool txAuxLowSeen = false;     // Diagnose: AUX war während des Sendens LOW
uint32_t txAuxLowSince = 0;
uint32_t txAuxLowMs = 0;

void txEnter(TxState st) {
  txState = st;
  txT0 = millis();
}

void txStart(bool alarm) {
  txIsAlarm = alarm;
  txPacket = makePacket(alarm ? proto::ALARM : proto::TELE, alarm ? proto::FLAG_TILT : 0);
  txAttempt = 1;
  hw::loraWake();
  txEnter(TxState::WakeWait);
}

// Diagnose nach jedem Sendevorgang: hat das Modul wirklich gesendet?
void logTxAux() {
  if (txAuxLowSeen) {
    slog::out.printf("LoRa TX: AUX %lu ms LOW (Modul hat gesendet)\n", (unsigned long)txAuxLowMs);
  } else {
    slog::out.println("LoRa TX: AUX nie LOW (Modul hat vermutlich nicht gesendet)");
  }
}

// status: "ok", "keine Quittung" oder "fehler" (Senden nicht möglich)
void txFinish(const char* status) {
  strlcpy(loraStatus, status, sizeof(loraStatus));
  if (!txIsAlarm) {
    slog::out.printf("LoRa Telemetrie: %s (Seq %u, Nr %u)\n", loraStatus, txPacket.seq, txPacket.number);
  }
  hw::loraSleep();
  txState = TxState::Idle;
  lastLoraTeleMs = millis();
}

// Alarm: nächster Versuch oder Abbruch. Telemetrie: Abbruch ohne Wiederholung.
// noAck = true: gesendet, aber keine Quittung erhalten.
void txFailAttempt(const char* why, bool noAck = false) {
  const char* status = noAck ? "keine Quittung" : "fehler";
  if (!txIsAlarm) {
    noteNoAck();
    txFinish(status);
    return;
  }
  slog::out.printf("LoRa Alarm Versuch %u/%u: %s\n", txAttempt, ALARM_MAX_TRIES, why);
  if (txAttempt >= ALARM_MAX_TRIES) {
    noteNoAck();
    txFinish(status);
  } else {
    txAttempt++;
    txEnter(TxState::WakeWait);
  }
}

void txUpdate() {
  uint32_t el = millis() - txT0;
  switch (txState) {
    case TxState::Idle:
      break;
    case TxState::WakeWait:  // warten, bis AUX frei ist
      if (txAttempt == 1 && el < LORA_WAKE_MS) break;  // Moduswechsel abwarten
      if (hw::loraAuxHigh()) {
        txEnter(TxState::Settle);
      } else if (el > LORA_AUX_TIMEOUT) {
        txFailAttempt("Modul nicht bereit");
      }
      break;
    case TxState::Settle:
      if (el >= LORA_SETTLE_MS) {
        txAuxLowSeen = false;
        txAuxLowMs = 0;
        hw::loraWrite(&txPacket, sizeof(txPacket));
        txEnter(TxState::TxWait);
      }
      break;
    case TxState::TxWait:  // AUX geht während der Übertragung LOW
      if (!hw::loraAuxHigh()) {
        if (!txAuxLowSeen) txAuxLowSince = millis();
        txAuxLowSeen = true;
        txAuxLowMs = millis() - txAuxLowSince;
      }
      if (el < LORA_SETTLE_MS) break;
      if (hw::loraAuxHigh()) {
        logTxAux();
        txEnter(TxState::AckWait);  // Alarm und Telemetrie werden quittiert
      } else if (el > LORA_TX_TIMEOUT) {
        txFailAttempt("Senden nicht abgeschlossen");
      }
      break;
    case TxState::AckWait: {  // Quittung des Masters für genau diese Sequenz
      proto::Packet r;
      if (loraRx.poll(Serial2, r) && r.type == proto::ACK && r.number == ownNumber &&
          r.seq == txPacket.seq) {
        if (txIsAlarm) slog::out.printf("LoRa Alarm Versuch %u/%u: quittiert\n", txAttempt, ALARM_MAX_TRIES);
        noteAck(r, loraRx.lastRssi());
        txFinish("ok");
      } else if (el > (txIsAlarm ? ALARM_RETRY_MS : TELE_ACK_MS)) {
        txFailAttempt("keine Quittung", true);
      }
      break;
    }
  }
}

bool txIdle() {
  return txState == TxState::Idle && !alarmPending;
}

}  // namespace

void setup() {
  // Lastpuls-Takt zuerst: beim Timer-Aufwachen beginnt der Puls sofort und läuft
  // im Hintergrund, sonst zählt das Intervall ab jetzt.
  const bool timerWake = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
  powertest::startCycle(timerWake);
  Serial.begin(115200);
  hw::initPins();
  if (timerWake) armTiltEarly();

  params::begin();  // vor Servo, Sensoren und Zeiten, die davon abhängen
  tiltDebounceMs = (uint32_t)params::get().tiltDebounceMs;
  powertest::begin();
  Serial2.begin(LORA_BAUD, SERIAL_8N1, PIN_LORA_RX, PIN_LORA_TX);
  // Nur beim Kaltstart (nicht nach Deep-Sleep): Modulkonfiguration prüfen,
  // bei Abweichung Soll aus shared/e220.h schreiben. Danach Modul wieder schlafen.
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED) {
    e220::ensureConfig(Serial2, {PIN_LORA_M0, PIN_LORA_M1, PIN_LORA_AUX});
    while (Serial2.available()) Serial2.read();  // Konfig-Antworten nicht als Funkpakete lesen
    hw::loraSleep();
  }

  esp_read_mac(ownMac, ESP_MAC_WIFI_STA);
  ownNumber = devices::numberFor(ownMac);
  slog::out.printf("MAC %02X:%02X:%02X:%02X:%02X:%02X, Slave-Nummer %u\n",
                ownMac[0], ownMac[1], ownMac[2], ownMac[3], ownMac[4], ownMac[5], ownNumber);
  if (ownNumber == 0) slog::out.println("Hinweis: MAC nicht in shared/devices.json, Master verwirft die Pakete");
  net::setNumber(ownNumber);  // Anzeige im Webfrontend
  // DS18B20: Standard-Adressen aus devices.json (leer = Busreihenfolge), Einstellungen aus temps.json
  const devices::Entry* dev = devices::byNumber(ownNumber);
  temps::begin(dev ? dev->dsAir : nullptr, dev ? dev->dsWater : nullptr,
              dev ? dev->nameAir : nullptr, dev ? dev->nameWater : nullptr);

  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  if (cause == ESP_SLEEP_WAKEUP_TIMER) {
    // Jedes Timer-Aufwachen gibt einen Lastpuls aus (läuft seit dem Anfang von setup).
    // Schritt 0: zusätzlich Jigging-Phasen 1–3 und LoRa-Telemetrie.
    // Neigung in der ganzen Wachzeit sofort alarmieren.
    startTiltWatch();
    if (rtcCycleStep == 0) {
      slog::out.println("Timer: Jigging-Zyklus");
      hw::servoJiggingAwake(jigStopOnTilt);
      if (alarmSentThisWake) {
        slog::out.println("Telemetrie entfällt: der Alarm enthielt die aktuellen Messwerte");
      } else {
        xSemaphoreTake(loraMutex, portMAX_DELAY);
        sendTelemetry();
        xSemaphoreGive(loraMutex);
      }
    } else {
      slog::out.printf("Timer: nur Lastpuls (%u/%u)\n", rtcCycleStep, cycleLength());
    }
    while (powertest::outputOn()) delay(2);  // Pulsende abwarten, Neigung bleibt überwacht
    stopTiltWatch();
    rtcCycleStep = (rtcCycleStep + 1) % cycleLength();
    goSleep();
  }

  if (cause == ESP_SLEEP_WAKEUP_EXT0) {
    // Neigungs-Ereignis: kein WLAN, nur Automatik-Zyklus.
    // Der Aufwachgrund LOW ist das Ereignis. Ein kurzes Anschlagen ist daher
    // auch dann gültig, wenn der Schalter schon wieder losgelassen hat.
    rtcTiltCount++;
    slog::out.println("Neigungs-Ereignis");
    hw::setLed(true);  // LED an beim Aufwachen
    // Kein Puls beim Neigungs-Aufwachen: Bezug für den Takt ist der Beginn dieses Aufwachens
    startAlarmTask();
    while (alarmRunning) delay(5);
    delay(250); //minimum 250ms LED ansteuern
    hw::setLed(false);  // LED aus nach dem LoRa-Senden
    // Läuft noch ein Lastpuls (bis 5 s), Neigungen bis zu seinem Ende weiter alarmieren
    if (powertest::outputOn()) {
      tiltEdges = 0;
      attachTilt();
      startTiltWatch();
      while (powertest::outputOn()) delay(2);
      stopTiltWatch();
    }
    goSleep();
  }

  // Kaltstart: einmalige WLAN-Suche (30 s), bei Erfolg Wartungsmodus
  slog::out.println("Kaltstart: WLAN-Suche");
  char hostname[40];
  makeHostname(hostname, sizeof(hostname));
  slog::out.printf("Hostname: %s.local\n", hostname);
  powertest::reserveWifi();  // WLAN-Lastpuls beenden, das WLAN gehört jetzt der Wartung
  // 1. Heimnetz, 2. Access Point des Masters, 3. eigener Access Point
  bool linked = net::connect(WIFI_SSID, WIFI_PASSWORD, WIFI_SCAN_TIMEOUT_MS, hostname);
  if (!linked) {
    slog::out.println("Kein Heimnetz, versuche Fish-Master");
    linked = net::connect(FISH_AP_SSID, FISH_AP_PASSWORD, FISH_AP_TIMEOUT_MS, hostname);
  }
  if (!linked) {
    slog::out.println("Fish-Master nicht erreichbar, starte eigenen Access Point");
    linked = net::startAccessPoint(hostname, hostname);
  }
  if (!linked || !net::begin()) {
    goSleep();
  }

  webActive = true;
  temps::readBlocking(tel);
  lastSensorMs = lastTelemetryMs = lastLoraTeleMs = millis();
  tiltEdges = 0;
  attachTilt();  // Neigung per Interrupt, auch während Jigging oder Servo-Zyklus
}

void loop() {
  hw::servoUpdate();
  net::loop();
  powertest::loop(millis());

  // LED-Takt bei aktivem WLAN: 250 ms ein, 750 ms aus. Bei aktivem Lastausgang dauernd ein.
  if (webActive) {
    hw::setLed((millis() % 1000) < 250);
  }

  // Neigungs-Ereignis in der Wartung: zählen und Alarm per LoRa senden.
  // Erkennung per Interrupt, also auch während Jigging oder blockierendem Servo-Zyklus.
  // Kein Servo-Zyklus (der läuft nur beim Timer).
  static uint32_t tiltSeen = 0;
  const uint32_t edges = tiltEdges;
  if (edges != tiltSeen) {
    rtcTiltCount += edges - tiltSeen;
    tiltSeen = edges;
    lastTiltMs = millis();
    haveTiltThisSession = true;
    slog::out.printf("Neigungs-Ereignis (Wartung%s)\n", hw::jigActive() ? ", während Jigging" : "");
    alarmPending = true;  // ein laufender Alarm wird danach erneut gesendet
    hw::jigStop();        // Jigging bei Neigung sofort stoppen (ohne Wirkung, wenn keins läuft)
  }

  // LoRa nicht blockierend: Alarm hat Vorrang vor der Telemetrie.
  // Wartung hält den Slave wach, damit der Master ihn als online sieht.
  if (txState == TxState::Idle) {
    if (alarmPending) {
      alarmPending = false;
      txStart(true);
    } else if (millis() - lastLoraTeleMs >= (uint32_t)devices::get().telemetryIntervalS * 1000UL) {
      txStart(false);
    }
  }
  txUpdate();

  // Temperaturen nicht blockierend: Wandlung anstossen, Werte später abholen
  if (millis() - lastSensorMs >= SENSOR_MS) {
    temps::start();
    lastSensorMs = millis();
  }
  temps::poll(tel);

  if (millis() - lastTelemetryMs >= TELEMETRY_MS) {
    int32_t tiltLastS = haveTiltThisSession ? (int32_t)((millis() - lastTiltMs) / 1000) : -1;
    net::broadcast(tel, rtcTiltCount, tiltLastS, loraStatus,
                   proto::rssiDbm(rtcRssiSlave), proto::rssiDbm(rtcRssiMaster));
    lastTelemetryMs = millis();
  }

  // Servo-Zyklus aus dem Manuell-Modus (blockiert ca. 1.7 s)
  if (net::takeServoCycleRequest()) {
    slog::out.println("Servo-Zyklus (manuell)");
    hw::servoSequence();
  }

  // Jigging-Zyklus aus dem Manuell-Modus (läuft ca. 38 s, nicht blockierend)
  if (net::takeJigCycleRequest()) {
    slog::out.println("Jigging-Zyklus (manuell)");
    hw::jigStart();
  }

  // Jigging-Stop (jeder Modus)
  if (net::takeJigStopRequest()) {
    hw::jigStop();
  }

  // Jigging-Test von der Seite Jigging-Parameter (jeder Modus, nicht blockierend)
  if (net::takeJigTestRequest()) {
    slog::out.println("Jigging-Zyklus (Test)");
    hw::jigStart(true);
  }

  // Benutzer hat „WLAN aus“ gewählt (laufendes LoRa-Senden erst abschliessen)
  if (net::shutdownRequested() && txIdle()) {
    slog::out.println("WLAN durch Benutzer ausgeschaltet");
    goSleep();
  }

  // Keine Bedienung über Timeout: zurück in den Deep-Sleep
  if (net::idleMs() > (uint32_t)params::get().webInactivityMs && txIdle()) {
    slog::out.printf("Inaktivität, Wartung beendet (letzte Bedienung: %s, Grenze %lu s)\n",
                     net::lastCommand(), (unsigned long)(params::get().webInactivityMs / 1000));
    goSleep();
  }
}
