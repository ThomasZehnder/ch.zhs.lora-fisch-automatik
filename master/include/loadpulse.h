#pragma once
// Lastpuls für die Powerbank am Master (GPIO 4, BC337). Nicht blockierend.
// Die blaue Onboard-LED folgt dem Lastausgang und dient als Lebenszeichen.
//
// Dauer und Intervall: Standard aus config.h, im Webfrontend (lastpuls.html) einstellbar,
// gespeichert im NVS (Namespace "loadpulse"). Bleibt damit auch nach uploadfs erhalten.
#include <Arduino.h>
#include <ArduinoJson.h>

namespace loadpulse {

// Einmal in setup(): Pins einrichten (Last und LED aus), gespeicherte Werte laden
void begin();

// In loop() aufrufen
void loop(uint32_t nowMs);

// Einstellungen und Zustand als JSON für die Seite lastpuls.html ({"type":"load",...})
String infoJson();

// Werte aus dem Frontend übernehmen und speichern: {"duration_ms":…,"interval_ms":…}.
// Liefert false bei ungültiger Eingabe oder wenn das Speichern scheitert.
bool configure(JsonObjectConst o);

// Standardwerte aus config.h übernehmen und speichern
bool reset();

}  // namespace loadpulse
