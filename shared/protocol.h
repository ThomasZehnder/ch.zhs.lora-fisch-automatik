#pragma once
// LoRa-Protokoll Slave <-> Master (gemeinsam genutzt, header-only).
// Jedes Paket ist fest 26 Byte lang, das letzte Byte ist eine CRC-8-Prüfsumme.
// Das E220 hängt beim Empfang ein RSSI-Byte an (REG3 Bit 7, siehe e220.h),
// über Funk gehen nur die 26 Byte.
// Nicht benötigte Felder werden mit 0 gefüllt.

#include <Arduino.h>
#include <string.h>

namespace proto {

// v3: Feld uptimeS. v4: Feld rssi. Master und Slave müssen dieselbe Version haben.
constexpr uint8_t VERSION = 4;

enum Type : uint8_t {
  TELE  = 1,  // Telemetrie (periodisch)
  ALARM = 2,  // Neigungsalarm (wird vom Master quittiert)
  ACK   = 3,  // Quittung vom Master an einen Slave
};

constexpr uint8_t FLAG_TILT = 0x01;   // Neigungsereignis
// Ankerschutz-Schalter (anchorswitch) am Slave, in jedem TELE/ALARM-Paket:
// FLAG_ANCHOR_KNOWN = Slave hat den Eingang (ältere Firmware setzt das Bit nicht),
// FLAG_ANCHOR = Kontakt geschlossen (Eingang LOW).
constexpr uint8_t FLAG_ANCHOR_KNOWN = 0x02;
constexpr uint8_t FLAG_ANCHOR       = 0x04;
// Neigungsschalter beim Erstellen des Pakets geneigt (LOW), in jedem TELE/ALARM-Paket.
// Bleibt er dauerhaft geneigt, meldet der Slave das nur noch mit der Telemetrie.
constexpr uint8_t FLAG_TILT_LOW     = 0x08;
constexpr int16_t TEMP_NONE = INT16_MIN;  // Sensor nicht verfügbar
constexpr uint8_t RSSI_NONE = 0;          // Feldstärke unbekannt

// RSSI-Byte des E220 in dBm: dBm = -(256 - RSSI) (Handbuch v1.2, REG1/REG3).
// Liefert 0 für RSSI_NONE.
inline int rssiDbm(uint8_t raw) {
  return raw == RSSI_NONE ? 0 : -(256 - (int)raw);
}

#pragma pack(push, 1)
struct Packet {
  uint8_t  version;    // VERSION
  uint8_t  type;       // Type
  uint8_t  mac[6];     // Absender-MAC (bei ACK: MAC des Masters)
  uint8_t  number;     // Slave-Nummer (bei ACK: Nummer des quittierten Slaves)
  uint16_t seq;        // Sequenz je Slave (bei ACK: quittierte Sequenz)
  int16_t  tempAir;    // Lufttemperatur in 1/10 °C, TEMP_NONE = keine
  int16_t  tempWater;  // Wassertemperatur in 1/10 °C, TEMP_NONE = keine
  uint32_t tiltCount;  // Neigungszähler des Slaves
  uint32_t uptimeS;    // Laufzeit des Slaves seit dem Einschalten in s (inkl. Deep Sleep)
  uint8_t  rssi;       // RSSI-Rohwert, RSSI_NONE = unbekannt. TELE/ALARM: Feldstärke der
                       // letzten Quittung am Slave. ACK: Feldstärke des quittierten Pakets am Master.
  uint8_t  flags;      // FLAG_*
  uint8_t  crc;        // CRC-8 über alle Bytes davor
};
#pragma pack(pop)

static_assert(sizeof(Packet) == 26, "Paketgrösse muss 26 Byte sein");

// CRC-8 (Polynom 0x07, Startwert 0) über n Bytes
inline uint8_t crc8(const uint8_t* d, size_t n) {
  uint8_t c = 0;
  for (size_t i = 0; i < n; i++) {
    c ^= d[i];
    for (uint8_t bit = 0; bit < 8; bit++) {
      c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
  }
  return c;
}

// Vor dem Senden aufrufen: setzt die Prüfsumme
inline void seal(Packet& p) {
  p.crc = crc8((const uint8_t*)&p, sizeof(Packet) - 1);
}

// Prüft Version, Typ und Prüfsumme. Phantombytes aus dem Modul fallen hier raus.
inline bool valid(const uint8_t* b) {
  if (b[0] != VERSION) return false;
  if (!(b[1] == TELE || b[1] == ALARM || b[1] == ACK)) return false;
  return crc8(b, sizeof(Packet) - 1) == b[sizeof(Packet) - 1];
}

// Liest Bytes aus einem Stream und liefert vollständige, gültige Pakete.
// Ungültige Bytes werden verworfen, bis wieder ein Paketstart passt.
// Nach jedem Paket folgt das RSSI-Byte des E220, abrufbar mit lastRssi().
class Receiver {
 public:
  // Zähler für die Diagnose
  struct Stats {
    uint32_t bytesIn = 0;       // alle empfangenen Bytes
    uint32_t bytesDropped = 0;  // verworfene Bytes (kein gültiger Paketstart)
    uint32_t packetsOk = 0;     // gültige Pakete
    uint32_t rssiMissing = 0;   // Pakete ohne RSSI-Byte (RSSI im Modul aus)
  };

  bool poll(Stream& s, Packet& out) {
    while (s.available() && len_ < sizeof(buf_)) {
      buf_[len_++] = (uint8_t)s.read();
      stats_.bytesIn++;
    }
    while (len_ >= sizeof(Packet)) {
      if (valid(buf_)) {
        if (len_ < sizeof(Packet) + 1) {
          // RSSI-Byte noch nicht da. Das Modul sendet es direkt nach dem Paket (1 ms
          // bei 9600 Baud). Kommt es nicht innert RSSI_WAIT_MS, ist das RSSI-Byte im
          // Modul aus (Konfiguration nicht übernommen): Paket ohne Feldstärke liefern.
          // Sonst würde das erste Byte des nächsten Pakets als RSSI gelesen.
          const uint32_t now = millis();
          if (!rssiWaiting_) {
            rssiWaiting_ = true;
            rssiWaitSince_ = now;
            return false;
          }
          if (now - rssiWaitSince_ < RSSI_WAIT_MS) return false;
          rssiWaiting_ = false;
          memcpy(&out, buf_, sizeof(Packet));
          lastRssi_ = RSSI_NONE;
          consume(sizeof(Packet));
          stats_.packetsOk++;
          stats_.rssiMissing++;
          return true;
        }
        rssiWaiting_ = false;
        memcpy(&out, buf_, sizeof(Packet));
        lastRssi_ = buf_[sizeof(Packet)];
        consume(sizeof(Packet) + 1);
        stats_.packetsOk++;
        return true;
      }
      dropped_[dropHead_] = buf_[0];
      dropHead_ = (dropHead_ + 1) % DROP_KEEP;
      if (dropCount_ < DROP_KEEP) dropCount_++;
      stats_.bytesDropped++;
      consume(1);
    }
    return false;
  }

  const Stats& stats() const { return stats_; }

  // RSSI-Rohwert des zuletzt gelieferten Pakets (dBm siehe rssiDbm)
  uint8_t lastRssi() const { return lastRssi_; }

  // Letzte verworfene Bytes, i = 0 ist das neueste. Gibt false, wenn i zu alt ist.
  bool recentDropped(size_t i, uint8_t& out) const {
    if (i >= dropCount_) return false;
    size_t idx = (dropHead_ + DROP_KEEP - 1 - i) % DROP_KEEP;
    out = dropped_[idx];
    return true;
  }
  size_t droppedKept() const { return dropCount_; }

 private:
  static constexpr size_t DROP_KEEP = 16;
  static constexpr uint32_t RSSI_WAIT_MS = 30;
  bool rssiWaiting_ = false;
  uint32_t rssiWaitSince_ = 0;
  void consume(size_t n) {
    memmove(buf_, buf_ + n, len_ - n);
    len_ -= n;
  }
  uint8_t buf_[64];
  size_t len_ = 0;
  uint8_t lastRssi_ = RSSI_NONE;
  Stats stats_;
  uint8_t dropped_[DROP_KEEP] = {0};
  size_t dropHead_ = 0;
  size_t dropCount_ = 0;
};

}  // namespace proto
