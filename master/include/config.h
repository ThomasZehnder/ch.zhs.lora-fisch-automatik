#pragma once
#include <Arduino.h>

// LoRa (E220), gleiche Verdrahtung wie beim Slave
constexpr uint8_t  PIN_LORA_RX  = 25;  // ESP32 RX2 <- E220 TXD
constexpr uint8_t  PIN_LORA_TX  = 26;  // ESP32 TX2 -> E220 RXD
constexpr uint8_t  PIN_LORA_M0  = 14;
constexpr uint8_t  PIN_LORA_M1  = 27;
constexpr uint8_t  PIN_LORA_AUX = 33;  // Eingang
constexpr uint32_t LORA_BAUD    = 9600;
constexpr uint32_t LORA_AUX_TIMEOUT = 2000;

// Temperatur: 2 × DS18B20 am selben Bus, Pull-Up 4.7 kΩ gegen 3.3 V
constexpr uint8_t  PIN_ONEWIRE  = 16;
constexpr uint32_t TEMP_INTERVAL_MS = 10000;  // Abstand zwischen zwei Messungen

// Alarm
constexpr uint8_t  PIN_SUMMER   = 19;  // Summer (aktiver Piezo, HIGH = an)
constexpr uint32_t SUMMER_ON_MS     = 500;   // Summer-Intervall bei Alarm: Ton
constexpr uint32_t SUMMER_PERIOD_MS = 1000;  // Periode (Ton + Pause)
constexpr uint8_t  PIN_ACK_BTN  = 23;  // Quittier-Taster gegen GND, interner Pull-Up
constexpr uint32_t ACK_DEBOUNCE_MS = 50;

// WLAN: erst Client, nach Timeout Access Point
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 15000;
constexpr char     AP_SSID[]  = "Fish-Master";
constexpr char     MDNS_NAME[] = "fischmaster";

// Blaue Onboard-LED, Active LOW: folgt dem Lastausgang und dient als Lebenszeichen
constexpr uint8_t  PIN_LED      = 22;

// Lastpuls für Powerbank (wie beim Slave): BC337 über 270 Ω an GPIO 4.
// Standardwerte, einstellbar im Webfrontend (lastpuls.html)
constexpr uint8_t  PIN_LOAD_PULSE = 4;
constexpr uint32_t LOAD_PULSE_INTERVAL_MS = 10000;  // Abstand von Pulsbeginn zu Pulsbeginn
constexpr uint32_t LOAD_PULSE_MS = 5000;            // Dauer des Lastpulses

// OLED 0,96" (SSD1306, I2C, 128 × 64) und Seitentaster
constexpr uint8_t  PIN_OLED_SDA   = 17;
constexpr uint8_t  PIN_OLED_SCL   = 18;
constexpr uint8_t  PIN_PAGE_BTN   = 32;  // Seitenumschaltung, gegen GND, interner Pull-up
constexpr uint8_t  OLED_ADDR      = 0x3C;
constexpr uint32_t OLED_REFRESH_MS = 500;

// Zustand an das Frontend senden
constexpr uint32_t STATE_INTERVAL_MS = 1000;
