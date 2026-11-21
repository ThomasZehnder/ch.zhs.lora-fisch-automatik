#include "fleet.h"
#include <ArduinoJson.h>
#include "mlog.h"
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
  bool tiltOpen = false;      // Neigungsalarm offen
  bool offlineOpen = false;   // Offline-Alarm offen
};

SlaveState states[devices::MAX_SLAVES];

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
}

}  // namespace

namespace fleet {

void begin() {
  const devices::Data& d = devices::get();
  mlog::printf("Slaves in devices.json: %u\n", d.count);
  for (uint8_t i = 0; i < d.count; i++) {
    mlog::printf("  %u: %s\n", d.slaves[i].number, d.slaves[i].name);
  }
}

bool onPacket(const proto::Packet& p, uint32_t nowMs) {
  int i = indexOf(p.number, p.mac);
  if (i < 0) {
    mlog::printf("Paket verworfen: Nummer %u nicht bekannt\n", p.number);
    return false;
  }
  SlaveState& s = states[i];
  updateFromPacket(s, p, nowMs);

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
  return false;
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

String stateJson(uint32_t nowMs) {
  const devices::Data& d = devices::get();
  JsonDocument doc;
  doc["type"] = "state";
  doc["alarm"] = alarmOpen();
  doc["offline_after_s"] = d.offlineAfterS;
  JsonArray arr = doc["slaves"].to<JsonArray>();
  for (uint8_t i = 0; i < d.count; i++) {
    const SlaveState& s = states[i];
    JsonObject o = arr.add<JsonObject>();
    o["number"] = d.slaves[i].number;
    o["name"] = d.slaves[i].name;
    o["seen"] = s.seen;
    o["online"] = s.online;
    o["age_s"] = s.seen ? (int32_t)((nowMs - s.lastSeenMs) / 1000) : -1;
    if (s.tempAir == proto::TEMP_NONE) o["temp_air"] = nullptr;
    else o["temp_air"] = (double)s.tempAir / 10.0;
    if (s.tempWater == proto::TEMP_NONE) o["temp_water"] = nullptr;
    else o["temp_water"] = (double)s.tempWater / 10.0;
    o["tilt_count"] = s.tiltCount;
    o["tilt_open"] = s.tiltOpen;
    o["offline_open"] = s.offlineOpen;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

}  // namespace fleet
