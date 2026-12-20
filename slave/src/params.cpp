#include "params.h"
#include "slog.h"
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
  {"jig_up_ramp_ms",      &current.jigUpRampMs,       0,   10000, JIG_UP_RAMP_MS},
  {"jig_drop_ms",         &current.jigDropMs,         100, 10000, JIG_DROP_MS},
  {"jig_ramp_step_ms",    &current.jigRampStepMs,     20,  500,  JIG_RAMP_STEP_MS},
  {"jig_tremble_ms",      &current.jigTrembleMs,      0,   60000, JIG_TREMBLE_MS},
  {"jig_tremble_deg",     &current.jigTrembleDeg,     0,   90,   JIG_TREMBLE_DEG},
  {"jig_tremble_step_ms", &current.jigTrembleStepMs,  20,  5000, JIG_TREMBLE_STEP_MS},
  {"web_inactivity_ms",   &current.webInactivityMs,   60000, 3600000, WEB_INACTIVITY_MS},
  {"tilt_debounce_ms",    &current.tiltDebounceMs,    0,   1000, TILT_DEBOUNCE_MS},
  // Puls-Bereiche so gewählt, dass min < max immer gilt
  {"pulse_min_us",        &current.pulseMinUs,        300, 1400, SERVO_PULSE_MIN_US},
  {"pulse_max_us",        &current.pulseMaxUs,        1600, 2700, SERVO_PULSE_MAX_US},};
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
    slog::out.println("LittleFS konnte nicht geladen werden, Standardwerte");
    return;
  }
  File f = LittleFS.open(PARAMS_FILE, "r");
  if (!f) {
    slog::out.println("params.json fehlt, Standardwerte");
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    slog::out.printf("params.json fehlerhaft (%s), Standardwerte\n", err.c_str());
    setDefaults();
    return;
  }
  applyObject(doc.as<JsonObjectConst>());
  slog::out.println("params.json geladen");
}

const Params& get() {
  return current;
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
