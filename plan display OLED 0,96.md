# PLAN Display bei Master

## Step 1 Machbarkeit
Display: 0,96 Zoll OLED, IIC, weiss, 128 × 64, Controller SSD1306 (Modul „OLED IIC Serielles Weisses OLED-Displaymodul 128X64 I2C SSD1306 12864“).
Prüfen, ob die Anzahl freier PIN's noch genügt, Vorschlag für Verdrahtung am Master.

### Ergebnis

**Belegte GPIO am Master** (aus `master/include/config.h` und `documentation/Verdrahtung_Master.md`):
4 (Lastpuls), 14, 27, 33 (E220 M0/M1/AUX), 16 (DS18B20), 19 (Summer), 22 (LED), 23 (Quittier-Taster), 25, 26 (E220 UART).

**Freie GPIO:**
- Ausgang geeignet: 5, 13, 17, 18, 32 (21 ist auf dem Lolin32 Lite nicht nach aussen geführt)
- Hinweis Slave: Der Ankerschalter wird auf GPIO 23 umgelegt, auf dem Slave ist 23 dann belegt
- Strapping-Pins (beim Booten heikel, nach Möglichkeit meiden): 0, 2, 12, 15
- Nur Eingang (ohne internen Pull-up): 34, 35, 36, 39

**Fazit:** Die Anzahl genügt deutlich. Das OLED ist ein I2C-Gerät und braucht nur 2 Signalleitungen (SDA, SCL). Dazu kommt der Seitentaster aus Step 2.

**Vorschlag Verdrahtung Display (I2C, Adresse meist 0x3C):**

| Display-Pin | GPIO Master | Hinweis |
|---|---|---|
| VCC | 3.3 V | Modul meist 3.3–5 V; 3.3 V verwenden, da Logik-Pegel am ESP32 3.3 V ist |
| GND | GND | |
| SCL | 18 | I2C-Takt |
| SDA | 17 | I2C-Daten |

- Die meisten Module haben Pull-ups (4.7 kΩ bis 10 kΩ) auf SDA und SCL. [prüfen: auf dem Modul vorhanden] Falls nicht, 4.7 kΩ von SDA und SCL nach 3.3 V.
- Auf dem Modul die Adresse prüfen (0x3C oder 0x3D, oft per Lötbrücke). [prüfen]
- Die Ansteuerung ist nur Schreiben, kein MISO nötig.

**Helligkeit:**
- Das OLED hat keine Hintergrundbeleuchtung. Die Helligkeit wird per Kontrast-Befehl des SSD1306 in Software eingestellt. 
- GPIO 5 bleibt frei.

**Vorschlag Seitentaster (Step 2):**
- Taster zwischen GPIO 32 und GND
- Interner Pull-up (`INPUT_PULLUP`), kein externer Widerstand nötig
- Gedrückt = LOW, Entprellung wie beim Quittier-Taster (50 ms)

**Belegung nach dem Umbau:** 18 (I2C SCL), 17 (I2C SDA) und 32 (Seitentaster) belegt. Frei bleiben 5, 13 (Ausgang), 0, 2, 12, 15 (Strapping) sowie 34, 35, 36, 39 (nur Eingang).
Quittier-Taster bleibt auf GPIO 23 (Master).

**Offene Punkte (nicht Teil der Pin-Prüfung):**
- RAM: Der Puffer für 128 × 64 Pixel braucht nur ca. 1 kB. Kein Problem für den Lolin32 Lite ohne PSRAM.
- Stromaufnahme: Ein weisses OLED zieht bei vielen hellen Pixeln einige 10 mA. Es läuft am 3.3-V-Regler, der bereits durch WLAN, LoRa und Lastpuls belastet ist. Messung vor dem Einbau empfohlen. Dunkle Darstellung (wenig weisse Fläche) reduziert den Verbrauch.
- Bibliothek: Adafruit SSD1306 @ 2.5.18 und Adafruit GFX Library @ 2.0.1, eingetragen in `platformio.ini` (nur `lolin32_master`). Build noch nicht geprüft.
- Der I2C-Bus ist nur für das Display gedacht, damit kein Konflikt mit anderen Geräten entsteht.
- Pinbelegung ist ein Vorschlag, noch nicht am Board verifiziert. Vor dem Verlöten die Pinbezeichnungen am Lolin32 Lite prüfen.

## Step 2 Anzeige

**Status: Code umgesetzt, Build und Test am Board stehen aus.**

 * Umschalten mit einen zusätzlichen Taster (Pullup, ziehen auf GND): GPIO 32, interner Pull-up, Entprellung 50 ms
 * Seite 1 Netzwerk: Eigene IP Adresse, ob WLAN verbunden oder als Accesspoint arbeitend, Verbindungszustand der Slaves (bis 3 Zeilen)
 * Seite 2 Master: Temperaturen beider Master-Eingänge, Alarmstatus, Anzahl Slaves online
 * Seite 3-5 Slave 1-3: Luft- und Wassertemperatur, Ankerschalter, Neigung, Status
 * Seite 6 AP-Clients, nur wenn der Master als Access Point arbeitet: Anzahl verbundener Geräte, je Gerät IP-Adresse und Feldstärke (bis 5 Zeilen). Ohne IP (DHCP läuft noch) das Ende der MAC-Adresse.
 * Umsetzung: `master/src/oled.cpp`, `master/include/oled.h`, Pins in `master/include/config.h`, Schnittstellen `fleet::slaveView()` und `web::ipAddress()`/`web::isAccessPoint()`. Aktualisierung alle 500 ms (`OLED_REFRESH_MS`) und beim Seitenwechsel.
 * Offen: Build mit `lolin32_master`, Test am Board, Messung der I2C-Blockierzeit bei der Aktualisierung.

### Vorschlag: Gelb-Blau-OLED (zweifarbig)

Ein OLED mit gelbem oberen und blauem unteren Bereich (gleiche Auflösung 128 × 64, gleicher Controller SSD1306, gleiche I2C-Verdrahtung wie oben).

- **Gelber Bereich (oben, ca. 16 Pixelzeilen):** Kopfzeile mit Seitentitel und Status, z. B. Seitennummer, WLAN/AP-Symbol, Verbindungsstatus.
- **Blauer Bereich (unten, ca. 48 Pixelzeilen):** Inhalt der Seite, z. B. IP-Adresse, Slave-Werte, Temperaturen.
- Texte in der gelben Zone gut lesbar halten: nur grosse, kurze Angaben, keine dünnen Linien.
- Die Grenze zwischen Gelb und Blau liegt bei der Pixelzeile 16 [prüfen: Höhe der gelben Zone beim gewählten Modul].
- Die Software-Helligkeit (Kontrast-Befehl) wirkt auf beide Bereiche gleich. Gelb und Blau lassen sich nicht separat dimmen.

