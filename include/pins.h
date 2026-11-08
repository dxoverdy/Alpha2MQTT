/*
pins.h - ESP32 GPIO assignments for Alpha2MQTT.

These match the wiring documented in README.md (NodeMCU-32S / ESP32-DevKitC style boards).
*/
#pragma once

#include <stdint.h>

// RS485 transceiver (MAX3485 / MAX485) on UART2
constexpr int PIN_RS485_RX = 16;        // ESP32 RX2  <- transceiver RO / TXD
constexpr int PIN_RS485_TX = 17;        // ESP32 TX2  -> transceiver DI / RXD
constexpr int PIN_RS485_DE_RE = 33;     // Driver enable (DE+RE tied together, or EN).  High = transmit.
constexpr uint8_t RS485_UART_NUM = 2;

// I2C for the SH1106G OLED (4-pin module, no reset line)
constexpr int PIN_I2C_SDA = 21;
constexpr int PIN_I2C_SCL = 22;
constexpr int8_t PIN_OLED_RESET = -1;   // Not connected

// On-board LED.  Active HIGH on NodeMCU-32S / DevKitC (the ESP8266 D1 mini was active LOW).
constexpr int PIN_STATUS_LED = 2;
constexpr bool STATUS_LED_ACTIVE_HIGH = true;
