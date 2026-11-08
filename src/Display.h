/*
Display.h - SH1106G 128x64 OLED status screen.

Layout (6x8 font, 21 columns):
	row 0      "Alpha2MQTT      *WM"   header: activity blink, WiFi, MQTT
	rows 1-4   four content lines set by the rest of the firmware
	row 5      network line: "WiFi..." / "MQTT..." / IP address (automatic)

The old code pushed the whole frame over I2C on every pass of loop(); at 128x64 that is ~1KB
per redraw.  Now the frame is only sent when content changes or the activity marker blinks.
*/
#pragma once

#include <Arduino.h>

namespace display
{
	constexpr uint8_t CONTENT_LINES = 4;
	constexpr uint8_t COLUMNS = 21;

	void begin();
	void loop();

	// Set one content line (0-3).  Text longer than the screen is truncated.
	void setLine(uint8_t line, const char* text);
	void setLines(const char* l0, const char* l1, const char* l2, const char* l3);

	// Full-screen OTA progress, drawn immediately (the main loop is suspended during OTA).
	void showOta(const char* status, int percent);

	// Draw now, e.g. before a blocking operation.
	void refresh();
}
