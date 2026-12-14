/*
Dispatch.cpp - force charge / discharge / normal.

AlphaESS's "Modbus/Server API Guide" (dispatch, V1.0 EN, 2022-11-11) defines dispatch as nine
registers starting at 0x0880, written together with one function 0x10 request:

	0x0880       Status          1 = dispatch active, 0 = off
	0x0881-0882  Active power    32000 offset (32 bit): below charges ("from grid"), above discharges
	0x0883-0884  Reactive power  0 (32 bit)
	0x0885       Mode            2 = state of charge control (charge or discharge until SOC)
	0x0886       SOC to stop     SOC / 0.4 (250 = 100%)
	0x0887-0888  Time            seconds (32 bit)

"All registers should receive correct command to execute dispatch."  The original firmware wrote
these one or two at a time in five separately nested requests with 400ms pauses; the single
block write is what the guide's own example does, and means the inverter never sees a
half-written command.  It's also reported (by other AlphaESS integrations) that a SMILE-B3 ignores
parameters written while dispatch is stopped - another reason to send everything at once.
*/
#include "Dispatch.h"

#include "config.h"
#include "Inverter.h"
#include "Log.h"

namespace
{
	constexpr uint32_t DISPATCH_POWER_OFFSET = 32000;
	constexpr uint8_t DISPATCH_BLOCK_REGISTERS = 9;
	constexpr uint16_t DISPATCH_SOC_MAX_RAW = 255;

	dispatch::Result send(const uint16_t* values, uint8_t count, const char* successStatus)
	{
		dispatch::Result result;
		modbusRequestAndResponse r;
		if (inverter::registers().writeRegisters(REG_DISPATCH_RW_DISPATCH_START, values, count, &r) == modbusRequestAndResponseStatusValues::writeDataRegisterSuccess)
		{
			result.ok = true;
			strlcpy(result.status, successStatus, sizeof(result.status));
		}
		else
		{
			strlcpy(result.status, r.statusMqttMessage, sizeof(result.status));
			result.failedRegister = "REG_DISPATCH_RW_DISPATCH_START";
			LOGF("Dispatch write failed: %s", result.status);
		}
		inverter::refreshSoon();
		return result;
	}
}

namespace dispatch
{
	Result start(Mode mode, uint32_t watts, uint8_t socPercent, uint32_t seconds)
	{
		const uint32_t power = (mode == Mode::charge) ? DISPATCH_POWER_OFFSET - watts : DISPATCH_POWER_OFFSET + watts;
		uint32_t soc = static_cast<uint32_t>(socPercent / DISPATCH_SOC_MULTIPLIER + 0.5);
		if (soc > DISPATCH_SOC_MAX_RAW)
		{
			soc = DISPATCH_SOC_MAX_RAW;
		}
		LOGF("%s: %lu W until %u%% SOC (raw %lu) for %lu s", mode == Mode::charge ? "Charge" : "Discharge",
			 static_cast<unsigned long>(watts), socPercent, static_cast<unsigned long>(soc), static_cast<unsigned long>(seconds));

		const uint16_t block[DISPATCH_BLOCK_REGISTERS] = {
			DISPATCH_START_START,							// 0x0880 status
			static_cast<uint16_t>(power >> 16),				// 0x0881 active power (high word)
			static_cast<uint16_t>(power & 0xFFFF),			// 0x0882 active power (low word)
			0,												// 0x0883 reactive power (high word)
			0,												// 0x0884 reactive power (low word)
			DISPATCH_MODE_STATE_OF_CHARGE_CONTROL,			// 0x0885 mode 2
			static_cast<uint16_t>(soc),						// 0x0886 SOC to stop
			static_cast<uint16_t>(seconds >> 16),			// 0x0887 time (high word)
			static_cast<uint16_t>(seconds & 0xFFFF),		// 0x0888 time (low word)
		};
		return send(block, DISPATCH_BLOCK_REGISTERS, mode == Mode::charge ? MODBUS_REQUEST_AND_RESPONSE_SET_CHARGE_SUCCESS_MQTT_DESC
																		  : MODBUS_REQUEST_AND_RESPONSE_SET_DISCHARGE_SUCCESS_MQTT_DESC);
	}

	Result stop()
	{
		// Status 0 turns dispatch off; the inverter returns to its normal mode.
		const uint16_t off[] = { DISPATCH_START_STOP };
		return send(off, 1, MODBUS_REQUEST_AND_RESPONSE_SET_NORMAL_SUCCESS_MQTT_DESC);
	}
}
