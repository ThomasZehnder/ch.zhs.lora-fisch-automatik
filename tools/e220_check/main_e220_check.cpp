// E220-900T22D Konfigurations-Check
// Liest die im Modul gespeicherte Konfiguration (M0 = M1 = HIGH, Befehl C1)
// und vergleicht sie mit der Soll-Konfiguration aus shared/e220.h,
// die Master und Slave beim Start ins Modul schreiben.
// Ausgabe auf der seriellen Schnittstelle (115200 Baud). Nur Lesen, es wird nichts geschrieben.
//
// Bedienung im Seriellen Monitor: Enter (oder beliebige Taste) = erneut lesen.

#include <Arduino.h>
#include "config.h"  // Pins aus master/include bzw. slave/include (je nach Env)
#include "../../shared/e220.h"

namespace {

const e220::Pins PINS = {PIN_LORA_M0, PIN_LORA_M1, PIN_LORA_AUX};
constexpr uint32_t CFG_BAUD = 9600;  // im Konfigurationsmodus immer 9600 8N1

const char* baudText(uint8_t b) {
  static const char* t[] = {"1200", "2400", "4800", "9600", "19200", "38400", "57600", "115200"};
  return t[b & 0x07];
}

const char* parityText(uint8_t p) {
  static const char* t[] = {"8N1", "8O1", "8E1", "8N1"};
  return t[p & 0x03];
}

const char* airRateText(uint8_t r) {
  static const char* t[] = {"2.4k", "2.4k", "2.4k", "4.8k", "9.6k", "19.2k", "38.4k", "62.5k"};
  return t[r & 0x07];
}

const char* packetText(uint8_t s) {
  static const char* t[] = {"200 Byte", "128 Byte", "64 Byte", "32 Byte"};
  return t[s & 0x03];
}

const char* powerText(uint8_t p) {
  static const char* t[] = {"22 dBm", "17 dBm", "13 dBm", "10 dBm"};
  return t[p & 0x03];
}

const char* onOff(bool b) { return b ? "ein" : "aus"; }

uint8_t deviations = 0;

// Eine Zeile: Name, Ist-Text, Soll-Text, Vergleich
void row(const char* name, const String& ist, const String& soll, bool ok) {
  if (!ok) deviations++;
  Serial.printf("%-20s %-22s %-22s %s\n", name, ist.c_str(), soll.c_str(), ok ? "OK" : "ABWEICHUNG");
}

String freqText(uint8_t ch) {
  char b[32];
  snprintf(b, sizeof(b), "%u (%.3f MHz)", ch, 850.125 + ch);
  return String(b);
}

String hex2(uint8_t h, uint8_t l) {
  char b[8];
  snprintf(b, sizeof(b), "0x%02X%02X", h, l);
  return String(b);
}

void compare(const e220::Config& ist, const e220::Config& soll) {
  auto bits = [](uint8_t v, uint8_t shift, uint8_t mask) -> uint8_t { return (v >> shift) & mask; };

  deviations = 0;
  Serial.println();
  Serial.printf("%-20s %-22s %-22s %s\n", "Parameter", "Ist (Modul)", "Soll (e220.h)", "");
  Serial.println("--------------------------------------------------------------------------");
  row("Adresse", hex2(ist.addh, ist.addl), hex2(soll.addh, soll.addl),
      ist.addh == soll.addh && ist.addl == soll.addl);

  uint8_t bi = bits(ist.reg0, 5, 7), bs = bits(soll.reg0, 5, 7);
  row("UART Baudrate", baudText(bi), baudText(bs), bi == bs);
  uint8_t pi = bits(ist.reg0, 3, 3), ps = bits(soll.reg0, 3, 3);
  row("UART Parität", parityText(pi), parityText(ps), pi == ps);
  uint8_t ai = bits(ist.reg0, 0, 7), as = bits(soll.reg0, 0, 7);
  row("Luft-Datenrate", airRateText(ai), airRateText(as), ai == as);

  uint8_t si = bits(ist.reg1, 6, 3), ss = bits(soll.reg1, 6, 3);
  row("Paketgrösse", packetText(si), packetText(ss), si == ss);
  bool ni = ist.reg1 & 0x20, ns = soll.reg1 & 0x20;
  row("RSSI Umgebung", onOff(ni), onOff(ns), ni == ns);
  uint8_t wi = bits(ist.reg1, 0, 3), ws = bits(soll.reg1, 0, 3);
  row("Sendeleistung", powerText(wi), powerText(ws), wi == ws);

  row("Kanal", freqText(ist.reg2), freqText(soll.reg2), ist.reg2 == soll.reg2);

  bool ri = ist.reg3 & 0x80, rs = soll.reg3 & 0x80;
  row("RSSI-Byte anhängen", onOff(ri), onOff(rs), ri == rs);
  bool fi = ist.reg3 & 0x40, fs = soll.reg3 & 0x40;
  row("Übertragungsmodus", fi ? "Fixed" : "Transparent", fs ? "Fixed" : "Transparent", fi == fs);
  bool li = ist.reg3 & 0x10, ls = soll.reg3 & 0x10;
  row("LBT", onOff(li), onOff(ls), li == ls);
  uint8_t oi = bits(ist.reg3, 0, 7), os = bits(soll.reg3, 0, 7);
  row("WOR-Zyklus", String((oi + 1) * 500) + " ms", String((os + 1) * 500) + " ms", oi == os);
  Serial.println("--------------------------------------------------------------------------");

  // Reservierte Bits und Bytes, die oben nicht einzeln geprüft sind
  if (!e220::equal(ist, soll) && deviations == 0) {
    Serial.println("Hinweis: Abweichung nur in reservierten Bits");
    deviations++;
  }
  Serial.printf("Ist-Bytes : %02X %02X %02X %02X %02X %02X\n",
                ist.addh, ist.addl, ist.reg0, ist.reg1, ist.reg2, ist.reg3);
  Serial.printf("Soll-Bytes: %02X %02X %02X %02X %02X %02X\n",
                soll.addh, soll.addl, soll.reg0, soll.reg1, soll.reg2, soll.reg3);
  Serial.println();
  if (deviations == 0) {
    Serial.println("ERGEBNIS: OK, gespeicherte Konfiguration entspricht dem Soll");
  } else {
    Serial.printf("ERGEBNIS: %u ABWEICHUNG(EN). Master- oder Slave-Firmware einmal starten,\n", deviations);
    Serial.println("          sie schreibt das Soll beim Kaltstart ins Modul.");
  }
}

void runCheck() {
  Serial.println();
  Serial.println("Konfigurationsmodus (M0 = HIGH, M1 = HIGH) ...");
  if (!e220::enterConfigMode(PINS)) Serial.println("WARNUNG: AUX bleibt LOW nach Moduswechsel");

  uint8_t raw[3 + 16];
  size_t rawLen = 0;
  e220::Config ist;
  bool ok = e220::readRegs(Serial2, 0x00, e220::CFG_LEN, (uint8_t*)&ist, raw, &rawLen);
  Serial.print("Antwort roh (C1 00 06):");
  for (size_t i = 0; i < rawLen; i++) Serial.printf(" %02X", raw[i]);
  Serial.println(rawLen ? "" : " keine");

  if (ok) {
    compare(ist, e220::SOLL);
  } else {
    Serial.println("FEHLER: keine oder fehlerhafte Antwort vom Modul (Verdrahtung, Versorgung prüfen)");
  }

  // Registerauszug 00H..05H (User Manual v1.2, Tabelle 7-2)
  uint8_t all[6] = {0};
  size_t allRawLen = 0;
  uint8_t allRaw[3 + 6] = {0};
  bool okAll = e220::readRegs(Serial2, 0x00, sizeof(all), all, allRaw, &allRawLen);
  Serial.println();
  Serial.println("Registerauszug 00H..05H:");
  if (okAll) {
    const char* names[6] = {"ADDH", "ADDL", "REG0", "REG1", "REG2 (CH)", "REG3"};
    for (uint8_t i = 0; i < 6; i++) {
      Serial.printf("  %02XH %-8s %02X\n", i, names[i], all[i]);
    }
  } else {
    Serial.println("  nicht lesbar");
  }

  e220::enterNormalMode(PINS);
  Serial.println();
  Serial.println("Zurück im Normalbetrieb. Enter = erneut lesen, k + Enter = Schlüssel auf 00 00 setzen.");
}

// Schlüssel 06H/07H (CRYPT, nur schreibbar) dauerhaft auf 00 00 setzen.
// Beide Module müssen denselben Schlüssel haben, sonst hören sie sich nicht.
void writeKeyZero() {
  Serial.println();
  Serial.println("Schlüssel schreiben: C0 06 02 00 00");
  if (!e220::enterConfigMode(PINS)) Serial.println("WARNUNG: AUX bleibt LOW nach Moduswechsel");
  while (Serial2.available()) Serial2.read();
  const uint8_t cmd[5] = {0xC0, 0x06, 0x02, 0x00, 0x00};
  Serial2.write(cmd, sizeof(cmd));
  Serial2.flush();
  delay(200);
  uint8_t resp[8] = {0};
  size_t n = 0;
  while (Serial2.available() && n < sizeof(resp)) resp[n++] = (uint8_t)Serial2.read();
  while (Serial2.available()) Serial2.read();

  Serial.print("Antwort vom Modul:");
  for (size_t i = 0; i < n; i++) Serial.printf(" %02X", resp[i]);
  Serial.println(n ? "" : " keine");

  const uint8_t ok[5] = {0xC1, 0x06, 0x02, 0x00, 0x00};
  if (n == 5 && memcmp(resp, ok, 5) == 0) {
    Serial.println("ERGEBNIS: OK, Schlüssel ist jetzt 00 00");
  } else if (n == 3 && resp[0] == 0xFF && resp[1] == 0xFF && resp[2] == 0xFF) {
    Serial.println("ERGEBNIS: FEHLER, Modul hat den Befehl abgelehnt (falsches Format)");
  } else if (n == 0) {
    Serial.println("ERGEBNIS: FEHLER, keine Antwort (Verdrahtung, Versorgung prüfen)");
  } else {
    Serial.println("ERGEBNIS: FEHLER, unerwartete Antwort");
  }
  e220::enterNormalMode(PINS);
  Serial.println("Zurück im Normalbetrieb.");
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== E220-900T22D Konfigurations-Check ===");
  Serial.printf("Pins: RX %u, TX %u, M0 %u, M1 %u, AUX %u\n",
                PIN_LORA_RX, PIN_LORA_TX, PIN_LORA_M0, PIN_LORA_M1, PIN_LORA_AUX);
  Serial.println("Für einen Persistenz-Test das Modul vorher stromlos machen (USB ab- und anstecken).");

  pinMode(PIN_LORA_M0, OUTPUT);
  pinMode(PIN_LORA_M1, OUTPUT);
  pinMode(PIN_LORA_AUX, INPUT);
  digitalWrite(PIN_LORA_M0, LOW);
  digitalWrite(PIN_LORA_M1, LOW);
  Serial2.begin(CFG_BAUD, SERIAL_8N1, PIN_LORA_RX, PIN_LORA_TX);
  delay(100);

  runCheck();
}

// Funktest unabhängig von Master- und Slave-Firmware:
// s = alle 2 s ein Testpaket senden, r = alles Empfangene ausgeben.
enum class Mode : uint8_t { Idle, Send, Receive };
Mode mode = Mode::Idle;
uint32_t lastSendMs = 0;
uint32_t sendCount = 0;
uint32_t rxBytes = 0;

void printHelp() {
  Serial.println("Tasten: Enter = Check, k = Schlüssel 00 00, s = Senden, r = Empfangen");
}

void loop() {
  if (Serial.available()) {
    delay(50);  // ganze Eingabezeile abwarten
    char cmd = 0;
    while (Serial.available()) {
      char c = (char)Serial.read();
      if (c != '\r' && c != '\n' && cmd == 0) cmd = c;
    }
    if (cmd == 'k' || cmd == 'K') {
      mode = Mode::Idle;
      writeKeyZero();
    } else if (cmd == 's' || cmd == 'S') {
      e220::enterNormalMode(PINS);
      mode = Mode::Send;
      sendCount = 0;
      Serial.println("SENDEN: alle 2 s ein Testpaket. Enter = Stopp.");
    } else if (cmd == 'r' || cmd == 'R') {
      e220::enterNormalMode(PINS);
      while (Serial2.available()) Serial2.read();
      mode = Mode::Receive;
      rxBytes = 0;
      Serial.println("EMPFANGEN: alle empfangenen Bytes werden ausgegeben. Enter = Stopp.");
    } else if (mode != Mode::Idle) {
      mode = Mode::Idle;
      Serial.println("Stopp.");
      printHelp();
    } else {
      runCheck();
      printHelp();
    }
  }

  if (mode == Mode::Send && millis() - lastSendMs >= 2000) {
    lastSendMs = millis();
    char msg[24];
    int n = snprintf(msg, sizeof(msg), "PING %lu\n", (unsigned long)++sendCount);
    if (!e220::waitAux(PINS)) Serial.println("WARNUNG: AUX bleibt LOW vor dem Senden");
    Serial2.write((const uint8_t*)msg, n);
    Serial2.flush();
    Serial.printf("[%8lu] gesendet: PING %lu\n", (unsigned long)millis(), (unsigned long)sendCount);
  }

  if (mode == Mode::Receive && Serial2.available()) {
    delay(30);  // restliche Bytes des Pakets abwarten
    Serial.printf("[%8lu] empfangen:", (unsigned long)millis());
    String text;
    while (Serial2.available()) {
      uint8_t b = (uint8_t)Serial2.read();
      rxBytes++;
      Serial.printf(" %02X", b);
      text += (b >= 32 && b < 127) ? (char)b : '.';
    }
    Serial.printf("  \"%s\"  (total %lu Byte)\n", text.c_str(), (unsigned long)rxBytes);
  }
}
