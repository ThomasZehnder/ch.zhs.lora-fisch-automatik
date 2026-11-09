# Powerbank-Lastpuls: Schaltung mit BC337

Mit dem BC337 (NPN) genügt ein einziger Basiswiderstand, um den Strom aus dem ESP32-Pin zu begrenzen. Ein Pull-Down-Widerstand wie beim MOSFET ist hier nicht nötig.

## Schaltplan

```
Powerbank 5 V ───────────[ Lastwiderstand 39 oder 47 Ω ]
                                      │
                                  ┌───┘ Kollektor (Pin 1)
                                  │
ESP32 GPIO ──[ R_Basis 270 Ω ]────┤  BC337 (NPN)
                                  │
                                  └───┐ Emitter (Pin 3)
                                      │
GND ──────────────────────────────────┘
```

## Bauteile

| Bauteil | Wert | Hinweis |
|---|---|---|
| Transistor | BC337 | NPN |
| Lastwiderstand | 39 Ω oder 47 Ω | 39 Ω zieht ca. 128 mA, 47 Ω ca. 106 mA. Belastung nur ca. 50 ms, daher ist ein Standardwiderstand ausreichend. |
| Basiswiderstand R_Basis | 270 Ω | Zulässig sind 220 bis 330 Ω. Bei 270 Ω fliessen knapp 10 mA aus dem GPIO. |

Der Basiswiderstand begrenzt den Strom aus dem GPIO. Der Transistor wird damit voll in die Sättigung gesteuert. Das schont den Pin des Lolin32 Lite, dessen Grenze bei 20 mA liegt.

## Pinbelegung BC337

Ansicht von vorne auf die flache Seite mit der Beschriftung, Beinchen nach unten:

| Pin | Lage | Anschluss |
|---|---|---|
| 1 | links | Kollektor, zum Lastwiderstand |
| 2 | Mitte | Basis, über 270 Ω zum ESP32 |
| 3 | rechts | Emitter, direkt an GND |
