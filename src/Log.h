/*
Log.h - serial diagnostics.

Replaces the old pattern of sprintf() into a shared 100-byte buffer followed by Serial.println(),
which overflowed whenever a message (e.g. a long MQTT topic) was bigger than the buffer.
Serial.printf formats into its own appropriately sized buffer.
*/
#pragma once

#include <Arduino.h>
#include "config.h"

#ifdef A2M_DEBUG
#define LOGF(fmt, ...) Serial.printf(fmt "\r\n", ##__VA_ARGS__)
#else
#define LOGF(fmt, ...) do {} while (0)
#endif

#ifdef A2M_DEBUG_LEVEL2
#define LOGF2(fmt, ...) Serial.printf(fmt "\r\n", ##__VA_ARGS__)
#else
#define LOGF2(fmt, ...) do {} while (0)
#endif
