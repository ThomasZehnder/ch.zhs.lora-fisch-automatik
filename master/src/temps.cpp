#include "temps.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>
#include "config.h"
#include "mlog.h"

namespace {

OneWire oneWire(PIN_ONEWIRE);
DallasTemperature sensors(&oneWire);

constexpr uint8_t MAX_BUS = 8;
constexpr size_t NAME_LEN = sizeof(devices::MasterTemp::name);  // 24 inkl. Nullbyte
constexpr char NVS_NS[] = "temps";

// Adressmodus eines Eingangs
enum class Mode : uint8_t { Default, Auto, Fixed };

// Einstellung aus dem Frontend (NVS). Fehlt sie, gilt devices.json.
struct Override {
  bool hasName = false;
  char name[NAME_LEN] = {0};
  Mode mode = Mode::Default;  // Default = Adresse aus devices.json
  uint8_t ds[8] = {0};        // nur bei Mode::Fixed
};
Override overrides[temps::COUNT];

// Wirksame Einstellung
char effName[temps::COUNT][NAME_LEN];
uint8_t effDs[temps::COUNT][8];  // Null = Busreihenfolge

// Sensoren am Bus (Busreihenfolge) mit letztem Messwert
DeviceAddress bus[MAX_BUS];
float busValues[MAX_BUS];
uint8_t busCount = 0;

// Eingang -> Index in bus[], -1 = kein Sensor
int8_t busOf[temps::COUNT] = {-1, -1};

bool converting = false;
uint32_t convStartMs = 0;
uint32_t lastStartMs = 0;

bool addrSet(const uint8_t a[8]) {
  for (int i = 0; i < 8; i++) if (a[i]) return true;
  return false;
}

void addrHex(const uint8_t a[8], char out[17]) {
  for (int b = 0; b < 8; b++) snprintf(out + b * 2, 3, "%02X", a[b]);
}

String nKey(uint8_t i) { return "n" + String(i); }
String aKey(uint8_t i) { return "a" + String(i); }

// Wirksame Einstellung aus devices.json und Overrides berechnen
void applyConfig() {
  const devices::Data& d = devices::get();
  for (uint8_t i = 0; i < temps::COUNT; i++) {
    const Override& o = overrides[i];
    strlcpy(effName[i], o.hasName ? o.name : d.masterTemps[i].name, NAME_LEN);
    switch (o.mode) {
      case Mode::Default: memcpy(effDs[i], d.masterTemps[i].ds, 8); break;
      case Mode::Auto:    memset(effDs[i], 0, 8); break;
      case Mode::Fixed:   memcpy(effDs[i], o.ds, 8); break;
    }
  }
}

void loadOverrides() {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, true)) return;  // noch nichts gespeichert
  for (uint8_t i = 0; i < temps::COUNT; i++) {
    Override& o = overrides[i];
    String nk = nKey(i), ak = aKey(i);
    if (prefs.isKey(nk.c_str())) {
      o.hasName = true;
      strlcpy(o.name, prefs.getString(nk.c_str()).c_str(), NAME_LEN);
    }
    if (prefs.isKey(ak.c_str())) {
      String a = prefs.getString(ak.c_str());
      if (a == "auto") o.mode = Mode::Auto;
      else if (devices::parseAddr(a.c_str(), o.ds)) o.mode = Mode::Fixed;
    }
  }
  prefs.end();
}

bool saveOverrides() {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) return false;
  bool ok = true;
  for (uint8_t i = 0; i < temps::COUNT; i++) {
    const Override& o = overrides[i];
    String nk = nKey(i), ak = aKey(i);
    if (o.hasName) ok &= prefs.putString(nk.c_str(), o.name) > 0;
    else if (prefs.isKey(nk.c_str())) ok &= prefs.remove(nk.c_str());
    if (o.mode == Mode::Default) {
      if (prefs.isKey(ak.c_str())) ok &= prefs.remove(ak.c_str());
    } else {
      char hex[17] = "auto";
      if (o.mode == Mode::Fixed) addrHex(o.ds, hex);
      ok &= prefs.putString(ak.c_str(), hex) > 0;
    }
  }
  prefs.end();
  return ok;
}

// Bus absuchen. Messwerte bleiben bei Sensoren erhalten, die schon bekannt waren.
void scanBus() {
  DeviceAddress oldBus[MAX_BUS];
  float oldValues[MAX_BUS];
  uint8_t oldCount = busCount;
  memcpy(oldBus, bus, sizeof(bus));
  memcpy(oldValues, busValues, sizeof(busValues));

  sensors.begin();
  sensors.setResolution(12);
  sensors.setWaitForConversion(false);
  uint8_t n = sensors.getDeviceCount();
  busCount = 0;
  for (uint8_t i = 0; i < n && busCount < MAX_BUS; i++) {
    if (!sensors.getAddress(bus[busCount], i)) continue;
    busValues[busCount] = NAN;
    for (uint8_t k = 0; k < oldCount; k++) {
      if (memcmp(oldBus[k], bus[busCount], 8) == 0) busValues[busCount] = oldValues[k];
    }
    busCount++;
  }
}

// Eingänge den gefundenen Sensoren zuordnen: zuerst feste Adressen, dann Busreihenfolge
void assign() {
  bool used[MAX_BUS] = {false};
  for (uint8_t t = 0; t < temps::COUNT; t++) {
    busOf[t] = -1;
    if (!addrSet(effDs[t])) continue;
    for (uint8_t b = 0; b < busCount; b++) {
      if (!used[b] && memcmp(bus[b], effDs[t], 8) == 0) {
        used[b] = true;
        busOf[t] = b;
        break;
      }
    }
  }
  // Busreihenfolge: feste Adressen anderer Eingänge nicht vergeben, auch wenn sie fehlen
  for (uint8_t b = 0; b < busCount; b++) {
    for (uint8_t t = 0; t < temps::COUNT; t++) {
      if (addrSet(effDs[t]) && memcmp(bus[b], effDs[t], 8) == 0) used[b] = true;
    }
  }
  uint8_t next = 0;
  for (uint8_t t = 0; t < temps::COUNT; t++) {
    if (addrSet(effDs[t])) continue;
    while (next < busCount && used[next]) next++;
    if (next >= busCount) break;
    used[next] = true;
    busOf[t] = next;
  }
}

void logAssignment() {
  char hex[17];
  mlog::printf("DS18B20 am Master gefunden: %u\n", busCount);
  for (uint8_t t = 0; t < temps::COUNT; t++) {
    bool fixed = addrSet(effDs[t]);
    if (busOf[t] >= 0) {
      addrHex(bus[busOf[t]], hex);
      mlog::printf("  %s: %s (%s)\n", effName[t], hex, fixed ? "fest" : "Busreihenfolge");
    } else if (fixed) {
      addrHex(effDs[t], hex);
      mlog::printf("  %s: Sensor %s nicht gefunden\n", effName[t], hex);
    } else {
      mlog::printf("  %s: kein Sensor\n", effName[t]);
    }
  }
}

// Adresse aus dem Frontend: "default", "auto" oder 16 Hex-Zeichen
bool parseMode(const char* s, Override& o) {
  if (!s || strcmp(s, "default") == 0) { o.mode = Mode::Default; return true; }
  if (strcmp(s, "auto") == 0) { o.mode = Mode::Auto; return true; }
  if (devices::parseAddr(s, o.ds) && addrSet(o.ds)) { o.mode = Mode::Fixed; return true; }
  return false;
}

}  // namespace

namespace temps {

void begin() {
  for (uint8_t b = 0; b < MAX_BUS; b++) busValues[b] = NAN;
  loadOverrides();
  applyConfig();
  scanBus();
  assign();
  logAssignment();
}

void loop(uint32_t nowMs) {
  if (!converting) {
    if (lastStartMs != 0 && nowMs - lastStartMs < TEMP_INTERVAL_MS) return;
    lastStartMs = nowMs == 0 ? 1 : nowMs;
    // Bei jeder Messung neu suchen: neue oder entfernte Sensoren erscheinen ohne Neustart
    scanBus();
    assign();
    if (busCount == 0) return;
    sensors.requestTemperatures();
    convStartMs = nowMs;
    converting = true;
    return;
  }
  if (nowMs - convStartMs < sensors.millisToWaitForConversion(12)) return;
  converting = false;
  for (uint8_t b = 0; b < busCount; b++) {
    float t = sensors.getTempC(bus[b]);
    busValues[b] = (t == DEVICE_DISCONNECTED_C) ? NAN : t;
  }
}

float get(uint8_t index) {
  if (index >= COUNT || busOf[index] < 0) return NAN;
  return busValues[busOf[index]];
}

const char* name(uint8_t index) { return index < COUNT ? effName[index] : ""; }

String infoJson() {
  const devices::Data& d = devices::get();
  JsonDocument doc;
  doc["type"] = "temps";
  char hex[17];
  JsonArray inputs = doc["inputs"].to<JsonArray>();
  for (uint8_t i = 0; i < COUNT; i++) {
    const Override& o = overrides[i];
    JsonObject in = inputs.add<JsonObject>();
    in["name"] = o.hasName ? o.name : "";  // leer = Standardname
    in["default_name"] = d.masterTemps[i].name;
    if (addrSet(d.masterTemps[i].ds)) {
      addrHex(d.masterTemps[i].ds, hex);
      in["default_ds"] = hex;
    } else {
      in["default_ds"] = "";
    }
    if (o.mode == Mode::Default) in["ds"] = "default";
    else if (o.mode == Mode::Auto) in["ds"] = "auto";
    else { addrHex(o.ds, hex); in["ds"] = hex; }
    if (busOf[i] >= 0) {
      addrHex(bus[busOf[i]], hex);
      in["active_ds"] = hex;
    } else {
      in["active_ds"] = nullptr;
    }
  }
  JsonArray arr = doc["bus"].to<JsonArray>();
  for (uint8_t b = 0; b < busCount; b++) {
    JsonObject s = arr.add<JsonObject>();
    addrHex(bus[b], hex);
    s["ds"] = hex;
    if (isnan(busValues[b])) s["value"] = nullptr;
    else s["value"] = roundf(busValues[b] * 10.0f) / 10.0;
    int8_t input = -1;
    for (uint8_t t = 0; t < COUNT; t++) if (busOf[t] == b) input = t;
    s["input"] = input;  // 0, 1 oder -1 = nicht zugeordnet
  }
  String out;
  serializeJson(doc, out);
  return out;
}

bool configure(JsonArrayConst inputs) {
  if (inputs.size() != COUNT) return false;
  Override next[COUNT];
  for (uint8_t i = 0; i < COUNT; i++) {
    JsonObjectConst in = inputs[i].as<JsonObjectConst>();
    String n = in["name"] | "";
    n.trim();
    if (n.length() > 0) {
      next[i].hasName = true;
      strlcpy(next[i].name, n.c_str(), NAME_LEN);
    }
    if (!parseMode(in["ds"] | "default", next[i])) return false;
  }
  for (uint8_t i = 0; i < COUNT; i++) overrides[i] = next[i];
  bool ok = saveOverrides();
  applyConfig();
  assign();  // sofort wirksam, Bus wurde bei der letzten Messung abgesucht
  mlog::printf("Temperatur-Einstellungen %s", ok ? "gespeichert" : "FEHLER beim Speichern");
  logAssignment();
  return ok;
}

}  // namespace temps
