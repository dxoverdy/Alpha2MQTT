/*
Name:		main.cpp (formerly Alpha2MQTT.ino)
Created:	24/Aug/2022
Author:		Daniel Young

This file is part of Alpha2MQTT (A2M) which is released under GNU GENERAL PUBLIC LICENSE.
See file LICENSE or go to https://choosealicense.com/licenses/gpl-3.0/ for full license details.

Notes

Settings: include/config.h.  Credentials: include/secrets.h (copy secrets.h.example).
Pins: include/pins.h.

Module map:
	Net			WiFi, mDNS, OTA, MQTT connection
	Commands	MQTT requests (<DEVICE_NAME>/request/...)
	Publisher	scheduled state publishing (<DEVICE_NAME>/state/...)
	Schedules	which registers each schedule publishes
	Inverter	baud discovery, runstate, LED
	Display		SH1106G OLED
	RegisterHandler / RS485Handler	AlphaESS register decoding / Modbus RTU transport
*/

#include <Arduino.h>
#include <esp_system.h>

#include "config.h"
#include "Commands.h"
#include "Display.h"
#include "Inverter.h"
#include "Log.h"
#include "Net.h"
#include "Publisher.h"
#include "Timing.h"

namespace
{
	// Survive a crash-reboot (but not a power cycle) so repeated crashes can be detected.
	RTC_NOINIT_ATTR uint32_t crashMagic;
	RTC_NOINIT_ATTR uint8_t crashCount;
	constexpr uint32_t CRASH_MAGIC = 0xA2A2C0DE;

	bool safeMode = false;
	bool bootMarkedGood = false;

	const char* resetReasonName(esp_reset_reason_t reason)
	{
		switch (reason)
		{
		case ESP_RST_POWERON: return "power on";
		case ESP_RST_SW: return "software restart";
		case ESP_RST_PANIC: return "crash (panic)";
		case ESP_RST_INT_WDT: return "interrupt watchdog";
		case ESP_RST_TASK_WDT: return "task watchdog";
		case ESP_RST_WDT: return "watchdog";
		case ESP_RST_BROWNOUT: return "brownout";
		case ESP_RST_DEEPSLEEP: return "deep sleep";
		default: return "other";
		}
	}

	/*
	If the firmware keeps crashing soon after boot, come up in safe mode (WiFi + OTA only) so a
	fixed build can be sent over the air instead of needing a USB cable at the inverter.
	*/
	void evaluateSafeMode(esp_reset_reason_t reason)
	{
		const bool crashed = reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
		if (crashMagic != CRASH_MAGIC || !crashed)
		{
			crashMagic = CRASH_MAGIC;
			crashCount = 0;
		}
		else if (crashCount < UINT8_MAX)
		{
			crashCount++;
		}
		safeMode = SAFE_MODE_CRASH_THRESHOLD > 0 && crashCount >= SAFE_MODE_CRASH_THRESHOLD;
	}

	void housekeeping()
	{
		const uint64_t uptime = uptimeMs();

		if (!bootMarkedGood && uptime >= SAFE_MODE_STABLE_SECONDS * 1000ULL)
		{
			bootMarkedGood = true;
			crashCount = 0;
		}

		// 64-bit maths: the old FORCE_RESTART_HOURS * 60 * 60 * 1000 was a 32-bit int expression,
		// which overflows above ~596 hours, and millis() itself wraps at ~49.7 days.
		if (FORCE_RESTART_HOURS > 0 && uptime >= FORCE_RESTART_HOURS * 3600000ULL)
		{
			LOGF("Scheduled restart after %lu hours", static_cast<unsigned long>(FORCE_RESTART_HOURS));
			delay(100);
			ESP.restart();
		}
	}
}

void setup()
{
	Serial.begin(115200);

	const esp_reset_reason_t reason = esp_reset_reason();
	evaluateSafeMode(reason);

	LOGF("");
	LOGF("Alpha2MQTT %s - reset reason: %s", A2M_VERSION, resetReasonName(reason));

	display::begin();
	net::begin(commands::handle, safeMode);

	if (safeMode)
	{
		LOGF("SAFE MODE after %u crashes: WiFi and OTA only", crashCount);
		display::setLines("SAFE MODE", "Repeated crashes", "OTA update only", "");
		return;
	}

	inverter::begin();
}

void loop()
{
	net::loop();

	if (!net::otaInProgress() && !safeMode)
	{
		inverter::loop();
		publisher::loop();
	}

	display::loop();
	housekeeping();
}
