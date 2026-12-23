# Fischmonitor (Android-App)

Kleine App für das Handy: überwacht den Master auch bei dunklem Bildschirm, zeigt die Temperaturen
des Masters und je Slave vier Kacheln (Luft- und Wassertemperatur, Ankerschutz, Neigungsereignisse).

Bedienungsanleitung für Anwender: [documentation/Fischmonitor_App.md](../documentation/Fischmonitor_App.md).

## Warum eine App

Im Browser friert Android die Seite im Ruhezustand ein. Der WebSocket wird nicht mehr bedient, und das
Web-Frontend meldet einen Verbindungsfehler. Die App läuft als Vordergrund-Dienst mit Wake- und WLAN-Lock
und fragt den Master alle 2 s per HTTP ab (`GET /state`).

## Verhalten

- Offener Alarm am Master: Fischalarm in Schleife (`fischalarm.wav`, wird beim ersten Verbinden vom Master
  geladen, sonst Sirenenton), Vibration, Benachrichtigung mit **Quittieren** (`POST /ack`).
- Keine Antwort während 6 s (nach erster Verbindung): tiefer Piepton alle 1.5 s, lokal mit
  **Warnton quittieren** stummschaltbar bis zur nächsten Verbindung.
- Ton über den Alarm-Audiokanal (Lautstärke «Wecker»), klingt also auch im Lautlos-Modus.
- **Beenden** in der Benachrichtigung oder **Stop** in der App beendet die Überwachung.

## Karte und Positionen

Die Knöpfe **Karte** und **Positionen einmessen** öffnen die Seiten `karte.html` bzw. `positionen.html`
des Masters in der App. Der Browser gibt über HTTP (`http://fischmaster.local`) keine Handy-Position
frei, darum liest die App den Standort selbst (GPS, anfangs Netz-Ortung) und reicht ihn über das
JavaScript-Objekt `FischApp` an die Seite weiter (`getPosition()`, `getStatus()`, `close()` für den Knopf «‹ Zurück», siehe
`data/master/geo.js`). Beim ersten Öffnen fragt die App nach der Standortberechtigung. Geortet wird
nur, solange die Seite offen ist. Die Karte braucht Internet (Leaflet, Kartenkacheln). Ist das Handy
mit dem Access Point des Masters verbunden (WLAN ohne Internet), holt die App diese HTTPS-Anfragen
über die mobilen Daten; die Seiten des Masters laufen weiter über das WLAN.

## Bauen

Benötigt Android Studio (bringt SDK und JDK mit).

**Einfachster Weg:** `android\build_apk.bat` ausführen. Das Skript baut die APK und kopiert sie nach
`data/master/fischmonitor.apk`. Android Studio muss installiert und einmal eingerichtet sein (SDK).
Danach Dateisystem auf den Master laden (`pio run -e lolin32_master_ota -t uploadfs`).

In Android Studio:

1. Ordner `android/` öffnen (Gradle-Sync läuft automatisch).
2. *Build > Build App Bundle(s) / APK(s) > Build APK(s)*.
3. `android/app/build/outputs/apk/debug/app-debug.apk` nach `data/master/fischmonitor.apk` kopieren.
4. Dateisystem auf den Master laden (`pio run -e lolin32_master_ota -t uploadfs`).

Die Debug-APK ist mit dem Debug-Schlüssel von Android Studio signiert. Für Updates immer vom selben
Rechner bauen, sonst muss die App vorher deinstalliert werden.

## Installieren

1. Im Web-Frontend des Masters auf **App** tippen, die APK herunterladen und öffnen.
2. Installation aus unbekannter Quelle für den Browser erlauben.
3. In der App die Adresse des Masters eintragen. `fischmaster.local` funktioniert nicht auf jedem
   Android-Gerät, dann die IP-Adresse des Masters verwenden (im Access-Point-Modus `192.168.4.1`).
4. **Start**, Benachrichtigungen erlauben, **Akku-Optimierung ausschalten** antippen und bestätigen.
   Bei manchen Herstellern (Samsung, Xiaomi, Huawei) zusätzlich in den Akku-Einstellungen
   «Nicht einschränken» bzw. «Autostart» setzen.

## Master-Schnittstelle

| Pfad                | Methode | Zweck                                          |
|---------------------|---------|------------------------------------------------|
| `/state`            | GET     | gleicher JSON-Zustand wie über den WebSocket   |
| `/ack`              | POST    | alle Alarme quittieren                         |
| `/fischmonitor.apk` | GET     | App-Download (404, wenn keine APK abgelegt ist) |
| `/karte.html`, `/positionen.html` | GET | in der App angezeigt, Standorte über WebSocket (`set_pos`, `clear_pos`) |
| `/phone?lat=…&lon=…&acc=…` | POST | Handy-Position für die Karte im Web-Frontend (alle 5 s während der Überwachung, abschaltbar) |
