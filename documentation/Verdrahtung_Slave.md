# Verdrahtungsplan: Fischautomatik (WEMOS LOLIN32 Lite)

> Entwurf. Punkte mit **[prüfen]** sind am Board oder im Schaltplan zu verifizieren, bevor verlötet wird.

Zur Einordnung: Das Foto in diesem Ordner zeigt die Platine von oben. Die Pin-Beschriftung ist auf dem Foto nur teilweise lesbar.

---

## 1. Stromversorgung

```
Powerbank LiPo 10 000 mAh, 5-V-Ausgang (USB)
        │
        ├──► 5-V-Pad des Lolin32 Lite (VBUS / 5V)   [prüfen: Pad-Bezeichnung]
        │         │
        │         └──► Servo (+5 V, dauerhaft)
        │
        └──► GND (Sternpunkt)

Lade-Eingang: Powerbank über USB-C laden (nicht über den Lolin32-Lader).
```

**Regeln:**
- Die Powerbank hängt am 5-V-Pad. Der Servo hängt dauerhaft an derselben 5-V-Leitung. Es gibt keinen Schalt-MOSFET. Ohne PWM-Signal zieht das Servo kaum Strom.
- Kein Boost-Regler nötig. Keine NiMH-Zellen im Aufbau.
- Der JST-Stecker des Lolin32 Lite bleibt frei. Er gehört zum Lithium-Lader des Boards, und die Powerbank wird nicht darüber angeschlossen.
- Der Servo wird **nicht** über den 3.3-V-Regler des ESP32 versorgt (Stromspitzen beim Anfahren).
- **Auto-Off:** Viele Powerbanks schalten bei sehr kleinem Strom ab. Die Firmware hält den Strom durch kurze Servo-Hübe im 10-s-Takt über der Schwelle. Das Verhalten muss mit der konkreten Powerbank gemessen werden.

---

## 2. Masse (GND)

Ein gemeinsamer Sternpunkt für GND: Powerbank-Minus, Servo-GND, ESP32-GND, DS18B20-GND, E220-GND, Neigungsschalter-GND.

---

## 3. Servo

| Anschluss | Verbindung |
|---|---|
| Servo +5 V | 5-V-Leitung (dauerhaft) |
| Servo Signal | GPIO 13 (PWM, 50 Hz) |
| Servo GND | Sternpunkt-GND |

**Logik:** Das Servo wird über das PWM-Signal angesteuert. Ohne Signal bleibt es ohne Ansteuerung. Der Motor wird nicht betromt und keine Drehmoment.

---

## 4. Neigungsschalter (SW-520D)

| Anschluss | Verbindung |
|---|---|
| Schalter-Kontakt 1 | GPIO 27 |
| Schalter-Kontakt 2 | GND |

Interner Pull-Up (`INPUT_PULLUP`). LOW = geneigt. GPIO 27 ist RTC-fähig und weckt aus dem Deep-Sleep.

---

## 5. Temperatur (2 × DS18B20)

Beide Sensoren am selben Bus:

| Leitung | Verbindung |
|---|---|
| VDD (rot) | 3.3 V (Pad „3U“ / 3V3) |
| GND (schwarz) | GND |
| DATA (gelb) | GPIO 14 |

- Ein gemeinsamer Pull-Up **4.7 kΩ** zwischen DATA und 3.3 V (nur einmal im Bus).
- Sensor „Luft“ und Sensor „Wasser“: Adressen nach dem ersten Start notieren und in `include/config.h` eintragen.
- Wassersensor: wasserdicht vergossene Version verwenden.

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

**Logikpegel:** Der E220 arbeitet mit 3.3 V-Logik. Die Leitungen vom ESP32 passen direkt, ein Pegelwandler ist nicht nötig.

**Konfiguration vor dem Einbau:** 9600 Baud, 8N1, Transparent-Modus, Kanal und Adresse passend zum Gegenmodul. Master und Slave schreiben die Soll-Konfiguration aus `shared/e220.h` beim Start ins Modul (nur bei Abweichung). Prüfen mit dem Werkzeug `tools/e220_check` (Env `e220_check`), siehe [E220-Konfigurationscheck.md](E220-Konfigurationscheck.md).

---

## 7. Übersicht Pin-Belegung

| GPIO | Funktion | Richtung | Hinweis |
|---|---|---|---|
| 4 | Lastpuls (BC337) | Ausgang | RTC, im Deep-Sleep nach GND gezogen |
| 13 | Servo PWM | Ausgang | |
| 14 | DS18B20 Bus | Ein-/Ausgang | Pull-Up 4.7 kΩ |
| 22 | Onboard-LED | Ausgang | Active LOW |
| 25 | LoRa M1 | Ausgang | RTC-fähig |
| 26 | LoRa M0 | Ausgang | |
| 27 | Neigungsschalter | Eingang | RTC, Pull-Up, weckt |
| 32 | LoRa RX (RX2) | Eingang | |
| 33 | LoRa TX (TX2) | Ausgang | |
| 35 | LoRa AUX | Eingang | nur Input, kein interner Pull-up |

---

## 8. Vor dem ersten Einschalten

1. Sichtprüfung auf Kurzschlüsse zwischen +5 V, 3.3 V und GND (Multimeter, Durchgang).
2. Nur USB anschliessen, Powerbank noch nicht aufstecken: Servo darf nicht zucken, LoRa-Verhalten prüfen.
3. Danach Powerbank anschliessen und Auto-Off im Deep-Sleep prüfen (Strommessgerät, Dauer bis zur Abschaltung).
4. DS18B20-Adressen auslesen und in `include/config.h` eintragen.

---

## Offene Punkte

- Pad-Bezeichnung für 5 V am Lolin32 Lite [prüfen]
- Versorgungsspannung E220 (3.3 V oder 5 V) [prüfen]
- Auto-Off-Verhalten der gewählten Powerbank bei dem Strom im Deep-Sleep und den Hüben
- Verhalten bei Frost (Kapazität und Abschaltung der LiPo-Powerbank)
- Gehäuse und Wasserdichtigkeit der Sensoren und Steckverbindungen
