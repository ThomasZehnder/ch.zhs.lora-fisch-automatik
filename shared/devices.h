#pragma once
// Zuordnung MAC -> Slave-Nummer aus shared/devices.json.
// Die JSON wird beim Bauen über board_build.embed_txtfiles eingebettet
// (siehe platformio.ini). Änderung also: JSON anpassen und neu flashen.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

extern const uint8_t _binary_shared_devices_json_start[];
extern const uint8_t _binary_shared_devices_json_end[];

namespace devices {

constexpr uint8_t MAX_SLAVES = 8;

struct Entry {
  uint8_t number;
  uint8_t mac[6];
  char name[24];
  uint8_t dsAir[8] = {0};    // DS18B20-Adresse Luft, Null = nicht konfiguriert
  uint8_t dsWater[8] = {0};  // DS18B20-Adresse Wasser, Null = nicht konfiguriert
  char nameAir[24];          // Anzeigename Temperatur Luft (Standard "Lufttemperatur")
  char nameWater[24];        // Anzeigename Temperatur Wasser (Standard "Wassertemperatur")
  double lat = NAN;          // Standort (WGS84, Grad), NAN = nicht eingetragen
  double lon = NAN;
};

// Gültige Geoposition (WGS84, Grad)
inline bool validPos(double lat, double lon) {
  return !isnan(lat) && !isnan(lon) && lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0;
}

constexpr char DEFAULT_NAME_AIR[] = "Lufttemperatur";
constexpr char DEFAULT_NAME_WATER[] = "Wassertemperatur";

// Temperatureingang am Master
constexpr uint8_t MASTER_TEMPS = 2;
struct MasterTemp {
  char name[24];
  uint8_t ds[8] = {0};  // DS18B20-Adresse, Null = Busreihenfolge
};

struct Data {
  uint8_t count = 0;
  Entry slaves[MAX_SLAVES];
  MasterTemp masterTemps[MASTER_TEMPS];
  uint32_t telemetryIntervalS = 30;
  uint32_t offlineAfterS = 120;
};

// Wandelt "AA:BB:CC:DD:EE:01" in 6 Bytes. false bei ungültigem Format.
inline bool parseMac(const char* s, uint8_t out[6]) {
  if (!s || strlen(s) != 17) return false;
  for (int i = 0; i < 6; i++) {
    char hex[3] = {s[i * 3], s[i * 3 + 1], 0};
    char* end = nullptr;
    long v = strtol(hex, &end, 16);
    if (end != hex + 2 || v < 0 || v > 255) return false;
    out[i] = (uint8_t)v;
    if (i < 5 && s[i * 3 + 2] != ':') return false;
  }
  return true;
}

// Wandelt "2874A3E3000000E6" (16 Hex-Zeichen, Bytes in Reihenfolge) in 8 Bytes.
inline bool parseAddr(const char* s, uint8_t out[8]) {
  if (!s || strlen(s) != 16) return false;
  for (int i = 0; i < 8; i++) {
    char hex[3] = {s[i * 2], s[i * 2 + 1], 0};
    char* end = nullptr;
    long v = strtol(hex, &end, 16);
    if (end != hex + 2 || v < 0 || v > 255) return false;
    out[i] = (uint8_t)v;
  }
  return true;
}

// Einmal beim ersten Zugriff parsen. Fehlerhafte Einträge werden übersprungen.
inline const Data& get() {
  static Data data;
  static bool loaded = false;
  if (loaded) return data;
  loaded = true;

  size_t len = _binary_shared_devices_json_end - _binary_shared_devices_json_start;
  JsonDocument doc;
  if (deserializeJson(doc, (const char*)_binary_shared_devices_json_start, len)) {
    Serial.println("devices.json fehlerhaft");
    return data;
  }
  for (JsonObjectConst s : doc["slaves"].as<JsonArrayConst>()) {
    if (data.count >= MAX_SLAVES) break;
    Entry& e = data.slaves[data.count];
    e.number = s["number"] | 0;
    if (e.number == 0 || !parseMac(s["mac"] | "", e.mac)) continue;
    strlcpy(e.name, s["name"] | "", sizeof(e.name));
    parseAddr(s["ds_air"] | "", e.dsAir);
    parseAddr(s["ds_water"] | "", e.dsWater);
    const char* na = s["name_air"] | "";
    const char* nw = s["name_water"] | "";
    strlcpy(e.nameAir, na[0] ? na : DEFAULT_NAME_AIR, sizeof(e.nameAir));
    strlcpy(e.nameWater, nw[0] ? nw : DEFAULT_NAME_WATER, sizeof(e.nameWater));
    // Standort: "lat"/"lon" in Grad (WGS84). Fehlt einer oder ist ungültig: kein Standort.
    if (s["lat"].is<double>() && s["lon"].is<double>()) {
      double lat = s["lat"].as<double>();
      double lon = s["lon"].as<double>();
      if (validPos(lat, lon)) { e.lat = lat; e.lon = lon; }
    }
    data.count++;
  }
  JsonArrayConst mt = doc["master"]["temps"].as<JsonArrayConst>();
  for (uint8_t i = 0; i < MASTER_TEMPS; i++) {
    JsonObjectConst t = mt[i].as<JsonObjectConst>();
    const char* fallback = i == 0 ? "Temperatur 1" : "Temperatur 2";
    const char* name = t["name"] | "";
    strlcpy(data.masterTemps[i].name, name[0] ? name : fallback, sizeof(data.masterTemps[i].name));
    parseAddr(t["ds"] | "", data.masterTemps[i].ds);
  }
  data.telemetryIntervalS = doc["thresholds"]["telemetryIntervalS"] | 30;
  data.offlineAfterS = doc["thresholds"]["offlineAfterS"] | 120;
  return data;
}

// Eintrag zur Slave-Nummer, nullptr wenn unbekannt
inline const Entry* byNumber(uint8_t number) {
  const Data& d = get();
  for (uint8_t i = 0; i < d.count; i++) {
    if (d.slaves[i].number == number) return &d.slaves[i];
  }
  return nullptr;
}

// Slave-Nummer zur MAC, 0 wenn unbekannt
inline uint8_t numberFor(const uint8_t mac[6]) {
  const Data& d = get();
  for (uint8_t i = 0; i < d.count; i++) {
    if (memcmp(d.slaves[i].mac, mac, 6) == 0) return d.slaves[i].number;
  }
  return 0;
}

}  // namespace devices
