#include "Inverter.h"

#include "config.h"
#include "pins.h"
#include "Display.h"
#include "Log.h"
#include "Timing.h"

namespace
{
	constexpr uint32_t KNOWN_BAUD_RATES[] = { 9600, 115200, 19200, 57600, 38400, 14400, 4800 };
	constexpr size_t KNOWN_BAUD_RATE_COUNT = sizeof(KNOWN_BAUD_RATES) / sizeof(KNOWN_BAUD_RATES[0]);
	constexpr uint32_t BAUD_ATTEMPT_INTERVAL_MS = 1000;
	constexpr uint32_t RUNSTATE_INTERVAL_MS = 5000;
	constexpr uint32_t LED_FLASH_MS = 30;

	// Dispatch active power is offset: < 32000 charging, > 32000 discharging.
	constexpr int32_t DISPATCH_POWER_OFFSET = 32000;

	RS485Handler modbus;
	RegisterHandler handler(&modbus);
	bool isOnline = false;
	bool refreshRequested = false;
	size_t baudIndex = 0;
	Interval baudTimer(BAUD_ATTEMPT_INTERVAL_MS, true);
	Interval runstateTimer(RUNSTATE_INTERVAL_MS, true);
	uint32_t ledOnAt = 0;
	bool ledOn = false;

	void setLed(bool on)
	{
		digitalWrite(PIN_STATUS_LED, (on == STATUS_LED_ACTIVE_HIGH) ? HIGH : LOW);
		ledOn = on;
	}

	void readSerialNumber()
	{
		modbusRequestAndResponse response;
		if (handler.readHandledRegister(REG_SYSTEM_INFO_R_EMS_SN_BYTE_1_2, &response) == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
		{
			LOGF("Alpha serial number: %s", response.dataValueFormatted);
			// Some system fault descriptions differ between AL and AE prefixed systems.
			handler.setSerialNumberPrefix(response.dataValueFormatted[0], response.dataValueFormatted[1]);
			display::setLines("Hello", response.dataValueFormatted, "", "");
		}
		else
		{
			display::setLines("Alpha sys", "not known", "", "");
		}
	}

	void tryNextBaudRate()
	{
		const uint32_t baud = ALPHA_BAUD_RATE ? ALPHA_BAUD_RATE : KNOWN_BAUD_RATES[baudIndex];
		baudIndex = (baudIndex + 1) % KNOWN_BAUD_RATE_COUNT;

		char line[display::COLUMNS + 1];
		snprintf(line, sizeof(line), "%lu", static_cast<unsigned long>(baud));
		display::setLines("Test baud", line, "", "");
		display::refresh();		// The attempt below can block for the byte timeout
		LOGF("Trying inverter at %lu baud", static_cast<unsigned long>(baud));

		modbus.setBaudRate(baud);
		modbusRequestAndResponse response;
		const auto result = handler.readHandledRegister(REG_SAFETY_TEST_RW_GRID_REGULATION, &response);
		if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
		{
			LOGF("Inverter answered at %lu baud", static_cast<unsigned long>(baud));
			isOnline = true;
			inverter::flashLed();
			readSerialNumber();
			runstateTimer.reset();	// Leave the greeting up for one runstate interval
		}
		else
		{
			LOGF("No good response at %lu baud: %s", static_cast<unsigned long>(baud), response.statusMqttMessage);
			display::setLines("Test baud", line, response.displayMessage, "");
		}
	}

	/*
	updateRunstate

	Shows whether Alpha2MQTT is driving the inverter (dispatch), battery power and SOC.
	*/
	void updateRunstate()
	{
		modbusRequestAndResponse response;
		modbusRequestAndResponseStatusValues result;
		char runningMode[display::COLUMNS + 1] = "Other";
		char batteryPower[display::COLUMNS + 1] = "";
		char batterySoc[display::COLUMNS + 1] = "";

		inverter::flashLed();

		result = handler.readHandledRegister(REG_DISPATCH_RW_DISPATCH_START, &response);
		if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
		{
			if (response.unsignedShortValue != DISPATCH_START_START)
			{
				strcpy(runningMode, "Normal");
			}
			else
			{
				result = handler.readHandledRegister(REG_DISPATCH_RW_DISPATCH_MODE, &response);
				if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess
					&& response.unsignedShortValue == DISPATCH_MODE_STATE_OF_CHARGE_CONTROL)
				{
					result = handler.readHandledRegister(REG_DISPATCH_RW_ACTIVE_POWER_1, &response);
					if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
					{
						// Previously this compared the power register to the *mode* constant (2),
						// which was never true, so the screen never showed Charge/Discharge/Hold.
						if (response.signedIntValue < DISPATCH_POWER_OFFSET)
						{
							strcpy(runningMode, "Charge");
						}
						else if (response.signedIntValue > DISPATCH_POWER_OFFSET)
						{
							strcpy(runningMode, "Discharge");
						}
						else
						{
							strcpy(runningMode, "Hold");
						}
					}
				}
				else if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
				{
					strcpy(runningMode, "Dispatch");
				}
			}
		}

		if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
		{
			result = handler.readHandledRegister(REG_BATTERY_HOME_R_BATTERY_POWER, &response);
			if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
			{
				snprintf(batteryPower, sizeof(batteryPower), "Battery: %dW", response.signedShortValue);
			}
		}

		if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
		{
			result = handler.readHandledRegister(REG_BATTERY_HOME_R_SOC, &response);
			if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
			{
				snprintf(batterySoc, sizeof(batterySoc), "SOC: %0.1f%%", response.unsignedShortValue * 0.1);
			}
		}

		if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
		{
			display::setLines(runningMode, batteryPower, batterySoc, "");
		}
		else
		{
			LOGF("Runstate read failed: %s", response.statusMqttMessage);
			display::setLine(3, response.displayMessage);
		}
	}
}

namespace inverter
{
	void begin()
	{
		pinMode(PIN_STATUS_LED, OUTPUT);
		setLed(false);
		modbus.begin(ALPHA_BAUD_RATE ? ALPHA_BAUD_RATE : KNOWN_BAUD_RATES[0]);
	}

	void loop()
	{
		if (ledOn && millis() - ledOnAt >= LED_FLASH_MS)
		{
			setLed(false);
		}

		if (!isOnline)
		{
			if (baudTimer.due())
			{
				tryNextBaudRate();
			}
			return;
		}

		if (runstateTimer.due() || refreshRequested)
		{
			refreshRequested = false;
			updateRunstate();
		}
	}

	bool online()
	{
		return isOnline;
	}

	uint32_t baudRate()
	{
		return modbus.baudRate();
	}

	RegisterHandler& registers()
	{
		return handler;
	}

	void refreshSoon()
	{
		refreshRequested = true;
	}

	void flashLed()
	{
		setLed(true);
		ledOnAt = millis();
	}
}
