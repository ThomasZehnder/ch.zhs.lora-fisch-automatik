#pragma once
// LoRa-Protokoll Slave <-> Master (gemeinsam genutzt, header-only).
// Jedes Paket ist fest 20 Byte lang. Nicht benötigte Felder werden mit 0 gefüllt.

#include <Arduino.h>
#include <string.h>

namespace proto {

constexpr uint8_t VERSION = 1;

enum Type : uint8_t {
  TELE  = 1,  // Telemetrie (periodisch)
  ALARM = 2,  // Neigungsalarm (wird vom Master quittiert)
  ACK   = 3,  // Quittung vom Master an einen Slave
};

constexpr uint8_t FLAG_TILT = 0x01;   // Neigungsereignis
constexpr int16_t TEMP_NONE = INT16_MIN;  // Sensor nicht verfügbar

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
  uint8_t  flags;      // FLAG_*
};
#pragma pack(pop)

static_assert(sizeof(Packet) == 20, "Paketgrösse muss 20 Byte sein");

inline bool valid(const uint8_t* b) {
  if (b[0] != VERSION) return false;
  return b[1] == TELE || b[1] == ALARM || b[1] == ACK;
}

// Liest Bytes aus einem Stream und liefert vollständige, gültige Pakete.
// Ungültige Bytes werden verworfen, bis wieder ein Paketstart passt.
class Receiver {
 public:
  bool poll(Stream& s, Packet& out) {
    while (s.available() && len_ < sizeof(buf_)) buf_[len_++] = (uint8_t)s.read();
    while (len_ >= sizeof(Packet)) {
      if (valid(buf_)) {
        memcpy(&out, buf_, sizeof(Packet));
        consume(sizeof(Packet));
        return true;
      }
      consume(1);
    }
    return false;
  }

 private:
  void consume(size_t n) {
    memmove(buf_, buf_ + n, len_ - n);
    len_ -= n;
  }
  uint8_t buf_[64];
  size_t len_ = 0;
};

}  // namespace proto
