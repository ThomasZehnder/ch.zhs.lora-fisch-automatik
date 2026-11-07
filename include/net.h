#pragma once
#include <Arduino.h>
#include "hw.h"

// WLAN (Station) und Webfrontend (HTTP + WebSocket)
namespace net {

// Verbindet mit WLAN. Gibt false zurück, wenn das Netz nicht innerhalb timeoutMs erreichbar ist.
bool connect(const char* ssid, const char* pass, uint32_t timeoutMs);

// Startet LittleFS, Webserver, WebSocket und mDNS. Nur nach erfolgreichem connect().
bool begin();

// WLAN und Webserver komplett abschalten (vor Deep-Sleep)
void stop();

// In loop() aufrufen
void loop();

// Verbundene WebSocket-Clients
uint32_t clients();

// Zeit seit letzter Aktivität (Client verbunden oder Nachricht)
uint32_t idleMs();

// Telemetrie an alle Clients senden
void broadcast(const Telemetry& t, uint32_t tiltCount, int32_t tiltLastS, const char* lora);

}  // namespace net
