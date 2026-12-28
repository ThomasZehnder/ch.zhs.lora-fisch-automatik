#pragma once
#include <Arduino.h>
#include "hw.h"

// WLAN (Station) und Webfrontend (HTTP + WebSocket)
namespace net {

// Verbindet mit WLAN und setzt den Hostnamen (mDNS, z. B. fischautomatik-slave-1).
// Gibt false zurück, wenn das Netz nicht innerhalb timeoutMs erreichbar ist.
bool connect(const char* ssid, const char* pass, uint32_t timeoutMs, const char* hostname);

// Eigener Access Point (offen, Name = ssid), wenn kein WLAN erreichbar ist.
// Gibt false zurück, wenn der Access Point nicht gestartet werden konnte.
bool startAccessPoint(const char* ssid, const char* hostname);

// Startet LittleFS, Webserver, WebSocket und mDNS. Nur nach erfolgreichem connect()
// oder startAccessPoint().
bool begin();

// WLAN und Webserver komplett abschalten (vor Deep-Sleep)
void stop();

// In loop() aufrufen
void loop();

// Verbundene WebSocket-Clients
uint32_t clients();

// Zeit seit letzter Aktivität (Verbindungsaufbau oder Nachricht vom Client)
uint32_t idleMs();

// Typ der letzten Bedienung (z. B. "servo", "params_get"), "verbunden" nach Verbindungsaufbau
const char* lastCommand();

// true, wenn der Benutzer im Frontend „WLAN aus“ gewählt hat
bool shutdownRequested();

// true (einmalig), wenn der Benutzer im Manuell-Modus einen Servo-Zyklus gestartet hat
bool takeServoCycleRequest();

// true (einmalig), wenn der Benutzer im Manuell-Modus den Jigging-Zyklus gestartet hat
bool takeJigCycleRequest();

// true (einmalig), wenn auf der Seite Jigging-Parameter der Test ausgelöst wurde (jeder Modus)
bool takeJigTestRequest();

// true (einmalig), wenn der Benutzer den laufenden Jigging-Zyklus stoppen will (jeder Modus)
bool takeJigStopRequest();

// Slave-Nummer aus devices.json (0 = MAC nicht eingetragen), wird im Frontend angezeigt
void setNumber(uint8_t number);

// Telemetrie an alle Clients senden.
// rssiSlaveDbm / rssiMasterDbm: LoRa-Feldstärke der letzten Quittung, 0 = unbekannt
void broadcast(const Telemetry& t, uint32_t tiltCount, int32_t tiltLastS, const char* lora,
               int rssiSlaveDbm, int rssiMasterDbm);

}  // namespace net
