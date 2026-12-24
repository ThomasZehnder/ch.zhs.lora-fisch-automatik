#pragma once
// Zustand aller Slaves und offene Alarme des Masters.
#include <Arduino.h>
#include <ArduinoJson.h>
#include "../../shared/protocol.h"

namespace fleet {

// Einmal beim Start: Slaves aus devices.json übernehmen, eigene Namen aus dem NVS laden
void begin();

// Anzeigenamen setzen und im NVS speichern.
// values: {"1":{"name":"Teich Nord","air":"Luft Steg","water":"Wasser 1 m"},...}
// (älteres Format {"1":"Teich Nord"} setzt nur den Slave-Namen).
// Leerer Name = Standard aus devices.json. Liefert false, wenn das Speichern scheitert.
bool setNames(JsonObjectConst values);

// Standort eines Slaves setzen (WGS84, Grad) und im NVS speichern.
// Liefert false bei unbekannter Nummer, ungültiger Position oder Speicherfehler.
bool setPosition(uint8_t number, double lat, double lon);

// Gespeicherten Standort löschen: danach gilt wieder lat/lon aus devices.json
bool clearPosition(uint8_t number);

// Position des Handys mit der Fischmonitor-App (WGS84, Grad, Genauigkeit in m).
// Nur im RAM; im Zustand bis PHONE_MAX_AGE_S nach dem letzten Empfang.
// Liefert false bei ungültiger Position.
bool setPhone(double lat, double lon, float accM, uint32_t nowMs);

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

// Auszug für das OLED am Master
struct SlaveView {
  const char* name;      // Anzeigename (Slave)
  bool seen;             // mindestens ein Paket empfangen
  bool online;
  bool hasAlarm;         // offener Alarm (Neigung oder offline)
  bool tiltOpen;
  bool offlineOpen;
  int16_t tempAir;       // proto::TEMP_NONE = unbekannt, sonst in 0.1 °C
  int16_t tempWater;
  bool anchorKnown;      // Slave meldet den Ankerschutz
  bool anchorClosed;
  bool tiltLow;          // Neigungsschalter beim letzten Paket geneigt
};

uint8_t slaveCount();

// Liefert false bei ungültigem Index
bool slaveView(uint8_t index, SlaveView& out);

}  // namespace fleet
