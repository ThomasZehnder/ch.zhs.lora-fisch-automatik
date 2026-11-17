#pragma once
#include <Arduino.h>

class AsyncWebServer;

// Lasttest für den Lastausgang (GPIO 18). Webseite /powertest/, nur in der Wartung aktiv.
namespace powertest {

// Registriert Webseite und WebSocket. Vor dem Start des Webservers aufrufen.
void attach(AsyncWebServer& server);

// Gespeicherte Werte laden. Der Ausgang bleibt nach dem Start AUS.
void begin();

// In loop() aufrufen: Pulsmuster und Statusmeldungen
void loop(uint32_t nowMs);

// Ausgang sofort AUS und Test beenden (vor dem Deep-Sleep)
void stop();

}  // namespace powertest
