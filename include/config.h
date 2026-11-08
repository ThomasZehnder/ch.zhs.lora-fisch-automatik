#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------
// Pin-Belegung (laut PLAN.md)
// ---------------------------------------------------------------
constexpr uint8_t PIN_LED          = 22;  // blaue Onboard-LED (Active LOW, nur Info)
constexpr uint8_t PIN_TILT         = 27;  // SW-520D, gegen GND, interner Pull-Up, LOW = geneigt
constexpr uint8_t PIN_BATT         = 34;  // Batteriespannung über Teiler 100k/100k
constexpr uint8_t PIN_ONEWIRE      = 14;  // 2 × DS18B20 (Luft, Wasser)
constexpr uint8_t PIN_SERVO_PWM    = 13;  // Modellservo
constexpr uint8_t PIN_SERVO_POWER  = 12;  // Gate des P-Kanal-MOSFET
constexpr uint8_t PIN_LORA_RX      = 16;  // ESP32 RX2 <- E220 TXD
constexpr uint8_t PIN_LORA_TX      = 17;  // ESP32 TX2 -> E220 RXD
constexpr uint8_t PIN_LORA_M0      = 4;
constexpr uint8_t PIN_LORA_M1      = 2;
constexpr uint8_t PIN_LORA_AUX     = 15;

// ---------------------------------------------------------------
// Servo
// ---------------------------------------------------------------
constexpr int      SERVO_MIN          = 0;
constexpr int      SERVO_MAX          = 180;
constexpr int      SERVO_PULSE_MIN_US = 500;
constexpr int      SERVO_PULSE_MAX_US = 2500;
constexpr uint32_t SERVO_SETTLE_MS    = 200;   // Vorlauf nach MOSFET-Einschalten
constexpr uint32_t SERVO_OFF_DELAY_MS = 3000;  // Abschalten nach Verbindungsabbruch / Moduswechsel
constexpr uint32_t SERVO_STEP_MS      = 500;   // Auto-Sequenz 0 -> 90 -> 0
constexpr uint8_t  SERVO_LEDC_CH      = 0;     // LEDC-Kanal für PWM (Arduino-ESP32 2.x API)

// Jigging-Zyklus (documentation/4-Phasen-Jigging-Zyklus.md)
constexpr int      JIG_ANGLE_UP      = 120;    // Phase 1: Aufmerksamkeits-Sprung
constexpr uint32_t JIG_UP_MS         = 2000;
constexpr uint32_t JIG_DROP_MS       = 2000;  // Phase 2: Trudelndes Absinken auf 0°
constexpr uint32_t JIG_DROP_STEPS    = 20;    // Phase 2 in 20 gleiche Schritte aufgeteilt
constexpr uint32_t JIG_DROP_STEP_MS  = JIG_DROP_MS / JIG_DROP_STEPS;  // 200 ms je Schritt
constexpr uint32_t JIG_TREMBLE_MS    = 5000;  // Phase 3: Zittern zwischen 0° und 3°
constexpr int      JIG_TREMBLE_DEG   = 15;
constexpr uint32_t JIG_TREMBLE_STEP_MS = 100;
constexpr uint32_t JIG_PAUSE_MS      = 30000; // Phase 4: Todes-Pause, Servo steht still
// P-Kanal-MOSFET am Pluspol: GPIO LOW schaltet das Servo ein
constexpr uint8_t  SERVO_POWER_ON     = LOW;

// ---------------------------------------------------------------
// LoRa (E220)
// ---------------------------------------------------------------
constexpr uint32_t LORA_BAUD        = 9600;
constexpr uint32_t LORA_AUX_TIMEOUT = 2000;
constexpr uint32_t LORA_TX_TIMEOUT  = 3000;

// ---------------------------------------------------------------
// Zeiten und WLAN
// ---------------------------------------------------------------
constexpr uint32_t WIFI_SCAN_TIMEOUT_MS  = 30000;   // WLAN nur nach Kaltstart, 30 s
constexpr uint32_t WEB_INACTIVITY_MS     = 300000;  // 5 min ohne Client -> Deep-Sleep
constexpr uint32_t TILT_DEBOUNCE_MS      = 50;
// Ruhe-Phase: alle 10 s ein kurzer Hub um ca. 5° statt 30 s Stillstand
constexpr uint32_t JIG_HUB_INTERVAL_MS = 10000;
constexpr int      JIG_HUB_DEG         = 5;
constexpr uint32_t JIG_HUB_MOVE_MS     = 200;   // Dauer je Richtung
constexpr uint8_t  JIG_HUB_COUNT       = JIG_PAUSE_MS / JIG_HUB_INTERVAL_MS;  // 3 Hübe in 30 s

constexpr uint64_t AUTO_INTERVAL_US      = JIG_HUB_INTERVAL_MS * 1000ULL;  // Timer-Aufwachen: alle 10 s
constexpr uint32_t TELEMETRY_MS          = 1000;
constexpr uint32_t SENSOR_MS             = 5000;
constexpr char     MDNS_NAME[]           = "fischautomatik";

// ---------------------------------------------------------------
// DS18B20-Adressen (64 Bit)
// Alle Nullen = nicht konfiguriert: Sensor wird über Busreihenfolge gewählt
// (Index 0 = Luft, Index 1 = Wasser). Nach dem ersten Start die im Seriellen
// Monitor ausgegebenen Adressen hier eintragen.
// ---------------------------------------------------------------
constexpr uint8_t DS_ADDR_AIR[8]   = {0, 0, 0, 0, 0, 0, 0, 0};
constexpr uint8_t DS_ADDR_WATER[8] = {0, 0, 0, 0, 0, 0, 0, 0};
