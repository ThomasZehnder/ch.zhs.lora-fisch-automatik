# 4-Phasen-Jigging-Zyklus

Ein kompletter Durchlauf dauert etwa 20 bis 30 Sekunden und wiederholt sich endlos. Er simuliert ein verletztes, sterbendes Fischchen.
text
       ▲ (Aggressiver Sprung)
      / \
     /   \  ▼ (Trudelndes Absinken)
    /     \
___/       \________________________ (Lange Ruhepause / Biss-Phase)
Verwende Code mit Vorsicht.

## Phase 1: Der "Aufmerksamkeits-Sprung" (Dauer: 1 Sekunde)

• Aktion: Das Servo reißt den Köder ruckartig um ca. 30 bis 50 cm nach oben.
• Zweck: Das erzeugt Druckwellen im kalten Wasser, die die Fische über ihr Seitenlinienorgan auch aus größerer Entfernung wahrnehmen. Es weckt die Neugier des Jägers.
• Code-Steuerung: Servo fährt sehr schnell von 0° auf 60°.

## Phase 2: Das "Trudelnde Absinken" (Dauer: 2 Sekunden)

• Aktion: Das Servo lässt den Köder relativ zügig, aber kontrolliert wieder auf die Ausgangstiefe herabfallen.
• Zweck: Spezielle Eisfisch-Köder (wie Balance Jigs / Nils Master oder Zocker) brechen bei diesem Manöver seitlich aus und kreisen unkontrolliert. Das imitiert einen sterbenden Beutefisch.
• Code-Steuerung: Servo fährt mittelschwer zurück auf 0°.

## Phase 3: Das "Zittern" (Dauer: 5 Sekunden)

• Aktion: Das Servo bewegt sich minimal und ganz leicht hin und her (nur wenige Millimeter bzw. Grad).
• Zweck: Wenn ein neugieriger Fisch herangeschwommen ist, starrt er den Köder oft sekundenlang an. Ein aggressiver Sprung würde ihn jetzt verscheuchen. Ein ganz feines Zittern (wie ein vor Kälte zitternder Fisch) löst den finalen Beißreflex aus.
• Code-Steuerung: Ein kleiner Loop, der das Servo ganz sanft zwischen 0° und 3° hin und her pendeln lässt.

## Phase 4: Die "Todes-Pause" (Dauer: 30 Sekunden) — Die wichtigste Phase!  --> Sleep mode ESP

• Aktion: Absolute Bewegungslosigkeit. Der Köder steht komplett still im Wasser.
• Zweck: In über 80 % der Fälle beißen die Fische beim Eisfischen in der absoluten Ruhephase. Der Fisch hat Zeit, den Köder anzuvisieren und einzusaugen. Ist die Pause zu kurz, schwimmt der Fisch frustriert weg.

---

## Umsetzung im Projekt (Stand Code)

Dieser Abschnitt beschreibt, wie der Ablauf aktuell im Code umgesetzt ist. Die Standardwerte stehen in `slave/include/config.h`. Im Betrieb gelten die Werte der Seite «Jigging-Parameter» des Slaves (`params.json`).

| Phase | Umsetzung | Dauer |
|---|---|---|
| 1 Sprung | Lineare Rampe von 0° auf `JIG_ANGLE_UP` (aktuell 120°) in `JIG_UP_RAMP_MS` (400 ms), danach oben halten | 2 s gesamt |
| 2 Absinken | Lineare Rampe von `JIG_ANGLE_UP` auf 0° über die ganze Phase | 2 s |
| 3 Zittern | Wechsel zwischen 0° und `JIG_TREMBLE_DEG` (aktuell 15°) im 100-ms-Takt | 5 s |
| 4 Ruhe | Im WLAN-Betrieb sofort ohne PWM-Signal. Im Deep-Sleep ebenfalls ohne Signal, nur der Lastpuls für die Powerbank läuft im 10-s-Takt weiter | 30 s |

**Rampen (Phase 1 und 2):** Der Winkel ändert sich im Rampen-Takt `JIG_RAMP_STEP_MS` (Standard 20 ms, also jede PWM-Periode). Die Geschwindigkeit ergibt sich aus Winkel und Rampendauer: 120° in 400 ms sind 300°/s, 120° in 2 s sind 60°/s. Ein grösserer Takt, zum Beispiel 100 ms, gibt gröbere Schritte. Ist die Sprung-Rampe länger als Phase 1, wird sie auf die Phasendauer gekürzt. Bei 0 ms springt das Servo wie früher direkt nach oben.

Einstellbar auf der Seite «Jigging-Parameter»: «Rampe Sprung», «Dauer Absinken (Rampe)», «Rampen-Takt». Oben auf der Seite startet «Jigging-Zyklus testen» einen Zyklus mit den gespeicherten Werten, in jedem Modus. «Stopp» bricht ihn ab: Servo sofort ohne Signal, es bleibt an der aktuellen Position stehen.

**Abweichungen vom Konzept:**
- **Gesamtdauer:** Im Deep-Sleep dauert ein Durchlauf (Jigging ca. 9 s, LoRa und Pause) etwa 40 bis 50 s, nicht 20 bis 30 s. Der Ablauf wiederholt sich dauerhaft.
- **Ruhe im Deep-Sleep:** Der Servo steht still. Damit die Powerbank nicht abschaltet, wacht der ESP32 im 10-s-Takt kurz auf und gibt einen Lastpuls aus (siehe [powerbank lastpuls.md](powerbank%20lastpuls.md)).
- **Ruhe im WLAN-Betrieb:** Keine Pause, der Button kann direkt nach dem Zyklus erneut ausgelöst werden.
- **Winkel:** Der Sprung ist mit 120° größer als im Konzept mit 60°. Das ist eine bewusste Anpassung im Code.