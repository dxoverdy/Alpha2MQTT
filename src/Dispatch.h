/*
Dispatch.h - force charge / force discharge / return to normal.

Shared by the MQTT commands and the front panel menu so both behave identically.
Each call blocks for a couple of seconds while the register writes are made.
*/
#pragma once

#include <Arduino.h>
#include "Definitions.h"

namespace dispatch
{
	enum class Mode { charge, discharge };

	struct Result
	{
		bool ok = false;
		char status[MAX_MQTT_STATUS_LENGTH] = "";	// e.g. setChargeSuccess, noResponse
		const char* failedRegister = "";			// Register name where it stopped, if it failed
	};

	// watts: 1 .. maxWatts (setting), soc: target 0-100, seconds: > 0
	Result start(Mode mode, uint32_t watts, uint8_t socPercent, uint32_t seconds);
	Result stop();
}
