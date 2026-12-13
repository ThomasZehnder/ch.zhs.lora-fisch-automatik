# E220-Konfiguration und Prüfprogramm

Die Konfiguration des LoRa-Moduls E220-900T22D ist an **einer** Stelle festgelegt: [`shared/e220.h`](../shared/e220.h) (`e220::SOLL`). Master und Slave schreiben sie beim Start ins Modul, das Prüfprogramm vergleicht das Modul damit.

---

## 1. Soll-Konfiguration

| Parameter | Soll | Register |
|---|---|---|
| Adresse | 0x0000 | 00H, 01H |
| UART | 9600 Baud, 8N1 | 02H |
| Luft-Datenrate | 2.4k (langsamste, robusteste Stufe) | 02H |
| Paketgrösse | 200 Byte (Protokollpaket: 26 Byte) | 03H |
| RSSI Umgebung | aus | 03H |
| Sendeleistung | 22 dBm | 03H |
| Kanal | 18 → 868.125 MHz | 04H |
| RSSI-Byte anhängen | ein (Feldstärke je empfangenem Paket) | 05H |
| Übertragungsmodus | Transparent | 05H |
| LBT | aus | 05H |
| WOR-Zyklus | 2000 ms (ohne Bedeutung, WOR wird nicht genutzt) | 05H |

Soll-Bytes: `00 00 62 00 12 83`. Abweichend von den Werkseinstellungen laut Datenblatt (`00 00 62 00 17`, Kanal 23): Kanal 18 (868.125 MHz) und RSSI-Byte ein (REG3 Bit 7).

Der Schlüssel (06H, 07H) wird nicht geschrieben und bleibt, wie er im Modul ist.

**Sendeleistung:** Im Band 868.0–868.6 MHz sind max. 25 mW ERP (14 dBm) zulässig. 22 dBm liegt darüber. [prüfen: Leistung in `shared/e220.h` (`POWER_22DBM`) anpassen]

Änderungen nur in `shared/e220.h`, danach Master **und** Slave neu flashen.

---

## 2. Verhalten von Master und Slave

Beim Start (`e220::ensureConfig`):

1. Modul in den Konfigurationsmodus (M0 = M1 = HIGH, AUX abwarten).
2. Register 00H–05H lesen (`C1 00 06`).
3. Stimmt alles mit dem Soll überein: nichts schreiben.
4. Bei Abweichung: Soll dauerhaft schreiben (`C0 00 06 …`), zurückgelesen und kontrolliert.
5. Zurück in den Betriebsmodus (Master: Normalbetrieb, Slave: Schlafmodus).

Weil nur bei Abweichung geschrieben wird, wird der Speicher im Modul nicht bei jedem Start beschrieben.

- **Master:** bei jedem Start.
- **Slave:** nur beim Kaltstart (Einschalten, Reset), nicht beim Aufwachen aus dem Deep-Sleep.

Ausgabe im Seriellen Monitor:

| Meldung | Bedeutung |
|---|---|
| `E220: Konfiguration stimmt` | Modul hatte bereits das Soll |
| `E220: Abweichung, ist …, schreibe Soll` / `… geschrieben und kontrolliert` | Modul wurde korrigiert |
| `E220: Konfiguration nicht lesbar` | keine Antwort, Verdrahtung prüfen |
| `E220: Schreiben fehlgeschlagen` / `Kontrolle … fehlgeschlagen` | Modul hat das Soll nicht übernommen |

Die Firmware läuft in allen Fällen weiter.

---

## 3. Prüfprogramm `e220_check`

- Quelle: [`tools/e220_check/main_e220_check.cpp`](../tools/e220_check/main_e220_check.cpp)
- PlatformIO-Env: `e220_check_master` bzw. `e220_check_slave`
- Pins: je nach Env aus `master/include/config.h` oder `slave/include/config.h`. Master und Slave sind gleich verdrahtet: TXD → GPIO 25, RXD → GPIO 26, M0 → GPIO 14, M1 → GPIO 27, AUX → GPIO 33. Siehe [Verdrahtung_Master.md](Verdrahtung_Master.md) und [Verdrahtung_Slave.md](Verdrahtung_Slave.md), E220-Abschnitt.

Das Programm liest die im Modul gespeicherte Konfiguration und vergleicht sie Feld für Feld mit `e220::SOLL`. Es **schreibt nichts**.

### Bedienung

1. Modul stromlos machen (USB ab- und wieder anstecken). Damit ist sicher, dass das Modul die gespeicherte (persistierte) Konfiguration geladen hat.
2. Bauen und flashen:
   ```
   pio run -e e220_check -t upload
   ```
3. Seriellen Monitor öffnen (115200 Baud):
   ```
   pio device monitor -e e220_check
   ```
4. **Enter** im Monitor liest erneut.
5. Nacheinander das Master-Modul und das Slave-Modul prüfen.

Danach wieder die normale Firmware (`lolin32_master` bzw. `lolin32_slave`) flashen.

**Typischer Ablauf für ein neues Modul:** Master- oder Slave-Firmware einmal starten (schreibt das Soll), Gerät stromlos machen, `e220_check` flashen und prüfen.

### Beispielausgabe

Beispiel, nicht am Modul aufgenommen:

```
=== E220-900T22D Konfigurations-Check ===
Pins: RX 32, TX 33, M0 26, M1 25, AUX 35
Für einen Persistenz-Test das Modul vorher stromlos machen (USB ab- und anstecken).

Konfigurationsmodus (M0 = HIGH, M1 = HIGH) ...
Antwort roh (C1 00 06): C1 00 06 00 00 62 00 12 83

Parameter            Ist (Modul)            Soll (e220.h)
--------------------------------------------------------------------------
Adresse              0x0000                 0x0000                 OK
UART Baudrate        9600                   9600                   OK
UART Parität         8N1                    8N1                    OK
Luft-Datenrate       2.4k                   2.4k                   OK
Paketgrösse          200 Byte               200 Byte               OK
RSSI Umgebung        aus                    aus                    OK
Sendeleistung        22 dBm                 22 dBm                 OK
Kanal                18 (868.125 MHz)       18 (868.125 MHz)       OK
RSSI-Byte anhängen   ein                    ein                    OK
Übertragungsmodus    Transparent            Transparent            OK
LBT                  aus                    aus                    OK
WOR-Zyklus           2000 ms                2000 ms                OK
--------------------------------------------------------------------------
Ist-Bytes : 00 00 62 00 12 83
Soll-Bytes: 00 00 62 00 12 83

ERGEBNIS: OK, gespeicherte Konfiguration entspricht dem Soll

Zurück im Normalbetrieb. Enter = erneut lesen.
```

### Fehlerbilder

| Meldung | Mögliche Ursache |
|---|---|
| `FEHLER: keine oder fehlerhafte Antwort` | TXD/RXD vertauscht, keine Versorgung, GND fehlt, M0/M1 nicht verbunden |
| `WARNUNG: AUX bleibt LOW nach Moduswechsel` | AUX nicht verbunden, Modul nicht bereit |
| `ERGEBNIS: … ABWEICHUNG(EN)` | Modul wurde noch nie von Master/Slave konfiguriert, Schreiben fehlgeschlagen oder Modul hat die Konfiguration nicht gespeichert |

---

## 4. Grenzen

- Die Registerbelegung folgt dem Datenblatt des E220-900T22D. Bei anderen E220-Varianten (z. B. 400 MHz) stimmen Frequenzformel und Sendeleistung nicht.
- Der Schlüssel (CRYPT) ist nur schreibbar und wird weder geprüft noch gesetzt.
