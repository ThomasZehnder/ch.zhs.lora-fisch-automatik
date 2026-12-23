# Mechanik: Servo-Hebel und Fischerute

Kurzdokumentation des Mechanik-Entwurfs.

## Zeichnung

![Servo-Hebel und Fischerute](zeichnung_servo_rute.svg)

Quelle: [zeichnung_servo_rute.svg](zeichnung_servo_rute.svg) (Massstab 1 Einheit = 1 mm)

## Eckdaten

| Grösse | Wert |
|---|---|
| Rutenlänge | 550 mm |
| Hub Rutenspitze | 300 mm |
| Servo-Drehung | 120° (±60°) |
| Servohebel | 40 mm |
| Abstand Drehpunkt P – Angriffspunkt A | 127 mm |
| Rutenwinkel | ±15.8° |

## Punkte

- **P, Drehpunkt:** Rutenlager am Rutenende. Fester Punkt, um den die Rute schwenkt.
- **A, Angriffspunkt:** Gestängeanschluss am Rutenrohr, 127 mm von P.
- **S, Servoachse:** Drehachse des Servos mit 40 mm Hebel.

## Berechnung

- Hebel-Sehne bei 120°: 2 · 40 · sin(60°) ≈ 69.3 mm. Ein direkter Anschluss an der Rutenspitze reicht somit nicht für 300 mm Hub.
- Übersetzung: 550 / 127 ≈ 4.3. Die Rute schwenkt um ±15.8°, die Rutenspitze bewegt sich um ±150 mm.

## Offen

- Ruhelage des Servohebels: aktuell nach rechts (um 90° im Uhrzeigersinn gedreht). Dadurch ist das Gestänge von Hebelspitze zu A ca. 89 mm statt 40 mm lang.
- Servoposition und Gestängelänge kinematisch nachrechnen, bevor gebaut wird.
- Die Gelenkpositionen in der Zeichnung sind schematisch.
