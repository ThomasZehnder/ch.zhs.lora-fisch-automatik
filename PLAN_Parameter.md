# Parameterseite Webfrontend (Slave)

## Ziel

- Parameter im Webfrontend editieren
- Gespeichert als JSON auf dem Filesystem (LittleFS)
- Beim Hochlauf werden die Parameter aus dem JSON geladen

## Anforderungen

1. **Editieren:** Alle Parameter sind auf der Seite im Webfrontend änderbar.
2. **Speichern:** Die Werte werden als JSON auf dem Filesystem abgelegt.
3. **Laden:** Beim Hochlauf liest der Slave die JSON-Datei und übernimmt die Werte.
4. **Zurücksetzen:** Das Frontend hat eine Taste „Auf Werkseinstellung zurücksetzen“.
