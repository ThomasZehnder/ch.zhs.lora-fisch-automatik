#pragma once
// Log des Slaves: alles, was über slog::out ausgegeben wird, geht auf die serielle
// Konsole und landet zeilenweise in einem Ringpuffer im RAM. Die Logger-Seite im
// Frontend liest ihn über GET /log. Der Puffer überlebt keinen Deep-Sleep, er zeigt
// also die Meldungen seit dem letzten Start (Kaltstart mit Wartungsmodus).
#include <Arduino.h>

namespace slog {

constexpr uint8_t LOG_LINES = 40;      // maximal gepufferte Zeilen
constexpr size_t  LOG_LINE_LEN = 128;  // Zeichen je Zeile (länger wird abgeschnitten)

// Wie Serial: print, println, printf. Eine Zeile endet mit \n.
class Tee : public Print {
 public:
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* buf, size_t size) override;
};

extern Tee out;

// Alle gepufferten Zeilen als JSON: {"now":ms,"lines":[{"t":ms,"s":"..."},...]}, älteste zuerst
String json();

}  // namespace slog
