# Plan: Master/Slave-Netzwerk über LoRa

## Ziel

Ein Master sammelt die Daten von bis zu drei Slave-Stationen über LoRa und zeigt die Zustände per WLAN auf dem Handy an. Meldet ein Slave einen Neigungsalarm oder unterschreitet die Spannung einen kritischen Wert, alarmiert der Master akustisch: am Gerät selbst und im Frontend auf dem Handy.

## Annahmen (bitte prüfen)

- **Zuordnung:** Die Slaves unterscheiden sich über ihre MAC-Adresse. Die gemeinsame JSON ordnet jede MAC einer Slave-Nummer (1, 2, 3) zu.
- **Hardware:** ESP32 mit LoRa-Modul (z. B. SX1262) auf beiden Seiten. Der Master hat zusätzlich einen Summer.
- **Frequenz:** EU868. Die Duty-Cycle-Grenze von 1 % ist beim Senden zu beachten.
- **Netzwerk:** Der Master verbindet sich mit zhs_22_wil oder wenn nach 30 Sekunden nicht gefunden spannt er ein eigenen Accesspoint  "Fish-master" auf, damit er auch ohne Router funktioniert. 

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
    "voltageMinV": 210.0,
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

- **Telemetrie:** alle 30 s (aus der JSON). Enthält Spannung, Strom, Neigung und Status.
- **Alarm:** wird sofort gesendet und bis zur Quittung durch den Master wiederholt (z. B. alle 2 s, maximal 5 Mal).
- **Quittung:** Der Master bestätigt jeden Alarm. Ohne Quittung wiederholt der Slave.
- **Offline:** Meldet sich ein Slave länger als `offlineAfterS` nicht, zeigt der Master „offline“ und alarmiert.

Optional: einen kurzen Schlüssel oder HMAC anhängen, damit fremde Sender nicht einfach Alarme auslösen können. Das ist eine offene Entscheidung, siehe unten.

## Alarmierung

- **Auslöser:** Neigungsmeldung eines Slaves, Spannung unter `voltageMinV`, Slave offline.
- **Am Master:** Summer dauerhaft, bis quittiert.
- **Im Frontend:** Der Alarm wird per WebSocket gemeldet und mit einem Ton im Browser abgespielt. Browser erlauben Ton erst nach einer Interaktion. Deshalb gibt es einen Knopf „Alarmton aktivieren“, den man einmal nach dem Öffnen drückt.
- **Quittieren:** Ein Knopf im Frontend und einer am Master stoppen den Alarm. Ein neuer Alarm nach dem Quittieren startet wieder.

## Master: Frontend

- Kacheln pro Slave: Name, Nummer, online/offline, Spannung, Strom, Neigung, Zeitpunkt der letzten Meldung.
- Alarmbereich oben, wenn ein Alarm offen ist.
- Keine Installation nötig: einfache Webseite, die der Master ausliefert, Aktualisierung per WebSocket.

## Slave

- Misst Spannung (Spannungsteiler auf ADC) und Neigung (Sensor oder Schalter).
- Sendet Telemetrie und Alarme über LoRa.
- Schlafmodus nur, wenn die Versorgung das verlangt. Das ist noch offen.

## Offene Fragen

1. **Hardware:** Welche Boards und LoRa-Module genau? Gibt es schon Geräte?
2. **Neigungssensor:** Schalter (ja/nein) oder Messsensor (Winkel)? Welcher Typ?
3. **Spannung:** Welche Spannung wird gemessen, und welcher Wert gilt als kritisch? Der Wert 210 V in der JSON ist nur ein Platzhalter.
4. **Stromversorgung:** Netzteil oder Batterie bei den Slaves?
5. **Reichweite und Umgebung:** Wie weit liegen Master und Slaves auseinander, und gibt es Hindernisse?
6. **Netzwerk:** Soll der Master einen eigenen Access Point aufspannen oder ins bestehende WLAN?
7. **Sicherheit:** Reicht die MAC als Erkennung, oder soll ein Schlüssel dazukommen?
8. **JSON-Verteilung:** Einbetten beim Bauen (Änderung = neu flashen) oder Änderung über den Master (Slave bekommt die Nummer per LoRa zugewiesen)?

## Umsetzungsschritte

1. Hardware festlegen und LoRa-Verbindung zwischen zwei Boards testen (Reichweite, Paketverlust).
2. Paketformat und Zuordnungs-JSON festlegen (Schritt 1 nach Antworten auf die offenen Fragen).
3. Slave-Firmware: Messung, Telemetrie, Alarm mit Quittung.
4. Master-Firmware: Empfang, Prüfung über MAC, Speicherung des letzten Stands, offline-Erkennung.
5. Master-Frontend: Kacheln, Alarmbereich, Ton, Quittieren.
6. Summer am Master und Test aller Alarmwege.
7. Feldtest über mehrere Stunden mit allen drei Slaves.
