# Entwicklungsplan: Batteriebetriebenes LoRa-Sensorsystem mit ESP32 Lolin32 Lite

## Projekt-Kontext & Hardware-Setup
- **Mikrocontroller:** ESP32 Lolin32 Lite (Low-Power optimiert via CH340, kein permanent stromfressendes Power-LED).
- **Stromversorgung:** 32700 LiFePO4-Akku (7000 mAh) für den Einsatz bei -10 °C. Externe Ladung via TP5000 (3.6V Ladeschluss) und Betrieb via hocheffizientem 5V-Step-Up-Regler am 5V/VBUS-Pin des Lolin32 Lite.
- **Ziel-Laufzeit:** Maximal 36 Stunden (durch den 7000-mAh-Akku massiv überdimensioniert und absolut sicher).
- **Peripherie:**
  - Ebyte E220-900T22D LoRa-Modul (UART-Schnittstelle, LLCC68-Chip, softwareseitig auf 868 MHz für Schweden/EU eingestellt).
  - Modellservo (5V, zur Stromersparnis und Stabilität im Deep-Sleep über einen P-Kanal-MOSFET an GPIO 12 geschaltet).
  - DS18B20 Temperatursensor (One-Wire an GPIO 14).
  - SW-520D mechanischer Kugel-Neigungsschalter (an GPIO 27 gegen GND verdrahtet, nutzt internen Pull-Up).
  - Batterieüberwachung (Analog-Eingang an GPIO 34).

---

## Pin-Belegungs-Referenz
- **Ebyte LoRa:** TXD -> GPIO 16 (RX2) | RXD -> GPIO 17 (TX2) | M0 -> GPIO 4 | M1 -> GPIO 2 | AUX -> GPIO 15
- **Modellservo:** PWM -> GPIO 13 | MOSFET Gate -> GPIO 12
- **Temperatur (DS18B20):** Data -> GPIO 14 (mit externem 4.7kΩ Pull-Up gegen 3.3V)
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

### Schritt 1.4: Temperatur (DS18B20) & Batterie (GPIO 34) auslesen
* **KI-Prompt:** "Schreibe einen Code, der die Temperatur eines DS18B20 Sensors an GPIO 14 (mittels DallasTemperature-Bibliothek) ausliest. Gleichzeitig soll die analoge Spannung an GPIO 34 gemessen und über die Spannungsteiler-Formel in die tatsächliche Akkuspannung (Bereich ca. 3.0V - 3.6V für LiFePO4) umgerechnet werden. Gib beide Werte im Seriellen Monitor aus."

---

## Phase 2: System-Integration & Logik-Zusammenführung

* **KI-Prompt für den finalen Code:** 
  "Führe nun alle vorherigen Schritte zu einem einzigen, robusten Produktions-Code zusammen. Die Programmlogik soll wie folgt ablaufen:
  1. Der ESP32 befindet sich im Deep-Sleep. Das Ebyte-LoRa-Modul schläft ebenfalls (M0=HIGH, M1=HIGH), das Servo ist über den MOSFET stromlos.
  2. Der mechanische Neigungsschalter an GPIO 27 löst aus und weckt den ESP32 per Hardware-Interrupt auf.
  3. Nach dem Aufwachen wartet das System 50ms (Software-Entprellung des Kugelschalters) und überprüft, ob die Neigung stabil ist.
  4. Der ESP32 schaltet das Ebyte LoRa-Modul in den Normalmodus (M0=LOW, M1=LOW) und weckt das Modellservo über den MOSFET (GPIO 12).
  5. Das System liest die aktuelle Temperatur (DS18B20) und die Batteriespannung (GPIO 34) aus.
  6. Das Modellservo führt seine mechanische Bewegung aus (0 auf 90 Grad und zurück) und wird danach sofort wieder per MOSFET abgeschaltet.
  7. Die Sensordaten (Temperatur, Spannung, Event-Trigger) werden in ein kompaktes Datenpaket gepackt und über das Ebyte LoRa-Modul (UART2) abgeschickt. Es wird gewartet, bis der AUX-Pin wieder HIGH signalisiert (Sendevorgang beendet).
  8. Das Ebyte-Modul wird wieder in den Sleep-Modus versetzt (M0=HIGH, M1=HIGH).
  9. Der ESP32 legt sich wieder in den Deep-Sleep und wartet auf das nächste Neigungs-Event."
