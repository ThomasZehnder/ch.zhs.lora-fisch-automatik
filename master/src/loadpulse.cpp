#include "loadpulse.h"
#include <Preferences.h>
#include "config.h"
#include "mlog.h"

namespace {

constexpr char NVS_NS[] = "loadpulse";

// Grenzen wie beim Slave. Die Dauer darf zusätzlich höchstens das halbe Intervall betragen.
constexpr uint32_t DURATION_MIN_MS = 10;
constexpr uint32_t DURATION_MAX_MS = 5000;
constexpr uint32_t INTERVAL_MIN_MS = 1000;
constexpr uint32_t INTERVAL_MAX_MS = 60000;

// Geschrieben vom Webserver, gelesen in loop()
volatile uint32_t durationMs = LOAD_PULSE_MS;
volatile uint32_t intervalMs = LOAD_PULSE_INTERVAL_MS;

volatile bool outOn = false;
uint32_t lastStartMs = 0;  // Beginn des letzten Pulses

bool valid(uint32_t duration, uint32_t interval) {
  return duration >= DURATION_MIN_MS && duration <= DURATION_MAX_MS &&
         interval >= INTERVAL_MIN_MS && interval <= INTERVAL_MAX_MS &&
         duration <= interval / 2;
}

void setOutput(bool on) {
  outOn = on;
  digitalWrite(PIN_LOAD_PULSE, on ? HIGH : LOW);
  digitalWrite(PIN_LED, on ? LOW : HIGH);  // Active LOW
}

// Werte sofort übernehmen und im NVS speichern
bool store(uint32_t duration, uint32_t interval) {
  durationMs = duration;
  intervalMs = interval;
  Preferences prefs;
  bool ok = prefs.begin(NVS_NS, false);
  if (ok) {
    ok = prefs.putUInt("duration", duration) > 0;
    ok &= prefs.putUInt("interval", interval) > 0;
    prefs.end();
  }
  mlog::printf("Lastpuls: %lu ms alle %lu ms, %s", (unsigned long)duration,
               (unsigned long)interval, ok ? "gespeichert" : "FEHLER beim Speichern");
  return ok;
}

}  // namespace

namespace loadpulse {

void begin() {
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_LOAD_PULSE, OUTPUT);
  setOutput(false);

  Preferences prefs;
  if (!prefs.begin(NVS_NS, true)) return;  // noch nichts gespeichert
  const uint32_t duration = prefs.getUInt("duration", LOAD_PULSE_MS);
  const uint32_t interval = prefs.getUInt("interval", LOAD_PULSE_INTERVAL_MS);
  prefs.end();
  if (!valid(duration, interval)) return;
  durationMs = duration;
  intervalMs = interval;
}

void loop(uint32_t nowMs) {
  const uint32_t el = nowMs - lastStartMs;
  if (outOn) {
    if (el >= durationMs) setOutput(false);
  } else if (el >= intervalMs) {
    lastStartMs = nowMs;
    setOutput(true);
  }
}

String infoJson() {
  JsonDocument doc;
  doc["type"] = "load";
  doc["duration_ms"] = (uint32_t)durationMs;
  doc["interval_ms"] = (uint32_t)intervalMs;
  doc["out"] = (bool)outOn;
  String out;
  serializeJson(doc, out);
  return out;
}

bool configure(JsonObjectConst o) {
  if (!o["duration_ms"].is<uint32_t>() || !o["interval_ms"].is<uint32_t>()) return false;
  const uint32_t duration = o["duration_ms"].as<uint32_t>();
  const uint32_t interval = o["interval_ms"].as<uint32_t>();
  if (!valid(duration, interval)) return false;
  return store(duration, interval);
}

bool reset() {
  return store(LOAD_PULSE_MS, LOAD_PULSE_INTERVAL_MS);
}

}  // namespace loadpulse
