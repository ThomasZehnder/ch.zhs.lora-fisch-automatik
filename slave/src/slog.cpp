#include "slog.h"
#include <ArduinoJson.h>

namespace {

struct Line {
  uint32_t t;
  char s[slog::LOG_LINE_LEN];
};

Line ring[slog::LOG_LINES];
uint8_t head = 0;   // nächster Schreibplatz
uint8_t count = 0;  // belegte Zeilen

// Angefangene Zeile, bis \n kommt
char cur[slog::LOG_LINE_LEN];
size_t curLen = 0;
uint32_t curT = 0;  // Zeit des ersten Zeichens der Zeile

// Geschrieben wird aus loop(), Timern und dem Webserver-Task, gelesen aus dem
// Webserver-Task: kurz sperren. Serial selbst wird ausserhalb der Sperre beschrieben.
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

// Nur unter Sperre aufrufen
void appendLocked(const uint8_t* buf, size_t size, uint32_t now) {
  for (size_t i = 0; i < size; i++) {
    const char c = (char)buf[i];
    if (c == '\r') continue;
    if (c == '\n') {
      cur[curLen] = '\0';
      ring[head].t = curLen ? curT : now;
      memcpy(ring[head].s, cur, curLen + 1);
      head = (head + 1) % slog::LOG_LINES;
      if (count < slog::LOG_LINES) count++;
      curLen = 0;
      continue;
    }
    if (curLen == 0) curT = now;
    if (curLen < slog::LOG_LINE_LEN - 1) cur[curLen++] = c;  // Rest abschneiden
  }
}

}  // namespace

namespace slog {

Tee out;

size_t Tee::write(uint8_t c) {
  return write(&c, 1);
}

size_t Tee::write(const uint8_t* buf, size_t size) {
  Serial.write(buf, size);
  const uint32_t now = millis();
  portENTER_CRITICAL(&lock);
  appendLocked(buf, size, now);
  portEXIT_CRITICAL(&lock);
  return size;
}

String json() {
  // Kopie unter Sperre, JSON danach ohne Sperre aufbauen
  static Line copy[LOG_LINES];
  uint8_t n, start;
  portENTER_CRITICAL(&lock);
  n = count;
  start = (head + LOG_LINES - count) % LOG_LINES;
  for (uint8_t i = 0; i < n; i++) copy[i] = ring[(start + i) % LOG_LINES];
  portEXIT_CRITICAL(&lock);

  JsonDocument doc;
  doc["now"] = millis();
  JsonArray arr = doc["lines"].to<JsonArray>();
  for (uint8_t i = 0; i < n; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["t"] = copy[i].t;
    o["s"] = copy[i].s;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

}  // namespace slog
