#pragma once
#include <Arduino.h>

class AsyncWebServer;

// Lasttest für den Lastausgang (GPIO 25). Webseite /powertest/, nur in der Wartung aktiv.
namespace powertest {

// Registriert Webseite und WebSocket. Vor dem Start des Webservers aufrufen.
void attach(AsyncWebServer& server);

// Gespeicherte Werte laden. Der Ausgang bleibt nach dem Start AUS.
void begin();

// In loop() aufrufen: Pulsmuster und Statusmeldungen
void loop(uint32_t nowMs);

// Ausgang sofort AUS und Test beenden (vor dem Deep-Sleep)
void stop();

// true, solange der Lasttest EIN oder Pulsmuster aktiv ist
bool active();

// Intervall Lastpuls / Timer-Aufwachen in ms (einstellbar auf dieser Seite)
uint32_t loadPulseIntervalMs();

}  // namespace powertest
