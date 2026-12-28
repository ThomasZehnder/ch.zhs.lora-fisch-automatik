# Verdrahtungsplan: Master (WEMOS LOLIN32 Lite)

> Entwurf. Punkte mit **[prüfen]** sind am Board oder im Schaltplan zu verifizieren, bevor verlötet wird.

Der Master empfängt die Telemetrie der Slaves über LoRa, zeigt sie im Webfrontend an und löst bei Alarm den Summer aus. Die LoRa-Verdrahtung ist identisch mit dem Slave, siehe [Verdrahtung_Slave.md](Verdrahtung_Slave.md).

---

## 1. Stromversorgung

Der Master wird über ein USB-C-Kabel an der USB-C-Buchse des Lolin32 Lite von einer Powerbank LiPo 10 000 mAh mit 5-V-Ausgang versorgt. Die Powerbank wird über USB-C geladen, nicht über den Lolin32-Lader.

- Der Master hat WLAN und LoRa dauerhaft aktiv, die Stromaufnahme ist höher als beim Slave. [prüfen: Laufzeit der Powerbank mit dem Master]
- Der Lastpuls (Abschnitt 2a) hält die Powerbank oberhalb ihrer Auto-Off-Schwelle. [prüfen: Auto-Off-Verhalten der Powerbank]
- Der JST-Stecker des Lolin32 Lite bleibt frei.

---

## 2. Masse (GND)

Ein gemeinsamer GND für: Powerbank-Minus (über USB), ESP32-GND, E220-GND, DS18B20-GND, Summer-GND, Quittier-Taster (Gegenkontakt).

---

## 2a. Lastpuls für die Powerbank

Schaltung wie beim Slave, siehe [powerbank lastpuls.md](powerbank%20lastpuls.md):

```
ESP32 GPIO 4 ─[ R_Basis 270 Ω ]──┤  BC337 (NPN)
                                 │
                                 └───┐ Emitter → GND
Kollektor ─[ Lastwiderstand 33 Ω ]── 3.3 V (Regler auf dem Board)
```

- Strom: ca. 95 mA während des Pulses. Der Regler ist linear, die Powerbank sieht an 5 V denselben Strom. Am Widerstand fallen ca. 0.3 W an, einen 0.5-W-Typ verwenden.
- Der Lastpuls belastet den 3.3-V-Regler zusätzlich zu WLAN und LoRa, die beim Master dauerhaft aktiv sind. [prüfen: 3.3 V beim LoRa-Senden während eines Lastpulses messen, auf Neustarts achten]
- Ablauf: im Standard alle 10 s für 5 s Last zuschalten (`LOAD_PULSE_INTERVAL_MS`, `LOAD_PULSE_MS` in `master/include/config.h`). Einstellbar im Webfrontend auf der Seite «Lastpuls».
- Der Master braucht keinen Deep-Sleep, daher keine RTC-Pull-down-Schaltung nötig. Beim Einschalten kann der Pin kurz floaten. [prüfen: ob ein Pull-down-Widerstand (z. B. 10 kΩ Basis nach GND) nötig ist]

---

## 3. Summer (aktiver Piezo)

| Anschluss | Verbindung |
|---|---|
| Summer + | GPIO 19 |
| Summer − | GND |

- Aktiver Piezo, HIGH = an (`PIN_SUMMER`).
- Bei offenem Alarm taktet die Firmware den Summer: 500 ms ein, 500 ms aus (`SUMMER_ON_MS`, `SUMMER_PERIOD_MS` in `master/include/config.h`), bis quittiert. Einen Summer ohne eingebautes Intervall verwenden, sonst überlagern sich die Takte.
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
- Folgt dem Lastausgang (GPIO 4), im Standard 5 s ein, 5 s aus. Daran sieht man auch, dass der Master läuft.

---

## 5a. Temperatur (2 × DS18B20)

Beide Sensoren am selben Bus, wie beim Slave:

| Leitung | Verbindung |
|---|---|
| VDD (rot) | 3.3 V |
| GND (schwarz) | GND |
| DATA (gelb) | GPIO 16 |

- Ein gemeinsamer Pull-Up **4.7 kΩ** zwischen DATA und 3.3 V (nur einmal im Bus).
- Zuordnung und Anzeigenamen in `shared/devices.json` unter `master.temps` (zwei Einträge mit `name` und `ds`):
  ```json
  "master": {
    "temps": [
      { "name": "Temperatur 1", "ds": "28AABBCCDD000011" },
      { "name": "Temperatur 2", "ds": "" }
    ]
  }
  ```
  `ds` ist die Sensoradresse (16 Hex-Zeichen). Leer = der nächste freie Sensor in Busreihenfolge. Änderungen an `devices.json` brauchen neues Flashen der Firmware.
- Im Webfrontend (Seite „Temperaturen“) lassen sich Name und Sensor je Eingang überschreiben. Die Seite zeigt alle gefundenen Sensoren mit Adresse und Messwert. Die Einstellungen liegen im NVS (Namespace `temps`), überstehen uploadfs und gelten sofort. „Standard“ bzw. ein leerer Name = wieder der Eintrag aus `devices.json`.
- Die gefundenen Adressen und die Zuordnung stehen beim Start im Logger.
- Messung alle 10 s (`TEMP_INTERVAL_MS`), Anzeige in der Masterkarte des Webfrontends.

---

## 6. LoRa E220-900T22D

| E220-Pin | Verbindung |
|---|---|
| GND | GND |
| VCC | 3.3 V (Pad „3U“ / 3V3) |
| AUX | GPIO 33 (Eingang) |
| TXD | GPIO 25 (RX2 am ESP32) |
| RXD | GPIO 26 (TX2 am ESP32) |
| M1 | GPIO 27 |
| M0 | GPIO 14 |

**Antenne:** Vor dem Einschalten anschrauben. Ohne Antenne nicht senden, das Modul kann beschädigt werden.

**Versorgung:** 3.3 V aus dem Regler des Lolin32 Lite. Beim Senden mit 22 dBm zieht das Modul kurz ca. 100–130 mA. Einen Stützkondensator (100–470 µF, Elko) nahe am Modul zwischen VCC und GND setzen, damit die Stromspitzen den 3.3-V-Regler nicht einbrechen lassen. Beim Master ist WLAN dauerhaft aktiv (eigene Stromspitzen); bei Resets beim Senden zuerst die 3.3-V-Versorgung prüfen.

**Logikpegel:** 3.3 V-Logik, Leitungen passen direkt.

**Konfiguration:** Master und Slave schreiben die Soll-Konfiguration aus `shared/e220.h` beim Start ins Modul. Prüfen mit `tools/e220_check`, siehe [E220-Konfigurationscheck.md](E220-Konfigurationscheck.md).

---

## 7. Übersicht Pin-Belegung

| GPIO | Funktion | Richtung | Hinweis |
|---|---|---|---|
| 4 | Lastpuls (BC337) | Ausgang | über 270 Ω an die Basis, für die Powerbank |
| 14 | LoRa M0 | Ausgang | gibt beim Booten kurz Signale aus, unkritisch |
| 16 | DS18B20 Bus | Ein-/Ausgang | Pull-Up 4.7 kΩ, kein Strapping-Pin |
| 19 | Summer | Ausgang | aktiv HIGH |
| 22 | Onboard-LED | Ausgang | Active LOW, folgt dem Lastausgang |
| 23 | Quittier-Taster | Eingang | Pull-up, gegen GND |
| 25 | LoRa RX (RX2) | Eingang | ← E220 TXD |
| 26 | LoRa TX (TX2) | Ausgang | → E220 RXD |
| 27 | LoRa M1 | Ausgang | |
| 33 | LoRa AUX | Eingang | |

---

## 8. Vor dem ersten Einschalten

1. Sichtprüfung auf Kurzschlüsse zwischen +5 V, 3.3 V und GND (Multimeter, Durchgang).
2. Antenne am E220 anschrauben.
3. Erst ohne Summer testen: Quittier-Taster und Webfrontend prüfen.
4. Danach den Summer anschliessen und Alarm auslösen. Lautstärke und Stromaufnahme messen.

---

## Offene Punkte

- Versorgung über USB-Powerbank (siehe Abschnitt 1): Laufzeit mit WLAN und LoRa dauerhaft aktiv und Auto-Off-Verhalten [prüfen]
- 3.3-V-Regler: Reserve bei gleichzeitigem WLAN, LoRa-Senden und Lastpuls [prüfen]
- Stromaufnahme des Summers und ob ein Transistor nötig ist [prüfen]
- Gehäuse und Montageort
