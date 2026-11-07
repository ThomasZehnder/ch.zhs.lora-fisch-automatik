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