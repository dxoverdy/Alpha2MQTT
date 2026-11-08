#include "Display.h"

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

#include "config.h"
#include "pins.h"
#include "Log.h"
#include "Net.h"
#include "Timing.h"

namespace
{
	constexpr uint8_t OLED_I2C_ADDRESS = 0x3C;
	constexpr int16_t ROW_HEIGHT = 10;
	constexpr uint32_t BLINK_INTERVAL_MS = 500;

	Adafruit_SH1106G oled(128, 64, &Wire, PIN_OLED_RESET);
	bool present = false;
	bool dirty = true;
	bool blink = false;
	char lines[display::CONTENT_LINES][display::COLUMNS + 1] = {};
	char lastNetLine[display::COLUMNS + 1] = "";
	bool lastWifi = false;
	bool lastMqtt = false;
	Interval blinkTimer(BLINK_INTERVAL_MS);

	void copyLine(char* dest, const char* src)
	{
		strncpy(dest, src ? src : "", display::COLUMNS);
		dest[display::COLUMNS] = '\0';
	}

	void networkLine(char* out, size_t size)
	{
		if (!net::wifiConnected())
		{
			snprintf(out, size, "WiFi connecting...");
		}
		else if (!net::mqttConnected())
		{
			snprintf(out, size, "MQTT connecting...");
		}
		else
		{
			snprintf(out, size, "%s", WiFi.localIP().toString().c_str());
		}
	}

	void draw()
	{
		if (!present)
		{
			return;
		}
		char header[display::COLUMNS + 1];
		snprintf(header, sizeof(header), "%-17s %c%c%c", DEVICE_NAME, blink ? '*' : ' ',
				 net::wifiConnected() ? 'W' : ' ', net::mqttConnected() ? 'M' : ' ');

		oled.clearDisplay();
		oled.setTextSize(1);
		oled.setTextColor(SH110X_WHITE);
		oled.setCursor(0, 0);
		oled.print(header);
		oled.drawFastHLine(0, 9, 128, SH110X_WHITE);

		for (uint8_t i = 0; i < display::CONTENT_LINES; i++)
		{
			oled.setCursor(0, 12 + i * ROW_HEIGHT);
			oled.print(lines[i]);
		}
		oled.setCursor(0, 56);
		oled.print(lastNetLine);
		oled.display();
		dirty = false;
	}
}

namespace display
{
	void begin()
	{
		Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
		present = oled.begin(OLED_I2C_ADDRESS, true);
		if (!present)
		{
			LOGF("OLED not found at 0x%02X - continuing without a display", OLED_I2C_ADDRESS);
			return;
		}
		oled.clearDisplay();
		oled.display();
		setLines("Booting", A2M_VERSION, "", "");
		refresh();
	}

	void loop()
	{
		if (blinkTimer.due())
		{
			blink = !blink;
			dirty = true;
		}

		char netLine[COLUMNS + 1];
		networkLine(netLine, sizeof(netLine));
		const bool wifi = net::wifiConnected();
		const bool mqtt = net::mqttConnected();
		if (strcmp(netLine, lastNetLine) != 0 || wifi != lastWifi || mqtt != lastMqtt)
		{
			copyLine(lastNetLine, netLine);
			lastWifi = wifi;
			lastMqtt = mqtt;
			dirty = true;
		}

		if (dirty)
		{
			draw();
		}
	}

	void setLine(uint8_t line, const char* text)
	{
		if (line >= CONTENT_LINES)
		{
			return;
		}
		char candidate[COLUMNS + 1];
		copyLine(candidate, text);
		if (strcmp(candidate, lines[line]) != 0)
		{
			strcpy(lines[line], candidate);
			dirty = true;
		}
	}

	void setLines(const char* l0, const char* l1, const char* l2, const char* l3)
	{
		setLine(0, l0);
		setLine(1, l1);
		setLine(2, l2);
		setLine(3, l3);
	}

	void showOta(const char* status, int percent)
	{
		if (!present)
		{
			return;
		}
		oled.clearDisplay();
		oled.setTextColor(SH110X_WHITE);
		oled.setTextSize(1);
		oled.setCursor(0, 0);
		oled.print("Firmware update");
		oled.drawFastHLine(0, 9, 128, SH110X_WHITE);
		oled.setCursor(0, 16);
		oled.print(status);
		if (percent >= 0)
		{
			oled.drawRect(0, 34, 128, 12, SH110X_WHITE);
			oled.fillRect(2, 36, (124 * percent) / 100, 8, SH110X_WHITE);
			oled.setCursor(0, 52);
			oled.printf("%d%%", percent);
		}
		oled.display();
		dirty = true;	// Restore the normal screen afterwards
	}

	void refresh()
	{
		networkLine(lastNetLine, sizeof(lastNetLine));
		draw();
	}
}
