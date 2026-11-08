/*
Commands.h - handles requests arriving on <DEVICE_NAME>/request/...
*/
#pragma once

#include <Arduino.h>

namespace commands
{
	void handle(const char* topicSuffix, const uint8_t* payload, size_t length);
}
