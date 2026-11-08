# Lora-Fischen-Automatik

![Logo: Hecht unter dem Eis mit Angelrute](data/favicon.svg)

Das Repository enthält zwei PlatformIO-Projekte für das **WEMOS/LOLIN32 Lite** (ESP32, Framework: Arduino):

| Ordner | Projekt | Inhalt |
|---|---|---|
| `slave/` | Slave-Station | Sensoren, Servo, Neigung, LoRa-Sender, WLAN-Webfrontend |
| `master/` | Master | LoRa-Empfänger (Grundgerüst), Webfrontend und Alarm folgen laut `Master_Slave_Lora_Netzwerk.md` |

Jedes Projekt wird in seinem eigenen Ordner gebaut:

```bash
cd slave   && pio run -t upload    # bzw. master
```

Die WLAN-Zugangsdaten des Slaves stehen in `slave/include/credentials.h` (nicht im Git, Vorlage: `slave/include/credentials.example.h`).

![WEMOS LOLIN32 Lite](Documentation/WEMOS_LOLIN32_Lite_klein.png)

## Bedienung

### Einschalten und WLAN

- Nach dem Einschalten sucht das Gerät 30 Sekunden lang das WLAN `zhs_22_wil`.
- Wird das WLAN gefunden, bleibt das Gerät wach und die LED blinkt im Sekundentakt (kurz an, lang aus).
- Wird das WLAN nicht gefunden, schaltet sich das Gerät nach 30 Sekunden selbst in den Energiesparmodus.
- Wird das Gerät durch die Neigung geweckt, sucht es kein WLAN. Die LED leuchtet kurz auf, das Gerät sendet die Messwerte per LoRa und schläft danach wieder.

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

- **Auto:** Alle 10 Sekunden wacht das Gerät auf. Der Zyklus beginnt mit Sprung, Absinken und Zittern (zusammen etwa 8 Sekunden), danach werden die Messwerte per LoRa gesendet. Anschliessend folgen drei kurze Hübe des Servos um 5 Grad, jeweils im 10-Sekunden-Takt. Danach beginnt der nächste Zyklus. Eine Neigung bewegt den Servo nicht, sie sendet nur die Messwerte.
- **Manuell:** Der Slider bewegt das Servo im Bereich 0 bis 180 Grad. Der automatische 30-Sekunden-Ablauf läuft in diesem Modus nicht, weil das Gerät dann wach bleibt.
- Eine Neigung sendet auch im Manuell-Modus die Messwerte per LoRa. Der Servo bewegt sich dabei nicht.
- Im Manuell-Modus lässt sich mit **Servo-Zyklus starten** eine Bewegung auslösen: einmal von 0 über 90 Grad zurück auf 0 Grad.
- Im Manuell-Modus lässt sich mit **Jigging-Zyklus starten** ein Köder-Spiel abspielen. Es dauert etwa 8 Sekunden und besteht aus drei Bewegungen:
  1. **Sprung:** Der Servo fährt schnell nach oben.
  2. **Absinken:** Der Servo fährt zurück in die Ausgangslage.
  3. **Zittern:** Der Servo bewegt sich wenige Sekunden lang leicht hin und her.
  4. **Ruhe:** Danach wird das Servo sofort ohne Signal gelassen. Ein neuer Befehl ist direkt danach möglich.
- Ein laufender Jigging-Zyklus lässt sich nicht mit dem Slider unterbrechen. Ein Wechsel zu Auto oder das Schliessen der Seite bricht ihn ab.
- Wird die Seite geschlossen oder die Verbindung unterbrochen, wechselt das Gerät nach 3 Sekunden zurück in den Auto-Modus. Das Servo bekommt dabei kein Signal mehr.
- Die aktuelle Position des Servos wird auf der Seite angezeigt.

### Anzeige

- **Temperaturen:** Lufttemperatur und Wassertemperatur in Grad Celsius.
- **Signale:** Anzahl der Neigungs-Ereignisse, Zeit seit dem letzten Ereignis und Ergebnis des letzten LoRa-Sendevorgangs.
- **Darstellung:** Der Button oben rechts wechselt zwischen **Auto** (folgt dem Gerät), **Hell** und **Dunkel**. Die Auswahl merkt sich der Browser.

