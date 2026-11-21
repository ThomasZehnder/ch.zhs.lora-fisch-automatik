# Verdrahtungsplan: Master (WEMOS LOLIN32 Lite)

> Entwurf. Punkte mit **[prüfen]** sind am Board oder im Schaltplan zu verifizieren, bevor verlötet wird.

Der Master empfängt die Telemetrie der Slaves über LoRa, zeigt sie im Webfrontend an und löst bei Alarm den Summer aus. Die LoRa-Verdrahtung ist identisch mit dem Slave, siehe [Verdrahtung_Slave.md](Verdrahtung_Slave.md).

---

## 1. Stromversorgung

Der Master wird über die USB-C-Buchse des Lolin32 Lite mit 5 V versorgt, z. B. über ein USB-Netzteil.

- Das Netzteil muss genug Strom liefern. Für WLAN, LoRa-Sendespitzen und Summer ist das Netzteil entsprechend zu wählen. [prüfen: Strombedarf, Netzteil-Leistung]
- Der Master ist ortsfest und braucht keinen Deep-Sleep, die Versorgung läuft dauerhaft.
- Der Master hat keine Powerbank und keinen Akku. Der JST-Stecker bleibt frei.

---

## 2. Masse (GND)

Ein gemeinsamer GND für: Netzteil-Minus, ESP32-GND, E220-GND, Summer-GND, Quittier-Taster (Gegenkontakt).

---

## 3. Summer (aktiver Piezo)

| Anschluss | Verbindung |
|---|---|
| Summer + | GPIO 19 |
| Summer − | GND |

- Aktiver Piezo, HIGH = an (`PIN_SUMMER`).
- Der GPIO liefert nur wenige mA. [prüfen: Stromaufnahme des Summers im Datenblatt] Falls der Summer mehr zieht, einen Transistor (z. B. BC337 mit Basiswiderstand, wie beim Lastpuls) zwischen GPIO und Summer setzen.

---

## 4. Quittier-Taster

| Anschluss | Verbindung |
|---|---|
| Taster Kontakt 1 | GPIO 23 |
| Taster Kontakt 2 | GND |

- Interner Pull-up (`INPUT_PULLUP`). Gedrückt = LOW.
- Entprellung in der Firmware: 50 ms (`ACK_DEBOUNCE_MS`).

---

## 5. Lebenszeichen-LED

- Blaue Onboard-LED auf GPIO 22, Active LOW. Kein externer Anschluss nötig.
- Blinkt kurz alle 5 s, damit man sieht, dass der Master läuft.

---

## 6. LoRa E220-900T22D

| E220-Pin | Verbindung |
|---|---|
| VCC | 3.3 V oder 5 V [prüfen: Datenblatt, Versorgungsbereich des Moduls] |
| GND | GND |
| TXD | GPIO 32 (RX2 am ESP32) |
| RXD | GPIO 33 (TX2 am ESP32) |
| M0 | GPIO 26 |
| M1 | GPIO 25 |
| AUX | GPIO 35 (Eingang, nur Input am ESP32) |

**Antenne:** Vor dem Einschalten anschrauben. Ohne Antenne nicht senden, das Modul kann beschädigt werden.

**Logikpegel:** 3.3 V-Logik, Leitungen passen direkt.

**Konfiguration:** Master und Slave schreiben die Soll-Konfiguration aus `shared/e220.h` beim Start ins Modul. Prüfen mit `tools/e220_check`, siehe [E220-Konfigurationscheck.md](E220-Konfigurationscheck.md).

---

## 7. Übersicht Pin-Belegung

| GPIO | Funktion | Richtung | Hinweis |
|---|---|---|---|
| 19 | Summer | Ausgang | aktiv HIGH |
| 22 | Onboard-LED | Ausgang | Active LOW |
| 23 | Quittier-Taster | Eingang | Pull-up, gegen GND |
| 25 | LoRa M1 | Ausgang | |
| 26 | LoRa M0 | Ausgang | |
| 32 | LoRa RX (RX2) | Eingang | |
| 33 | LoRa TX (TX2) | Ausgang | |
| 35 | LoRa AUX | Eingang | nur Input, kein interner Pull-up |

---

## 8. Vor dem ersten Einschalten

1. Sichtprüfung auf Kurzschlüsse zwischen +5 V, 3.3 V und GND (Multimeter, Durchgang).
2. Antenne am E220 anschrauben.
3. Erst ohne Summer testen: Quittier-Taster und Webfrontend prüfen.
4. Danach den Summer anschliessen und Alarm auslösen. Lautstärke und Stromaufnahme messen.

---

## Offene Punkte

- Netzteil für den Master: Leistung und Qualität [prüfen]
- Pad-Bezeichnung für 5 V am Lolin32 Lite [prüfen]
- Versorgungsspannung E220 (3.3 V oder 5 V) [prüfen]
- Stromaufnahme des Summers und ob ein Transistor nötig ist [prüfen]
- Gehäuse und Montageort
