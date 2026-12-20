#pragma once
// Zwei DS18B20-Eingänge am Slave (Luft, Wasser) am 1-Wire-Bus an PIN_ONEWIRE.
//
// Zuordnung je Eingang:
//   - Standard aus shared/devices.json (slaves[].ds_air / ds_water)
//   - auf der Seite temps.html überschreibbar, gespeichert als /temps.json auf LittleFS
// Adresse leer bzw. "auto" = nächster freier Sensor in Busreihenfolge.
// Die Namen gelten nur auf dem Slave (Webfrontend, Log), per LoRa gehen nur die Werte.
// Der Master führt eigene Namen (Seite Slaves), mit denselben Standardnamen aus devices.json.
#include <Arduino.h>
#include <ArduinoJson.h>
#include "hw.h"

namespace temps {

constexpr uint8_t COUNT = 2;  // 0 = Luft, 1 = Wasser

// Einmal in setup() nach params::begin() (LittleFS gemountet):
// Einstellungen laden, Bus absuchen, Zuordnung ins Log schreiben.
// defAir / defWater: Adressen aus devices.json, nullptr oder Null = Busreihenfolge.
// nameAir / nameWater: Standardnamen aus devices.json, nullptr oder leer = "Lufttemperatur" / "Wassertemperatur".
void begin(const uint8_t* defAir, const uint8_t* defWater, const char* nameAir, const char* nameWater);

// Temperaturen blockierend (Wandlung ca. 750 ms), für die Deep-Sleep-Abläufe
void readBlocking(Telemetry& t);
// Nicht blockierend, für den Wartungsmodus: Bus neu absuchen und Wandlung anstossen
void start();
// true, sobald die Werte der laufenden Wandlung abgeholt sind
bool poll(Telemetry& t);

// Wirksamer Anzeigename des Eingangs
const char* name(uint8_t index);

// Einstellungen und gefundene Sensoren als JSON für temps.html ({"type":"temps",...})
String infoJson();

// Einstellungen aus dem Frontend übernehmen und in /temps.json speichern.
// inputs: [{"name":"…","ds":"default"|"auto"|"<16 Hex>"}, …]; leerer Name = Standard.
// Liefert false bei ungültiger Eingabe oder wenn das Speichern scheitert.
bool configure(JsonArrayConst inputs);

}  // namespace temps
