#pragma once
#include <Arduino.h>

// LoRa (E220), gleiche Verdrahtung wie beim Slave
constexpr uint8_t  PIN_LORA_RX  = 16;  // ESP32 RX2 <- E220 TXD
constexpr uint8_t  PIN_LORA_TX  = 17;  // ESP32 TX2 -> E220 RXD
constexpr uint8_t  PIN_LORA_M0  = 4;
constexpr uint8_t  PIN_LORA_M1  = 2;
constexpr uint8_t  PIN_LORA_AUX = 15;
constexpr uint32_t LORA_BAUD    = 9600;
