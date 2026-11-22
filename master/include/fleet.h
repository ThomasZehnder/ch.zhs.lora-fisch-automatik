#pragma once
// Zustand aller Slaves und offene Alarme des Masters.
#include <Arduino.h>
#include <ArduinoJson.h>
#include "../../shared/protocol.h"

namespace fleet {

// Einmal beim Start: Slaves aus devices.json übernehmen, eigene Namen von LittleFS laden
void begin();

// Anzeigenamen setzen und auf LittleFS speichern. values: {"1":"Teich Nord",...}
// Leerer Name = Standard aus devices.json. Liefert false, wenn das Speichern scheitert.
bool setNames(JsonObjectConst values);

// Verarbeitet ein gültiges Paket. rssi = RSSI-Rohwert, mit dem der Master es empfangen hat.
// Liefert true, wenn der Master eine Quittung senden soll (jedes Paket eines bekannten Slaves).
bool onPacket(const proto::Packet& p, uint8_t rssi, uint32_t nowMs);

// Offline-Erkennung und Alarm-Übergänge, regelmässig aufrufen
void tick(uint32_t nowMs);

// true, solange mindestens ein Alarm offen (nicht quittiert) ist
bool alarmOpen();

// Alle offenen Alarme quittieren
void ackAll();

// Zustand als JSON für das Frontend. clients = verbundene WebSocket-Clients (Masterstatus)
String stateJson(uint32_t nowMs, uint32_t clients);

}  // namespace fleet
