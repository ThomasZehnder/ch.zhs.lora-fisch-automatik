# Entwicklungsplan: LoRa-Sensorsystem mit ESP32 Lolin32 Lite

## Projekt-Kontext & Hardware-Setup
- **Mikrocontroller:** ESP32 Lolin32 Lite.
- **Stromversorgung (Entscheidung):** Powerbank LiPo 10 000 mAh mit 5-V-Ausgang, direkt an den 5V-Pin des Lolin32 Lite. Kein Boost-Regler nötig. Begründung: günstigste kompakte Lösung.
  - **Ladezustand:** Nicht messbar. Die Powerbank liefert eine geregelte 5-V-Ausgangsspannung, die bis kurz vor dem Ende konstant bleibt. Ein leerer Slave wird über die Offline-Erkennung des Masters erkannt (siehe `Master_Slave_Lora_Netzwerk.md`).
  - **Auto-Off:** Viele Powerbanks schalten bei sehr kleinem Strom ab. Der Deep-Sleep muss so gestaltet werden, dass die Powerbank wach bleibt. Umgesetzt sind kurze Hübe alle 10 s in der Ruhe-Phase. Das Verhalten muss am Gerät gemessen werden.
  - **Kälte:** Eine LiPo-Powerbank verliert bei Frost an Kapazität und kann sich abschalten. Der Betrieb bei -10 °C ist im Feldtest zu prüfen.
- **Ziel-Laufzeit:** Offen, abhängig von der Strombilanz und dem Auto-Off-Verhalten der Powerbank. Die Messung erfolgt mit Multimeter oder Shunt.
- **Peripherie:**
  - Ebyte E220-900T22D LoRa-Modul (UART-Schnittstelle, LLCC68-Chip, softwareseitig auf 868 MHz für Schweden/EU eingestellt).
  - Modellservo (5 V, über einen P-Kanal-MOSFET an GPIO 12 geschaltet, damit es im Deep-Sleep stromlos ist).
  - Zwei DS18B20 Temperatursensoren (Lufttemperatur und Wassertemperatur, beide am One-Wire-Bus an GPIO 14).
  - SW-520D mechanischer Kugel-Neigungsschalter (an GPIO 27 gegen GND verdrahtet, nutzt internen Pull-Up).

---

## Pin-Belegungs-Referenz
- **Ebyte LoRa:** TXD -> GPIO 16 (RX2) | RXD -> GPIO 17 (TX2) | M0 -> GPIO 4 | M1 -> GPIO 2 | AUX -> GPIO 15
- **Modellservo:** PWM -> GPIO 13 | MOSFET Gate -> GPIO 12
- **Temperatur (2 × DS18B20):** Data beider Sensoren -> GPIO 14 (ein gemeinsamer 4.7kΩ Pull-Up gegen 3.3V)
- **Neigungsschalter:** OUT -> GPIO 27 (Nutzt internen `INPUT_PULLUP`)

---

## Phase 1: Modulare Hardware-Tests (Einzelne Prompts an die KI)

### Schritt 1.1: Neigungsschalter & Deep-Sleep Wakeup
* **KI-Prompt:** "Schreibe einen minimalen Arduino C++ Code für das Lolin32 Lite. Der ESP32 soll in den Deep-Sleep versetzt werden. Er soll sofort aufwachen, wenn der mechanische Neigungsschalter SW-520D an GPIO 27 auslöst (Wechsel von HIGH auf LOW durch internen Pull-Up). Nach dem Aufwachen soll die blaue Onboard-LED an GPIO 22 (Active LOW) für 3 Sekunden blinken und das Board schläft wieder ein."

### Schritt 1.2: Servo-Stromversorgung über MOSFET steuern
* **KI-Prompt:** "Schreibe einen Test-Code für ein Modellservo an GPIO 13. Die 5V-Stromversorgung des Servos hängt an einem P-Kanal-MOSFET, dessen Gate von GPIO 12 gesteuert wird. Nach dem Aufwachen soll GPIO 12 auf HIGH (oder LOW, je nach P-Kanal Logik) gezogen werden, um das Servo einzuschalten. Warte 200ms, fahre das Servo von 0 auf 90 Grad und wieder zurück. Schalte danach das Servo über GPIO 12 wieder komplett stromlos."

### Schritt 1.3: Ebyte LoRa-Modul initialisieren & Senden (UART2)
* **KI-Prompt:** "Schreibe einen Code, um das Ebyte E220-Modul über Hardware-Serial2 (Pins 16 und 17) des ESP32 anzusprechen. Die Steuerpins M0 (GPIO 4) und M1 (GPIO 2) sollen im Normalbetrieb auf LOW gesetzt werden. Sende alle 5 Sekunden eine Test-Nachricht 'Hello LoRa' über die serielle Schnittstelle. Lies den AUX-Pin (GPIO 15) aus, um sicherzustellen, dass das Modul vor dem Senden nicht ausgelastet ist."

### Schritt 1.4: Temperaturen (2 × DS18B20) auslesen
* **KI-Prompt:** "Schreibe einen Code, der die Temperaturen zweier DS18B20 Sensoren an GPIO 14 (Lufttemperatur und Wassertemperatur, mittels DallasTemperature-Bibliothek, Sensoren über ihre feste Adresse ansprechen) ausliest. Gib beide Werte im Seriellen Monitor aus."

---

## Phase 2: System-Integration & Logik-Zusammenführung

* **KI-Prompt für den finalen Code:**
  "Führe nun alle vorherigen Schritte zu einem einzigen, robusten Produktions-Code zusammen. Die Programmlogik soll wie folgt ablaufen:
  1. Der ESP32 befindet sich im Deep-Sleep. Das Ebyte-LoRa-Modul schläft ebenfalls (M0=HIGH, M1=HIGH), das Servo ist über den MOSFET stromlos.
  2. Der mechanische Neigungsschalter an GPIO 27 löst aus und weckt den ESP32 per Hardware-Interrupt auf.
  3. Das Aufwachen durch LOW gilt als Ereignis. Die Messwerte werden per LoRa gesendet, kein Servo-Zyklus.
  4. Der Timer weckt den ESP32 alle 10 s. Dann laufen Jigging-Phasen 1–3 (ca. 8 s wach), das LoRa-Senden und danach die Ruhe-Phase (drei Hübe um 5° im 10-s-Takt).
  5. Das System liest die aktuelle Luft- und Wassertemperatur (2 × DS18B20) aus.
  6. Das Modellservo führt seine mechanische Bewegung aus und wird danach stromlos geschaltet.
  7. Die Sensordaten (Lufttemperatur, Wassertemperatur, Neigungszähler) werden in ein kompaktes Datenpaket gepackt und über das Ebyte LoRa-Modul (UART2) abgeschickt. Es wird gewartet, bis der AUX-Pin wieder HIGH signalisiert (Sendevorgang beendet).
  8. Das Ebyte-Modul wird wieder in den Sleep-Modus versetzt (M0=HIGH, M1=HIGH).
  9. Der ESP32 legt sich wieder in den Deep-Sleep und wartet auf das nächste Ereignis."

### Aufweck-Quellen (Stand Umsetzung)
- **Neigungsschalter (GPIO 27):** Weckt sofort. Das Aufwachen durch LOW gilt als Ereignis. Es werden nur die Messwerte per LoRa gesendet, **kein Servo-Zyklus**. Danach wieder Deep-Sleep. Gleiches Verhalten im WLAN-Betrieb.
- **Timer (alle 10 s):** Weckt den ESP32 im 10-s-Takt. Schritt 0 ist der Jigging-Zyklus (Phasen 1–3, ca. 8 s wach, dann LoRa). Die Schritte 1 bis 3 sind Ruhe-Hübe um 5°, jeweils im Abstand von 10 s. Danach beginnt der nächste Jigging-Zyklus. Die Intervalle stehen in `include/config.h` (`AUTO_INTERVAL_US`, `JIG_HUB_INTERVAL_MS`, `JIG_HUB_COUNT`).
- **Kaltstart:** WLAN-Suche (30 s), ohne Erfolg Deep-Sleep. Mit Erfolg Wartungsmodus (siehe `PLAN_Webmonitoring.md`).

**Strom:** Der 10-s-Takt mit Hüben verbraucht mehr als reines Warten auf die Neigung. Die Strombilanz muss mit der Powerbank gemessen werden. Eine feste Laufzeit steht noch nicht fest.
