/*
Schedules.h - register lists for the publishing schedules and the "read all" command.
*/
#pragma once

#include "Definitions.h"

struct RegisterList
{
	const mqttState* entries;
	size_t count;
};

extern const RegisterList SCHEDULE_TEN_SECONDS;
extern const RegisterList SCHEDULE_ONE_MINUTE;
extern const RegisterList SCHEDULE_FIVE_MINUTES;
extern const RegisterList SCHEDULE_ONE_HOUR;
extern const RegisterList SCHEDULE_ONE_DAY;
extern const RegisterList ALL_HANDLED_REGISTERS;
