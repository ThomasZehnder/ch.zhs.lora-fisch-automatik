# Powerbank-Lastpuls: Schaltung mit BC337

Mit dem BC337 (NPN) genügt ein einziger Basiswiderstand, um den Strom aus dem ESP32-Pin zu begrenzen. Ein Pull-Down-Widerstand wie beim MOSFET ist hier nicht nötig.

## Schaltplan

```
Powerbank 5 V ───────────[ Lastwiderstand 39 oder 47 Ω ]
                                      │
                                  ┌───┘ Kollektor (Pin 1)
                                  │
ESP32 GPIO 25 ─[ R_Basis 270 Ω ]──┤  BC337 (NPN)
                                  │
                                  └───┐ Emitter (Pin 3)
                                      │
GND ──────────────────────────────────┘
```

## Bauteile

| Bauteil | Wert | Hinweis |
|---|---|---|
| Transistor | BC337 | NPN |
| Lastwiderstand | 39 Ω | 39 Ω zieht ca. 128 mA bei 5V, 47 Ω ca. 106 mA. Belastung nur ca. 50 ms, daher ist ein Standardwiderstand ausreichend. |
| Basiswiderstand R_Basis | 270 Ω | Zulässig sind 220 bis 330 Ω. Bei 270 Ω fliessen knapp 10 mA aus dem GPIO. |

Der Basiswiderstand begrenzt den Strom aus dem GPIO. Der Transistor wird damit voll in die Sättigung gesteuert. Das schont den Pin des Lolin32 Lite, dessen Grenze bei 20 mA liegt.

## Pinbelegung BC337

Ansicht von vorne auf die flache Seite mit der Beschriftung, Beinchen nach unten:

| Pin | Lage | Anschluss |
|---|---|---|
| 1 | links | Kollektor, zum Lastwiderstand |
| 2 | Mitte | Basis, über 270 Ω zum ESP32 |
| 3 | rechts | Emitter, direkt an GND |

## Timing des Lastpulses

Der Lastausgang schaltet im Intervall `LOAD_PULSE_INTERVAL_MS` (`slave/include/config.h`, 10 s = 10 000 ms).

| Parameter | Wert | Bedeutung |
|---|---|---|
| Intervall | `LOAD_PULSE_INTERVAL_MS` = 10 s | Abstand zwischen zwei Lastpulsen |
| Last-Pulsdauer | 50 ms (fest, `LOAD_PULSE_MS`) | Lastwiderstand (39 oder 47 Ω) ist für diese Zeit zugeschaltet. |
| Pin | `PIN_LOAD_PULSE` = GPIO 25 (RTC-fähig, für sicheren Pulldown im Deep-Sleep) | Steuert die Basis des BC337 über 270 Ω. Umbau: Basiswiderstand von GPIO 18 auf GPIO 25 verlegen. |

Ablauf je Intervall:
1. GPIO 25 auf HIGH: BC337 leitet, der Lastwiderstand zieht Strom aus der Powerbank.
2. Nach 50 ms GPIO 25 auf LOW: Last abgeschaltet.
3. Nächster Puls nach `LOAD_PULSE_INTERVAL_MS`.

Jigging-Zyklus: Je Zyklus gibt es ein Jigging-Aufwachen und `JIG_PAUSE_MS / LOAD_PULSE_INTERVAL_MS` Lastpuls-Aufwachen (mit 30 s Pause und 10 s Intervall also 3, Zyklus 4 Aufwachen). Ist `LOAD_PULSE_INTERVAL_MS` grösser als `JIG_PAUSE_MS`, gibt es keine Lastpuls-Aufwachen. Dann läuft bei jedem Aufwachen der Jigging-Ablauf mit einem Lastpuls. Ruhe-Hübe des Servos gibt es nicht mehr.

Umsetzung: `hw::loadPulse()` wird bei jedem Timer-Aufwachen aufgerufen. Im Deep-Sleep ist der Pin per Pulldown auf GND gezogen.

## Lasttest-Seite im Slave

Die Seite ist in die Slave-Firmware integriert. Aufruf in der Wartung (WLAN an): `http://fischautomatik-slave-<n>.local/powertest/`, über den Link „Lasttest“ auf der Slave-Startseite. Der Ausgang wird nur in der Wartung gesteuert. Vor dem Deep-Sleep geht er aus. Nach dem Start ist er immer AUS, auch wenn ein Modus gespeichert ist.

- **Modus:** AUS (0), EIN (1) dauerhaft oder Pulsmuster
- **Pulsmuster:** Pulslänge 10 bis 60 000 ms, Pausendauer 10 bis 600 000 ms
- **Speichern:** sichert Modus und Pulsmuster nach `/powertest.json`, wird beim Start geladen
- **Werkseinstellung:** AUS, Pulslänge 50 ms, Pausendauer 10 s

Die Test-Firmware hat keine Slave-Funktionen. Sie dient nur zum Prüfen des Lastausgangs.
