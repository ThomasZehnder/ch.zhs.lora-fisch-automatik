#pragma once
#include <Arduino.h>

// LoRa (E220), gleiche Verdrahtung wie beim Slave
constexpr uint8_t  PIN_LORA_RX  = 32;  // ESP32 RX2 <- E220 TXD
constexpr uint8_t  PIN_LORA_TX  = 33;  // ESP32 TX2 -> E220 RXD
constexpr uint8_t  PIN_LORA_M0  = 26;
constexpr uint8_t  PIN_LORA_M1  = 25;
constexpr uint8_t  PIN_LORA_AUX = 35;  // Eingang (nur Input am ESP32)
constexpr uint32_t LORA_BAUD    = 9600;
constexpr uint32_t LORA_AUX_TIMEOUT = 2000;

// Alarm
constexpr uint8_t  PIN_SUMMER   = 19;  // Summer (aktiver Piezo, HIGH = an)
constexpr uint8_t  PIN_ACK_BTN  = 23;  // Quittier-Taster gegen GND, interner Pull-Up
constexpr uint32_t ACK_DEBOUNCE_MS = 50;

// WLAN: erst Client, nach Timeout Access Point
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 30000;
constexpr char     AP_SSID[]  = "Fish-master";
constexpr char     MDNS_NAME[] = "fischmaster";

// Blaue Onboard-LED: Lebenszeichen, Active LOW
constexpr uint8_t  PIN_LED      = 22;
constexpr uint32_t LED_PERIOD_MS = 5000;  // alle 5 s
constexpr uint32_t LED_ON_MS     = 500;    // für 500 ms an

// Lastpuls für Powerbank (wie beim Slave): BC337 über 270 Ω an GPIO 4
constexpr uint8_t  PIN_LOAD_PULSE = 4;
constexpr uint32_t LOAD_PULSE_INTERVAL_MS = 10000;  // Abstand zwischen zwei Lastpulsen
constexpr uint32_t LOAD_PULSE_MS = 50;              // Dauer des Lastpulses

// Zustand an das Frontend senden
constexpr uint32_t STATE_INTERVAL_MS = 1000;
