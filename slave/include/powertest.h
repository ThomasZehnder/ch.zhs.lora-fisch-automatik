#pragma once
#include <Arduino.h>

class AsyncWebServer;

// Lastausgang (GPIO 4): Lastpuls-Takt für die Powerbank in allen Betriebsarten und
// Lasttest über die Webseite /powertest/ (nur in der Wartung). Der Ausgang wird von
// einer eigenen Task geschaltet, der Takt läuft daher auch bei blockierendem Code weiter.
namespace powertest {

// Registriert Webseite und WebSocket. Vor dem Start des Webservers aufrufen.
void attach(AsyncWebServer& server);

// Lastpuls-Takt starten, ganz am Anfang von setup(). pulseNow = true: sofort ein Puls
// (Timer-Aufwachen), sonst folgt der erste Puls nach einem Intervall.
void startCycle(bool pulseNow);

// Gespeicherte Werte laden (nach LittleFS.begin). Der Lasttest bleibt AUS.
void begin();

// In loop() aufrufen: Statusmeldungen an die Webseite
void loop(uint32_t nowMs);

// Lasttest beenden und Webverbindungen schliessen. Der Lastpuls-Takt läuft weiter.
void endTest();

// true, solange der Lastausgang EIN ist
bool outputOn();

// Vor dem Deep-Sleep: Takt anhalten. Liefert false, solange noch ein Puls läuft.
bool tryHalt();

// Vor net::connect(): WLAN für die Wartung belegen. Wartet, bis ein laufender WLAN-Puls
// abgeschaltet ist. Danach gibt es keinen WLAN-Puls mehr (das WLAN läuft ohnehin).
void reserveWifi();

// Zeit seit dem Beginn des letzten Lastpulses in µs (Bezug für die Schlafzeit)
int64_t sinceLastPulseUs();

// Intervall Lastpuls / Timer-Aufwachen in ms, von Pulsbeginn zu Pulsbeginn
uint32_t loadPulseIntervalMs();

}  // namespace powertest
