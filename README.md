# Lora-Fischen-Automatik

![Logo: Hecht unter dem Eis mit Angelrute](data/favicon.svg)

PlatformIO-Projekt für das **WEMOS/LOLIN32 Lite** (ESP32, Framework: Arduino).

![WEMOS LOLIN32 Lite](Documentation/WEMOS_LOLIN32_Lite_klein.png)

## Bedienung

### Einschalten und WLAN

- Nach dem Einschalten sucht das Gerät 30 Sekunden lang das WLAN `zhs_22_wil`.
- Wird das WLAN gefunden, bleibt das Gerät wach und die LED blinkt im Sekundentakt (kurz an, lang aus).
- Wird das WLAN nicht gefunden, schaltet sich das Gerät nach 30 Sekunden selbst in den Energiesparmodus.
- Wird das Gerät durch die Neigung geweckt, sucht es kein WLAN. Es führt nur den Auto-Ablauf aus und schläft danach wieder.

### Webseite öffnen

- Im gleichen WLAN das Gerät über `http://fischautomatik.local/` aufrufen.
- Falls der Name nicht funktioniert, die IP-Adresse verwenden. Sie steht im Seriellen Monitor.

### WLAN-Wartung

- Oben im Bereich **WLAN-Wartung** läuft ein Countdown bis zur Abschaltung. Er beginnt bei 5:00.
- Jede Bedienung (Schalter, Slider, Modus) setzt den Countdown auf 5:00 zurück.
- Ist der Countdown abgelaufen, schaltet sich das WLAN ab und das Gerät geht in den Energiesparmodus.
- Mit **WLAN jetzt ausschalten** lässt sich das WLAN früher abschalten. Vorher erscheint eine Rückfrage.
- Beim Ausschalten blinkt die LED einmal kurz auf.

### Modus und Servo

- **Auto:** Der Servo bleibt in Ruhe. Die automatische Bewegung läuft nur bei einem Neigungs-Ereignis.
- **Manuell:** Der Slider bewegt das Servo im Bereich 0 bis 180 Grad.
- Im Manuell-Modus lässt sich mit **Servo-Zyklus starten** eine Bewegung auslösen: einmal von 0 über 90 Grad zurück auf 0 Grad.
- Wird die Seite geschlossen oder die Verbindung unterbrochen, wechselt das Gerät nach 3 Sekunden zurück in den Auto-Modus. Das Servo wird dabei stromlos.
- Die aktuelle Position des Servos wird auf der Seite angezeigt.

### Anzeige

- **Batterie:** Spannung in Volt mit Balken. Der Balken ist bei etwa 4.0 V leer und bei 5.8 V voll.
- **Temperaturen:** Lufttemperatur und Wassertemperatur in Grad Celsius.
- **Signale:** Anzahl der Neigungs-Ereignisse, Zeit seit dem letzten Ereignis und Ergebnis des letzten LoRa-Sendevorgangs.
- **Darstellung:** Der Button oben rechts wechselt zwischen **Auto** (folgt dem Gerät), **Hell** und **Dunkel**. Die Auswahl merkt sich der Browser.

