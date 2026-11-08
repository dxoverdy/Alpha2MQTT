/*
config.h - user-tunable settings for Alpha2MQTT.

Credentials live in secrets.h (copy secrets.h.example).  GPIOs live in pins.h.
*/
#pragma once

#include <stdint.h>

// Firmware version, shown on the display and in the boot log.
#define A2M_VERSION "v2.0-dev"

// Used as the network hostname, the mDNS name for OTA (<DEVICE_NAME>.local),
// the MQTT client id and the root of every MQTT topic.
// Give each Alpha2MQTT on your network a unique name.
#define DEVICE_NAME "Alpha2MQTT"

// ---------------------------------------------------------------------------------------------
// Inverter
// ---------------------------------------------------------------------------------------------

// Modbus slave address. 0x55 is the AlphaESS default.
#define ALPHA_SLAVE_ID 0x55

// Fixed baud rate, or 0 to scan the common rates on boot until the inverter answers.
// Known defaults: SMILE5 / SMILE-B3 / SMILE-T10 9600, Storion T30 19200.
constexpr uint32_t ALPHA_BAUD_RATE = 0;

// Some systems (reported at 115200 baud) need a pause between requests to answer reliably.
// 0 disables.  Try 80, then reduce (60, 40...) until reads become unreliable.
constexpr uint32_t RS485_INTER_REQUEST_DELAY_MS = 0;

// How long to wait for each byte of a response.  The Modbus spec says 300ms; 400ms proved reliable.
constexpr uint32_t RS485_BYTE_TIMEOUT_MS = 400;

// Pause between the individual register writes that make up a charge/discharge command.
constexpr uint32_t DISPATCH_WRITE_GAP_MS = 400;

// If values for some registers appear to be out by a decimal place or two, adjust these.
// Documentation declares 1V; readings of 2421 for 242.1V show it's really 0.1V.
#define GRID_VOLTAGE_MULTIPLIER 0.1
// Documentation declares 0.001V; a reading of 334 is clearly 3.34V.
#define CELL_VOLTAGE_MULTIPLIER 0.01
// Documentation declares 0.1C; readings of 2720 suggest 0.01C.
#define INVERTER_TEMP_MULTIPLIER 0.01
// Documentation declares 0.1kWh; 308695 against 3086kWh on the web portal suggests 0.01.
#define TOTAL_ENERGY_MUTLIPLIER 0.01
// Dispatch SOC is documented as 0.4%/bit (measured closer to 0.396).
#define DISPATCH_SOC_MULTIPLIER 0.4

// ---------------------------------------------------------------------------------------------
// MQTT
// ---------------------------------------------------------------------------------------------

// Largest JSON payload Alpha2MQTT will build.  16KB comfortably holds every handled register.
constexpr size_t MQTT_PAYLOAD_SIZE = 16384;
constexpr uint16_t MQTT_KEEPALIVE_SECONDS = 60;

// ---------------------------------------------------------------------------------------------
// Resilience
// ---------------------------------------------------------------------------------------------

// Restart the device every N hours, or 0 to never.  For routers whose DHCP leases silently
// stop traffic without dropping WiFi.  Uses 64-bit uptime so any value works.
constexpr uint32_t FORCE_RESTART_HOURS = 0;

// Restart if WiFi has been down this long (0 = never).  Reconnection is otherwise automatic.
constexpr uint32_t WIFI_DOWN_RESTART_MINUTES = 30;

// If the firmware crashes this many times in a row shortly after boot, start in safe mode:
// WiFi + OTA only, so a bad build can be replaced without a USB cable.
constexpr uint8_t SAFE_MODE_CRASH_THRESHOLD = 3;
// Uptime after which a boot is considered good and the crash counter is cleared.
constexpr uint32_t SAFE_MODE_STABLE_SECONDS = 60;

// ---------------------------------------------------------------------------------------------
// Diagnostics (serial output at 115200 baud)
// ---------------------------------------------------------------------------------------------
#define A2M_DEBUG                 // General progress and errors
//#define A2M_DEBUG_LEVEL2        // Byte-by-byte Modbus tracing (floods the serial port)
//#define A2M_DEBUG_TX_RX         // Hex dump of every Modbus frame sent and received
