#pragma once
// OLED 0,96" (SSD1306, I2C, 128 × 64) am Master: Netzwerk, Master und die Slaves seitenweise,
// im Access-Point-Modus zusätzlich die verbundenen Geräte (IP, Feldstärke).
// Die obersten 16 Pixelzeilen sind beim Gelb-Blau-Display gelb, darunter blau.
#include <Arduino.h>

namespace oled {

// Einmal in setup(): Taster und Display einrichten. Ohne Display läuft der Master normal weiter.
void begin();

// Startbildschirm während setup(): "Fisch Master" und eine Statuszeile.
// Die erste Seite in loop() ersetzt ihn.
void splash(const char* status);

// In loop() aufrufen: Taster auswerten und das Display regelmässig aktualisieren
void loop(uint32_t nowMs);

}  // namespace oled
