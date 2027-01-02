#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------
// Pin-Belegung (laut PLAN.md)
// ---------------------------------------------------------------
constexpr uint8_t PIN_LED          = 22;  // blaue Onboard-LED (Active LOW, nur Info)
constexpr uint8_t PIN_TILT         = 32;  // RTC-fähig (Deep-Sleep-Wecker), SW-520D, gegen GND, interner Pull-Up, LOW = geneigt
constexpr uint8_t PIN_ONEWIRE      = 16;  // 2 × DS18B20 (Luft, Wasser)
constexpr uint8_t PIN_SERVO_PWM    = 13;  // Modellservo
constexpr uint8_t PIN_LORA_RX      = 25;  // ESP32 RX2 <- E220 TXD
constexpr uint8_t PIN_LORA_TX      = 26;  // ESP32 TX2 -> E220 RXD
constexpr uint8_t PIN_LORA_M0      = 14;
constexpr uint8_t PIN_LORA_M1      = 27;
constexpr uint8_t PIN_LORA_AUX     = 33;  // Eingang
constexpr uint8_t PIN_ANCHOR       = 23;  // Ankerschutz-Schalter gegen GND, interner Pull-Up, LOW = geschlossen
constexpr uint8_t PIN_LOAD_PULSE   = 4;  // Lastpuls für Powerbank: GPIO4 (RTC-fähig) -> R_Basis 270 Ω -> BC337 (siehe documentation/powerbank lastpuls.md)

// ---------------------------------------------------------------
// Servo
// ---------------------------------------------------------------
constexpr int      SERVO_MIN          = 0;
constexpr int      SERVO_MAX          = 180;
constexpr int      SERVO_PULSE_MIN_US = 1000;
constexpr int      SERVO_PULSE_MAX_US = 2200;
constexpr uint32_t SERVO_SETTLE_MS    = 200;   // Vorlauf nach dem Start des PWM-Signals
constexpr uint32_t SERVO_OFF_DELAY_MS = 3000;  // PWM-Signal aus nach Verbindungsabbruch / Moduswechsel
constexpr uint32_t SERVO_STEP_MS     = 500;   // Auto-Sequenz 0 -> 90 -> 0
constexpr uint8_t  SERVO_LEDC_CH      = 0;     // LEDC-Kanal für PWM (Arduino-ESP32 2.x API)

// Jigging-Zyklus (documentation/4-Phasen-Jigging-Zyklus.md)
constexpr int      JIG_ANGLE_UP      = 120;    // Phase 1: Aufmerksamkeits-Sprung
constexpr uint32_t JIG_UP_MS         = 2000;
constexpr uint32_t JIG_UP_RAMP_MS    = 400;   // Phase 1: Rampe 0° -> Sprung-Winkel (Rest von JIG_UP_MS: oben halten)
constexpr uint32_t JIG_DROP_MS       = 2000;  // Phase 2: Trudelndes Absinken auf 0°, Rampe über die ganze Dauer
constexpr uint32_t JIG_RAMP_STEP_MS  = 20;    // Rampen-Takt: neuer Winkel alle 20 ms (= 1 PWM-Periode)
constexpr uint32_t JIG_TREMBLE_MS    = 10000;  // Phase 3: Zittern zwischen 0° und 3°
constexpr int      JIG_TREMBLE_DEG   = 30;
constexpr uint32_t JIG_TREMBLE_STEP_MS = 1000;
constexpr uint32_t JIG_PAUSE_MS      = 30000; // Phase 4: Todes-Pause, Servo steht still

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
// Ablauf nach Kaltstart: 1. zhs_22_wil, 2. Fish-Master (Access Point des Masters), 3. eigener Access Point
constexpr uint32_t FISH_AP_TIMEOUT_MS    = 30000;   // Verbindungsversuch mit Fish-Master
constexpr char     FISH_AP_SSID[]        = "Fish-Master";  // muss mit AP_SSID des Masters übereinstimmen
constexpr char     FISH_AP_PASSWORD[]    = "";      // muss mit AP_PASSWORD des Masters übereinstimmen (leer = offen)
constexpr uint32_t WEB_INACTIVITY_MS     = 120000;  // 2 min ohne Client -> Deep-Sleep
constexpr uint32_t TILT_DEBOUNCE_MS      = 50;
// Lastpuls für die Powerbank, Standardwerte (einstellbar auf der Lasttest-Seite)
constexpr uint32_t LOAD_PULSE_INTERVAL_MS = 10000;  // Abstand von Pulsbeginn zu Pulsbeginn
constexpr uint32_t LOAD_PULSE_MS = 5000;            // Dauer des Lastpulses

constexpr uint32_t TELEMETRY_MS          = 1000;
constexpr uint32_t SENSOR_MS             = 5000;

