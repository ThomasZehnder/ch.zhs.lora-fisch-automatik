# Lora-Fische-Automatik

PlatformIO-Projekt für das **WEMOS/LOLIN32 Lite** (ESP32, Framework: Arduino).

## Voraussetzungen

- [VS Code](https://code.visualstudio.com/) mit der Erweiterung **PlatformIO IDE**
- oder PlatformIO Core (`pip install platformio`)

## Verwendung

```bash
pio run                  # Kompilieren
pio run -t upload        # Auf das Board flashen
pio device monitor       # Serielle Ausgabe (115200 Baud)
```

Die Umgebung heisst `lolin32_lite` (siehe `platformio.ini`).

## Struktur

```
platformio.ini   Projekt- und Board-Konfiguration
src/main.cpp     Hauptprogramm
include/         Header-Dateien
lib/             Eigene Bibliotheken
test/            Tests
```
