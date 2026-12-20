#include "temps.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <LittleFS.h>
#include "config.h"
#include "slog.h"
#include "../../shared/devices.h"

namespace {

constexpr char    TEMPS_FILE[] = "/temps.json";
constexpr uint8_t MAX_BUS = 8;
constexpr size_t  NAME_LEN = 24;  // inkl. Nullbyte
// Standardnamen aus devices.json (name_air, name_water), sonst "Lufttemperatur" / "Wassertemperatur"
char defaultNames[temps::COUNT][NAME_LEN] = {{0}};
const char* const INPUT_KEYS[temps::COUNT] = {"air", "water"};

OneWire oneWire(PIN_ONEWIRE);
DallasTemperature sensors(&oneWire);

// Adressmodus eines Eingangs
enum class Mode : uint8_t { Default, Auto, Fixed };

// Einstellung aus dem Frontend (/temps.json). Fehlt sie, gilt devices.json.
struct Override {
  bool hasName = false;
  char name[NAME_LEN] = {0};
  Mode mode = Mode::Default;  // Default = Adresse aus devices.json
  uint8_t ds[8] = {0};        // nur bei Mode::Fixed
};

// Gemeinsamer Zustand: Hauptprogramm (Messung) und Webserver-Task (Seite, Speichern)
// greifen zu. Nur kurze Kopien im kritischen Abschnitt, keine Bus- oder Dateizugriffe.
struct State {
  Override overrides[temps::COUNT];
  uint8_t defDs[temps::COUNT][8] = {{0}};  // aus devices.json
  char effName[temps::COUNT][NAME_LEN] = {{0}};
  uint8_t effDs[temps::COUNT][8] = {{0}};  // Null = Busreihenfolge
  DeviceAddress bus[MAX_BUS];               // Sensoren am Bus (Busreihenfolge)
  float busValues[MAX_BUS];
  uint8_t busCount = 0;
  int8_t busOf[temps::COUNT] = {-1, -1};    // Eingang -> Index in bus[], -1 = kein Sensor
};
State st;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

struct Lock {
  Lock() { portENTER_CRITICAL(&mux); }
  ~Lock() { portEXIT_CRITICAL(&mux); }
};

bool converting = false;
uint32_t convStart = 0;
uint32_t convWaitMs = 0;

bool addrSet(const uint8_t a[8]) {
  for (int i = 0; i < 8; i++) if (a[i]) return true;
  return false;
}

void addrHex(const uint8_t a[8], char out[17]) {
  for (int b = 0; b < 8; b++) snprintf(out + b * 2, 3, "%02X", a[b]);
}

// Wirksame Einstellung aus devices.json und Overrides berechnen (mit Lock aufrufen)
void applyConfig(State& s) {
  for (uint8_t i = 0; i < temps::COUNT; i++) {
    const Override& o = s.overrides[i];
    strlcpy(s.effName[i], o.hasName ? o.name : defaultNames[i], NAME_LEN);
    switch (o.mode) {
      case Mode::Default: memcpy(s.effDs[i], s.defDs[i], 8); break;
      case Mode::Auto:    memset(s.effDs[i], 0, 8); break;
      case Mode::Fixed:   memcpy(s.effDs[i], o.ds, 8); break;
    }
  }
}

// Eingänge den gefundenen Sensoren zuordnen: zuerst feste Adressen, dann Busreihenfolge.
// Feste Adressen anderer Eingänge werden nicht vergeben, auch wenn sie fehlen. (mit Lock)
void assign(State& s) {
  bool used[MAX_BUS] = {false};
  for (uint8_t t = 0; t < temps::COUNT; t++) {
    s.busOf[t] = -1;
    if (!addrSet(s.effDs[t])) continue;
    for (uint8_t b = 0; b < s.busCount; b++) {
      if (memcmp(s.bus[b], s.effDs[t], 8) == 0) {
        used[b] = true;
        if (s.busOf[t] < 0) s.busOf[t] = b;
      }
    }
  }
  uint8_t next = 0;
  for (uint8_t t = 0; t < temps::COUNT; t++) {
    if (addrSet(s.effDs[t])) continue;
    while (next < s.busCount && used[next]) next++;
    if (next >= s.busCount) break;
    used[next] = true;
    s.busOf[t] = next;
  }
}

// Bus absuchen. Messwerte bleiben bei Sensoren erhalten, die schon bekannt waren.
void scanBus() {
  DeviceAddress found[MAX_BUS];
  uint8_t n = 0;
  sensors.begin();
  const uint8_t count = sensors.getDeviceCount();
  for (uint8_t i = 0; i < count && n < MAX_BUS; i++) {
    if (sensors.getAddress(found[n], i)) n++;
  }
  Lock lock;
  float values[MAX_BUS];
  for (uint8_t b = 0; b < n; b++) {
    values[b] = NAN;
    for (uint8_t k = 0; k < st.busCount; k++) {
      if (memcmp(st.bus[k], found[b], 8) == 0) values[b] = st.busValues[k];
    }
  }
  memcpy(st.bus, found, sizeof(DeviceAddress) * n);
  memcpy(st.busValues, values, sizeof(float) * n);
  st.busCount = n;
  assign(st);
}

// Ergebnisse der letzten Wandlung abholen und den Eingängen zuweisen
void fetch(Telemetry& t) {
  DeviceAddress addrs[MAX_BUS];
  uint8_t n;
  {
    Lock lock;
    n = st.busCount;
    memcpy(addrs, st.bus, sizeof(DeviceAddress) * n);
  }
  float values[MAX_BUS];
  for (uint8_t b = 0; b < n; b++) {
    float v = sensors.getTempC(addrs[b]);
    values[b] = (v == DEVICE_DISCONNECTED_C) ? NAN : v;
  }
  Lock lock;
  for (uint8_t b = 0; b < n && b < st.busCount; b++) {
    if (memcmp(st.bus[b], addrs[b], 8) == 0) st.busValues[b] = values[b];
  }
  t.tempAir = st.busOf[0] >= 0 ? st.busValues[st.busOf[0]] : NAN;
  t.tempWater = st.busOf[1] >= 0 ? st.busValues[st.busOf[1]] : NAN;
}

void logAssignment() {
  State s;
  {
    Lock lock;
    s = st;
  }
  char hex[17];
  slog::out.printf("DS18B20 am Bus gefunden: %u\n", s.busCount);
  for (uint8_t b = 0; b < s.busCount; b++) {
    addrHex(s.bus[b], hex);
    slog::out.printf("  Index %u: %s\n", b, hex);
  }
  for (uint8_t t = 0; t < temps::COUNT; t++) {
    const bool fixed = addrSet(s.effDs[t]);
    if (s.busOf[t] >= 0) {
      addrHex(s.bus[s.busOf[t]], hex);
      slog::out.printf("  %s: %s (%s)\n", s.effName[t], hex, fixed ? "fest" : "Busreihenfolge");
    } else if (fixed) {
      addrHex(s.effDs[t], hex);
      slog::out.printf("  %s: Sensor %s nicht gefunden\n", s.effName[t], hex);
    } else {
      slog::out.printf("  %s: kein Sensor\n", s.effName[t]);
    }
  }
}

// Adresse aus Frontend oder Datei: "default", "auto" oder 16 Hex-Zeichen
bool parseMode(const char* s, Override& o) {
  if (!s || strcmp(s, "default") == 0) { o.mode = Mode::Default; return true; }
  if (strcmp(s, "auto") == 0) { o.mode = Mode::Auto; return true; }
  if (devices::parseAddr(s, o.ds) && addrSet(o.ds)) { o.mode = Mode::Fixed; return true; }
  return false;
}

// Eingang als JSON-Objekt {"name":"…","ds":"…"} lesen. false bei ungültiger Adresse.
bool parseInput(JsonObjectConst in, Override& o) {
  String n = in["name"] | "";
  n.trim();
  if (n.length() > 0) {
    o.hasName = true;
    strlcpy(o.name, n.c_str(), NAME_LEN);
  }
  return parseMode(in["ds"] | "default", o);
}

void modeText(const Override& o, char out[17]) {
  if (o.mode == Mode::Default) strlcpy(out, "default", 17);
  else if (o.mode == Mode::Auto) strlcpy(out, "auto", 17);
  else addrHex(o.ds, out);
}

void loadFile() {
  File f = LittleFS.open(TEMPS_FILE, "r");
  if (!f) return;  // noch nie gespeichert: Standard aus devices.json
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    slog::out.printf("temps.json fehlerhaft (%s), Standard aus devices.json\n", err.c_str());
    return;
  }
  for (uint8_t i = 0; i < temps::COUNT; i++) {
    Override o;
    if (!parseInput(doc[INPUT_KEYS[i]].as<JsonObjectConst>(), o)) o.mode = Mode::Default;
    st.overrides[i] = o;
  }
  slog::out.println("temps.json geladen");
}

bool saveFile(const Override (&ov)[temps::COUNT]) {
  JsonDocument doc;
  char ds[17];
  for (uint8_t i = 0; i < temps::COUNT; i++) {
    JsonObject in = doc[INPUT_KEYS[i]].to<JsonObject>();
    in["name"] = ov[i].hasName ? ov[i].name : "";
    modeText(ov[i], ds);
    in["ds"] = ds;
  }
  File f = LittleFS.open(TEMPS_FILE, "w");
  if (!f) return false;
  bool ok = serializeJson(doc, f) > 0;
  f.close();
  return ok;
}

}  // namespace

namespace temps {

void begin(const uint8_t* defAir, const uint8_t* defWater, const char* nameAir, const char* nameWater) {
  strlcpy(defaultNames[0], nameAir && nameAir[0] ? nameAir : devices::DEFAULT_NAME_AIR, NAME_LEN);
  strlcpy(defaultNames[1], nameWater && nameWater[0] ? nameWater : devices::DEFAULT_NAME_WATER, NAME_LEN);
  for (uint8_t b = 0; b < MAX_BUS; b++) st.busValues[b] = NAN;
  if (defAir) memcpy(st.defDs[0], defAir, 8);
  if (defWater) memcpy(st.defDs[1], defWater, 8);
  loadFile();
  {
    Lock lock;
    applyConfig(st);
  }
  sensors.setWaitForConversion(true);
  scanBus();
  logAssignment();
}

void readBlocking(Telemetry& t) {
  sensors.setWaitForConversion(true);
  sensors.requestTemperatures();  // blockiert bis zum Ende der Wandlung
  converting = false;
  fetch(t);
}

void start() {
  // Bei jeder Messung neu suchen: neue oder entfernte Sensoren erscheinen ohne Neustart
  scanBus();
  sensors.setWaitForConversion(false);
  sensors.requestTemperatures();  // kehrt sofort zurück
  sensors.setWaitForConversion(true);
  convStart = millis();
  convWaitMs = sensors.millisToWaitForConversion();
  converting = true;
}

bool poll(Telemetry& t) {
  if (!converting || millis() - convStart < convWaitMs) return false;
  converting = false;
  fetch(t);
  return true;
}

const char* name(uint8_t index) {
  return index < COUNT ? st.effName[index] : "";
}

String infoJson() {
  State s;
  {
    Lock lock;
    s = st;
  }
  JsonDocument doc;
  doc["type"] = "temps";
  char hex[17];
  JsonArray inputs = doc["inputs"].to<JsonArray>();
  for (uint8_t i = 0; i < COUNT; i++) {
    const Override& o = s.overrides[i];
    JsonObject in = inputs.add<JsonObject>();
    in["key"] = INPUT_KEYS[i];
    in["name"] = o.hasName ? o.name : "";  // leer = Standardname
    in["default_name"] = defaultNames[i];
    if (addrSet(s.defDs[i])) {
      addrHex(s.defDs[i], hex);
      in["default_ds"] = hex;
    } else {
      in["default_ds"] = "";
    }
    modeText(o, hex);
    in["ds"] = hex;
    if (s.busOf[i] >= 0) {
      addrHex(s.bus[s.busOf[i]], hex);
      in["active_ds"] = hex;
    } else {
      in["active_ds"] = nullptr;
    }
  }
  JsonArray arr = doc["bus"].to<JsonArray>();
  for (uint8_t b = 0; b < s.busCount; b++) {
    JsonObject o = arr.add<JsonObject>();
    addrHex(s.bus[b], hex);
    o["ds"] = hex;
    if (isnan(s.busValues[b])) o["value"] = nullptr;
    else o["value"] = roundf(s.busValues[b] * 10.0f) / 10.0;
    int8_t input = -1;
    for (uint8_t t = 0; t < COUNT; t++) if (s.busOf[t] == b) input = t;
    o["input"] = input;  // 0 = Luft, 1 = Wasser, -1 = nicht zugeordnet
  }
  String out;
  serializeJson(doc, out);
  return out;
}

bool configure(JsonArrayConst inputs) {
  if (inputs.size() != COUNT) return false;
  Override next[COUNT];
  for (uint8_t i = 0; i < COUNT; i++) {
    if (!parseInput(inputs[i].as<JsonObjectConst>(), next[i])) return false;
  }
  {
    Lock lock;
    for (uint8_t i = 0; i < COUNT; i++) st.overrides[i] = next[i];
    applyConfig(st);
    assign(st);  // sofort wirksam, Bus wurde bei der letzten Messung abgesucht
  }
  const bool ok = saveFile(next);
  slog::out.printf("Temperatur-Einstellungen %s\n", ok ? "gespeichert" : "FEHLER beim Speichern");
  logAssignment();
  return ok;
}

}  // namespace temps
