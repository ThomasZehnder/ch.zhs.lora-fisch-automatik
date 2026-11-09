#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Einstellbare Parameter. Gespeichert als /params.json auf LittleFS.
// Fehlt die Datei oder ist sie fehlerhaft, gelten die Standardwerte aus config.h.
struct Params {
  int32_t jigAngleUp;        // Winkel Phase 1 (Sprung nach oben), Grad
  int32_t jigUpMs;           // Dauer Phase 1, ms
  int32_t jigDropMs;         // Dauer Phase 2 (Absinken), ms
  int32_t jigTrembleMs;      // Dauer Phase 3 (Zittern), ms
  int32_t jigTrembleDeg;     // Zitter-Winkel, Grad
  int32_t jigTrembleStepMs;  // Wechsel beim Zittern, ms
  int32_t hubDeg;            // Ruhe-Hub, Grad
  int32_t hubIntervalMs;     // Abstand der Ruhe-Hübe, ms
  int32_t webInactivityMs;   // Inaktivität bis Deep-Sleep, ms
  int32_t tiltDebounceMs;    // Entprellzeit Neigungsschalter (Wartung), ms
  int32_t pulseMinUs;        // PWM-Puls bei 0 Grad, us
  int32_t pulseMaxUs;        // PWM-Puls bei 180 Grad, us
  int32_t loadPulseMs;       // Dauer des Lastpulses für die Powerbank, ms
};

namespace params {

// LittleFS mounten und /params.json laden. Vor allen anderen Modulen aufrufen.
void begin();

// Aktuelle Werte
const Params& get();

// Anzahl Ruhe-Hübe pro Jigging-Zyklus (aus Pause und Hub-Intervall)
uint8_t hubCount();

// Werte aus JSON-Objekt übernehmen (unbekannte Schlüssel werden ignoriert,
// Werte auf den erlaubten Bereich begrenzt) und speichern. false bei Schreibfehler.
bool update(JsonObjectConst values);

// Standardwerte setzen und speichern. false bei Schreibfehler.
bool resetDefaults();

// Alle Werte als JSON, z. B. {"type":"params","values":{...},"saved":true}
String toJson(bool saved);

}  // namespace params
