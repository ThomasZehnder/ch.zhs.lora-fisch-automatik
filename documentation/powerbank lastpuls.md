# Powerbank-Lastpuls: Schaltung mit BC337

Mit dem BC337 (NPN) genügt ein einziger Basiswiderstand, um den Strom aus dem ESP32-Pin zu begrenzen. Ein Pull-Down-Widerstand wie beim MOSFET ist hier nicht nötig.

## Schaltplan

Slave: Lastwiderstand 33 Ω an 3.3 V. Der Master verwendet dieselbe Schaltung mit 39 Ω an 5 V, siehe [Verdrahtung_Master.md](Verdrahtung_Master.md).

```
3.3 V (Regler Lolin32) ──[ Lastwiderstand 33 Ω ]
                                      │
                                  ┌───┘ Kollektor (Pin 1)
                                  │
ESP32 GPIO 4  ─[ R_Basis 270 Ω ]──┤  BC337 (NPN)
                                  │
                                  └───┐ Emitter (Pin 3)
                                      │
GND ──────────────────────────────────┘
```

## Bauteile

| Bauteil | Wert | Hinweis |
|---|---|---|
| Transistor | BC337 | NPN |
| Lastwiderstand (Slave) | 33 Ω an 3.3 V | Zieht ca. 95 mA. Der Regler ist linear, die Powerbank sieht deshalb an 5 V denselben Strom. Während des Pulses fallen am Widerstand ca. 0.3 W an. Bei 50 ms genügt ein 0.25-W-Typ, für lange Pulse (bis 1000 ms) oder Dauer-EIN im Lasttest einen 0.5-W-Typ verwenden. |
| Lastwiderstand (Master) | 39 Ω an 5 V | Zieht ca. 125 mA, während des Pulses ca. 0.6 W. |
| Basiswiderstand R_Basis | 270 Ω | Zulässig sind 220 bis 330 Ω. Bei 270 Ω fliessen knapp 10 mA aus dem GPIO. |

Der Basiswiderstand begrenzt den Strom aus dem GPIO. Der Transistor wird damit voll in die Sättigung gesteuert. Das schont den Pin des Lolin32 Lite, dessen Grenze bei 20 mA liegt.

**Belastung des 3.3-V-Reglers (Slave):** Der Lastpuls belastet den Regler zusätzlich zu ESP32 und E220 (beim Senden ca. 100 bis 130 mA). Der Puls kann mit LoRa-Senden und WLAN zusammenfallen. [prüfen: 3.3 V mit dem Oszilloskop messen, während in der Wartung gesendet wird und der Lastausgang EIN ist. Bricht die Spannung ein, startet der ESP32 neu.]

## Pinbelegung BC337

Ansicht von vorne auf die flache Seite mit der Beschriftung, Beinchen nach unten:

| Pin | Lage | Anschluss |
|---|---|---|
| 1 | links | Kollektor, zum Lastwiderstand |
| 2 | Mitte | Basis, über 270 Ω zum ESP32 |
| 3 | rechts | Emitter, direkt an GND |

## Timing des Lastpulses

Intervall und Dauer sind auf der Lasttest-Seite einstellbar. Die Standardwerte stehen in `slave/include/config.h`.

| Parameter | Wert | Bedeutung |
|---|---|---|
| Intervall | 1 bis 60 s, Standard `LOAD_PULSE_INTERVAL_MS` = 10 s | Abstand von Pulsbeginn zu Pulsbeginn. Im Sleep-Betrieb kommt die Boot-Zeit dazu. |
| Lastpuls-Dauer | 10 bis 1000 ms, höchstens das halbe Intervall, Standard `LOAD_PULSE_MS` = 50 ms | Lastwiderstand ist für diese Zeit zugeschaltet. |
| Pin | `PIN_LOAD_PULSE` = GPIO 4 (RTC-fähig, für sicheren Pulldown im Deep-Sleep) | Steuert die Basis des BC337 über 270 Ω. |

Ablauf je Intervall:
1. GPIO 4 auf HIGH: BC337 leitet, der Lastwiderstand zieht Strom aus der Powerbank.
2. Nach der Lastpuls-Dauer GPIO 4 auf LOW: Last abgeschaltet.
3. Nächster Puls ein Intervall nach dem letzten Pulsbeginn.

Jigging-Zyklus: Je Zyklus gibt es ein Jigging-Aufwachen und `JIG_PAUSE_MS / LOAD_PULSE_INTERVAL_MS` Lastpuls-Aufwachen (mit 30 s Pause und 10 s Intervall also 3, Zyklus 4 Aufwachen). Ist `LOAD_PULSE_INTERVAL_MS` grösser als `JIG_PAUSE_MS`, gibt es keine Lastpuls-Aufwachen. Dann läuft bei jedem Aufwachen der Jigging-Ablauf mit einem Lastpuls. Ruhe-Hübe des Servos gibt es nicht mehr.

Umsetzung: Eine eigene Task in `slave/src/powertest.cpp` schaltet den Ausgang, ohne das übrige Programm zu blockieren. Beim Timer-Aufwachen beginnt der Puls sofort, und der Takt läuft auch während Jigging, Telemetrie, Alarm und Wartung weiter. Die Neigung wird beim Timer-Aufwachen während der ganzen Wachzeit überwacht. Beim Aufwachen durch Neigung gibt es keinen Sofortpuls, das Intervall beginnt neu. Im Deep-Sleep ist der Pin per Pulldown auf GND gezogen. Die Onboard-LED (GPIO 22) leuchtet, solange der Lastausgang EIN ist.

## Lasttest-Seite im Slave

Die Seite ist in die Slave-Firmware integriert. Aufruf in der Wartung (WLAN an): `http://fischautomatik-slave-<n>.local/powertest/`, über den Link „Lasttest“ auf der Slave-Startseite. Der Lasttest läuft nur in der Wartung und hat Vorrang vor dem Lastpuls-Takt. Vor dem Deep-Sleep wird er beendet. Nach dem Start steht der Modus immer auf AUS, auch wenn ein anderer gespeichert ist. Bei AUS läuft der normale Lastpuls-Takt.

- **Modus:** AUS (0), EIN (1) dauerhaft oder Pulsmuster
- **Pulsmuster:** Pulslänge 10 bis 60 000 ms, Pausendauer 10 bis 600 000 ms
- **Lastpuls im Normalbetrieb:** Lastpuls-Dauer und Lastpuls-Intervall, gelten gespeichert auch im Sleep-Betrieb
- **Speichern:** sichert alle Werte nach `/powertest.json`, wird beim Start geladen
- **Werkseinstellung:** AUS, Pulslänge 50 ms, Pausendauer 10 s, Lastpuls-Dauer 50 ms, Lastpuls-Intervall 10 s

Die Test-Firmware hat keine Slave-Funktionen. Sie dient nur zum Prüfen des Lastausgangs.
