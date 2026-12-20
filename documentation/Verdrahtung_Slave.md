# Verdrahtungsplan SLAVE: Fischautomatik (WEMOS LOLIN32 Lite)

> Entwurf. Punkte mit **[prüfen]** sind am Board oder im Schaltplan zu verifizieren, bevor verlötet wird.

Zur Einordnung: Das Foto in diesem Ordner zeigt die Platine von oben. Die Pin-Beschriftung ist auf dem Foto nur teilweise lesbar.

---

## 1. Stromversorgung

```
Powerbank LiPo 10 000 mAh, 5-V-Ausgang (USB)
        │  USB-Kabel
        ▼
USB-C-Buchse des Lolin32 Lite (versorgt das Board)
        │
        ├──► VBUS an der USB-C-Buchse abgegriffen (5 V)
        │         │
        │         └──► Servo (+5 V, dauerhaft)
        │
        ├──► 3.3 V (Regler auf dem Board)
        │         │
        │         ├──► E220, DS18B20
        │         └──► Lastwiderstand 33 Ω ──► BC337 ──► GND (Lastpuls, GPIO 4)
        │
        └──► GND (Sternpunkt)

Lade-Eingang: Powerbank über USB-C laden (nicht über den Lolin32-Lader).
```

**Regeln:**
- Die Powerbank versorgt das Board über die USB-C-Buchse. Die 5 V für den Servo werden an der Buchse (VBUS) abgegriffen, der Servo hängt dauerhaft daran. Es gibt keinen Schalt-MOSFET. Ohne PWM-Signal zieht das Servo kaum Strom.
- Kein Boost-Regler nötig. Keine NiMH-Zellen im Aufbau.
- Der JST-Stecker des Lolin32 Lite bleibt frei. Er gehört zum Lithium-Lader des Boards, und die Powerbank wird nicht darüber angeschlossen.
- Der Servo wird **nicht** über den 3.3-V-Regler des ESP32 versorgt (Stromspitzen beim Anfahren).
- **Auto-Off:** Viele Powerbanks schalten bei sehr kleinem Strom ab. Die Firmware erzeugt deshalb alle 10 s einen Lastpuls (Standard 5000 ms), auch im Deep-Sleep-Betrieb. Standard ist der WLAN-Puls: Das Funkmodul sucht für die Pulsdauer aktiv nach Netzen (Stromspitzen ca. 150–250 mA). Alternativ oder zusätzlich schaltet GPIO 4 einen Lastwiderstand von 33 Ω an 3.3 V zu (ca. 95 mA). Lastquelle, Dauer (10 bis 5000 ms) und Intervall sind auf der Lasttest-Seite des Slaves einstellbar. Schaltung und Bauteile: [powerbank lastpuls.md](powerbank%20lastpuls.md). Das Verhalten muss mit der konkreten Powerbank gemessen werden.

---

## 2. Masse (GND)

Ein gemeinsamer Sternpunkt für GND: Powerbank-Minus, Servo-GND, ESP32-GND, DS18B20-GND, E220-GND, Neigungsschalter-GND, Ankerschutz-GND.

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
| Schalter-Kontakt 1 | GPIO 32 |
| Schalter-Kontakt 2 | GND |

Interner Pull-Up (`INPUT_PULLUP`). LOW = geneigt. GPIO 32 ist RTC-fähig und weckt aus dem Deep-Sleep.

---

## 5. Ankerschutz-Schalter

| Anschluss | Verbindung |
|---|---|
| Schalter-Kontakt 1 | GPIO 17 |
| Schalter-Kontakt 2 | GND |

- Interner Pull-Up (`INPUT_PULLUP`, ca. 45 kΩ). LOW = Kontakt **geschlossen**, HIGH = **offen**.
- Bei langer Leitung zum Schalter zusätzlich einen externen Pull-Up **10 kΩ** nach 3.3 V und **100 nF** gegen GND direkt am Board setzen.
- GPIO 17 ist kein RTC-Pin: Ein Wechsel am Schalter weckt den Slave nicht. Der Zustand wird bei jedem LoRa-Paket gelesen (Telemetrie im Sendeintervall und Neigungsalarm) und an den Master übertragen.
- Anzeige: Slave-Hauptseite (Signale) und Master-HMI (Slave-Karte) als „Ankerschutz: geschlossen / offen“. Datenfeld `anchorswitch` (`true` = geschlossen). Am Master steht „–“, solange der Slave den Zustand nicht meldet (z. B. ältere Firmware).

---

## 6. Temperatur (2 × DS18B20)

Beide Sensoren am selben Bus:

| Leitung | Verbindung |
|---|---|
| VDD (rot) | 3.3 V (Pad „3U“ / 3V3) |
| GND (schwarz) | GND |
| DATA (gelb) | GPIO 16 |

- Ein gemeinsamer Pull-Up **4.7 kΩ** zwischen DATA und 3.3 V (nur einmal im Bus).
- Sensor „Luft“ und Sensor „Wasser“: Standard-Adressen in `shared/devices.json` (`ds_air`, `ds_water`). Die Zuordnung lässt sich auf der Seite „Temperaturen“ des Slaves ändern (gespeichert in `/temps.json`). Ohne Adresse gilt die Busreihenfolge. Namen: Standard in `shared/devices.json` (`name_air`, `name_water`), eigene Namen auf dem Master unter „Slaves“.
- Wassersensor: wasserdicht vergossene Version verwenden.

---

## 7. LoRa E220-900T22D

| E220-Pin | Verbindung |
|---|---|
| GND | GND |
| VCC | 3.3 V (Pad „3U“ / 3V3) |
| AUX | GPIO 33 (Eingang) |
| TXD | GPIO 25 (RX2 am ESP32) |
| RXD | GPIO 26 (TX2 am ESP32) |
| M1 | GPIO 27 |
| M0 | GPIO 14 |

**Versorgung:** 3.3 V aus dem Regler des Lolin32 Lite. Beim Senden mit 22 dBm zieht das Modul kurz ca. 100–130 mA. Einen Stützkondensator (100–470 µF, Elko) nahe am Modul zwischen VCC und GND setzen, damit die Stromspitzen den 3.3-V-Regler nicht einbrechen lassen.

**Logikpegel:** Der E220 arbeitet mit 3.3 V-Logik. Die Leitungen vom ESP32 passen direkt, ein Pegelwandler ist nicht nötig.

**Konfiguration vor dem Einbau:** 9600 Baud, 8N1, Transparent-Modus, Kanal und Adresse passend zum Gegenmodul. Master und Slave schreiben die Soll-Konfiguration aus `shared/e220.h` beim Start ins Modul (nur bei Abweichung). Prüfen mit dem Werkzeug `tools/e220_check` (Env `e220_check`), siehe [E220-Konfigurationscheck.md](E220-Konfigurationscheck.md).

---

## 8. Übersicht Pin-Belegung

| GPIO | Funktion | Richtung | Hinweis |
|---|---|---|---|
| 4 | Lastpuls (BC337) | Ausgang | über 270 Ω an die Basis, RTC, im Deep-Sleep nach GND gezogen |
| 13 | Servo PWM | Ausgang | |
| 14 | LoRa M0 | Ausgang | gibt beim Booten kurz Signale aus, unkritisch |
| 16 | DS18B20 Bus | Ein-/Ausgang | Pull-Up 4.7 kΩ, kein Strapping-Pin |
| 17 | Ankerschutz-Schalter | Eingang | Pull-Up intern, LOW = geschlossen, weckt nicht |
| 22 | Onboard-LED | Ausgang | Active LOW, leuchtet bei aktivem Lastausgang und Neigungsalarm, blinkt bei WLAN |
| 25 | LoRa RX (RX2) | Eingang | ← E220 TXD |
| 26 | LoRa TX (TX2) | Ausgang | → E220 RXD |
| 27 | LoRa M1 | Ausgang | |
| 32 | Neigungsschalter | Eingang | RTC, Pull-Up, weckt |
| 33 | LoRa AUX | Eingang | |

---

## 9. Vor dem ersten Einschalten

1. Sichtprüfung auf Kurzschlüsse zwischen +5 V, 3.3 V und GND (Multimeter, Durchgang).
2. Nur USB anschliessen, Powerbank noch nicht aufstecken: Servo darf nicht zucken, LoRa-Verhalten prüfen.
3. Danach Powerbank anschliessen und Auto-Off im Deep-Sleep prüfen (Strommessgerät, Dauer bis zur Abschaltung).
4. DS18B20-Adressen auslesen (Seite „Temperaturen“ oder Log) und in `shared/devices.json` eintragen.
5. Ankerschutz-Schalter betätigen und die Anzeige auf der Slave-Hauptseite prüfen („geschlossen“ / „offen“).

---

## Offene Punkte

- Abgriff VBUS an der USB-C-Buchse: Lötpunkt festlegen, Leiterbahn und Buchse für den Servo-Anlaufstrom ausreichend? [prüfen]
- Auto-Off-Verhalten der gewählten Powerbank bei dem Strom im Deep-Sleep und dem Lastpuls (nötige Dauer und Intervall)
- Verhalten bei Frost (Kapazität und Abschaltung der LiPo-Powerbank)
- Gehäuse und Wasserdichtigkeit der Sensoren und Steckverbindungen
