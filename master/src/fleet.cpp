#include "fleet.h"
#include <ArduinoJson.h>
#include <Preferences.h>
#include "mlog.h"
#include "temps.h"
#include "../../shared/devices.h"

namespace {

struct SlaveState {
  bool seen = false;          // mindestens ein gültiges Paket empfangen
  bool online = false;
  uint32_t lastSeenMs = 0;
  uint16_t lastAlarmSeq = 0;  // gegen doppelte Alarme bei erneutem Senden
  bool hasAlarm = false;
  int16_t tempAir = proto::TEMP_NONE;
  int16_t tempWater = proto::TEMP_NONE;
  uint32_t tiltCount = 0;
  bool anchorKnown = false;   // Slave meldet den Ankerschutz (neuere Firmware)
  bool anchorClosed = false;  // Ankerschutz-Kontakt geschlossen
  bool tiltLow = false;       // Neigungsschalter beim letzten Paket geneigt
  uint32_t uptimeS = 0;      // Laufzeit des Slaves zum Zeitpunkt des letzten Pakets
  uint8_t rssiMaster = proto::RSSI_NONE;  // Feldstärke des letzten Pakets am Master
  uint8_t rssiSlave = proto::RSSI_NONE;   // Feldstärke der letzten Quittung am Slave (aus dem Paket)
  bool tiltOpen = false;      // Neigungsalarm offen
  bool offlineOpen = false;   // Offline-Alarm offen
};

SlaveState states[devices::MAX_SLAVES];

// Letztes empfangenes Paket am Master (für die Masterkarte)
uint8_t lastRssi = proto::RSSI_NONE;
uint8_t lastRssiNumber = 0;
uint32_t lastRssiMs = 0;

// Anzeigenamen der Slaves und ihrer Temperaturen (Luft, Wasser).
// Standard aus devices.json (name, name_air, name_water), im Frontend änderbar.
// Gespeichert im NVS (Namespace "names", Schlüssel "s<Nummer>" Slave, "a<Nummer>" Luft,
// "w<Nummer>" Wasser), damit sie ein uploadfs (LittleFS wird neu geschrieben) überstehen.
constexpr char NVS_NS[] = "names";
constexpr size_t NAME_LEN = sizeof(devices::Entry::name);  // 24 inkl. Nullbyte

enum NameKind : uint8_t { SLAVE_NAME, AIR_NAME, WATER_NAME, NAME_KINDS };
constexpr char KIND_PREFIX[NAME_KINDS] = {'s', 'a', 'w'};
const char* const KIND_JSON[NAME_KINDS] = {"name", "air", "water"};

char names[NAME_KINDS][devices::MAX_SLAVES][NAME_LEN];

// Standardname aus devices.json
const char* defaultName(uint8_t kind, uint8_t i) {
  const devices::Entry& e = devices::get().slaves[i];
  switch (kind) {
    case AIR_NAME:   return e.nameAir;
    case WATER_NAME: return e.nameWater;
    default:         return e.name;
  }
}

// Name übernehmen: Leerzeichen am Rand weg, leer = Standard aus devices.json
void applyName(uint8_t kind, uint8_t i, const char* value) {
  String v = value ? String(value) : String();
  v.trim();
  if (v.length() == 0) v = defaultName(kind, i);
  strlcpy(names[kind][i], v.c_str(), NAME_LEN);
}

String nvsKey(uint8_t kind, uint8_t i) {
  return String(KIND_PREFIX[kind]) + String(devices::get().slaves[i].number);
}

void loadNames() {
  const devices::Data& d = devices::get();
  for (uint8_t k = 0; k < NAME_KINDS; k++) {
    for (uint8_t i = 0; i < d.count; i++) strlcpy(names[k][i], defaultName(k, i), NAME_LEN);
  }

  Preferences prefs;
  if (!prefs.begin(NVS_NS, true)) return;  // noch keine eigenen Namen gespeichert
  for (uint8_t k = 0; k < NAME_KINDS; k++) {
    for (uint8_t i = 0; i < d.count; i++) {
      String key = nvsKey(k, i);
      if (prefs.isKey(key.c_str())) applyName(k, i, prefs.getString(key.c_str()).c_str());
    }
  }
  prefs.end();
}

// Nur abweichende Namen speichern; Standardnamen entfernen, damit eine
// spätere Änderung in devices.json wieder greift.
bool saveNames() {
  const devices::Data& d = devices::get();
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) return false;
  bool ok = true;
  for (uint8_t k = 0; k < NAME_KINDS; k++) {
    for (uint8_t i = 0; i < d.count; i++) {
      String key = nvsKey(k, i);
      if (strcmp(names[k][i], defaultName(k, i)) == 0) {
        if (prefs.isKey(key.c_str())) ok &= prefs.remove(key.c_str());
      } else {
        ok &= prefs.putString(key.c_str(), names[k][i]) > 0;
      }
    }
  }
  prefs.end();
  return ok;
}

// Standorte der Slaves. Standard aus devices.json (lat, lon), auf der Seite
// positionen.html mit dem Handy einmessbar. Gespeichert im NVS (Namespace "geo",
// Schlüssel "la<Nummer>" / "lo<Nummer>"), übersteht wie die Namen ein uploadfs.
constexpr char GEO_NS[] = "geo";
double posLat[devices::MAX_SLAVES];
double posLon[devices::MAX_SLAVES];
bool posSaved[devices::MAX_SLAVES];  // true = eingemessen (NVS), false = devices.json

void geoKeys(uint8_t i, String& la, String& lo) {
  String n(devices::get().slaves[i].number);
  la = "la" + n;
  lo = "lo" + n;
}

void loadPositions() {
  const devices::Data& d = devices::get();
  for (uint8_t i = 0; i < d.count; i++) {
    posLat[i] = d.slaves[i].lat;
    posLon[i] = d.slaves[i].lon;
    posSaved[i] = false;
  }
  Preferences prefs;
  if (!prefs.begin(GEO_NS, true)) return;  // noch nichts eingemessen
  for (uint8_t i = 0; i < d.count; i++) {
    String la, lo;
    geoKeys(i, la, lo);
    if (!prefs.isKey(la.c_str()) || !prefs.isKey(lo.c_str())) continue;
    double lat = prefs.getDouble(la.c_str(), NAN);
    double lon = prefs.getDouble(lo.c_str(), NAN);
    if (!devices::validPos(lat, lon)) continue;
    posLat[i] = lat;
    posLon[i] = lon;
    posSaved[i] = true;
  }
  prefs.end();
}

// Position des App-Handys (nur RAM), für die Karte im Web-Frontend
constexpr uint32_t PHONE_MAX_AGE_S = 600;  // danach gilt die Position als veraltet
struct Phone {
  bool known = false;
  double lat = NAN;
  double lon = NAN;
  float acc = 0;
  uint32_t ms = 0;  // Empfangszeit
} phone;

// Index des Slaves zur Nummer bzw. -1
int indexOfNumber(uint8_t number) {
  const devices::Data& d = devices::get();
  for (uint8_t i = 0; i < d.count; i++) {
    if (d.slaves[i].number == number) return i;
  }
  return -1;
}

// Koordinate auf 7 Nachkommastellen (ca. 1 cm), null wenn nicht gesetzt
void putCoord(JsonObject o, const char* key, double v) {
  if (isnan(v)) o[key] = nullptr;
  else o[key] = round(v * 1e7) / 1e7;
}

// Index des Slaves zu Paket bzw. -1
int indexOf(uint8_t number, const uint8_t mac[6]) {
  const devices::Data& d = devices::get();
  for (uint8_t i = 0; i < d.count; i++) {
    if (d.slaves[i].number == number && memcmp(d.slaves[i].mac, mac, 6) == 0) return i;
  }
  return -1;
}

void updateFromPacket(SlaveState& s, const proto::Packet& p, uint32_t nowMs) {
  s.seen = true;
  s.online = true;
  s.lastSeenMs = nowMs;
  s.tempAir = p.tempAir;
  s.tempWater = p.tempWater;
  s.tiltCount = p.tiltCount;
  s.uptimeS = p.uptimeS;
  const bool known = p.flags & proto::FLAG_ANCHOR_KNOWN;
  const bool closed = known && (p.flags & proto::FLAG_ANCHOR);
  if (known && (!s.anchorKnown || closed != s.anchorClosed)) {
    mlog::printf("Slave %u Ankerschutz: %s\n", p.number, closed ? "geschlossen" : "offen");
  }
  s.anchorKnown = known;
  s.anchorClosed = closed;
  const bool low = p.flags & proto::FLAG_TILT_LOW;
  if (low != s.tiltLow) {
    mlog::printf("Slave %u Neigungsschalter: %s\n", p.number, low ? "geneigt" : "frei");
  }
  s.tiltLow = low;
}

}  // namespace

namespace fleet {

void begin() {
  const devices::Data& d = devices::get();
  loadNames();
  loadPositions();
  mlog::printf("Slaves in devices.json: %u\n", d.count);
  for (uint8_t i = 0; i < d.count; i++) {
    mlog::printf("  %u: %s (%s, %s)\n", d.slaves[i].number, names[SLAVE_NAME][i],
                 names[AIR_NAME][i], names[WATER_NAME][i]);
  }
}

bool setNames(JsonObjectConst values) {
  const devices::Data& d = devices::get();
  for (uint8_t i = 0; i < d.count; i++) {
    String key(d.slaves[i].number);
    JsonVariantConst v = values[key];
    if (v.is<const char*>()) {
      // älteres Format: nur der Slave-Name
      applyName(SLAVE_NAME, i, v.as<const char*>());
    } else if (v.is<JsonObjectConst>()) {
      for (uint8_t k = 0; k < NAME_KINDS; k++) {
        if (v[KIND_JSON[k]].is<const char*>()) applyName(k, i, v[KIND_JSON[k]].as<const char*>());
      }
    }
  }
  bool ok = saveNames();
  mlog::printf("Slave-Namen %s", ok ? "gespeichert" : "FEHLER beim Speichern");
  return ok;
}

bool setPosition(uint8_t number, double lat, double lon) {
  int i = indexOfNumber(number);
  if (i < 0 || !devices::validPos(lat, lon)) return false;
  String la, lo;
  geoKeys(i, la, lo);
  Preferences prefs;
  bool ok = prefs.begin(GEO_NS, false);
  if (ok) {
    ok = prefs.putDouble(la.c_str(), lat) > 0 && prefs.putDouble(lo.c_str(), lon) > 0;
    prefs.end();
  }
  if (ok) {
    posLat[i] = lat;
    posLon[i] = lon;
    posSaved[i] = true;
  }
  mlog::printf("Standort Slave %u %s: %.6f, %.6f\n", number, ok ? "gespeichert" : "FEHLER beim Speichern",
               lat, lon);
  return ok;
}

bool clearPosition(uint8_t number) {
  int i = indexOfNumber(number);
  if (i < 0) return false;
  String la, lo;
  geoKeys(i, la, lo);
  Preferences prefs;
  bool ok = prefs.begin(GEO_NS, false);
  if (ok) {
    if (prefs.isKey(la.c_str())) ok &= prefs.remove(la.c_str());
    if (prefs.isKey(lo.c_str())) ok &= prefs.remove(lo.c_str());
    prefs.end();
  }
  if (ok) {
    const devices::Entry& e = devices::get().slaves[i];
    posLat[i] = e.lat;
    posLon[i] = e.lon;
    posSaved[i] = false;
  }
  mlog::printf("Standort Slave %u %s\n", number, ok ? "auf devices.json zurückgesetzt" : "FEHLER beim Zurücksetzen");
  return ok;
}

bool setPhone(double lat, double lon, float accM, uint32_t nowMs) {
  if (!devices::validPos(lat, lon)) return false;
  phone.known = true;
  phone.lat = lat;
  phone.lon = lon;
  phone.acc = accM;
  phone.ms = nowMs;
  return true;
}

bool onPacket(const proto::Packet& p, uint8_t rssi, uint32_t nowMs) {
  int i = indexOf(p.number, p.mac);
  if (i < 0) {
    mlog::printf("Paket verworfen: Nummer %u nicht bekannt\n", p.number);
    return false;
  }
  SlaveState& s = states[i];
  updateFromPacket(s, p, nowMs);
  s.rssiMaster = rssi;
  s.rssiSlave = p.rssi;
  lastRssi = rssi;
  lastRssiNumber = p.number;
  lastRssiMs = nowMs;

  if (p.type == proto::ALARM) {
    // Dasselbe Paket kommt erneut, wenn die Quittung verloren ging: nur quittieren
    if (!(s.hasAlarm && s.lastAlarmSeq == p.seq)) {
      s.tiltOpen = true;
      s.hasAlarm = true;
      s.lastAlarmSeq = p.seq;
      mlog::printf("ALARM Slave %u (Neigung, Zähler %lu)\n", p.number, (unsigned long)p.tiltCount);
    }
    return true;
  }
  return true;  // Telemetrie ebenfalls quittieren: liefert dem Slave die Feldstärke
}

void tick(uint32_t nowMs) {
  const devices::Data& d = devices::get();
  uint32_t limitMs = d.offlineAfterS * 1000UL;
  for (uint8_t i = 0; i < d.count; i++) {
    SlaveState& s = states[i];
    if (!s.seen || !s.online) continue;
    if (nowMs - s.lastSeenMs > limitMs) {
      s.online = false;
      s.offlineOpen = true;
      mlog::printf("ALARM Slave %u offline\n", d.slaves[i].number);
    }
  }
}

bool alarmOpen() {
  const devices::Data& d = devices::get();
  for (uint8_t i = 0; i < d.count; i++) {
    if (states[i].tiltOpen || states[i].offlineOpen) return true;
  }
  return false;
}

void ackAll() {
  const devices::Data& d = devices::get();
  for (uint8_t i = 0; i < d.count; i++) {
    states[i].tiltOpen = false;
    states[i].offlineOpen = false;
  }
  mlog::printf("Alarme quittiert");
}

uint8_t slaveCount() {
  return devices::get().count;
}

bool slaveView(uint8_t index, SlaveView& out) {
  if (index >= devices::get().count) return false;
  const SlaveState& s = states[index];
  out.name = names[SLAVE_NAME][index];
  out.seen = s.seen;
  out.online = s.online;
  out.tiltOpen = s.tiltOpen;
  out.offlineOpen = s.offlineOpen;
  out.hasAlarm = s.tiltOpen || s.offlineOpen;
  out.tempAir = s.tempAir;
  out.tempWater = s.tempWater;
  out.anchorKnown = s.anchorKnown;
  out.anchorClosed = s.anchorClosed;
  out.tiltLow = s.tiltLow;
  return true;
}

String stateJson(uint32_t nowMs, uint32_t clients) {
  const devices::Data& d = devices::get();
  JsonDocument doc;
  doc["type"] = "state";
  doc["alarm"] = alarmOpen();
  JsonObject m = doc["master"].to<JsonObject>();
  m["clients"] = clients;
  m["uptime_s"] = nowMs / 1000;
  // Feldstärke des zuletzt empfangenen Pakets am Master
  if (lastRssi != proto::RSSI_NONE) {
    m["rssi"] = proto::rssiDbm(lastRssi);
    m["rssi_slave"] = lastRssiNumber;
    m["rssi_age_s"] = (nowMs - lastRssiMs) / 1000;
  } else {
    m["rssi"] = nullptr;
  }
  // Eigene Temperaturen: [{name, value}], value in °C mit einer Nachkommastelle, null = kein Sensor
  JsonArray mt = m["temps"].to<JsonArray>();
  for (uint8_t i = 0; i < temps::COUNT; i++) {
    JsonObject o = mt.add<JsonObject>();
    o["name"] = temps::name(i);
    float t = temps::get(i);
    if (isnan(t)) o["value"] = nullptr;
    else o["value"] = roundf(t * 10.0f) / 10.0;
  }
  // Position des App-Handys, null = keine aktuelle
  uint32_t phoneAgeS = (nowMs - phone.ms) / 1000;
  if (phone.known && phoneAgeS <= PHONE_MAX_AGE_S) {
    JsonObject ph = doc["phone"].to<JsonObject>();
    putCoord(ph, "lat", phone.lat);
    putCoord(ph, "lon", phone.lon);
    ph["acc"] = roundf(phone.acc);
    ph["age_s"] = phoneAgeS;
  } else {
    doc["phone"] = nullptr;
  }
  doc["offline_after_s"] = d.offlineAfterS;
  JsonArray arr = doc["slaves"].to<JsonArray>();
  for (uint8_t i = 0; i < d.count; i++) {
    const SlaveState& s = states[i];
    JsonObject o = arr.add<JsonObject>();
    o["number"] = d.slaves[i].number;
    o["name"] = names[SLAVE_NAME][i];
    o["default_name"] = d.slaves[i].name;
    // Namen der Temperaturen (Luft, Wasser), Standard aus devices.json
    o["name_air"] = names[AIR_NAME][i];
    o["default_name_air"] = d.slaves[i].nameAir;
    o["name_water"] = names[WATER_NAME][i];
    o["default_name_water"] = d.slaves[i].nameWater;
    o["seen"] = s.seen;
    o["online"] = s.online;
    o["age_s"] = s.seen ? (int32_t)((nowMs - s.lastSeenMs) / 1000) : -1;
    if (s.tempAir == proto::TEMP_NONE) o["temp_air"] = nullptr;
    else o["temp_air"] = (double)s.tempAir / 10.0;
    if (s.tempWater == proto::TEMP_NONE) o["temp_water"] = nullptr;
    else o["temp_water"] = (double)s.tempWater / 10.0;
    o["tilt_count"] = s.tiltCount;
    o["tilt_low"] = s.seen ? s.tiltLow : false;  // Neigungsschalter beim letzten Paket geneigt
    // Ankerschutz: true = Kontakt geschlossen, null = unbekannt (kein Paket oder ältere Firmware)
    if (s.anchorKnown) o["anchorswitch"] = s.anchorClosed;
    else o["anchorswitch"] = nullptr;
    o["uptime_s"] = s.seen ? (int32_t)s.uptimeS : -1;  // Stand beim letzten Paket
    // Feldstärke in dBm, null = unbekannt
    if (s.rssiMaster != proto::RSSI_NONE) o["rssi_master"] = proto::rssiDbm(s.rssiMaster);
    else o["rssi_master"] = nullptr;
    if (s.rssiSlave != proto::RSSI_NONE) o["rssi_slave"] = proto::rssiDbm(s.rssiSlave);
    else o["rssi_slave"] = nullptr;
    // Standort (WGS84), null = nicht bekannt. pos_saved: eingemessen statt devices.json
    putCoord(o, "lat", posLat[i]);
    putCoord(o, "lon", posLon[i]);
    o["pos_saved"] = posSaved[i];
    putCoord(o, "default_lat", d.slaves[i].lat);
    putCoord(o, "default_lon", d.slaves[i].lon);
    o["tilt_open"] = s.tiltOpen;
    o["offline_open"] = s.offlineOpen;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

}  // namespace fleet
