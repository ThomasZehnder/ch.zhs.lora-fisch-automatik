#pragma once
#include <Arduino.h>
#include <math.h>

enum class Mode : uint8_t { Auto, Manual };

struct Telemetry {
  float tempAir = NAN;
  float tempWater = NAN;
};

// Hardware-Zugriff: Sensoren, Servo (PWM), LoRa
namespace hw {

void initPins();
void loadPulse();                   // Lastpuls für die Powerbank: PIN_LOAD_PULSE für load_pulse_ms HIGH (blockierend)
void initSensors();
void shutdownForSleep();  // Servo aus, LoRa schlafen, LED aus

// Neigungsschalter
bool tiltLow();

// Temperaturen (DS18B20-Wandlung blockiert ca. 750 ms)
void readTelemetry(Telemetry& t);

// Modus (Auto = Servo gesperrt, Manuell = Slider aktiv)
Mode mode();
void setMode(Mode m);

// Servo
int  servoAngle();                  // letzter Winkel, -1 solange noch keiner gefahren wurde
bool servoPoweredNow();             // true, solange das PWM-Signal anliegt
void servoRequest(int angle);       // nur im Manuell-Modus wirksam
void servoScheduleOff(uint32_t ms); // PWM-Signal aus nach ms
void servoUpdate();                 // in loop() aufrufen
void servoSequence();               // Auto-Sequenz 0 -> 90 -> 0 (blockierend)
void jigStart();                    // Jigging-Zyklus (4 Phasen, nicht blockierend, nur Manuell)
void servoJiggingAwake();           // Deep-Sleep-Variante: Phasen 1–3 blockierend, danach Servo ohne Signal
void servoHub();                    // Ruhe-Phase: kurzer Hub um JIG_HUB_DEG und zurück
bool jigActive();                   // true, solange der Jigging-Zyklus läuft

// LoRa (E220)
void loraNormal();
void loraSleep();
bool loraSend(const void* data, size_t len);  // Bytes senden, true wenn AUX wieder frei

}  // namespace hw
