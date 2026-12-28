# Lora-Fischen-Automatik

![Logo: Hecht unter dem Eis mit Angelrute](data/favicon.svg)

Das Repository enthält Firmware für das **WEMOS/LOLIN32 Lite** (ESP32, Framework: Arduino) in einem gemeinsamen PlatformIO-Projekt (`platformio.ini` im Hauptordner):

| Ordner | Gerät | Inhalt |
|---|---|---|
| `slave/` | Slave-Station | Sensoren, Servo, Neigung, LoRa-Sender, WLAN-Webfrontend |
| `master/` | Master | LoRa-Empfänger, Alarm mit Summer und Taster, Webfrontend |
| `shared/` | beide | LoRa-Protokoll, E220-Ansteuerung, Zuordnung `devices.json` |
| `data/` | beide | Webfrontends (LittleFS): `data/master/`, `data/slave/` |
| `tools/e220_check/` | Werkzeug | E220-Konfiguration lesen und prüfen |

Konzept und Protokoll: `Master_Slave_Lora_Netzwerk.md`.

### Bauen und Flashen

| Env | Gerät | Upload |
|---|---|---|
| `lolin32_master` | Master | USB, COM3 |
| `lolin32_master_ota` | Master | WLAN (OTA), `fischmaster.local` |
| `lolin32_slave` | Slave | USB, COM6 |
| `lolin32_slave1_ota` … `lolin32_slave3_ota` | Slave 1–3 | WLAN (OTA), `fischautomatik-slave-<Nr>.local`, nur im Wartungsmodus |
| `e220_check_master` / `e220_check_slave` | E220-Prüfwerkzeug | USB, COM3 / COM6 |

```bash
pio run -e lolin32_master -t upload     # Firmware
pio run -e lolin32_master -t uploadfs   # Webfrontend (LittleFS)
```

- `uploadfs` lädt den ganzen Ordner `data/` auf das Gerät. Jede Firmware nutzt ihren eigenen Unterordner.
- Master und Slave müssen dieselbe Protokollversion haben (`shared/protocol.h`). Ändert sich das Paket, beide neu flashen.

### Zugangsdaten

- Slave: `slave/include/credentials.h` (nicht im Git, Vorlage: `slave/include/credentials.example.h`) mit `WIFI_SSID`, `WIFI_PASSWORD` und `OTA_PASSWORD`. Fehlt `OTA_PASSWORD`, nimmt der Slave OTA-Updates ohne Passwort an und meldet eine Warnung im Logger.
- Master: `master/include/credentials.h` (nicht im Git) mit `WIFI_SSID`, `WIFI_PASSWORD`, `AP_PASSWORD` und `OTA_PASSWORD`. Fehlt `OTA_PASSWORD`, nimmt der Master OTA-Updates ohne Passwort an und meldet eine Warnung im Logger.

### OTA (Master)

1. Einmal über USB flashen (`lolin32_master`, Firmware und `uploadfs`).
2. Danach über WLAN, das Passwort als Umgebungsvariable (PowerShell):

```powershell
$env:FISCH_OTA_PW = "…"   # gleicher Wert wie OTA_PASSWORD
pio run -e lolin32_master_ota -t upload
pio run -e lolin32_master_ota -t uploadfs
```

- Wird `fischmaster.local` nicht aufgelöst, in `platformio.ini` bei `upload_port` die IP eintragen.
- Während des Uploads empfängt der Master keine LoRa-Pakete.

### OTA (Slave)

Der Slave ist nur im Wartungsmodus im WLAN: nach einem Kaltstart (Strom aus/ein oder Reset) mit erreichbarem WLAN, danach bis zur Inaktivitäts-Abschaltung (Standard 2 min).

1. Einmal über USB flashen (`lolin32_slave`, Firmware und `uploadfs`).
2. Slave neu starten, warten bis die LED im WLAN-Takt blinkt, dann (PowerShell):

```powershell
$env:FISCH_SLAVE_OTA_PW = "…"   # gleicher Wert wie OTA_PASSWORD des Slaves
pio run -e lolin32_slave1_ota -t upload     # Slave 1, analog slave2 / slave3
pio run -e lolin32_slave1_ota -t uploadfs
```

- Wird der Name nicht aufgelöst: `--upload-port <IP>` anhängen. Ohne Eintrag in `shared/devices.json` heisst er `fischautomatik-xxyyzz` (letzte 3 Bytes der MAC).
- Nach dem Firmware-Upload startet der Slave neu, also wieder ein Kaltstart mit Wartungsmodus. `uploadfs` kann direkt folgen.
- Ein laufender Jigging-Zyklus wird beim Start des Uploads gestoppt. Während der Übertragung ruht die Bedienung.

### Logger (Slave)

Im Wartungsmodus zeigt die Seite **Logger** (`http://fischautomatik-slave-1.local/log.html`) die letzten 40 Meldungen der seriellen Konsole seit dem Start, auch die Bootmeldungen vor dem WLAN-Aufbau. Meldungen aus früheren Timer-Aufwachzyklen gehen beim Deep-Sleep verloren, dafür braucht es weiterhin USB. Ein offenes Logger-Fenster zählt nicht als Bedienung und hält den Slave nicht wach.

![WEMOS LOLIN32 Lite](Documentation/WEMOS_LOLIN32_Lite_klein.png)

## Bedienung Master

### Einschalten und WLAN

- Der Master sucht 15 Sekunden lang das WLAN aus `credentials.h`.
- Wird es nicht gefunden, spannt er den Access Point `Fish-Master` auf (IP `192.168.4.1`).
- Die blaue LED leuchtet, solange der Lastpuls für die Powerbank läuft, im Standard 5 Sekunden ein und 5 Sekunden aus. Sie dient zugleich als Lebenszeichen. Nach dem Einschalten leuchtet sie zum ersten Mal frühestens nach 10 Sekunden.

### Webseite

- Im gleichen WLAN `http://fischmaster.local/` aufrufen. Im Access-Point-Betrieb `http://192.168.4.1/`.
- **Übersicht:** Masterkarte (Verbindung, Clients, letzte Verbindung, Laufzeit, letzter LoRa-Empfang) und eine Kachel pro Slave (Status, Temperaturen, Neigungsereignisse, letzte Meldung, Laufzeit, Feldstärke am Master und am Slave).
- **Alarmton aktivieren** einmal nach dem Öffnen drücken, sonst spielt der Browser keinen Ton ab.
- **Slaves:** Anzeigenamen der Slaves ändern und speichern. Leer = Name aus `devices.json`. Die Namen bleiben auch nach einem `uploadfs` erhalten.
- **Lastpuls:** Dauer (10 bis 5000 ms, höchstens das halbe Intervall) und Intervall (1 bis 60 s) des Lastpulses für die Powerbank. Die Werte gelten nach **Speichern** sofort und bleiben auch nach einem `uploadfs` erhalten.
- **Logger:** die letzten 20 Meldungen des Masters.

### Alarm und Quittieren

- Neigungsalarm oder Offline eines Slaves: Summer am Master (500 ms ein, 500 ms aus), Alarmdialog und Ton im Browser.
- Quittieren mit dem Knopf **Quittieren** im Browser oder mit dem Taster am Master.
- Bleibt der Neigungsschalter geneigt, kommt nur ein Alarm. Danach meldet der Slave den Zustand nur noch mit der Telemetrie («Neigungsschalter: geneigt»). Erst wenn der Schalter im Timer-Aufwachen wieder frei ist, weckt eine neue Neigung den Slave wieder und löst einen Alarm aus.
- Bricht die Verbindung zum Master ab, piept der Browser tief. Mit **Warnton quittieren** wird er bis zur Wiederverbindung stumm.

## Bedienung Slave

### Einschalten und WLAN

- Nach dem Einschalten sucht das Gerät 30 Sekunden lang das WLAN `zhs_22_wil`.
- Wird das WLAN gefunden, bleibt das Gerät wach und die LED blinkt im Sekundentakt (kurz an, lang aus).
- Wird das WLAN nicht gefunden, schaltet sich das Gerät nach 30 Sekunden selbst in den Energiesparmodus.
- Wird das Gerät durch die Neigung geweckt, sucht es kein WLAN. Die LED leuchtet kurz auf, das Gerät sendet die Messwerte per LoRa und schläft danach wieder.

### Webseite öffnen

- Im gleichen WLAN das Gerät über `http://fischautomatik.local/` aufrufen.
- Falls der Name nicht funktioniert, die IP-Adresse verwenden. Sie steht im Seriellen Monitor.

### WLAN-Wartung

- Oben im Bereich **WLAN-Wartung** läuft ein Countdown bis zur Abschaltung. Er beginnt bei der eingestellten Inaktivitätszeit (Standard 2:00).
- Jede Bedienung (Schalter, Slider, Modus, Seite Jigging-Parameter) setzt den Countdown zurück.
- Ist der Countdown abgelaufen, schaltet sich das WLAN ab und das Gerät geht in den Energiesparmodus.
- Mit **WLAN jetzt ausschalten** lässt sich das WLAN früher abschalten. Vorher erscheint eine Rückfrage.
- Beim Ausschalten blinkt die LED einmal kurz auf.

### Lastpuls für die Powerbank

- Damit die Powerbank nicht abschaltet, schaltet das Gerät alle 10 Sekunden für 5 Sekunden eine Last zu, auch im Energiesparmodus. Die LED leuchtet dabei.
- Dauer (10 bis 5000 ms, höchstens das halbe Intervall) und Intervall (1 bis 60 s) lassen sich über den Link **Powerbank Lasttest** einstellen. Im Energiesparmodus gelten sie erst nach **Speichern**.
- Als Last dient der Widerstand an Pin 4, ein kurzes Einschalten des WLAN (Stromspitzen 150 bis 250 mA) oder beides. Die Wahl steht auf derselben Seite, Standard ist Pin 4.
- Einzelheiten: [powerbank lastpuls.md](documentation/powerbank%20lastpuls.md).

### Modus und Servo

- **Auto:** Alle 10 Sekunden wacht das Gerät auf. Der Zyklus beginnt mit Sprung, Absinken und Zittern (zusammen etwa 9 Sekunden), danach werden die Messwerte per LoRa gesendet. Anschliessend steht der Servo rund 30 Sekunden still, nur der Lastpuls läuft im 10-Sekunden-Takt weiter. Danach beginnt der nächste Zyklus. Eine Neigung bewegt den Servo nicht, sie sendet nur die Messwerte. Eine Neigung während des Jiggings löst sofort einen Alarm aus und stoppt das Jigging: Der Servo bekommt kein Signal mehr und bleibt stehen. Ist der Neigungsschalter beim Zyklusbeginn geneigt, entfällt das Jigging.
- **Manuell:** Der Slider auf der Seite **Jigging-Parameter** bewegt das Servo im Bereich 0 bis 180 Grad. Der automatische 30-Sekunden-Ablauf läuft in diesem Modus nicht, weil das Gerät dann wach bleibt.
- Eine Neigung sendet auch im Manuell-Modus die Messwerte per LoRa. Der Servo bewegt sich dabei nicht.
- Im Manuell-Modus lässt sich auf der Seite **Jigging-Parameter** mit **Servo-Zyklus starten** eine Bewegung auslösen: einmal von 0 über 90 Grad zurück auf 0 Grad. Die Übersicht zeigt die Jigging-Buttons.
- Im Manuell-Modus lässt sich mit **Jigging-Zyklus starten** ein Köder-Spiel abspielen. Es dauert etwa 9 Sekunden und besteht aus drei Bewegungen:
  1. **Sprung:** Der Servo fährt in einer schnellen Rampe nach oben und hält dort.
  2. **Absinken:** Der Servo fährt in einer langsamen Rampe zurück in die Ausgangslage.
  3. **Zittern:** Der Servo bewegt sich wenige Sekunden lang leicht hin und her.
  4. **Ruhe:** Danach wird das Servo sofort ohne Signal gelassen. Ein neuer Befehl ist direkt danach möglich.
- Eine Neigung stoppt einen laufenden Zyklus ebenfalls sofort.
- **Jigging stoppen** bricht einen laufenden Zyklus in jedem Modus ab. Der Servo bekommt sofort kein Signal mehr und bleibt an der aktuellen Position stehen.
- Ein laufender Jigging-Zyklus lässt sich nicht mit dem Slider unterbrechen. Ein Wechsel zu Auto oder das Schliessen der Seite bricht ihn ebenfalls ab.
- Auf der Seite **Jigging-Parameter** startet **Jigging-Zyklus testen** einen Zyklus mit den gespeicherten Werten, auch im Auto-Modus. **Stopp** daneben bricht ihn ab.
- Die Seite **Jigging-Parameter** enthält im Panel **Servo** den Slider, den Servo-Zyklus und die Werte **PWM-Puls bei 0°** und **PWM-Puls bei 180°**.
- Wird die Seite geschlossen oder die Verbindung unterbrochen, wechselt das Gerät nach 3 Sekunden zurück in den Auto-Modus. Das Servo bekommt dabei kein Signal mehr.
- Die aktuelle Position des Servos wird auf der Seite angezeigt.

### Anzeige

- **Temperaturen:** Lufttemperatur und Wassertemperatur in Grad Celsius.
- **Signale:** Anzahl der Neigungs-Ereignisse, Zeit seit dem letzten Ereignis und Ergebnis des letzten LoRa-Sendevorgangs (`ok`, `keine Quittung`, `fehler`).
- **Feldstärke:** Werte aus der letzten Quittung. „Am Slave“ ist die Feldstärke der Quittung beim Slave. „Am Master“ ist die Feldstärke des quittierten Pakets beim Master; der Master schickt sie in der Quittung mit. „–“, solange keine Quittung angekommen ist oder wenn die letzte ausblieb.
- **Darstellung:** Der Button oben rechts wechselt zwischen **Auto** (folgt dem Gerät), **Hell** und **Dunkel**. Die Auswahl merkt sich der Browser.

