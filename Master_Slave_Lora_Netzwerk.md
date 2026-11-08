# Plan: Master/Slave-Netzwerk über LoRa

## Ziel

Ein Master sammelt die Daten von bis zu drei Slave-Stationen über LoRa und zeigt die Zustände per WLAN auf dem Handy an. Meldet ein Slave einen Neigungsalarm oder ist ein Slave offline, alarmiert der Master akustisch: am Gerät selbst und im Frontend auf dem Handy.

## Annahmen (bitte prüfen)

- **Zuordnung:** Die Slaves unterscheiden sich über ihre MAC-Adresse. Die gemeinsame JSON ordnet jede MAC einer Slave-Nummer (1, 2, 3) zu.
- **Hardware:** ESP32 auf beiden Seiten. Für den Slave ist im Projekt bereits der Ebyte E220-900T22D (LLCC68, UART-Anbindung) vorgesehen, nicht ein SX1262. Der Master hat zusätzlich einen Summer.
- **Frequenz:** EU868. Die Duty-Cycle-Grenze von 1 % ist beim Senden zu beachten.
- **Netzwerk:** Der Master verbindet sich mit "zhs_22_wil" oder wenn nach 30 Sekunden nicht gefunden spannt er ein eigenen Accesspoint  "Fish-master" auf, damit er auch ohne Router funktioniert. 

## Stand im Projekt Lora-Fische-Automatik (Slave-Basis)

Das Projekt ist bereits eine Slave-Station. Die folgenden Punkte stammen aus dem Code und den Plänen `PLAN.md` und `PLAN_Webmonitoring.md`.

- **Hardware:** ESP32 Lolin32 Lite, Ebyte E220-900T22D (868 MHz, UART, Steuerpins M0 = GPIO 4, M1 = GPIO 2, AUX = GPIO 15, Serial2 an GPIO 16/17).
- **Sensorik:** Neigungsschalter SW-520D an GPIO 27 (Schalter, kein Winkelsensor), zwei DS18B20 (Luft und Wasser) am Bus an GPIO 14. Keine Spannungsmessung, siehe Abschnitt „Spannungsmessung entfernt“.
- **Versorgung (Entscheidung):** Powerbank LiPo 10 000 mAh mit 5-V-Ausgang, direkt an den 5V-Pin des Lolin32 Lite. Kein Boost nötig. Begründung: günstigste kompakte Lösung. Der bisherige Einzelbetrieb mit 4 × NiMH und Boost (`PLAN.md`) ist damit für die Slaves ersetzt.
- **Betrieb:** Deep-Sleep. Der Timer weckt alle 30 s für einen Jigging-Zyklus mit anschliessender LoRa-Sendung (ca. alle 38 s). Eine Neigung löst sofort eine LoRa-Sendung aus.
- **Aktuelles LoRa-Paket:** Klartext im Format `T:<Luft>,<Wasser>,V:<Spannung>,E:<Neigungszähler>`, ohne MAC, Nummer, Sequenz oder Quittung. Fehlende Temperaturen werden als -127 gesendet.
- **WLAN:** Der Slave ist im Projekt eine Station am Netz `zhs_22_wil`, mit 30 s Suche nur nach dem Kaltstart. Ein eigener Access Point ist nicht vorgesehen. Das Webfrontend ist über `fischautomatik.local` erreichbar.
- **Bekannte Lücke für das Netzwerk:** Während der WLAN-Wartung schläft der Slave nicht und sendet keinen Timer-Zyklus. Ohne Anpassung würde der Master ihn nach `offlineAfterS` als offline melden, obwohl er läuft. Entweder die Wartung im Master als Status berücksichtigen oder im Wartungsmodus periodisch senden.

## Systemübersicht

```
Slave 1 ─┐
Slave 2 ─┼── LoRa ──► Master (ESP32 + LoRa)
Slave 3 ─┘              ├─ Webserver + WebSocket (Frontend)
                        ├─ Summer (Alarm am Gerät)
                        └─ WLAN (AP oder Client) ──► Handy (Browser)
```

## Zuordnungs-JSON

Eine Datei, die Master und Slaves gemeinsam nutzen. Sie liegt im Repo und wird beim Bauen in beide Firmwares eingebettet.

```json
{
  "slaves": [
    { "number": 1, "mac": "AA:BB:CC:DD:EE:01", "name": "Slave 1" },
    { "number": 2, "mac": "AA:BB:CC:DD:EE:02", "name": "Slave 2" },
    { "number": 3, "mac": "AA:BB:CC:DD:EE:03", "name": "Slave 3" }
  ],
  "thresholds": {
    "telemetryIntervalS": 30,
    "offlineAfterS": 120
  }
}
```

- Der **Slave** liest beim Start seine eigene MAC und sucht sie in der JSON. Die Nummer dort ist seine Slave-Nummer.
- Der **Master** nutzt dieselbe JSON, um Pakete zu prüfen. Unbekannte MACs werden verworfen.
- Schwellwerte stehen ebenfalls in der JSON, damit sie an einer Stelle gepflegt werden.

## LoRa-Protokoll

Kleine Binärpakete mit festem Kopf:

| Feld | Grösse | Inhalt |
|---|---|---|
| Version | 1 Byte | Protokollversion |
| Typ | 1 Byte | Telemetrie, Alarm, Quittung |
| MAC | 6 Bytes | Absender-MAC |
| Nummer | 1 Byte | Slave-Nummer (1–3) |
| Sequenz | 2 Bytes | Zählt pro Slave hoch, erkennt verlorene Pakete |
| Nutzdaten | variabel | Messwerte bzw. Alarmgrund |

- **Telemetrie:** alle 30 s (aus der JSON). Enthält Neigung und Status, keine Spannung. Im Projekt: derzeit ca. alle 38 s über den Timer-Zyklus.

- **Alarm:** wird sofort gesendet und bis zur Quittung durch den Master wiederholt (z. B. alle 2 s, maximal 5 Mal).
- **Quittung:** Der Master bestätigt jeden Alarm. Ohne Quittung wiederholt der Slave.
- **Offline:** Meldet sich ein Slave länger als `offlineAfterS` nicht, zeigt der Master „offline“ und alarmiert.

Entschieden: Kein Schlüssel und kein HMAC. Die MAC im Paket dient als Erkennung, siehe Frage 7.

## Alarmierung

- **Auslöser:** Neigungsmeldung eines Slaves, Slave offline.
- **Am Master:** Summer dauerhaft, bis quittiert.
- **Im Frontend:** Der Alarm wird per WebSocket gemeldet und mit einem Ton im Browser abgespielt. Browser erlauben Ton erst nach einer Interaktion. Deshalb gibt es einen Knopf „Alarmton aktivieren“, den man einmal nach dem Öffnen drückt.
- **Quittieren:** Ein Knopf im Frontend und einer am Master stoppen den Alarm. Ein neuer Alarm nach dem Quittieren startet wieder.

## Master: Frontend

- Kacheln pro Slave: Name, Nummer, online/offline, Neigung, Zeitpunkt der letzten Meldung.
- Alarmbereich oben, wenn ein Alarm offen ist.
- Keine Installation nötig: einfache Webseite, die der Master ausliefert, Aktualisierung per WebSocket.

## Slave

- Misst Neigung (Schalter SW-520D) und Temperaturen. Keine Spannungsmessung.
- Sendet Telemetrie und Alarme über LoRa.
- Schlafmodus: Mit der Powerbank ist der Deep-Sleep nur sinnvoll, wenn die Powerbank bei dem sehr kleinen Strom nicht selbst abschaltet. Viele Powerbanks tun das bei wenigen Milliampere, je nach Modell. Das muss am Slave gemessen werden, bevor die Schlafphasen festgelegt werden.

## Spannungsmessung entfernt

Der Slave misst keine Spannung mehr, und der Master löst keinen Spannungsalarm aus.

**Begründung:**
- Die Powerbank liefert eine geregelte 5-V-Ausgangsspannung. Diese bleibt bis kurz vor dem Ende konstant und sagt deshalb nichts über den Ladezustand aus.
- Der Ladezustand der Powerbank ist über die Ausgangsspannung nicht messbar. Zellspannungen sind von aussen nicht zugänglich.
- Ein Spannungsgrenzwert wäre damit willkürlich und würde im Feld falsche Sicherheit oder Fehlalarme erzeugen.
- Ein leerer Slave wird über die Offline-Erkennung des Masters erkannt (`offlineAfterS`). Das deckt den wichtigsten Fall ab.

**Folgen:**
- Die JSON enthält keinen Spannungsgrenzwert mehr.
- Die Telemetrie überträgt keine Spannung mehr.
- Das Frontend zeigt keine Spannung mehr.

**Offen im Projekt-Code:** Die aktuelle Firmware misst die Batteriespannung über GPIO 34 und sendet sie im Paket als `V:`. Diese Messung ist mit der Powerbank nicht mehr sinnvoll. Die Entfernung aus dem Code ist noch nicht umgesetzt.

## Offene Fragen

1. **Hardware:** Welche Boards und LoRa-Module genau? Gibt es schon Geräte?
   → Projektstand: Slave-Prototyp mit Lolin32 Lite und E220-900T22D ist in Arbeit. Für den Master ist nichts festgelegt.
2. **Neigungssensor:** Schalter (ja/nein) oder Messsensor (Winkel)? Welcher Typ?
   → Projektstand: Schalter SW-520D (ja), kein Winkel.
3. **Spannungsmessung:** entfällt. Begründung siehe Abschnitt „Spannungsmessung entfernt“.
4. **Stromversorgung:** Netzteil oder Batterie bei den Slaves? --> Powerbank Lipo mit 10'000mAh
   → Entscheidung: Powerbank LiPo 10 000 mAh mit 5-V-Ausgang für die Slaves. Begründung: günstigste kompakte Lösung, 5 V vorhanden.
5. **Reichweite und Umgebung:** Wie weit liegen Master und Slaves auseinander, und gibt es Hindernisse?
   → Einsatzort: offenes Gelände auf einem zugefrorenen See, freie Sicht ohne Hindernisse.
   → Ziel-Reichweite: 1 bis 2 km zwischen Master und Slave. Die Herstellerangaben des E220 gelten nur unter Idealbedingungen. Der Reichweitentest in Umsetzungsschritt 1 muss deshalb auf dem Eis erfolgen.
   → Auslegung für 1 bis 2 km: Eine Antenne mit mehr Gewinn und eine erhöhte Montage (Master am Ufer oder in der Hütte) verbessern die Reichweite. Die Datenrate des E220 sollte auf den langsamen, robusten Modus gesetzt werden. Beides ist im Test zu prüfen.
   → Hinweis Kälte: Eine LiPo-Powerbank verliert bei Frost deutlich an Kapazität und kann sich bei Kälte abschalten. Das betrifft die Slaves draussen (Einsatz bei Frost, siehe Projekt -10 °C). Das muss im Test bei Kälte geprüft werden.
6. **Netzwerk:** Soll der Master einen eigenen Access Point aufspannen oder ins bestehende WLAN?
   → Projektstand: Die Slaves sind Stationen im Netz `zhs_22_wil`. Ein Fallback auf einen eigenen AP wäre neu und müsste mit der 30-s-Suche abgestimmt werden.
7. **Sicherheit:** Reicht die MAC als Erkennung, oder soll ein Schlüssel dazukommen?
   → Entscheidung: Die MAC als Erkennung reicht. Kein Schlüssel, kein HMAC.
8. **JSON-Verteilung:** Einbetten beim Bauen (Änderung = neu flashen) oder Änderung über den Master (Slave bekommt die Nummer per LoRa zugewiesen)?
   → Projektstand: Der E220 kann eine Adresse und einen Kanal pro Modul haben. Das wäre eine Alternative zur MAC-Erkennung im Paket. Entscheidung offen.

## Umsetzungsschritte

1. Hardware festlegen und LoRa-Verbindung zwischen zwei Boards testen (Reichweite, Paketverlust). Dabei den Auto-Off der Powerbank bei Slave-Strom im Deep-Sleep prüfen.
2. Paketformat und Zuordnungs-JSON festlegen (Schritt 1 nach Antworten auf die offenen Fragen).
3. Slave-Firmware: Messung, Telemetrie, Alarm mit Quittung.
4. Master-Firmware: Empfang, Prüfung über MAC, Speicherung des letzten Stands, offline-Erkennung.
5. Master-Frontend: Kacheln, Alarmbereich, Ton, Quittieren.
6. Summer am Master und Test aller Alarmwege.
7. Feldtest über mehrere Stunden mit allen drei Slaves.
