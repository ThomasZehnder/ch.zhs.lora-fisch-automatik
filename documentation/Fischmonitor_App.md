# Fischmonitor: Android-App

Die App Fischmonitor überwacht den Master der Fischautomatik vom Handy aus. Sie alarmiert auch bei dunklem Bildschirm und zeigt die Daten der Slaves an. Ausserdem öffnet sie die Karte und die Einrichtseite für die Standorte der Slaves; dafür liefert sie die Handy-Position.

Die App gibt es nur für Android. Das Handy muss im selben WLAN sein wie der Master (Heim-WLAN oder Access Point „Fish-Master“).

---

## 1. Wozu die App

Das Web-Frontend im Browser genügt zum Anschauen und Einstellen. Für die Überwachung taugt es nicht:

- **Ruhezustand:** Android friert eine Browserseite bei dunklem Bildschirm ein. Die Verbindung zum Master reisst ab, und ein Alarm kommt nicht an.
- **Handy-Position:** Über `http://fischmaster.local` gibt der Browser die Handy-Position nicht frei. Er verlangt dafür HTTPS. Die Karte könnte das Handy nicht anzeigen, und die Standorte der Slaves liessen sich nicht einmessen.

Die App löst beides. Sie läuft als Dienst im Hintergrund weiter und liest die Position selbst vom Handy.

---

## 2. Installation

1. Im Web-Frontend des Masters auf **App** tippen. Die Datei `fischmonitor.apk` wird heruntergeladen.
2. Die Datei öffnen und die Installation aus unbekannter Quelle für den Browser erlauben.
3. App öffnen und die Adresse des Masters eintragen:
   - `fischmaster.local` (Standard). Das funktioniert nicht auf jedem Android-Gerät.
   - Sonst die IP-Adresse des Masters, im Access-Point-Modus `192.168.4.1`.
4. **Start** antippen und Benachrichtigungen erlauben.
5. **Akku-Optimierung für diese App ausschalten** antippen und bestätigen. Bei Samsung, Xiaomi und Huawei zusätzlich in den Akku-Einstellungen der App „Nicht einschränken“ bzw. „Autostart“ setzen. Sonst beendet das System die Überwachung nach einiger Zeit.

**Update:** Neue APK genauso herunterladen und installieren. Die Einstellungen bleiben erhalten.

---

## 3. Bedienung

### 3.1 Startseite

| Element | Funktion |
|---|---|
| Adressfeld | Adresse des Masters. Antippen oder **▾** öffnet die Auswahl: `fischmaster.local` und die zuletzt erfolgreich verbundenen Adressen (höchstens 4). Eine neue Adresse kann auch eingetippt werden. Während der Überwachung gesperrt. |
| **Start** / **Stop** | Überwachung ein- bzw. ausschalten |
| **Karte** | Karte mit Slaves und Handy-Position öffnen (Abschnitt 4) |
| **Positionen einmessen** | Standorte der Slaves einmessen (Abschnitt 5) |
| Oranger Hinweis | steht anstelle der Knöpfe **Karte** und **Positionen einmessen**, solange keine Verbindung zum Master besteht (die Seiten kommen vom Master) |
| Verbindungszeile | Zustand der Verbindung und Alter der letzten Daten |
| **Handy-Position an den Master senden** | Während der Überwachung meldet die App ihre Position alle paar Sekunden an den Master. Die Karte im Web-Frontend zeigt dann dieses Handy und die Abstände zu den Slaves. Darunter steht, ob gesendet wird. Standard: ein. |
| **Akku-Optimierung … ausschalten** | nur sichtbar, solange die Optimierung aktiv ist |
| Kacheln Master | Temperaturen des Masters (Namen wie im Web-Frontend unter „Temperaturen“) |
| Kacheln je Slave | Luft- und Wassertemperatur, Ankerschutz, Neigungsereignisse |

Graue Werte sind veraltet: Entweder der Slave ist offline, oder die App hat keine Verbindung zum Master.

### 3.2 Überwachung

Nach **Start** fragt die App den Master alle 2 s ab. Sie läuft im Hintergrund weiter, auch bei dunklem Bildschirm, und zeigt eine dauerhafte Benachrichtigung.

| Ereignis | Reaktion der App |
|---|---|
| Alarm am Master offen (Neigung oder Slave offline) | Fischalarm in Schleife, Vibration, rotes Banner und Benachrichtigung mit **Quittieren** |
| Master antwortet 6 s lang nicht | tiefer Piepton alle 1.5 s, Benachrichtigung mit **Warnton quittieren** |
| Verbindung wieder da | Piepton hört auf |

- **Quittieren** quittiert alle offenen Alarme am Master, wie der Taster am Gerät oder das Web-Frontend.
- **Warnton quittieren** schaltet den Verbindungs-Piepton nur in der App stumm, bis die Verbindung wieder steht. Ohne Verbindung kann der Master nicht quittiert werden.
- Der Ton läuft über die Wecker-Lautstärke. Er klingt also auch im Lautlos-Modus. Die Lautstärke „Wecker“ darf nicht auf null stehen.
- **Beenden** in der Benachrichtigung oder **Stop** in der App beendet die Überwachung.

---

## 4. Karte

**Karte** öffnet die Kartenseite des Masters in der App.

- **Slaves:** Kreis mit Nummer. Grün = online, rot = Alarm offen, grau = offline oder noch nie gesehen. Antippen zeigt Name, Zustand, Temperaturen und Abstand zum Handy.
- **Handy:** blauer Punkt mit hellblauem Kreis. Der Kreis zeigt die Genauigkeit der Ortung.
- **Grundkarte:** oben rechts umschaltbar zwischen Luftbild (swisstopo) und Karte (OpenStreetMap). Die Wahl bleibt gespeichert.
- **Alle zeigen:** Ausschnitt auf alle Slaves und das Handy.
- **Handy folgen:** Die Karte wandert mit dem Handy mit. Verschieben von Hand beendet das Folgen.
- **Liste unter der Karte:** je Slave Zustand, die beiden Temperaturen sowie Abstand und Himmelsrichtung vom Handy aus, z. B. „34 m NO“. Antippen zeigt den Slave auf der Karte.

Die Karte im **Browser** (Web-Frontend) zeigt dasselbe. Als Handy erscheint dort das Handy mit der Fischmonitor-App, sofern es seine Position an den Master sendet (Abschnitt 3.1). Ist die letzte Meldung älter als 10 min, verschwindet der Punkt.

Die Karte braucht Internet für das Kartenmaterial. Ohne Internet erscheint ein Hinweis; die Liste mit den Abständen funktioniert trotzdem.

---

## 5. Positionen einmessen

**Positionen einmessen** öffnet die Einrichtseite für die Standorte der Slaves.

1. Mit dem Handy direkt neben den Slave stehen.
2. Warten, bis die **Genauigkeit** oben unter etwa 10 m liegt (grün). Freie Sicht zum Himmel hilft. Die ersten Werte stammen aus der Netz-Ortung und sind ungenau, nach einigen Sekunden übernimmt GPS.
3. Beim richtigen Slave **Handy-Position übernehmen** antippen und bestätigen. Die Rückfrage nennt die Genauigkeit und, falls schon ein Standort gespeichert ist, dessen Abstand.

Weitere Möglichkeiten je Slave:

- **Koordinaten von Hand:** im Feld „Breite, Länge“ eintragen, z. B. `47.1234567, 8.1234567` (so kopiert man sie aus einer Karten-App), dann **Speichern**.
- **Zurücksetzen:** löscht den eingemessenen Standort. Danach gilt wieder der Standort aus `shared/devices.json`.

Die Standorte werden auf dem Master gespeichert und gelten sofort für alle Geräte. Sie überstehen ein Neuladen des Webfrontends (`uploadfs`). Der Abschnitt **Für devices.json** unten auf der Seite zeigt die Koordinaten zum Übernehmen in `shared/devices.json`. Dort eingetragen, gelten sie auch nach einem Löschen des Master-Speichers.

---

## 6. Berechtigungen

| Berechtigung | Wofür |
|---|---|
| Benachrichtigungen | Überwachung und Alarme |
| Standort | Handy-Position auf Karte und Einrichtseite, und während der Überwachung für die Meldung an den Master (abschaltbar). „Nur während der Nutzung der App“ genügt. |
| Akku-Optimierung ausschalten | Überwachung im Hintergrund |
| WLAN, Netzwerk | Verbindung zum Master (nur HTTP im lokalen Netz) |

---

## 7. Störungen

| Problem | Abhilfe |
|---|---|
| „verbinde mit fischmaster.local …“ bleibt stehen | IP-Adresse des Masters statt `fischmaster.local` eintragen. Prüfen, ob das Handy im richtigen WLAN ist. |
| Überwachung hört nach einiger Zeit auf | Akku-Optimierung ausschalten, bei Samsung, Xiaomi, Huawei zusätzlich „Nicht einschränken“ bzw. „Autostart“ |
| Kein Alarmton | Lautstärke „Wecker“ prüfen |
| „Standortberechtigung fehlt“ | Android-Einstellungen > Apps > Fischmonitor > Berechtigungen > Standort erlauben |
| „Standort ist am Handy ausgeschaltet“ | Standort in den Schnelleinstellungen einschalten |
| Genauigkeit bleibt bei 20 m und mehr | ins Freie gehen, kurz warten. Netz-Ortung ohne GPS ist ungenau. |
| Karte bleibt leer | Internet am Handy prüfen. Im Access-Point-Modus des Masters hat das Handy kein Internet. |
| Slave fehlt auf der Karte | Kein Standort gespeichert: unter **Positionen einmessen** erfassen |

---

## 8. Technik in Kürze

- Die App fragt `GET /state` beim Master ab und quittiert mit `POST /ack`. Den Fischalarm-Ton lädt sie einmal von `/fischalarm.wav`.
- Die Handy-Position meldet sie mit `POST /phone?lat=…&lon=…&acc=…`. Der Master hält sie nur im RAM und gibt sie im Zustand als `phone` weiter (`lat`, `lon`, `acc`, `age_s`), bis 10 min nach der letzten Meldung.
- Die Ortung im Hintergrund braucht GPS und kostet Akku. Wer das Handy nur zur Alarmierung nutzt, schaltet die Meldung aus.
- Karte und Einrichtseite sind die Seiten `karte.html` und `positionen.html` des Masters. Die App zeigt sie in einer Web-Ansicht und stellt ihnen das JavaScript-Objekt `FischApp` bereit (`getPosition()`, `getStatus()`, `close()`). In der App blenden die Seiten die Navigation des Web-Frontends aus und zeigen stattdessen **‹ Zurück** zur App-Hauptseite. Gespeichert werden die Standorte über den WebSocket des Masters (`set_pos`, `clear_pos`).
- Am Access Point des Masters (`Fish-Master`, kein Internet) lädt die App Leaflet und die Kartenkacheln über die mobilen Daten. Dafür müssen die mobilen Daten am Handy eingeschaltet sein.
- Bauen der App und Ablegen auf dem Master: siehe [android/README.md](../android/README.md).
