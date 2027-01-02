#include "hw.h"
#include "slog.h"
#include <driver/rtc_io.h>
#include "config.h"
#include "params.h"

namespace {

Mode currentMode = Mode::Auto;

// Servo-Zustand
bool servoPowered = false;
int servoCurrent = -1;        // zuletzt geschriebener Winkel
int servoPending = -1;        // noch nicht angewendeter Winkel
uint32_t servoPowerOnAt = 0;  // Zeitpunkt des Einschaltens (für Vorlauf)
uint32_t servoOffAt = 0;
bool servoOffScheduled = false;

// Onboard-LED: zwei Quellen aus verschiedenen Tasks, daher gemeinsam geschützt
portMUX_TYPE ledMux = portMUX_INITIALIZER_UNLOCKED;
bool ledProgram = false;
bool ledLoad = false;

void writeLed() {
  digitalWrite(PIN_LED, (ledProgram || ledLoad) ? LOW : HIGH);  // Active LOW
}

void servoWriteAngle(int angle) {
  const Params& P = params::get();
  int us = P.pulseMinUs + (angle - SERVO_MIN) * (P.pulseMaxUs - P.pulseMinUs) /
                              (SERVO_MAX - SERVO_MIN);
  // 50 Hz, 16 Bit: Periodendauer 20000 us
  uint32_t duty = (uint32_t)us * 65535UL / 20000UL;
  ledcWrite(SERVO_LEDC_CH, duty);
  servoCurrent = angle;
}

// Servo ist dauerhaft am 5-V-Netz. "Aktiv" bedeutet: PWM-Signal liegt an.
void servoPowerOn() {
  if (servoPowered) return;
  servoPowered = true;
  servoPowerOnAt = millis();
}

void servoPowerOff() {
  ledcWrite(SERVO_LEDC_CH, 0);  // PWM-Signal aus, Servo ohne Signal
  servoPowered = false;
  // servoCurrent bleibt: letzter Winkel bleibt bekannt, auch ohne Signal
  servoPending = -1;
  servoOffScheduled = false;
}

// Jigging-Zyklus als Zustandsmaschine (nicht blockierend, läuft in servoUpdate)
enum class JigPhase : uint8_t { Idle, Settle, Up, Drop, Tremble };
JigPhase jigPhase = JigPhase::Idle;
uint32_t jigPhaseStart = 0;
uint32_t jigLastToggle = 0;
bool jigToggle = false;
uint32_t trembleCount = 0;  // Winkeländerungen in der Zittern-Phase (für die Konsole)
// Rampe: Phase-1-Rampe ist höchstens so lang wie Phase 1
uint32_t upRampMs(const Params& P) {
  return (uint32_t)min(P.jigUpRampMs, P.jigUpMs);
}

// Winkel einer linearen Rampe von "from" nach "to" über durMs. Die verstrichene Zeit
// wird auf den Rampen-Takt abgerundet: Der Winkel ändert sich nur alle stepMs.
int rampAngle(int from, int to, uint32_t el, uint32_t durMs, uint32_t stepMs) {
  if (durMs == 0 || el >= durMs) return to;
  el -= el % stepMs;
  return from + (to - from) * (int32_t)el / (int32_t)durMs;
}

// Abbruchbedingung des blockierenden Jiggings (Timer-Pfad), nullptr = keine
bool (*jigStopFn)() = nullptr;

bool jigStopRequested() {
  return jigStopFn && jigStopFn();
}

// Warten, dabei die Abbruchbedingung alle 5 ms prüfen. false = abgebrochen.
bool waitOrStop(uint32_t ms) {
  const uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    if (jigStopRequested()) return false;
    const uint32_t rest = ms - (millis() - t0);
    delay(rest < 5 ? rest : 5);
  }
  return !jigStopRequested();
}

// Rampe blockierend fahren (Timer-Pfad). false = abgebrochen.
bool rampBlocking(int from, int to, uint32_t durMs, uint32_t stepMs) {
  for (uint32_t el = 0;; el += stepMs) {
    servoWriteAngle(rampAngle(from, to, el, durMs, stepMs));
    if (el >= durMs) return true;
    if (!waitOrStop(min(stepMs, durMs - el))) return false;
  }
}

bool jigActive() {
  return jigPhase != JigPhase::Idle;
}

void jigSetPhase(JigPhase p) {
  jigPhase = p;
  jigPhaseStart = millis();
  jigLastToggle = millis();
  const Params& P = params::get();
  switch (p) {
    case JigPhase::Settle:  slog::out.println("Jigging: Start (Vorlauf)"); break;
    case JigPhase::Up:      slog::out.printf("Jigging Phase 1: Sprung auf %d° (Rampe %lu ms, gesamt %ld ms, Takt %ld ms)\n",
                                          (int)P.jigAngleUp, (unsigned long)upRampMs(P), (long)P.jigUpMs, (long)P.jigRampStepMs); break;
    case JigPhase::Drop:    slog::out.printf("Jigging Phase 2: Absinken auf %d° (Rampe %ld ms)\n", SERVO_MIN, (long)P.jigDropMs); break;
    case JigPhase::Tremble: trembleCount = 0; slog::out.printf("Jigging Phase 3: Zittern 0-%d° (%ld ms)\n", (int)P.jigTrembleDeg, (long)P.jigTrembleMs); break;
    case JigPhase::Idle:    break;
  }
}

void jigStep() {
  const Params& P = params::get();
  uint32_t el = millis() - jigPhaseStart;
  switch (jigPhase) {
    case JigPhase::Settle:
      if (el >= SERVO_SETTLE_MS) {
        servoWriteAngle(SERVO_MIN);
        jigSetPhase(JigPhase::Up);      // Phase 1: Rampe nach oben, danach oben halten
      }
      break;
    case JigPhase::Up: {
      if (el >= (uint32_t)P.jigUpMs) {
        servoWriteAngle(P.jigAngleUp);
        jigSetPhase(JigPhase::Drop);    // Phase 2: Rampe von oben auf 0°
        break;
      }
      int a = rampAngle(SERVO_MIN, P.jigAngleUp, el, upRampMs(P), P.jigRampStepMs);
      if (a != servoCurrent) servoWriteAngle(a);
      break;
    }
    case JigPhase::Drop: {
      if (el >= (uint32_t)P.jigDropMs) {
        jigToggle = false;
        servoWriteAngle(SERVO_MIN);
        jigSetPhase(JigPhase::Tremble);
        break;
      }
      int a = rampAngle(P.jigAngleUp, SERVO_MIN, el, P.jigDropMs, P.jigRampStepMs);
      if (a != servoCurrent) servoWriteAngle(a);
      break;
    }
    case JigPhase::Tremble:
      if (el >= (uint32_t)P.jigTrembleMs) {    // Phase 3 beendet: Phase 4 sofort, Servo ohne Signal
        servoWriteAngle(SERVO_MIN);
        slog::out.printf("Zittern beendet: %lu Winkeländerungen\n", (unsigned long)trembleCount);
        slog::out.println("Jigging Phase 4: Servo ohne Signal");
        jigPhase = JigPhase::Idle;
        servoPowerOff();
        slog::out.println("Jigging: Zyklus beendet");
      } else if (millis() - jigLastToggle >= (uint32_t)P.jigTrembleStepMs) {
        jigToggle = !jigToggle;
        servoWriteAngle(jigToggle ? P.jigTrembleDeg : SERVO_MIN);
        ++trembleCount;
        slog::out.printf("Zittern #%lu: %d°\n", (unsigned long)trembleCount, servoCurrent);
        jigLastToggle = millis();
      }
      break;
    case JigPhase::Idle:
    default:
      break;
  }
}

void jigAbort() {
  if (jigActive()) {
    slog::out.println("Jigging: abgebrochen");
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

void setLed(bool on) {
  portENTER_CRITICAL(&ledMux);
  ledProgram = on;
  writeLed();
  portEXIT_CRITICAL(&ledMux);
}

void setLedLoad(bool on) {
  portENTER_CRITICAL(&ledMux);
  ledLoad = on;
  writeLed();
  portEXIT_CRITICAL(&ledMux);
}

void initPins() {
  pinMode(PIN_LED, OUTPUT);
  setLed(false);  // leuchtet weiter, falls der Lastpuls schon läuft

  pinMode(PIN_TILT, INPUT_PULLUP);
  // Pull-Up auch im Deep-Sleep halten (RTC-GPIO)
  rtc_gpio_pullup_en((gpio_num_t)PIN_TILT);
  rtc_gpio_pulldown_dis((gpio_num_t)PIN_TILT);

  pinMode(PIN_ANCHOR, INPUT_PULLUP);  // kein RTC-Pin: wird nur im Wachzustand gelesen

  // Arduino-ESP32 2.x API: Kanal konfigurieren, dann Pin zuweisen
  ledcSetup(SERVO_LEDC_CH, 50, 16);
  ledcAttachPin(PIN_SERVO_PWM, SERVO_LEDC_CH);
  ledcWrite(SERVO_LEDC_CH, 0);

  pinMode(PIN_LORA_M0, OUTPUT);
  pinMode(PIN_LORA_M1, OUTPUT);
  pinMode(PIN_LORA_AUX, INPUT);
  loraSleep();

  // PIN_LOAD_PULSE gehört powertest (powertest::startCycle), hier nicht anfassen:
  // beim Timer-Aufwachen läuft der Lastpuls bereits.

  analogReadResolution(12);
}

void shutdownForSleep() {
  servoPowerOff();
  setLed(false);
  loraSleep();
}

bool tiltLow() {
  return digitalRead(PIN_TILT) == LOW;
}

bool anchorClosed() {
  return digitalRead(PIN_ANCHOR) == LOW;
}

Mode mode() {
  return currentMode;
}

void setMode(Mode m) {
  currentMode = m;
  if (m == Mode::Auto) {
    // Moduswechsel zu Auto: laufenden Jigging-Zyklus abbrechen, Servo nach 3 s ohne Signal
    jigAbort();
    servoScheduleOff(SERVO_OFF_DELAY_MS);
  }
}

int servoAngle() {
  return servoCurrent;
}

bool servoPoweredNow() {
  return servoPowered;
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

void jigStart(bool anyMode) {
  if ((!anyMode && currentMode != Mode::Manual) || jigActive()) return;
  servoPending = -1;
  servoOffScheduled = false;
  servoPowerOn();
  jigSetPhase(JigPhase::Settle);
}

void jigStop() {
  if (!::jigActive()) return;
  slog::out.println("Jigging: gestoppt, Servo bleibt stehen (ohne Signal)");
  jigPhase = JigPhase::Idle;
  // PWM sofort aus: Das Servo bleibt an der Position, an der es gerade ist
  servoPowerOff();
}

bool servoJiggingAwake(bool (*stop)()) {
  const Params& P = params::get();
  jigStopFn = stop;
  if (jigStopRequested()) {
    jigStopFn = nullptr;
    slog::out.println("Jigging (Timer): entfällt, Neigung");
    return false;
  }
  slog::out.println("Jigging (Timer): Start");
  servoPowerOn();

  bool ok = waitOrStop(SERVO_SETTLE_MS);

  uint32_t rampUp = upRampMs(P);
  if (ok) {
    slog::out.printf("Jigging Phase 1: Sprung auf %d° (Rampe %lu ms, gesamt %ld ms, Takt %ld ms)\n",
                  (int)P.jigAngleUp, (unsigned long)rampUp, (long)P.jigUpMs, (long)P.jigRampStepMs);
    ok = rampBlocking(SERVO_MIN, P.jigAngleUp, rampUp, P.jigRampStepMs) &&
         waitOrStop((uint32_t)P.jigUpMs - rampUp);  // oben halten
  }

  if (ok) {
    slog::out.printf("Jigging Phase 2: Absinken auf %d° (Rampe %ld ms)\n", SERVO_MIN, (long)P.jigDropMs);
    ok = rampBlocking(P.jigAngleUp, SERVO_MIN, P.jigDropMs, P.jigRampStepMs);
  }

  if (ok) {
    slog::out.printf("Jigging Phase 3: Zittern 0-%d° (%ld ms)\n", (int)P.jigTrembleDeg, (long)P.jigTrembleMs);
    uint32_t t0 = millis();
    bool up = false;
    uint32_t changes = 0;
    while (ok && millis() - t0 < (uint32_t)P.jigTrembleMs) {
      up = !up;
      servoWriteAngle(up ? P.jigTrembleDeg : SERVO_MIN);
      ++changes;
      slog::out.printf("Zittern #%lu: %d°\n", (unsigned long)changes, servoCurrent);
      ok = waitOrStop(P.jigTrembleStepMs);
    }
    slog::out.printf("Zittern beendet: %lu Winkeländerungen\n", (unsigned long)changes);
  }
  jigStopFn = nullptr;

  if (!ok) {
    // Neigung: PWM sofort aus, das Servo bleibt an der Position, an der es gerade ist
    slog::out.println("Jigging (Timer): gestoppt wegen Neigung, Servo bleibt stehen (ohne Signal)");
    servoPowerOff();
    return false;
  }
  servoWriteAngle(SERVO_MIN);

  slog::out.println("Jigging Phase 4: Servo ohne Signal. (Im Hintergrund läuft der Lastpulstakt.)");
  servoPowerOff();
  return true;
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

void loraWake() {
  digitalWrite(PIN_LORA_M0, LOW);
  digitalWrite(PIN_LORA_M1, LOW);
}

bool loraAuxHigh() {
  return digitalRead(PIN_LORA_AUX) == HIGH;
}

void loraWrite(const void* data, size_t len) {
  Serial2.write((const uint8_t*)data, len);
  Serial2.flush();  // ca. 20 ms bei 9600 Baud
}

void loraSleep() {
  digitalWrite(PIN_LORA_M0, HIGH);
  digitalWrite(PIN_LORA_M1, HIGH);
}

bool loraSend(const void* data, size_t len) {
  if (!waitAux(LORA_AUX_TIMEOUT)) return false;
  Serial2.write((const uint8_t*)data, len);
  Serial2.flush();
  delay(5);  // AUX geht während der Übertragung LOW
  return waitAux(LORA_TX_TIMEOUT);
}

}  // namespace hw
