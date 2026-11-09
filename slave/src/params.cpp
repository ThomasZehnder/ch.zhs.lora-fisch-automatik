#include "params.h"
#include <LittleFS.h>
#include "config.h"

namespace {

constexpr char PARAMS_FILE[] = "/params.json";

Params current;

struct Field {
  const char* key;
  int32_t* value;
  int32_t min;
  int32_t max;
  int32_t def;
};

// Schlüssel, Bereich und Standardwert je Parameter
const Field FIELDS[] = {
  {"jig_angle_up",        &current.jigAngleUp,        0,   180,  JIG_ANGLE_UP},
  {"jig_up_ms",           &current.jigUpMs,           100, 10000, JIG_UP_MS},
  {"jig_drop_ms",         &current.jigDropMs,         100, 10000, JIG_DROP_MS},
  {"jig_tremble_ms",      &current.jigTrembleMs,      0,   60000, JIG_TREMBLE_MS},
  {"jig_tremble_deg",     &current.jigTrembleDeg,     0,   90,   JIG_TREMBLE_DEG},
  {"jig_tremble_step_ms", &current.jigTrembleStepMs,  20,  5000, JIG_TREMBLE_STEP_MS},
  {"hub_deg",             &current.hubDeg,            0,   90,   JIG_HUB_DEG},
  {"hub_interval_ms",     &current.hubIntervalMs,     2000, 30000, JIG_HUB_INTERVAL_MS},
  {"web_inactivity_ms",   &current.webInactivityMs,   60000, 3600000, WEB_INACTIVITY_MS},
  {"tilt_debounce_ms",    &current.tiltDebounceMs,    0,   1000, TILT_DEBOUNCE_MS},
  // Puls-Bereiche so gewählt, dass min < max immer gilt
  {"pulse_min_us",        &current.pulseMinUs,        300, 1400, SERVO_PULSE_MIN_US},
  {"pulse_max_us",        &current.pulseMaxUs,        1600, 2700, SERVO_PULSE_MAX_US},
  {"load_pulse_ms",       &current.loadPulseMs,       10,   500,  LOAD_PULSE_MS_DEFAULT},
};
constexpr size_t FIELD_COUNT = sizeof(FIELDS) / sizeof(FIELDS[0]);

void setDefaults() {
  for (const Field& f : FIELDS) *f.value = f.def;
}

void applyObject(JsonObjectConst o) {
  for (const Field& f : FIELDS) {
    JsonVariantConst v = o[f.key];
    if (!v.is<int32_t>()) continue;
    int32_t x = v.as<int32_t>();
    if (x < f.min) x = f.min;
    if (x > f.max) x = f.max;
    *f.value = x;
  }
}

bool writeFile() {
  File f = LittleFS.open(PARAMS_FILE, "w");
  if (!f) return false;
  JsonDocument doc;
  JsonObject o = doc.to<JsonObject>();
  for (const Field& f2 : FIELDS) o[f2.key] = *f2.value;
  bool ok = serializeJson(doc, f) > 0;
  f.close();
  return ok;
}

}  // namespace

namespace params {

void begin() {
  setDefaults();
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS konnte nicht geladen werden, Standardwerte");
    return;
  }
  File f = LittleFS.open(PARAMS_FILE, "r");
  if (!f) {
    Serial.println("params.json fehlt, Standardwerte");
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("params.json fehlerhaft (%s), Standardwerte\n", err.c_str());
    setDefaults();
    return;
  }
  applyObject(doc.as<JsonObjectConst>());
  Serial.println("params.json geladen");
}

const Params& get() {
  return current;
}

uint8_t hubCount() {
  int32_t n = (int32_t)JIG_PAUSE_MS / current.hubIntervalMs;
  if (n < 1) n = 1;
  return (uint8_t)n;
}

bool update(JsonObjectConst values) {
  applyObject(values);
  return writeFile();
}

bool resetDefaults() {
  setDefaults();
  return writeFile();
}

String toJson(bool saved) {
  JsonDocument doc;
  doc["type"] = "params";
  doc["saved"] = saved;
  JsonObject v = doc["values"].to<JsonObject>();
  for (const Field& f : FIELDS) v[f.key] = *f.value;
  String out;
  serializeJson(doc, out);
  return out;
}

}  // namespace params
