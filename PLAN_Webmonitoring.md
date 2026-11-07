# Plan: Webfrontend mit WebSocket für Monitoring und Servo-Handsteuerung

## Umsetzungsstand
- **Umgesetzt (Build erfolgreich, nicht geflasht):** WLAN-Station mit 30-s-Suche nach Kaltstart, Webfrontend (LittleFS, WebSocket `/ws`, mDNS `fischautomatik.local`), Telemetrie 1 Hz, Servo-Slider im Manuell-Modus mit 200-ms-Vorlauf und Abschaltung nach 3 s, Inaktivitäts-Timeout 5 min, Auto-Zyklus bei Neigungs-Aufwachen (LoRa, Servo-Sequenz 0→90→0).
- **Dateien:** `src/main.cpp`, `src/hw.cpp`, `src/net.cpp`, `include/config.h`, `include/hw.h`, `include/net.h`, `data/index.html`, `data/style.css`, `data/app.js`.
- **Noch offen vor dem Test am Gerät:**
  - DS18B20-Adressen: beim ersten Start im Seriellen Monitor ausgeben und in `include/config.h` eintragen (`DS_ADDR_AIR`, `DS_ADDR_WATER`). Bis dahin gilt die Busreihenfolge.
  - E220-Modul: Werkseinstellung 9600 Baud 8N1 wird angenommen. Transparent-Modus und Adresse vorher prüfen.
  - Servo-MOSFET-Logik: LOW schaltet ein (`SERVO_POWER_ON` in `config.h`). Bei anderer Beschaltung anpassen.
  - Strapping-Pins: GPIO 12 und 2 beeinflussen den Boot. Bei Problemen beim Start Schaltung prüfen.
  - Dateisystem: `pio run -t uploadfs`, danach `pio run -t upload`.

## Ziel
Ein einfaches Webfrontend auf dem ESP32 (Lolin32 Lite), das im Feld ohne Internet funktioniert. Es zeigt:
- Batteriespannung (GPIO 34)
- Signale: Neigungsschalter-Ereignisse (GPIO 27), letzter LoRa-Sendestatus, Lufttemperatur und Wassertemperatur (je ein DS18B20 am 1-Wire-Bus, GPIO 14)

Es bietet einen Slider, um das Modellservo (GPIO 13, MOSFET an GPIO 12) im **Manuell-Modus** zu steuern.

Die Kommunikation läuft über WebSocket. Die Werte werden live aktualisiert, ohne die Seite neu zu laden.

---

## Rahmenbedingungen aus PLAN.md
- **Stromverbrauch:** Das System schläft normalerweise im Deep-Sleep. WLAN ist im Schlafmodus aus. Das Webfrontend darf nur in einem **Wartungsfenster** aktiv sein, sonst wird die 36-h-Laufzeit gefährdet.
- **Netzwerk:** Der ESP32 loggt sich als Station in das bestehende WLAN `zhs_22_wil` ein. SSID und Passwort kommen aus `include/credentials.h` (nicht im Git, Vorlage: `include/credentials.example.h`).
- **WLAN-Suche nur nach dem Booten:** Nach jedem Boot wird einmal nach `zhs_22_wil` gesucht (Timeout 30 s). Ist das Netz sichtbar, bleibt das Gerät wach und verbindet sich. Ist es nicht sichtbar, wird WLAN ausgeschaltet und der Deep-Sleep gestartet. Während der Wartung besteht kein Deep-Sleep.
- **Pins bleiben unverändert:** Servo GPIO 13, MOSFET GPIO 12, Batterie GPIO 34, Neigung GPIO 27, DS18B20 GPIO 14, LoRa UART2 (16/17), M0/M1 (4/2), AUX (15).

---

## Architektur

```
[Browser (Handy/Laptop)]
        |  WLAN (zhs_22_wil, ESP32 als Station)
        |  HTTP: index.html (aus LittleFS), erreichbar über IP oder mDNS
        |  (IP wird beim Verbinden im Seriellen Monitor ausgegeben)
        |  WebSocket: /ws  (JSON, 1 Hz Telemetrie + Befehle)
        v
[ESP32]
  ├─ Webserver (ESPAsyncWebServer)
  ├─ WebSocket-Handler
  ├─ Telemetrie-Puffer (Spannung, Ereignisse, LoRa-Status)
  ├─ Servo-Treiber (nur im Manuell-Modus aktiv)
  └─ Hauptlogik (Deep-Sleep-Zyklus aus PLAN.md)
```

### Betriebsmodi
| Modus | Beschreibung |
|---|---|
| **Auto** | Normaler Betrieb laut PLAN.md (Deep-Sleep, Ereignis → LoRa-Senden, Servo-Sequenz). WLAN nur nach dem Booten geprüft. |
| **Wartung** | WLAN (Station) verbunden, Webfrontend erreichbar. Automatische Servo-Sequenz ist gesperrt. |
| **Manuell** | Wie Wartung, zusätzlich steuert der Slider das Servo direkt. |

---

## Phase 1: Grundgerüst
1. **Libraries** in `platformio.ini` aufnehmen (Versionen beim Hinzufügen fixieren):
   - `me-no-dev/ESPAsyncWebServer`
   - `me-no-dev/AsyncTCP`
   - `bblanchon/ArduinoJson` (für JSON-Nachrichten)
2. **Dateisystem:** LittleFS für `index.html`, `app.js`, `style.css`. In `platformio.ini` `board_build.filesystem = littlefs` setzen.
3. **WLAN-Station:** Verbindung zu `WIFI_SSID` aus `credentials.h`. Verbindungsversuch und Netzsuche laufen mit 30-s-Timeout. Bei Erfolg IP im Seriellen Monitor ausgeben, optional mDNS (`fischautomatik.local`).
4. **Webserver:** `/` liefert die Seite, `/ws` ist der WebSocket-Endpunkt.
5. **Sicherheit WLAN:** Das Passwort wird nur aus `credentials.h` gelesen und nie ins Log geschrieben.

**Abnahme:** Gerät verbindet sich mit `zhs_22_wil`, Seite lädt über die IP im Browser, WebSocket-Verbindung sichtbar.

---

## Phase 2: Telemetrie (Anzeige)
1. **Spannung:** Messung GPIO 34 alle 5 s (Teiler 100k/100k, Umrechnung `Vbat = Vadc * 2`). Anzeige in V mit Balken (4.0 V leer bis 5.8 V voll).
2. **Signale:**
   - Neigungsschalter: Zeitstempel des letzten Ereignisses und Zähler (seit Start des Wartungsfensters).
   - LoRa: Status des letzten Sendevorgangs (OK / Fehler / AUX-Timeout) und Zeitstempel.
   - Lufttemperatur und Wassertemperatur (je DS18B20). Die Sensoren werden über ihre fest hinterlegten 64-Bit-Adressen angesprochen, nicht über die Reihenfolge am Bus. Die Adressen werden einmalig ermittelt und in der Konfiguration abgelegt.
3. **Nachrichtenformat Server → Browser** (1 Hz oder bei Ereignis):
   ```json
   {"type":"telemetry","vbat":4.92,"temp_air":8.5,"temp_water":6.1,"tilt_count":3,"tilt_last_s":42,"lora":"ok","mode":"manual","servo":90}
   (`tilt_last_s` = Sekunden seit dem letzten Ereignis in dieser Wartung, -1 wenn keines; `servo` = -1 wenn stromlos)
   ```
4. Frontend: Werte mit Zeitstempel "vor X s" aktualisieren, Verbindungsstatus anzeigen (verbunden / getrennt, automatische Wiederverbindung).

**Abnahme:** Werte ändern sich live, nach Trennung und Wiederverbindung wieder korrekt.

---

## Phase 3: Servo-Steuerung im Manuell-Modus
1. **Modus-Umschalter** im Frontend (Auto / Manuell). Manuell wird nur angenommen, wenn der Server im Wartungsfenster ist.
2. **Slider:** 0–180° (entschieden). Als Konstanten `SERVO_MIN = 0` und `SERVO_MAX = 180` festlegen.
3. **Befehl Browser → Server:**
   ```json
   {"type":"servo","angle":45}
   ```
4. **Sicherheitsregeln (Pflicht):**
   - Servo nur bei aktivem Manuell-Modus. Bei Moduswechsel oder Verbindungsabbruch wird das Servo nach ca. 3 s über den MOSFET stromlos geschaltet.
   - Winkel auf `SERVO_MIN`..`SERVO_MAX` begrenzen, auch serverseitig.
   - Befehle mit max. ca. 20 Hz, Slider sendet nur bei Änderung (Debounce ca. 50 ms).
   - Der MOSFET wird erst eingeschaltet, kurz bevor das Servo bewegt wird (z. B. 200 ms Vorlauf wie in PLAN.md 1.2).
5. Rückmeldung an Browser: aktueller Winkel und Modus.

**Abnahme:** Slider bewegt das Servo flüssig. Nach Verbindungsabbruch geht das Servo nach ca. 3 s stromlos. Winkel ausserhalb des Bereichs wird abgefangen.

---

## Phase 4: Wartungsfenster und Energie
Das WLAN darf nicht dauerhaft laufen. Vorschlag für den Start:
- **Ablauf nach dem Boot:**
  1. Gerät bootet (Reset, Stromzufuhr oder Aufwachen durch Ereignis).
  2. Einmalige Suche nach `zhs_22_wil`, Timeout 30 s.
  3. **Netz sichtbar:** WLAN verbinden, Webserver starten, Gerät bleibt wach (kein Deep-Sleep). Bis zum Inaktivitäts-Timeout bleibt die Wartung aktiv.
  4. **Netz nicht sichtbar (30 s):** `WiFi.mode(WIFI_OFF)`, weiter mit dem normalen Deep-Sleep-Zyklus aus PLAN.md.
- **Kein WLAN-Suche bei jedem Aufwachen:** Nur nach dem Booten. Weckt ein Neigungs-Ereignis das Gerät aus dem Deep-Sleep, wird kein WLAN gesucht.
- **Inaktivität:** Ohne Client-Aktivität über den Timeout (Vorschlag: 5 min) WLAN aus und zurück in den Deep-Sleep.
- **Messung:** Stromverbrauch im Wartungsmodus und während der 30-s-Suche messen und in die Strombilanz (36-h-Ziel) aufnehmen.

**Abnahme:** Netz nicht sichtbar → nach 30 s WLAN aus und Deep-Sleep. Netz sichtbar → Verbindung und Webfrontend funktionieren, kein Deep-Sleep, nach Inaktivität wieder Deep-Sleep. Neigungs-Aufwachen löst keine WLAN-Suche aus.

---

## Phase 5: Integration und Test
1. Webfrontend mit dem Ablauf aus PLAN.md Phase 2 zusammenführen. Automatische Servo-Sequenz und Manuell-Steuerung dürfen sich nicht gleichzeitig bewegen (Mutex / Zustandsvariable).
2. Tests:
   - Verbindungsabbruch während Servo-Bewegung
   - Mehrere Browser gleichzeitig (Empfehlung: max. 2–3 Clients)
   - Neigungsereignis während Wartung (Anzeige korrekt, kein Deep-Sleep-Zwang)
   - Wartungsfenster-Timeout
3. Dokumentation im `README.md`: Bedienung, Passwort-Hinweis, Ablauf Wartung.

---

## Offene Entscheidungen
Keine offenen Entscheidungen mehr.

**Entschieden:**
- Servo-Bereich 0–180°.
- Lufttemperatur und Wassertemperatur (zwei DS18B20 am selben Bus, GPIO 14) werden im Frontend angezeigt.
- Inaktivitäts-Timeout der Wartung: 5 min.
- Kein Taster für Wartungsstart. WLAN wird nur nach dem Booten aktiviert.

---

## Hinweis zur Sicherheit
- WLAN-Zugangsdaten nur in `include/credentials.h` (in `.gitignore`). Keine Passwörter im Quellcode oder Log.
- Das Webfrontend ist im selben Netz wie `zhs_22_wil` erreichbar. Es hat keine eigene Authentifizierung. Vor Produktivbetrieb eine Login-Abfrage im Frontend ergänzen (Vorschlag: einfaches Passwort, Entscheidung offen).
- Der Servo-Befehl wird im Manuell-Modus serverseitig geprüft (Bereich und Modus).
