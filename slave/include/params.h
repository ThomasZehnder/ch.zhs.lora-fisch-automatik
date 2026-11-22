#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Einstellbare Parameter. Gespeichert als /params.json auf LittleFS.
// Fehlt die Datei oder ist sie fehlerhaft, gelten die Standardwerte aus config.h.
struct Params {
  int32_t jigAngleUp;        // Winkel Phase 1 (Sprung nach oben), Grad
  int32_t jigUpMs;           // Dauer Phase 1, ms
  int32_t jigUpRampMs;       // Rampe Phase 1 (0° bis Sprung-Winkel), ms
  int32_t jigDropMs;         // Dauer Phase 2 (Absinken, Rampe bis 0°), ms
  int32_t jigRampStepMs;     // Rampen-Takt Phase 1 und 2, ms
  int32_t jigTrembleMs;      // Dauer Phase 3 (Zittern), ms
  int32_t jigTrembleDeg;     // Zitter-Winkel, Grad
  int32_t jigTrembleStepMs;  // Wechsel beim Zittern, ms
  int32_t webInactivityMs;   // Inaktivität bis Deep-Sleep, ms
  int32_t tiltDebounceMs;    // Entprellzeit Neigungsschalter (Wartung), ms
  int32_t pulseMinUs;        // PWM-Puls bei 0 Grad, us
  int32_t pulseMaxUs;        // PWM-Puls bei 180 Grad, us
};

namespace params {

// LittleFS mounten und /params.json laden. Vor allen anderen Modulen aufrufen.
void begin();

// Aktuelle Werte
const Params& get();

// Werte aus JSON-Objekt übernehmen (unbekannte Schlüssel werden ignoriert,
// Werte auf den erlaubten Bereich begrenzt) und speichern. false bei Schreibfehler.
bool update(JsonObjectConst values);

// Standardwerte setzen und speichern. false bei Schreibfehler.
bool resetDefaults();

// Alle Werte als JSON, z. B. {"type":"params","values":{...},"saved":true}
String toJson(bool saved);

}  // namespace params
