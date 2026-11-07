# Entwicklungsplan: Batteriebetriebenes LoRa-Sensorsystem mit ESP32 Lolin32 Lite

## Projekt-Kontext & Hardware-Setup
- **Mikrocontroller:** ESP32 Lolin32 Lite (Low-Power optimiert via CH340, kein permanent stromfressendes Power-LED).
- **Stromversorgung:** 4 × NiMH-Akkuzellen (1.2 V, 3000 mAh) in Serie, Nennspannung 4.8 V (voll ca. 5.6–5.8 V, leer ca. 4.0 V bei 1.0 V/Zelle).
  - **Laden:** Externes NiMH-Ladegerät (mit -ΔV- oder Zeit-/Temperatur-Abschaltung). Der LiPo-Lader des Lolin32 Lite ist für NiMh **nicht** geeignet und wird nicht genutzt.
  - **Kein Laden unter 0 °C:** NiMH darf bei Frost nicht geladen werden, da sonst Zellschäden und Gasung drohen. Laden nur über 0 °C.
  - **Betrieb bei -10 °C:** Die nutzbare Kapazität sinkt deutlich. Zellen müssen für Kälte geeignet sein (Low-Temperature-NiMH-Typ empfohlen), und die Laufzeit ist entsprechend zu reduzieren.
  - **Betrieb:** Der Akku speist direkt einen Spannungsregler auf 5 V (Step-Up/Boost mit geringem Ruhestrom und Enable-Pin, damit er im Deep-Sleep abgeschaltet werden kann). Begründung: Bei Entladung unter ca. 4.4 V fällt der 3.3-V-LDO des ESP32 aus, und die 5-V-Versorgung für das Servo bleibt so stabil.
  - **Selbstentladung:** NiMH verliert ca. 15–30 % pro Monat. Bei längeren Standzeiten vor dem Einsatz nachladen.
- **Ziel-Laufzeit:** Maximal 36 Stunden. Bei 3000 mAh und ca. 90 % nutzbarer Kapazität ergibt das einen mittleren Strom von höchstens ca. 75 mA. Das ist im Deep-Sleep mit ereignisgesteuertem Senden erreichbar. Einzelne Sendevorgänge und Servo-Bewegungen sind die Hauptverbraucher und müssen in einer Strombilanz geprüft werden (Messung mit Multimeter oder Shunt).
- **Peripherie:**
  - Ebyte E220-900T22D LoRa-Modul (UART-Schnittstelle, LLCC68-Chip, softwareseitig auf 868 MHz für Schweden/EU eingestellt).
  - Modellservo (5V, zur Stromersparnis und Stabilität im Deep-Sleep über einen P-Kanal-MOSFET an GPIO 12 geschaltet).
  - Zwei DS18B20 Temperatursensoren (Lufttemperatur und Wassertemperatur, beide am One-Wire-Bus an GPIO 14).
  - SW-520D mechanischer Kugel-Neigungsschalter (an GPIO 27 gegen GND verdrahtet, nutzt internen Pull-Up).
  - Batterieüberwachung (Analog-Eingang an GPIO 34).

---

## Pin-Belegungs-Referenz
- **Ebyte LoRa:** TXD -> GPIO 16 (RX2) | RXD -> GPIO 17 (TX2) | M0 -> GPIO 4 | M1 -> GPIO 2 | AUX -> GPIO 15
- **Modellservo:** PWM -> GPIO 13 | MOSFET Gate -> GPIO 12
- **Temperatur (2 × DS18B20):** Data beider Sensoren -> GPIO 14 (ein gemeinsamer 4.7kΩ Pull-Up gegen 3.3V)
- **Neigungsschalter:** OUT -> GPIO 27 (Nutzt internen `INPUT_PULLUP`)
- **Batterieüberwachung:** Analog-In -> GPIO 34

---

## Phase 1: Modulare Hardware-Tests (Einzelne Prompts an die KI)

### Schritt 1.1: Neigungsschalter & Deep-Sleep Wakeup
* **KI-Prompt:** "Schreibe einen minimalen Arduino C++ Code für das Lolin32 Lite. Der ESP32 soll in den Deep-Sleep versetzt werden. Er soll sofort aufwachen, wenn der mechanische Neigungsschalter SW-520D an GPIO 27 auslöst (Wechsel von HIGH auf LOW durch internen Pull-Up). Nach dem Aufwachen soll die blaue Onboard-LED an GPIO 22 (Active LOW) für 3 Sekunden blinken und das Board schläft wieder ein."

### Schritt 1.2: Servo-Stromversorgung über MOSFET steuern
* **KI-Prompt:** "Schreibe einen Test-Code für ein Modellservo an GPIO 13. Die 5V-Stromversorgung des Servos hängt an einem P-Kanal-MOSFET, dessen Gate von GPIO 12 gesteuert wird. Nach dem Aufwachen soll GPIO 12 auf HIGH (oder LOW, je nach P-Kanal Logik) gezogen werden, um das Servo einzuschalten. Warte 200ms, fahre das Servo von 0 auf 90 Grad und wieder zurück. Schalte danach das Servo über GPIO 12 wieder komplett stromlos."

### Schritt 1.3: Ebyte LoRa-Modul initialisieren & Senden (UART2)
* **KI-Prompt:** "Schreibe einen Code, um das Ebyte E220-Modul über Hardware-Serial2 (Pins 16 und 17) des ESP32 anzusprechen. Die Steuerpins M0 (GPIO 4) und M1 (GPIO 2) sollen im Normalbetrieb auf LOW gesetzt werden. Sende alle 5 Sekunden eine Test-Nachricht 'Hello LoRa' über die serielle Schnittstelle. Lies den AUX-Pin (GPIO 15) aus, um sicherzustellen, dass das Modul vor dem Senden nicht ausgelastet ist."

### Schritt 1.4: Temperaturen (2 × DS18B20) & Batterie (GPIO 34) auslesen
* **KI-Prompt:** "Schreibe einen Code, der die Temperaturen zweier DS18B20 Sensoren an GPIO 14 (Lufttemperatur und Wassertemperatur, mittels DallasTemperature-Bibliothek, Sensoren über ihre feste Adresse ansprechen) ausliest. Gleichzeitig soll die analoge Spannung an GPIO 34 gemessen und über die Spannungsteiler-Formel in die tatsächliche Akkuspannung (Bereich ca. 4.0 V leer bis 5.8 V voll für 4 × NiMH) umgerechnet werden. Gib beide Werte im Seriellen Monitor aus."

**Spannungsteiler (Batterie-Messung):** Der Akku liefert bis ca. 5.8 V, der ADC von GPIO 34 verträgt bei 11 dB Dämpfung nur ca. 3.1 V. Ein Teiler 100 kΩ (oben, zum Akku+) und 100 kΩ (unten, nach GND) halbiert die Spannung auf max. ca. 2.9 V. Der Messwert wird mit `Vbat = Vadc * 2` umgerechnet. Der Teiler verbraucht ca. 29 µA; wenn nötig, den Teiler über einen MOSFET oder GPIO schaltbar machen.

**Hinweis:** NiMH hat eine flache Entladekurve (1.2 V bis kurz vor Ende). Die Spannung ist daher nur eine grobe Ladezustandsanzeige. Für eine genauere Anzeige ist eine Coulomb-Zählung nötig.

---

## Phase 2: System-Integration & Logik-Zusammenführung

* **KI-Prompt für den finalen Code:** 
  "Führe nun alle vorherigen Schritte zu einem einzigen, robusten Produktions-Code zusammen. Die Programmlogik soll wie folgt ablaufen:
  1. Der ESP32 befindet sich im Deep-Sleep. Das Ebyte-LoRa-Modul schläft ebenfalls (M0=HIGH, M1=HIGH), das Servo ist über den MOSFET stromlos.
  2. Der mechanische Neigungsschalter an GPIO 27 löst aus und weckt den ESP32 per Hardware-Interrupt auf.
  3. Nach dem Aufwachen wartet das System 50ms (Software-Entprellung des Kugelschalters) und überprüft, ob die Neigung stabil ist.
  4. Der ESP32 schaltet das Ebyte LoRa-Modul in den Normalmodus (M0=LOW, M1=LOW) und weckt das Modellservo über den MOSFET (GPIO 12).
  5. Das System liest die aktuelle Luft- und Wassertemperatur (2 × DS18B20) und die Batteriespannung (GPIO 34) aus.
  6. Das Modellservo führt seine mechanische Bewegung aus (0 auf 90 Grad und zurück) und wird danach sofort wieder per MOSFET abgeschaltet.
  7. Die Sensordaten (Lufttemperatur, Wassertemperatur, Spannung, Event-Trigger) werden in ein kompaktes Datenpaket gepackt und über das Ebyte LoRa-Modul (UART2) abgeschickt. Es wird gewartet, bis der AUX-Pin wieder HIGH signalisiert (Sendevorgang beendet).
  8. Das Ebyte-Modul wird wieder in den Sleep-Modus versetzt (M0=HIGH, M1=HIGH).
  9. Der ESP32 legt sich wieder in den Deep-Sleep und wartet auf das nächste Neigungs-Event."

### Aufweck-Quellen (Stand Umsetzung)
- **Neigungsschalter (GPIO 27):** Weckt sofort. Das Aufwachen durch LOW gilt als Ereignis. Es werden nur die Messwerte per LoRa gesendet, **kein Servo-Zyklus**. Danach wieder Deep-Sleep. Gleiches Verhalten im WLAN-Betrieb.
- **Timer (alle 30 s, Ruhe-Phase):** Weckt den ESP32 nach der 30-s-Pause. Dann laufen Jigging-Phasen 1–3 (ca. 8 s wach), das LoRa-Senden, und Phase 4 als Deep-Sleep mit Servo stromlos. Das Intervall steht in `include/config.h` (`AUTO_INTERVAL_US`, aus `JIG_PAUSE_MS`). Der Servo bewegt sich nur bei diesem Timer-Zyklus.
- **Kaltstart:** WLAN-Suche (30 s), ohne Erfolg Deep-Sleep. Mit Erfolg Wartungsmodus (siehe `PLAN_Webmonitoring.md`).

**Strom:** Der Minuten-Takt verbraucht deutlich mehr als reines Warten auf die Neigung. Das ist bei 3000 mAh mit einer Strombilanz zu prüfen (Messung mit Multimeter oder Shunt). Die grobe Schätzung liegt bei ca. 15–20 mAh pro Stunde, also etwa eine Woche Laufzeit. Die 36-h-Vorgabe oben ist damit ein Mindestziel, das voraussichtlich erreicht wird. Die Schätzung ist nicht gemessen.
