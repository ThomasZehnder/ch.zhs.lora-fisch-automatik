#pragma once
// Log des Masters: schreibt auf die serielle Konsole und merkt sich die letzten
// LOG_LINES Zeilen im RAM. Die Logger-Seite im Frontend liest sie über GET /log.
#include <Arduino.h>

namespace mlog {

constexpr uint8_t LOG_LINES = 20;     // maximal gepufferte Zeilen
constexpr size_t  LOG_LINE_LEN = 128; // Zeichen je Zeile (länger wird abgeschnitten)

// Wie Serial.printf. Ein abschliessendes \n ist optional, je Aufruf eine Zeile.
void printf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

// Alle gepufferten Zeilen als JSON: {"now":ms,"lines":[{"t":ms,"s":"..."},...]}, älteste zuerst
String json();

}  // namespace mlog
