#pragma once
// Zustand aller Slaves und offene Alarme des Masters.
#include <Arduino.h>
#include "../../shared/protocol.h"

namespace fleet {

// Einmal beim Start: Slaves aus devices.json übernehmen
void begin();

// Verarbeitet ein gültiges Paket. Liefert true, wenn der Master eine Quittung senden soll.
bool onPacket(const proto::Packet& p, uint32_t nowMs);

// Offline-Erkennung und Alarm-Übergänge, regelmässig aufrufen
void tick(uint32_t nowMs);

// true, solange mindestens ein Alarm offen (nicht quittiert) ist
bool alarmOpen();

// Alle offenen Alarme quittieren
void ackAll();

// Zustand als JSON für das Frontend
String stateJson(uint32_t nowMs);

}  // namespace fleet
