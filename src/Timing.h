/*
Timing.h - rollover-safe interval timers and 64-bit uptime.

millis() is a 32-bit count that wraps after ~49.7 days.  The old checkTimer() compared
`now >= lastRun + interval`; near the wrap `lastRun + interval` overflows to a small number, so
the condition was true on every pass - the daily schedule fired continuously for the last day
before each wrap, the hourly one for the last hour.

Unsigned subtraction `now - last` gives the correct elapsed time across the wrap, as long as the
interval is under 49.7 days, which all of ours are.
*/
#pragma once

#include <Arduino.h>
#include <esp_timer.h>

// Milliseconds since boot as a 64-bit value - will not wrap in any realistic lifetime.
inline uint64_t uptimeMs()
{
	return static_cast<uint64_t>(esp_timer_get_time()) / 1000ULL;
}

class Interval
{
public:
	// fireImmediately: the first call to due() returns true straight away rather than
	// waiting one full interval (useful so daily data isn't withheld for 24 hours after boot).
	explicit Interval(uint32_t intervalMs, bool fireImmediately = false)
		: _interval(intervalMs), _primed(!fireImmediately) {}

	bool due()
	{
		const uint32_t now = millis();
		if (!_primed)
		{
			_primed = true;
			_last = now;
			return true;
		}
		if (now - _last >= _interval)
		{
			_last = now;
			return true;
		}
		return false;
	}

	void reset() { _last = millis(); _primed = true; }

private:
	uint32_t _interval;
	uint32_t _last = 0;
	bool _primed;
};
