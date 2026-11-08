/*
Net.h - WiFi, mDNS/OTA and MQTT connection management.

Nothing here blocks indefinitely.  The old setupWifi()/mqttReconnect() looped forever, so if the
broker or access point disappeared the device stopped doing anything else - fatal once firmware
updates are over the air.  Now each call to loop() advances a small state machine and returns.
*/
#pragma once

#include <Arduino.h>
#include <WiFi.h>

namespace net
{
	using CommandHandler = void (*)(const char* topicSuffix, const uint8_t* payload, size_t length);

	// safeMode: WiFi and OTA only, no MQTT.
	void begin(CommandHandler handler, bool safeMode);

	// Service WiFi, OTA and MQTT.  Incoming commands are dispatched from here.
	void loop();

	// Service OTA only.  Safe to call from inside long-running work (it never invokes the
	// command handler), so an update can always get through.
	void serviceOta();

	bool wifiConnected();
	bool mqttConnected();
	bool otaInProgress();

	// topicSuffix is appended to DEVICE_NAME, e.g. "/state/second/ten".
	bool publish(const char* topicSuffix, const char* payload, bool retain = false);
}
