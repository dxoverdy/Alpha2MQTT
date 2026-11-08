/*
Commands.cpp - MQTT request handling.

Requests are parsed with ArduinoJson.  The previous hand-rolled parser copied the incoming
payload into a 128 byte buffer and each key/value into 32 byte buffers without checking
lengths, so any oversized message could overwrite the stack.  ArduinoJson parses straight from
PubSubClient's buffer, and every field is range-checked before it goes near the inverter.

Numbers may be sent as JSON numbers or strings.  registerAddress strings are hexadecimal
("0x0880" or "0880"), as before; a JSON number is taken at face value.
*/
#include "Commands.h"

#include <ArduinoJson.h>

#include "Definitions.h"
#include "Inverter.h"
#include "Log.h"
#include "Net.h"
#include "Payload.h"
#include "Publisher.h"
#include "Schedules.h"

namespace
{
	enum class Command
	{
		readHandledRegister,
		readHandledRegisterAll,
		readRawRegister,
		writeRawSingleRegister,
		writeRawDataRegister,
		setCharge,
		setDischarge,
		setNormal
	};

	struct Route
	{
		const char* requestSuffix;
		const char* responseSuffix;
		Command command;
	};

	const Route ROUTES[] = {
		{ MQTT_SUB_REQUEST_READ_HANDLED_REGISTER, MQTT_MES_RESPONSE_READ_HANDLED_REGISTER, Command::readHandledRegister },
		{ MQTT_SUB_REQUEST_READ_HANDLED_REGISTER_ALL, MQTT_SUB_RESPONSE_READ_HANDLED_REGISTER_ALL, Command::readHandledRegisterAll },
		{ MQTT_SUB_REQUEST_READ_RAW_REGISTER, MQTT_MES_RESPONSE_READ_RAW_REGISTER, Command::readRawRegister },
		{ MQTT_SUB_REQUEST_WRITE_RAW_SINGLE_REGISTER, MQTT_MES_RESPONSE_WRITE_RAW_SINGLE_REGISTER, Command::writeRawSingleRegister },
		{ MQTT_SUB_REQUEST_WRITE_RAW_DATA_REGISTER, MQTT_MES_RESPONSE_WRITE_RAW_DATA_REGISTER, Command::writeRawDataRegister },
		{ MQTT_SUB_REQUEST_SET_CHARGE, MQTT_SUB_RESPONSE_SET_CHARGE, Command::setCharge },
		{ MQTT_SUB_REQUEST_SET_DISCHARGE, MQTT_SUB_RESPONSE_SET_DISCHARGE, Command::setDischarge },
		{ MQTT_SUB_REQUEST_SET_NORMAL, MQTT_SUB_RESPONSE_SET_NORMAL, Command::setNormal },
	};

	// Dispatch power is offset: 32000 = 0W, below charges, above discharges.
	constexpr uint32_t DISPATCH_POWER_OFFSET = 32000;
	constexpr uint32_t DISPATCH_MAX_WATTS = 32000;

	/*
	Read an unsigned field that may be a JSON number or a numeric string in the given base.
	Returns false if missing, malformed, negative or above maxValue.
	*/
	bool readUnsigned(JsonVariantConst value, int base, uint32_t maxValue, uint32_t& out)
	{
		if (value.isNull())
		{
			return false;
		}
		if (value.is<uint32_t>())
		{
			out = value.as<uint32_t>();
			return out <= maxValue;
		}
		if (value.is<const char*>())
		{
			const char* text = value.as<const char*>();
			while (*text == ' ')
			{
				text++;
			}
			if (*text == '\0' || *text == '-')
			{
				return false;
			}
			char* end = nullptr;
			const unsigned long parsed = strtoul(text, &end, base);
			if (end == text || *end != '\0' || parsed > maxValue)
			{
				return false;
			}
			out = static_cast<uint32_t>(parsed);
			return true;
		}
		return false;
	}

	const char* dataTypeName(modbusReturnDataType type)
	{
		switch (type)
		{
		case modbusReturnDataType::unsignedInt: return MODBUS_RETURN_DATA_TYPE_UNSIGNED_INT_DESC;
		case modbusReturnDataType::signedInt: return MODBUS_RETURN_DATA_TYPE_SIGNED_INT_DESC;
		case modbusReturnDataType::unsignedShort: return MODBUS_RETURN_DATA_TYPE_UNSIGNED_SHORT_DESC;
		case modbusReturnDataType::signedShort: return MODBUS_RETURN_DATA_TYPE_SIGNED_SHORT_DESC;
		case modbusReturnDataType::character: return MODBUS_RETURN_DATA_TYPE_CHARACTER_DESC;
		default: return MODBUS_RETURN_DATA_TYPE_NOT_DEFINED_DESC;
		}
	}

	void respondInvalid(Payload& p, const char* detail)
	{
		LOGF("Rejected request: %s", detail);
		p.beginObject();
		p.addString("responseStatus", MODBUS_REQUEST_AND_RESPONSE_INVALID_MQTT_PAYLOAD_MQTT_DESC);
		p.addString("failureDetail", detail);
		p.endObject();
	}

	bool gotInverterReply(modbusRequestAndResponseStatusValues r)
	{
		return r == modbusRequestAndResponseStatusValues::readDataRegisterSuccess
			|| r == modbusRequestAndResponseStatusValues::writeDataRegisterSuccess
			|| r == modbusRequestAndResponseStatusValues::writeSingleRegisterSuccess
			|| r == modbusRequestAndResponseStatusValues::slaveError;
	}

	/*
	Standard response for the register read/write commands.
	*/
	void respondRegister(Payload& p, Command command, uint16_t address, modbusRequestAndResponseStatusValues result,
						 const modbusRequestAndResponse& r)
	{
		char addressText[8];
		snprintf(addressText, sizeof(addressText), "0x%04X", address);

		p.beginObject();
		p.addString("responseStatus", r.statusMqttMessage);
		p.addString("registerAddress", addressText);

		if (gotInverterReply(result))
		{
			p.addUInt("functionCode", r.functionCode);
		}

		if (result == modbusRequestAndResponseStatusValues::readDataRegisterSuccess && command == Command::readHandledRegister)
		{
			p.addString("registerName", r.mqttName);
			p.addString("dataType", dataTypeName(r.returnDataType));
			switch (r.returnDataType)
			{
			case modbusReturnDataType::character: p.addString("dataValue", r.characterValue); break;
			case modbusReturnDataType::signedInt: p.addInt("dataValue", r.signedIntValue); break;
			case modbusReturnDataType::unsignedInt: p.addUInt("dataValue", r.unsignedIntValue); break;
			case modbusReturnDataType::signedShort: p.addInt("dataValue", r.signedShortValue); break;
			case modbusReturnDataType::unsignedShort: p.addUInt("dataValue", r.unsignedShortValue); break;
			default: p.addString("dataValue", ""); break;
			}
			if (r.returnDataType == modbusReturnDataType::character || r.hasLookup)
			{
				p.addString("formattedDataValue", r.dataValueFormatted);
			}
			else
			{
				p.addRaw("formattedDataValue", r.dataValueFormatted[0] ? r.dataValueFormatted : "null");
			}
		}

		if (result == modbusRequestAndResponseStatusValues::slaveError && r.dataSize > 0)
		{
			p.addUInt("slaveErrorCode", r.data[0]);
		}

		if (gotInverterReply(result))
		{
			p.addUInt("rawDataSize", r.dataSize);
			p.beginArray("rawData");
			for (uint8_t i = 0; i < r.dataSize && i < sizeof(r.data); i++)
			{
				p.addArrayUInt(r.data[i]);
			}
			p.endArray();
		}
		p.endObject();
	}

	void respondDispatch(Payload& p, const char* status, const char* failedRegister)
	{
		p.beginObject();
		p.addString("responseStatus", status);
		p.addString("failureDetail", failedRegister);
		p.endObject();
	}

	/*
	Charge or discharge under dispatch (state of charge control) for a set time.
	*/
	void handleChargeDischarge(Payload& p, Command command, JsonDocument& doc)
	{
		uint32_t watts, socPercent, duration;
		if (!readUnsigned(doc["watts"], 10, DISPATCH_MAX_WATTS, watts))
		{
			respondInvalid(p, "watts must be 0-32000");
			return;
		}
		if (!readUnsigned(doc["socPercent"], 10, 100, socPercent))
		{
			respondInvalid(p, "socPercent must be 0-100");
			return;
		}
		if (!readUnsigned(doc["duration"], 10, UINT32_MAX, duration) || duration == 0)
		{
			respondInvalid(p, "duration must be a number of seconds greater than 0");
			return;
		}

		const uint32_t power = (command == Command::setCharge) ? DISPATCH_POWER_OFFSET - watts : DISPATCH_POWER_OFFSET + watts;
		const uint32_t soc = static_cast<uint32_t>(socPercent / DISPATCH_SOC_MULTIPLIER);
		LOGF("%s: %lu W, %lu%% (raw %lu), %lu s", command == Command::setCharge ? "Charge" : "Discharge",
			 static_cast<unsigned long>(watts), static_cast<unsigned long>(socPercent), static_cast<unsigned long>(soc), static_cast<unsigned long>(duration));

		struct Step { uint16_t reg; uint8_t registerCount; uint32_t value; const char* name; };
		const Step steps[] = {
			{ REG_DISPATCH_RW_DISPATCH_START, 1, DISPATCH_START_START, "REG_DISPATCH_RW_DISPATCH_START" },
			{ REG_DISPATCH_RW_ACTIVE_POWER_1, 2, power, "REG_DISPATCH_RW_ACTIVE_POWER_1" },
			{ REG_DISPATCH_RW_DISPATCH_TIME_1, 2, duration, "REG_DISPATCH_RW_DISPATCH_TIME_1" },
			{ REG_DISPATCH_RW_DISPATCH_SOC, 1, soc, "REG_DISPATCH_RW_DISPATCH_SOC" },
			{ REG_DISPATCH_RW_DISPATCH_MODE, 1, DISPATCH_MODE_STATE_OF_CHARGE_CONTROL, "REG_DISPATCH_RW_DISPATCH_MODE" },
		};

		for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
		{
			if (i > 0)
			{
				delay(DISPATCH_WRITE_GAP_MS);
				net::serviceOta();
			}
			modbusRequestAndResponse r;
			r.registerCount = steps[i].registerCount;
			if (inverter::registers().writeRawDataRegister(steps[i].reg, steps[i].value, &r) != modbusRequestAndResponseStatusValues::writeDataRegisterSuccess)
			{
				respondDispatch(p, r.statusMqttMessage, steps[i].name);
				return;
			}
		}
		respondDispatch(p, command == Command::setCharge ? MODBUS_REQUEST_AND_RESPONSE_SET_CHARGE_SUCCESS_MQTT_DESC
														 : MODBUS_REQUEST_AND_RESPONSE_SET_DISCHARGE_SUCCESS_MQTT_DESC, "");
	}

	void handleSetNormal(Payload& p)
	{
		modbusRequestAndResponse r;
		r.registerCount = 1;
		if (inverter::registers().writeRawDataRegister(REG_DISPATCH_RW_DISPATCH_START, DISPATCH_START_STOP, &r) != modbusRequestAndResponseStatusValues::writeDataRegisterSuccess)
		{
			// Previously reported setNormalSuccess even when this write failed.
			respondDispatch(p, r.statusMqttMessage, "REG_DISPATCH_RW_DISPATCH_START");
			return;
		}
		respondDispatch(p, MODBUS_REQUEST_AND_RESPONSE_SET_NORMAL_SUCCESS_MQTT_DESC, "");
	}

	void handleReadAll(Payload& p, JsonDocument& doc)
	{
		// start/end are optional now that the buffer holds every register; both inclusive.
		uint32_t first = 0;
		uint32_t last = ALL_HANDLED_REGISTERS.count - 1;
		if (!doc["start"].isNull() && !readUnsigned(doc["start"], 10, last, first))
		{
			respondInvalid(p, "start must be a register index within the list");
			return;
		}
		if (!doc["end"].isNull() && !readUnsigned(doc["end"], 10, UINT16_MAX, last))
		{
			respondInvalid(p, "end must be a number");
			return;
		}
		if (last >= ALL_HANDLED_REGISTERS.count)
		{
			last = ALL_HANDLED_REGISTERS.count - 1;
		}
		if (first > last)
		{
			respondInvalid(p, "start must not be after end");
			return;
		}
		if (publisher::buildRegisterObject(ALL_HANDLED_REGISTERS, first, last, p) == publisher::BuildResult::overflow)
		{
			p.replaceWithError("Payload too large - request a smaller start/end range or increase MQTT_PAYLOAD_SIZE");
		}
	}

	void handleRegisterCommand(Payload& p, Command command, JsonDocument& doc)
	{
		uint32_t address;
		if (!readUnsigned(doc["registerAddress"], 16, 0xFFFF, address))
		{
			respondInvalid(p, "registerAddress must be a hex string such as \"0x0102\"");
			return;
		}

		modbusRequestAndResponse r;
		modbusRequestAndResponseStatusValues result = modbusRequestAndResponseStatusValues::preProcessing;
		RegisterHandler& registers = inverter::registers();
		const uint16_t reg = static_cast<uint16_t>(address);

		switch (command)
		{
		case Command::readHandledRegister:
			result = registers.readHandledRegister(reg, &r);
			break;

		case Command::readRawRegister:
		{
			uint32_t dataBytes;
			if (!readUnsigned(doc["dataBytes"], 10, MODBUS_MAX_READ_REGISTERS * 2, dataBytes) || dataBytes < 2 || dataBytes % 2)
			{
				char detail[64];
				snprintf(detail, sizeof(detail), "dataBytes must be an even number from 2 to %u", MODBUS_MAX_READ_REGISTERS * 2);
				respondInvalid(p, detail);
				return;
			}
			r.registerCount = static_cast<uint8_t>(dataBytes / 2);
			result = registers.readRawRegister(reg, &r);
			break;
		}

		case Command::writeRawSingleRegister:
		{
			uint32_t value;
			if (!readUnsigned(doc["value"], 10, 0xFFFF, value))
			{
				respondInvalid(p, "value must be 0-65535");
				return;
			}
			result = registers.writeRawSingleRegister(reg, static_cast<uint16_t>(value), &r);
			break;
		}

		case Command::writeRawDataRegister:
		{
			uint32_t dataBytes, value;
			if (!readUnsigned(doc["dataBytes"], 10, 4, dataBytes) || (dataBytes != 2 && dataBytes != 4))
			{
				respondInvalid(p, "dataBytes must be 2 or 4");
				return;
			}
			if (!readUnsigned(doc["value"], 10, dataBytes == 2 ? 0xFFFF : UINT32_MAX, value))
			{
				respondInvalid(p, dataBytes == 2 ? "value must be 0-65535" : "value must be 0-4294967295");
				return;
			}
			r.registerCount = static_cast<uint8_t>(dataBytes / 2);
			result = registers.writeRawDataRegister(reg, value, &r);
			break;
		}

		default:
			return;
		}

		respondRegister(p, command, reg, result, r);
	}
}

namespace commands
{
	void handle(const char* topicSuffix, const uint8_t* payload, size_t length)
	{
		const Route* route = nullptr;
		for (const Route& candidate : ROUTES)
		{
			if (strcmp(topicSuffix, candidate.requestSuffix) == 0)
			{
				route = &candidate;
				break;
			}
		}
		if (!route)
		{
			LOGF("Ignoring message on unknown topic %s%s", DEVICE_NAME, topicSuffix);
			return;
		}
		LOGF("Request on %s (%u bytes)", topicSuffix, static_cast<unsigned>(length));

		Payload& p = sharedPayload();
		p.clear();

		JsonDocument doc;
		const DeserializationError error = deserializeJson(doc, payload, length);

		if (route->command == Command::setNormal)
		{
			// No parameters needed; any (or no) payload is accepted.
			handleSetNormal(p);
		}
		else if (length == 0)
		{
			p.beginObject();
			p.addString("responseStatus", MODBUS_REQUEST_AND_RESPONSE_NO_MQTT_PAYLOAD_MQTT_DESC);
			p.endObject();
		}
		else if (error || !doc.is<JsonObject>())
		{
			char detail[64];
			snprintf(detail, sizeof(detail), "Payload is not a JSON object (%s)", error ? error.c_str() : "wrong type");
			respondInvalid(p, detail);
		}
		else
		{
			switch (route->command)
			{
			case Command::setCharge:
			case Command::setDischarge:
				handleChargeDischarge(p, route->command, doc);
				break;
			case Command::readHandledRegisterAll:
				handleReadAll(p, doc);
				break;
			default:
				handleRegisterCommand(p, route->command, doc);
				break;
			}
		}

		if (!p.overflowed() && p.length() > 0)
		{
			net::publish(route->responseSuffix, p.c_str());
		}
		p.clear();
	}
}
