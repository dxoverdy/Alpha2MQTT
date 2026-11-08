#include "Publisher.h"

#include "Definitions.h"
#include "Inverter.h"
#include "Log.h"
#include "Net.h"
#include "Timing.h"

namespace
{
	// Give up on a batch after this many unanswered reads in a row.  Without this an unplugged
	// cable meant every 10 second schedule spent ~20 seconds timing out, back to back.
	constexpr uint8_t MAX_CONSECUTIVE_FAILURES = 3;

	struct Schedule
	{
		const char* topicSuffix;
		const RegisterList* list;
		Interval timer;
	};

	Schedule schedules[] = {
		{ MQTT_MES_STATE_SECOND_TEN, &SCHEDULE_TEN_SECONDS, Interval(10UL * 1000, true) },
		{ MQTT_MES_STATE_MINUTE_ONE, &SCHEDULE_ONE_MINUTE, Interval(60UL * 1000, true) },
		{ MQTT_MES_STATE_MINUTE_FIVE, &SCHEDULE_FIVE_MINUTES, Interval(5UL * 60 * 1000, true) },
		{ MQTT_MES_STATE_HOUR_ONE, &SCHEDULE_ONE_HOUR, Interval(60UL * 60 * 1000, true) },
		{ MQTT_MES_STATE_DAY_ONE, &SCHEDULE_ONE_DAY, Interval(24UL * 60 * 60 * 1000, true) },
	};

	bool isFailureToCommunicate(modbusRequestAndResponseStatusValues result)
	{
		return result == modbusRequestAndResponseStatusValues::noResponse
			|| result == modbusRequestAndResponseStatusValues::responseTooShort
			|| result == modbusRequestAndResponseStatusValues::invalidFrame;
	}
}

namespace publisher
{
	BuildResult buildRegisterObject(const RegisterList& list, size_t first, size_t last, Payload& payload)
	{
		uint8_t consecutiveFailures = 0;
		BuildResult outcome = BuildResult::complete;

		payload.beginObject();
		for (size_t i = first; i <= last && i < list.count; i++)
		{
			// Let an OTA update in between reads - a full "read all" takes several seconds.
			net::serviceOta();

			const mqttState& entry = list.entries[i];
			modbusRequestAndResponse response;
			const auto result = inverter::registers().readHandledRegister(entry.registerAddress, &response);

			if (result != modbusRequestAndResponseStatusValues::readDataRegisterSuccess)
			{
				LOGF("Read of %s failed: %s", entry.mqttName, response.statusMqttMessage);
				if (isFailureToCommunicate(result) && ++consecutiveFailures >= MAX_CONSECUTIVE_FAILURES)
				{
					LOGF("Inverter not answering - abandoning this batch");
					outcome = BuildResult::aborted;
					break;
				}
				continue;
			}
			consecutiveFailures = 0;

			const bool isText = response.returnDataType == modbusReturnDataType::character || response.hasLookup;
			if (isText)
			{
				payload.addString(entry.mqttName, response.dataValueFormatted);
			}
			else
			{
				// A numeric register with no formatter would otherwise produce invalid JSON.
				payload.addRaw(entry.mqttName, response.dataValueFormatted[0] ? response.dataValueFormatted : "null");
			}

			if (payload.overflowed())
			{
				return BuildResult::overflow;
			}
		}
		payload.endObject();
		return payload.overflowed() ? BuildResult::overflow : outcome;
	}

	void loop()
	{
		if (!inverter::online() || !net::mqttConnected())
		{
			return;
		}

		for (Schedule& schedule : schedules)
		{
			if (!schedule.timer.due())
			{
				continue;
			}

			inverter::flashLed();
			Payload& payload = sharedPayload();
			payload.clear();
			const BuildResult result = buildRegisterObject(*schedule.list, 0, schedule.list->count - 1, payload);

			if (result == BuildResult::overflow)
			{
				char message[96];
				snprintf(message, sizeof(message), "Payload exceeds %u bytes - increase MQTT_PAYLOAD_SIZE", static_cast<unsigned>(payload.capacity() - 1));
				payload.replaceWithError(message);
			}
			net::publish(schedule.topicSuffix, payload.c_str());
			payload.clear();
		}
	}
}
