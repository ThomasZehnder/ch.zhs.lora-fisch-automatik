#include "hw.h"
#include <driver/rtc_io.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "config.h"

namespace {

OneWire oneWire(PIN_ONEWIRE);
DallasTemperature sensors(&oneWire);

Mode currentMode = Mode::Auto;

// Servo-Zustand
bool servoPowered = false;
int servoCurrent = -1;        // zuletzt geschriebener Winkel
int servoPending = -1;        // noch nicht angewendeter Winkel
uint32_t servoPowerOnAt = 0;  // Zeitpunkt des Einschaltens (für Vorlauf)
uint32_t servoOffAt = 0;
bool servoOffScheduled = false;

bool addrSet(const uint8_t* a) {
  for (int i = 0; i < 8; i++) {
    if (a[i] != 0) return true;
  }
  return false;
}

void servoWriteAngle(int angle) {
  int us = SERVO_PULSE_MIN_US + (angle - SERVO_MIN) * (SERVO_PULSE_MAX_US - SERVO_PULSE_MIN_US) /
                                   (SERVO_MAX - SERVO_MIN);
  // 50 Hz, 16 Bit: Periodendauer 20000 us
  uint32_t duty = (uint32_t)us * 65535UL / 20000UL;
  ledcWrite(SERVO_LEDC_CH, duty);
  servoCurrent = angle;
}

void servoPowerOn() {
  if (servoPowered) return;
  digitalWrite(PIN_SERVO_POWER, SERVO_POWER_ON);
  servoPowered = true;
  servoPowerOnAt = millis();
}

void servoPowerOff() {
  ledcWrite(SERVO_LEDC_CH, 0);  // Signal aus, bevor Strom wegfällt
  digitalWrite(PIN_SERVO_POWER, !SERVO_POWER_ON);
  servoPowered = false;
  servoCurrent = -1;
  servoPending = -1;
  servoOffScheduled = false;
}

// Jigging-Zyklus als Zustandsmaschine (nicht blockierend, läuft in servoUpdate)
enum class JigPhase : uint8_t { Idle, Settle, Up, Drop, Tremble, Pause };
JigPhase jigPhase = JigPhase::Idle;
uint32_t jigPhaseStart = 0;
uint32_t jigLastToggle = 0;
bool jigToggle = false;

bool jigActive() {
  return jigPhase != JigPhase::Idle;
}

void jigSetPhase(JigPhase p) {
  jigPhase = p;
  jigPhaseStart = millis();
  jigLastToggle = millis();
  switch (p) {
    case JigPhase::Settle:  Serial.println("Jigging: Start (Vorlauf)"); break;
    case JigPhase::Up:      Serial.printf("Jigging Phase 1: Sprung auf %d° (%lu ms)\n", JIG_ANGLE_UP, (unsigned long)JIG_UP_MS); break;
    case JigPhase::Drop:    Serial.printf("Jigging Phase 2: Absinken auf %d° (%lu ms)\n", SERVO_MIN, (unsigned long)JIG_DROP_MS); break;
    case JigPhase::Tremble: Serial.printf("Jigging Phase 3: Zittern 0-%d° (%lu ms)\n", JIG_TREMBLE_DEG, (unsigned long)JIG_TREMBLE_MS); break;
    case JigPhase::Pause:   Serial.printf("Jigging Phase 4: Todes-Pause (%lu ms)\n", (unsigned long)JIG_PAUSE_MS); break;
    case JigPhase::Idle:    break;
  }
}

void jigStep() {
  uint32_t el = millis() - jigPhaseStart;
  switch (jigPhase) {
    case JigPhase::Settle:
      if (el >= SERVO_SETTLE_MS) {
        servoWriteAngle(SERVO_MIN);
        servoWriteAngle(JIG_ANGLE_UP);  // Phase 1: sehr schnell nach oben
        jigSetPhase(JigPhase::Up);
      }
      break;
    case JigPhase::Up:
      if (el >= JIG_UP_MS) {
        servoWriteAngle(SERVO_MIN);     // Phase 2: zurück auf 0°
        jigSetPhase(JigPhase::Drop);
      }
      break;
    case JigPhase::Drop:
      if (el >= JIG_DROP_MS) {
        jigToggle = false;
        servoWriteAngle(SERVO_MIN);
        jigSetPhase(JigPhase::Tremble);
      }
      break;
    case JigPhase::Tremble:
      if (el >= JIG_TREMBLE_MS) {    // Phase 3 beendet, Ruhe beginnt
        servoWriteAngle(SERVO_MIN);
        jigSetPhase(JigPhase::Pause);
      } else if (millis() - jigLastToggle >= JIG_TREMBLE_STEP_MS) {
        jigToggle = !jigToggle;
        servoWriteAngle(jigToggle ? JIG_TREMBLE_DEG : SERVO_MIN);
        jigLastToggle = millis();
      }
      break;
    case JigPhase::Pause:
      if (el >= JIG_PAUSE_MS) {      // Phase 4: Zyklus fertig
        Serial.println("Jigging: Zyklus beendet");
        jigPhase = JigPhase::Idle;
        servoPowerOff();
      }
      break;
    case JigPhase::Idle:
    default:
      break;
  }
}

void jigAbort() {
  if (jigActive()) {
    Serial.println("Jigging: abgebrochen");
    jigPhase = JigPhase::Idle;
    servoOffAt = millis() + SERVO_OFF_DELAY_MS;
    servoOffScheduled = true;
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

}  // namespace

namespace hw {

void initPins() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);  // LED aus (Active LOW)

  pinMode(PIN_TILT, INPUT_PULLUP);
  // Pull-Up auch im Deep-Sleep halten (RTC-GPIO)
  rtc_gpio_pullup_en((gpio_num_t)PIN_TILT);
  rtc_gpio_pulldown_dis((gpio_num_t)PIN_TILT);

  pinMode(PIN_SERVO_POWER, OUTPUT);
  digitalWrite(PIN_SERVO_POWER, !SERVO_POWER_ON);  // Servo stromlos
  // Arduino-ESP32 2.x API: Kanal konfigurieren, dann Pin zuweisen
  ledcSetup(SERVO_LEDC_CH, 50, 16);
  ledcAttachPin(PIN_SERVO_PWM, SERVO_LEDC_CH);
  ledcWrite(SERVO_LEDC_CH, 0);

  pinMode(PIN_LORA_M0, OUTPUT);
  pinMode(PIN_LORA_M1, OUTPUT);
  pinMode(PIN_LORA_AUX, INPUT);
  loraSleep();

  analogReadResolution(12);
}

void initSensors() {
  sensors.begin();
  sensors.setWaitForConversion(true);
  Serial.printf("DS18B20 am Bus gefunden: %u\n", sensors.getDeviceCount());
  for (uint8_t i = 0; i < sensors.getDeviceCount(); i++) {
    uint8_t addr[8];
    if (sensors.getAddress(addr, i)) {
      Serial.printf("  Index %u: ", i);
      for (int b = 0; b < 8; b++) Serial.printf("%02X", addr[b]);
      Serial.println();
    }
  }
  if (!addrSet(DS_ADDR_AIR) || !addrSet(DS_ADDR_WATER)) {
    Serial.println("Hinweis: DS18B20-Adressen nicht konfiguriert, Auswahl über Busreihenfolge.");
  }
}

void shutdownForSleep() {
  servoPowerOff();
  digitalWrite(PIN_LED, HIGH);
  loraSleep();
}

bool tiltLow() {
  return digitalRead(PIN_TILT) == LOW;
}

void readTelemetry(Telemetry& t) {
  // Batterie: 8 Messungen mitteln, Teiler 1:2
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_BATT);
  t.vbat = (sum / 8.0f) / 1000.0f * 2.0f;

  sensors.requestTemperatures();
  int count = sensors.getDeviceCount();

  float air = NAN;
  float water = NAN;
  if (addrSet(DS_ADDR_AIR)) {
    air = sensors.getTempC(DS_ADDR_AIR);
  } else if (count > 0) {
    air = sensors.getTempCByIndex(0);
  }
  if (addrSet(DS_ADDR_WATER)) {
    water = sensors.getTempC(DS_ADDR_WATER);
  } else if (count > 1) {
    water = sensors.getTempCByIndex(1);
  }
  t.tempAir = (air == DEVICE_DISCONNECTED_C) ? NAN : air;
  t.tempWater = (water == DEVICE_DISCONNECTED_C) ? NAN : water;
}

Mode mode() {
  return currentMode;
}

void setMode(Mode m) {
  currentMode = m;
  if (m == Mode::Auto) {
    // Moduswechsel zu Auto: laufenden Jigging-Zyklus abbrechen, Servo nach 3 s stromlos
    jigAbort();
    servoScheduleOff(SERVO_OFF_DELAY_MS);
  }
}

int servoAngle() {
  return servoPowered ? servoCurrent : -1;
}

void servoRequest(int angle) {
  if (currentMode != Mode::Manual) return;
  if (jigActive()) return;  // während Jigging keine Slider-Befehle
  if (angle < SERVO_MIN) angle = SERVO_MIN;
  if (angle > SERVO_MAX) angle = SERVO_MAX;
  servoOffScheduled = false;
  servoPowerOn();
  servoPending = angle;
}

void servoScheduleOff(uint32_t ms) {
  servoOffAt = millis() + ms;
  servoOffScheduled = true;
}

void servoUpdate() {
  if (jigActive()) {
    jigStep();
    return;
  }
  if (servoOffScheduled && (int32_t)(millis() - servoOffAt) >= 0) {
    servoPowerOff();
    return;
  }
  if (servoPowered && servoPending >= 0 && millis() - servoPowerOnAt >= SERVO_SETTLE_MS) {
    servoWriteAngle(servoPending);
    servoPending = -1;
  }
}

bool jigActive() {
  return ::jigActive();
}

void jigStart() {
  if (currentMode != Mode::Manual || jigActive()) return;
  servoPending = -1;
  servoOffScheduled = false;
  servoPowerOn();
  jigSetPhase(JigPhase::Settle);
}

void servoJiggingAwake() {
  Serial.println("Jigging (Timer): Start");
  servoPowerOn();
  delay(SERVO_SETTLE_MS);

  Serial.printf("Jigging Phase 1: Sprung auf %d° (%lu ms)\n", JIG_ANGLE_UP, (unsigned long)JIG_UP_MS);
  servoWriteAngle(JIG_ANGLE_UP);
  delay(JIG_UP_MS);

  Serial.printf("Jigging Phase 2: Absinken auf %d° (%lu ms)\n", SERVO_MIN, (unsigned long)JIG_DROP_MS);
  servoWriteAngle(SERVO_MIN);
  delay(JIG_DROP_MS);

  Serial.printf("Jigging Phase 3: Zittern 0-%d° (%lu ms)\n", JIG_TREMBLE_DEG, (unsigned long)JIG_TREMBLE_MS);
  uint32_t t0 = millis();
  bool up = false;
  while (millis() - t0 < JIG_TREMBLE_MS) {
    up = !up;
    servoWriteAngle(up ? JIG_TREMBLE_DEG : SERVO_MIN);
    delay(JIG_TREMBLE_STEP_MS);
  }
  servoWriteAngle(SERVO_MIN);

  Serial.printf("Jigging Phase 4: Ruhe im Deep-Sleep (%lu ms), Servo stromlos\n", (unsigned long)JIG_PAUSE_MS);
  servoPowerOff();
}

void servoSequence() {
  servoPowerOn();
  delay(SERVO_SETTLE_MS);
  servoWriteAngle(0);
  delay(SERVO_STEP_MS);
  servoWriteAngle(90);
  delay(SERVO_STEP_MS);
  servoWriteAngle(0);
  delay(SERVO_STEP_MS);
  servoPowerOff();
}

void loraNormal() {
  digitalWrite(PIN_LORA_M0, LOW);
  digitalWrite(PIN_LORA_M1, LOW);
  waitAux(LORA_AUX_TIMEOUT);
  delay(5);
}

void loraSleep() {
  digitalWrite(PIN_LORA_M0, HIGH);
  digitalWrite(PIN_LORA_M1, HIGH);
}

bool loraSend(const char* msg) {
  if (!waitAux(LORA_AUX_TIMEOUT)) return false;
  Serial2.print(msg);
  Serial2.flush();
  delay(5);  // AUX geht während der Übertragung LOW
  return waitAux(LORA_TX_TIMEOUT);
}

}  // namespace hw
