# Verdrahtungsplan: Fischautomatik (WEMOS LOLIN32 Lite)

> Entwurf. Punkte mit **[prüfen]** sind am Board oder im Schaltplan zu verifizieren, bevor verlötet wird.

Zur Einordnung: Das Foto in diesem Ordner zeigt die Platine von oben. Die Pin-Beschriftung ist auf dem Foto nur teilweise lesbar.

---

## 1. Stromversorgung

```
4 × NiMH (1.2 V, 3000 mAh) in Serie  →  4.8 V nominal (4.0–5.8 V)
        │
        ├──► Boost-Regler 5 V (Enable-Pin, geringer Ruhestrom)
        │         │
        │         ├──► 5 V-Pad des Lolin32 Lite (VBUS / 5V)   [prüfen: Pad-Bezeichnung]
        │         └──► Servo (+5 V, über P-MOSFET geschaltet)
        │
        └──► Spannungsteiler 100 kΩ / 100 kΩ → GPIO 34 (Batteriemessung)

Lade-Eingang: externes NiMH-Ladegerät (nicht über den Lolin32-Lader)
```

**Regeln:**
- Die NiMh-Zellen gehen **nicht** an den JST-Stecker des Lolin32 Lite. Dieser gehört zum Lithium-Lader.
- Der Servo wird **nicht** über den 3.3-V-Regler des ESP32 versorgt (Stromspitzen beim Anfahren).
- Der Boost-Enable-Pin sitzt am Boost-Regler (nicht am Lolin32). Die Leitung geht zu GPIO 25 (Vorschlag). EN braucht einen Pull-Down (100 kΩ nach GND), damit der Boost im Deep-Sleep sicher aus ist.

---

## 2. Masse (GND)

Ein gemeinsamer Sternpunkt für GND: Akku-Minus, Boost-GND, Servo-GND, ESP32-GND, DS18B20-GND, E220-GND, Spannungsteiler-GND, Neigungsschalter-GND.

---

## 3. Servo

| Anschluss | Verbindung |
|---|---|
| Servo +5 V | Boost-Ausgang über P-MOSFET (Source am Boost, Drain am Servo) |
| Servo Signal | GPIO 13 (PWM, 50 Hz) |
| Servo GND | Sternpunkt-GND |
| MOSFET Gate | GPIO 12 über Widerstand 10 kΩ nach +5 V (Pull-Up) |

**Logik:** GPIO 12 = LOW schaltet das Servo ein (P-Kanal). Im Code: `SERVO_POWER_ON = LOW`.

**Hinweis:** GPIO 12 ist ein Strapping-Pin. Der Pull-Up gegen +5 V verhindert, dass der Pin beim Start den Flash-Spannungsmodus umschaltet. [prüfen beim ersten Start]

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
| TXD | GPIO 16 (RX2 am ESP32) |
| RXD | GPIO 17 (TX2 am ESP32) |
| M0 | GPIO 4 |
| M1 | GPIO 2 |
| AUX | GPIO 15 (Eingang) |

**Logikpegel:** Der E220 arbeitet mit 3.3 V-Logik. Die Leitungen vom ESP32 passen direkt, ein Pegelwandler ist nicht nötig.

**Konfiguration vor dem Einbau:** 9600 Baud, 8N1, Transparent-Modus, Kanal und Adresse passend zum Gegenmodul. [prüfen mit Konfigurationssoftware]

---

## 7. Batteriemessung

```
Akku+ ──[ 100 kΩ ]──┬──[ 100 kΩ ]── GND
                    │
                  GPIO 34
```

Teilerverhältnis 1:2. Bei 5.8 V liegen am Pin ca. 2.9 V (ADC-Bereich bei 11 dB ca. 3.1 V). Umrechnung im Code: `Vbat = Vadc × 2`. GPIO 34 ist ein reiner Eingang, das ist für die Messung ausreichend.

---

## 8. Übersicht Pin-Belegung

| GPIO | Funktion | Richtung | Hinweis |
|---|---|---|---|
| 2 | LoRa M1 | Ausgang | Strapping-Pin |
| 4 | LoRa M0 | Ausgang | |
| 12 | Servo-MOSFET | Ausgang | Strapping-Pin, Pull-Up gegen 5 V |
| 13 | Servo PWM | Ausgang | |
| 14 | DS18B20 Bus | Ein-/Ausgang | Pull-Up 4.7 kΩ |
| 15 | LoRa AUX | Eingang | Strapping-Pin |
| 16 | LoRa RX (RX2) | Eingang | |
| 17 | LoRa TX (TX2) | Ausgang | |
| 22 | Onboard-LED | Ausgang | Active LOW |
| 27 | Neigungsschalter | Eingang | RTC, Pull-Up, weckt |
| 34 | Batteriemessung | Eingang | Nur Eingang, Teiler 1:2 |
| 25 | Boost-Enable (EN) | Ausgang | Vorschlag, Pull-Down 100 kΩ nach GND |

---

## 9. Vor dem ersten Einschalten

1. Sichtprüfung auf Kurzschlüsse zwischen +5 V, 3.3 V und GND (Multimeter, Durchgang).
2. Nur USB anschliessen, Boost noch ohne Akku: Servo darf nicht zucken, LoRa-LED-Verhalten prüfen.
3. Erst danach Akku und Boost anschliessen, Stromaufnahme im Wartungsmodus messen.
4. DS18B20-Adressen auslesen und in `include/config.h` eintragen.

---

## Offene Punkte

- Pad-Bezeichnung für 5 V am Lolin32 Lite [prüfen]
- Versorgungsspannung E220 (3.3 V oder 5 V) [prüfen]
- Gehäuse und Wasserdichtigkeit der Sensoren und Steckverbindungen
