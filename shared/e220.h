#pragma once
// E220-900T22D: Soll-Konfiguration und Lesen/Schreiben der Register (header-only).
// Gemeinsam genutzt von Master, Slave und tools/e220_check.
// Master und Slave müssen dieselbe Konfiguration haben, darum steht sie nur hier.

#include <Arduino.h>

namespace e220 {

// ---------------------------------------------------------------
// Soll-Konfiguration
// ---------------------------------------------------------------
// REG0: UART-Baudrate (Bit 7–5)
constexpr uint8_t BAUD_9600   = 0b011;
// REG0: Parität (Bit 4–3)
constexpr uint8_t PARITY_8N1  = 0b00;
// REG0: Luft-Datenrate (Bit 2–0): 0b010 = 2.4k, langsamste und robusteste Stufe (Reichweite)
constexpr uint8_t AIR_2K4     = 0b010;
// REG1: Paketgrösse (Bit 7–6): 200 Byte, ein Paket des Protokolls hat 20 Byte
constexpr uint8_t SUBPKT_200  = 0b00;
// REG1: Sendeleistung (Bit 1–0): 00 = 22 dBm, 01 = 17 dBm, 10 = 13 dBm, 11 = 10 dBm
// Achtung: Im Band 868.0–868.6 MHz sind in der Schweiz/EU max. 25 mW ERP (14 dBm) zulässig.
// 22 dBm entspricht der Werkseinstellung, rechtlich prüfen.
constexpr uint8_t POWER_22DBM = 0b00;
// REG2: Kanal, Frequenz = 850.125 MHz + Kanal × 1 MHz. 18 = 868.125 MHz (Werkseinstellung)
constexpr uint8_t CHANNEL     = 18;
// REG3: WOR-Zyklus (Bit 2–0), (n + 1) × 500 ms. Ohne WOR-Betrieb ohne Bedeutung.
constexpr uint8_t WOR_2000MS  = 0b011;

// Registerbelegung laut E22-900T22D User Manual, Kapitel 7.2:
// 00H ADDH, 01H ADDL, 02H NETID, 03H REG0, 04H REG1, 05H REG2 (Kanal),
// 06H REG3, 07H CRYPT_H, 08H CRYPT_L
struct Config {
  uint8_t addh;     // 00H
  uint8_t addl;     // 01H
  uint8_t netid;    // 02H Netzwerk-Kennung, Module müssen gleich sein
  uint8_t reg0;     // 03H Baudrate, Parität, Luft-Datenrate
  uint8_t reg1;     // 04H Paketgrösse, RSSI-Umgebung, Sendeleistung
  uint8_t reg2;     // 05H Kanal
  uint8_t reg3;     // 06H RSSI-Byte, Fixed/Transparent, LBT, WOR
  uint8_t cryptH;   // 07H Verschlüsselung, 00 = aus
  uint8_t cryptL;   // 08H Verschlüsselung, 00 = aus
};

constexpr Config SOLL = {
  0x00,                                                   // ADDH
  0x00,                                                   // ADDL
  0x00,                                                   // NETID
  (uint8_t)((BAUD_9600 << 5) | (PARITY_8N1 << 3) | AIR_2K4),
  (uint8_t)((SUBPKT_200 << 6) | POWER_22DBM),             // RSSI-Umgebung aus
  CHANNEL,
  (uint8_t)WOR_2000MS,                                    // RSSI-Byte aus, Transparent, LBT aus
  0x00,                                                   // CRYPT_H
  0x00,                                                   // CRYPT_L
};

constexpr uint8_t CFG_LEN = sizeof(Config);  // 9 Register: 00H..08H
static_assert(CFG_LEN == 9, "Config muss 9 Byte haben");

inline bool equal(const Config& a, const Config& b) {
  return memcmp(&a, &b, CFG_LEN) == 0;
}

// ---------------------------------------------------------------
// Zugriff auf das Modul
// ---------------------------------------------------------------
struct Pins {
  uint8_t m0;
  uint8_t m1;
  uint8_t aux;
};

constexpr uint32_t AUX_TIMEOUT_MS   = 2000;
constexpr uint32_t REPLY_TIMEOUT_MS = 1000;

inline bool waitAux(const Pins& p, uint32_t timeoutMs = AUX_TIMEOUT_MS) {
  uint32_t t0 = millis();
  while (digitalRead(p.aux) == LOW) {
    if (millis() - t0 > timeoutMs) return false;
    delay(1);
  }
  return true;
}

// Konfigurationsmodus: M0 = M1 = HIGH. UART im Modus immer 9600 8N1.
inline bool enterConfigMode(const Pins& p) {
  digitalWrite(p.m0, HIGH);
  digitalWrite(p.m1, HIGH);
  delay(10);
  bool ok = waitAux(p);
  delay(10);
  return ok;
}

// Normalbetrieb: M0 = M1 = LOW
inline bool enterNormalMode(const Pins& p) {
  digitalWrite(p.m0, LOW);
  digitalWrite(p.m1, LOW);
  delay(10);
  bool ok = waitAux(p);
  delay(10);
  return ok;
}

// Sendet cmd (3 Byte Kopf + optional Daten) und erwartet C1 <addr> <len> <len Byte>.
// raw/rawLen: optional, empfangene Rohbytes (für Diagnose).
inline bool transfer(HardwareSerial& ser, const uint8_t* cmd, size_t cmdLen,
                     uint8_t addr, uint8_t len, uint8_t* out,
                     uint8_t* raw = nullptr, size_t* rawLen = nullptr) {
  while (ser.available()) ser.read();
  ser.write(cmd, cmdLen);
  ser.flush();

  uint8_t buf[3 + 16];
  const size_t total = 3 + len;
  if (total > sizeof(buf)) return false;
  size_t n = 0;
  uint32_t t0 = millis();
  while (n < total && millis() - t0 < REPLY_TIMEOUT_MS) {
    if (ser.available()) buf[n++] = ser.read();
  }
  if (raw && rawLen) {
    memcpy(raw, buf, n);
    *rawLen = n;
  }
  if (n < total || buf[0] != 0xC1 || buf[1] != addr || buf[2] != len) return false;
  memcpy(out, buf + 3, len);
  return true;
}

// Liest len Register ab addr (Befehl C1). Modul muss im Konfigurationsmodus sein.
inline bool readRegs(HardwareSerial& ser, uint8_t addr, uint8_t len, uint8_t* out,
                     uint8_t* raw = nullptr, size_t* rawLen = nullptr) {
  const uint8_t cmd[3] = {0xC1, addr, len};
  return transfer(ser, cmd, 3, addr, len, out, raw, rawLen);
}

inline bool readConfig(HardwareSerial& ser, Config& out) {
  return readRegs(ser, 0x00, CFG_LEN, (uint8_t*)&out);
}

// Schreibt die Konfiguration dauerhaft (Befehl C0, im Modul gespeichert).
// Modul muss im Konfigurationsmodus sein.
inline bool writeConfig(HardwareSerial& ser, const Config& cfg) {
  uint8_t cmd[3 + CFG_LEN] = {0xC0, 0x00, CFG_LEN};
  memcpy(cmd + 3, &cfg, CFG_LEN);
  Config echo;
  if (!transfer(ser, cmd, sizeof(cmd), 0x00, CFG_LEN, (uint8_t*)&echo)) return false;
  return equal(echo, cfg);
}

enum class Result { Ok, Written, Error };

// Liest die Konfiguration, vergleicht mit SOLL und schreibt nur bei Abweichung.
// Der Speicher im Modul wird so nicht bei jedem Start beschrieben.
// Erwartet Serial2 bzw. ser mit 9600 8N1. Lässt das Modul im Konfigurationsmodus,
// der Aufrufer stellt danach den gewünschten Modus ein.
inline Result ensureConfig(HardwareSerial& ser, const Pins& p) {
  if (!enterConfigMode(p)) Serial.println("E220: AUX bleibt LOW nach Moduswechsel");

  Config ist;
  if (!readConfig(ser, ist)) {
    Serial.println("E220: Konfiguration nicht lesbar (keine/fehlerhafte Antwort)");
    return Result::Error;
  }
  if (equal(ist, SOLL)) {
    Serial.println("E220: Konfiguration stimmt");
    return Result::Ok;
  }

  Serial.printf("E220: Abweichung, ist %02X %02X %02X %02X %02X %02X, schreibe Soll\n",
                ist.addh, ist.addl, ist.reg0, ist.reg1, ist.reg2, ist.reg3);
  if (!writeConfig(ser, SOLL)) {
    Serial.println("E220: Schreiben fehlgeschlagen");
    return Result::Error;
  }
  waitAux(p);

  Config check;
  if (!readConfig(ser, check) || !equal(check, SOLL)) {
    Serial.println("E220: Kontrolle nach dem Schreiben fehlgeschlagen");
    return Result::Error;
  }
  Serial.println("E220: Konfiguration geschrieben und kontrolliert");
  return Result::Written;
}

}  // namespace e220
