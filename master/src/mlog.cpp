#include "mlog.h"
#include <ArduinoJson.h>
#include <stdarg.h>

namespace {

struct Line {
  uint32_t t;
  char s[mlog::LOG_LINE_LEN];
};

Line ring[mlog::LOG_LINES];
uint8_t head = 0;   // nächster Schreibplatz
uint8_t count = 0;  // belegte Zeilen

// Geschrieben wird aus loop(), gelesen aus dem Webserver-Task: kurz sperren.
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

}  // namespace

namespace mlog {

void printf(const char* fmt, ...) {
  char buf[LOG_LINE_LEN];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);

  // Zeilenende entfernen; Serial bekommt immer genau ein \n
  size_t n = strlen(buf);
  while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
  Serial.println(buf);

  uint32_t now = millis();
  portENTER_CRITICAL(&lock);
  ring[head].t = now;
  memcpy(ring[head].s, buf, n + 1);
  head = (head + 1) % LOG_LINES;
  if (count < LOG_LINES) count++;
  portEXIT_CRITICAL(&lock);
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

}  // namespace mlog
