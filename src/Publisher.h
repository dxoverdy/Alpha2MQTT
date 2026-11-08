/*
Publisher.h - reads register lists and publishes them as JSON.
*/
#pragma once

#include "Payload.h"
#include "Schedules.h"

namespace publisher
{
	// Publish any schedules that are due.  Every schedule fires once straight after the inverter
	// is found, so daily values aren't withheld for 24 hours after a reboot.
	void loop();

	enum class BuildResult { complete, aborted, overflow };

	// Read entries [first, last] of a list into payload as {"NAME": value, ...}.
	// Stops early if the inverter stops answering or the payload fills.
	BuildResult buildRegisterObject(const RegisterList& list, size_t first, size_t last, Payload& payload);
}
