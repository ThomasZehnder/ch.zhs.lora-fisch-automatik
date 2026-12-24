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

// Onboard-LED: leuchtet, wenn das Programm sie einschaltet oder der Lastausgang EIN ist
void setLed(bool on);      // Anzeige des Programms (Alarm, WLAN-Takt)
void setLedLoad(bool on);  // folgt dem Lastausgang, nur von powertest aufgerufen

void shutdownForSleep();  // Servo aus, LoRa schlafen, LED aus

// Neigungsschalter
bool tiltLow();

// Ankerschutz-Schalter (PIN_ANCHOR): true = Kontakt geschlossen
bool anchorClosed();

// Temperaturen (DS18B20): siehe temps.h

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
void jigStart(bool anyMode = false);  // Jigging-Zyklus (4 Phasen, nicht blockierend); nur Manuell, ausser anyMode (Test)
void jigStop();                     // laufenden Jigging-Zyklus stoppen: Servo sofort ohne Signal, bleibt stehen
// Deep-Sleep-Variante: Phasen 1–3 blockierend, danach Servo ohne Signal.
// stop() wird laufend geprüft (alle 5 ms): true = sofort stoppen, Servo bleibt ohne Signal
// stehen. Ist stop() schon zu Beginn true, entfällt das Jigging. false = gestoppt/entfallen.
bool servoJiggingAwake(bool (*stop)() = nullptr);
bool jigActive();                   // true, solange der Jigging-Zyklus läuft

// LoRa (E220)
void loraNormal();
void loraSleep();
bool loraSend(const void* data, size_t len);  // Bytes senden, true wenn AUX wieder frei (blockierend)
// Bausteine für den nicht blockierenden Ablauf im Wartungsmodus
void loraWake();                               // M0/M1 auf Normalbetrieb, kehrt sofort zurück
bool loraAuxHigh();                            // true, wenn das Modul bereit ist
void loraWrite(const void* data, size_t len);  // Paket in die UART schreiben (ca. 20 ms)

}  // namespace hw
