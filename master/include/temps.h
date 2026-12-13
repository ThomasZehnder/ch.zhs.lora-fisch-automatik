#pragma once
// Zwei DS18B20-Eingänge am Master (1-Wire-Bus an PIN_ONEWIRE), nicht blockierend gelesen.
//
// Zuordnung je Eingang:
//   - Standard aus shared/devices.json (master.temps[i]: name, ds)
//   - im Webfrontend überschreibbar, gespeichert im NVS (Namespace "temps")
// Adresse leer bzw. "auto" = nächster freier Sensor in Busreihenfolge.
#include <Arduino.h>
#include <ArduinoJson.h>
#include "../../shared/devices.h"

namespace temps {

constexpr uint8_t COUNT = devices::MASTER_TEMPS;

// Einmal in setup(): Einstellungen laden, Bus starten, Zuordnung ins Log schreiben
void begin();

// In loop() aufrufen: sucht alle TEMP_INTERVAL_MS den Bus ab, startet eine Wandlung und holt das Ergebnis ab
void loop(uint32_t nowMs);

// Letzter Messwert in °C, NAN = kein Sensor oder Lesefehler. index 0 oder 1.
float get(uint8_t index);

// Wirksamer Anzeigename des Eingangs
const char* name(uint8_t index);

// Einstellungen und gefundene Sensoren als JSON für die Seite temps.html ({"type":"temps",...})
String infoJson();

// Einstellungen aus dem Frontend übernehmen und im NVS speichern.
// inputs: [{"name":"…","ds":"default"|"auto"|"<16 Hex>"}, …]; leerer Name = Standard.
// Liefert false bei ungültiger Eingabe oder wenn das Speichern scheitert.
bool configure(JsonArrayConst inputs);

}  // namespace temps
