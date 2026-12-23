#pragma once
// WLAN (Client mit AP-Fallback), Webserver und WebSocket für das Master-Frontend
#include <Arduino.h>

namespace web {

// WLAN verbinden. Nach 15 s ohne Erfolg Access Point aufspannen. Danach Webserver starten.
void begin();

// In loop() aufrufen: sendet regelmässig den Zustand an alle Clients
void loop(uint32_t nowMs);

}  // namespace web
