/*
Inverter.h - owns the Modbus link to the AlphaESS system.

On boot the baud rate is found by trying common rates one per second (or the fixed
ALPHA_BAUD_RATE).  The old setup() did this in an endless blocking loop, which meant an
unplugged RS485 cable stopped WiFi, MQTT and OTA from ever starting.  Now loop() makes at most
one attempt per call and returns.
*/
#pragma once

#include "RegisterHandler.h"

namespace inverter
{
	void begin();
	void loop();

	bool online();
	uint32_t baudRate();
	RegisterHandler& registers();

	// Refresh the display's runstate on the next loop (e.g. after a dispatch change).
	void refreshSoon();

	// Brief non-blocking flash of the status LED to show inverter activity.
	void flashLed();
}
