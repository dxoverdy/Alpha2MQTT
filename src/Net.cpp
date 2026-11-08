#include "Net.h"

#include <ArduinoOTA.h>
#include <PubSubClient.h>

#include "config.h"
#include "secrets.h"
#include "Definitions.h"
#include "Display.h"
#include "Log.h"
#include "Timing.h"

namespace
{
	constexpr size_t MQTT_HEADER_ALLOWANCE = 512;	// Topic + fixed header on top of the payload
	constexpr uint32_t WIFI_REBEGIN_MS = 30000;
	constexpr uint32_t MQTT_RETRY_MIN_MS = 2000;
	constexpr uint32_t MQTT_RETRY_MAX_MS = 60000;
	constexpr size_t TOPIC_LENGTH = 128;

	WiFiClient wifiClient;
	PubSubClient mqtt(wifiClient);
	net::CommandHandler commandHandler = nullptr;

	bool safeModeActive = false;
	bool otaStarted = false;
	bool otaActive = false;
	bool wasWifiConnected = false;
	uint32_t wifiLostAt = 0;
	uint32_t lastWifiBegin = 0;
	uint32_t lastMqttAttempt = 0;
	uint32_t mqttRetryMs = MQTT_RETRY_MIN_MS;
	bool mqttEverAttempted = false;

	void buildTopic(char* out, size_t size, const char* suffix)
	{
		snprintf(out, size, "%s%s", DEVICE_NAME, suffix);
	}

	void onMqttMessage(char* topic, uint8_t* payload, unsigned int length)
	{
		// Pass on the part after DEVICE_NAME, e.g. "/request/set/charge".
		const size_t prefix = strlen(DEVICE_NAME);
		if (commandHandler && strncmp(topic, DEVICE_NAME, prefix) == 0)
		{
			commandHandler(topic + prefix, payload, length);
		}
	}

	void startOta()
	{
		ArduinoOTA.setHostname(DEVICE_NAME);	// Also starts mDNS as <DEVICE_NAME>.local
		ArduinoOTA.setPassword(OTA_PASSWORD);
		ArduinoOTA.setRebootOnSuccess(true);

		ArduinoOTA.onStart([]() {
			otaActive = true;
			LOGF("OTA update starting");
			display::showOta("Receiving...", 0);
			// Tell subscribers we're going away; the last will can take a while to fire.
			char topic[TOPIC_LENGTH];
			buildTopic(topic, sizeof(topic), MQTT_MES_STATUS);
			mqtt.publish(topic, "updating", true);
		});
		ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
			static int lastPercent = -1;
			const int percent = total ? static_cast<int>((done * 100ULL) / total) : 0;
			if (percent != lastPercent && percent % 5 == 0)
			{
				lastPercent = percent;
				display::showOta("Receiving...", percent);
			}
		});
		ArduinoOTA.onEnd([]() {
			LOGF("OTA update complete, rebooting");
			display::showOta("Done - rebooting", 100);
		});
		ArduinoOTA.onError([](ota_error_t error) {
			otaActive = false;
			const char* reason = "Unknown error";
			switch (error)
			{
			case OTA_AUTH_ERROR: reason = "Auth failed"; break;
			case OTA_BEGIN_ERROR: reason = "Begin failed"; break;
			case OTA_CONNECT_ERROR: reason = "Connect failed"; break;
			case OTA_RECEIVE_ERROR: reason = "Receive failed"; break;
			case OTA_END_ERROR: reason = "End failed"; break;
			}
			LOGF("OTA error: %s", reason);
			display::showOta(reason, -1);
		});

		ArduinoOTA.begin();
		otaStarted = true;
		LOGF("OTA ready: %s.local", DEVICE_NAME);
	}

	void serviceWifi()
	{
		const bool connected = WiFi.status() == WL_CONNECTED;
		const uint32_t now = millis();

		if (connected && !wasWifiConnected)
		{
			LOGF("WiFi connected, IP %s, RSSI %d", WiFi.localIP().toString().c_str(), WiFi.RSSI());
			if (!otaStarted)
			{
				startOta();
			}
		}
		else if (!connected && wasWifiConnected)
		{
			LOGF("WiFi lost");
			wifiLostAt = now;
		}
		wasWifiConnected = connected;

		if (connected)
		{
			return;
		}

		// The ESP32 reconnects by itself; kick it with a fresh begin() if that is taking a while.
		if (now - lastWifiBegin >= WIFI_REBEGIN_MS)
		{
			lastWifiBegin = now;
			LOGF("WiFi: (re)starting connection to %s", WIFI_SSID);
			WiFi.disconnect();
			WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
		}

		if (WIFI_DOWN_RESTART_MINUTES > 0 && now - wifiLostAt >= WIFI_DOWN_RESTART_MINUTES * 60000UL)
		{
			LOGF("WiFi down for %lu minutes - restarting", static_cast<unsigned long>(WIFI_DOWN_RESTART_MINUTES));
			ESP.restart();
		}
	}

	bool connectMqtt()
	{
		char statusTopic[TOPIC_LENGTH];
		buildTopic(statusTopic, sizeof(statusTopic), MQTT_MES_STATUS);

		LOGF("MQTT: connecting to %s:%d", MQTT_SERVER, MQTT_PORT);
		const char* user = strlen(MQTT_USERNAME) ? MQTT_USERNAME : nullptr;
		const char* pass = strlen(MQTT_USERNAME) ? MQTT_PASSWORD : nullptr;
		if (!mqtt.connect(DEVICE_NAME, user, pass, statusTopic, 0, true, "offline"))
		{
			LOGF("MQTT: connect failed, state %d", mqtt.state());
			return false;
		}

		char subscription[TOPIC_LENGTH];
		buildTopic(subscription, sizeof(subscription), MQTT_SUB_REQUEST_PREFIX "#");
		if (!mqtt.subscribe(subscription))
		{
			LOGF("MQTT: subscribe to %s failed", subscription);
			mqtt.disconnect();
			return false;
		}
		mqtt.publish(statusTopic, "online", true);
		LOGF("MQTT: connected, subscribed to %s", subscription);
		return true;
	}

	void serviceMqtt()
	{
		if (mqtt.connected())
		{
			mqtt.loop();
			return;
		}
		if (!wasWifiConnected)
		{
			return;
		}
		const uint32_t now = millis();
		if (mqttEverAttempted && now - lastMqttAttempt < mqttRetryMs)
		{
			return;
		}
		mqttEverAttempted = true;
		lastMqttAttempt = now;
		if (connectMqtt())
		{
			mqttRetryMs = MQTT_RETRY_MIN_MS;
		}
		else
		{
			// Back off so an unreachable broker doesn't eat all our time in connect timeouts.
			mqttRetryMs = min(mqttRetryMs * 2, MQTT_RETRY_MAX_MS);
		}
	}
}

namespace net
{
	void begin(CommandHandler handler, bool safeMode)
	{
		commandHandler = handler;
		safeModeActive = safeMode;

		// On the ESP32 the hostname must be set before the station interface starts.  The old
		// code called WiFi.hostname() after connecting, so DHCP had already registered the
		// default "esp32-xxxxxx" name.
		WiFi.setHostname(DEVICE_NAME);
		WiFi.mode(WIFI_STA);
		WiFi.setSleep(false);			// Lower latency for OTA and MQTT; this device is mains powered
		WiFi.setAutoReconnect(true);
		WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
		lastWifiBegin = millis();
		wifiLostAt = millis();

		mqtt.setServer(MQTT_SERVER, MQTT_PORT);
		mqtt.setBufferSize(MQTT_PAYLOAD_SIZE + MQTT_HEADER_ALLOWANCE);
		mqtt.setKeepAlive(MQTT_KEEPALIVE_SECONDS);
		mqtt.setSocketTimeout(5);
		mqtt.setCallback(onMqttMessage);
		LOGF("WiFi: connecting to %s as %s", WIFI_SSID, DEVICE_NAME);
	}

	void loop()
	{
		serviceWifi();
		serviceOta();
		if (!safeModeActive)
		{
			serviceMqtt();
		}
	}

	void serviceOta()
	{
		if (otaStarted)
		{
			ArduinoOTA.handle();
		}
	}

	bool wifiConnected()
	{
		return WiFi.status() == WL_CONNECTED;
	}

	bool mqttConnected()
	{
		// Deliberately does not call mqtt.loop() (the old display code did, which could run
		// the command handler from inside a screen refresh).
		return mqtt.connected();
	}

	bool otaInProgress()
	{
		return otaActive;
	}

	bool publish(const char* topicSuffix, const char* payload, bool retain)
	{
		if (!mqtt.connected())
		{
			return false;
		}
		char topic[TOPIC_LENGTH];
		buildTopic(topic, sizeof(topic), topicSuffix);
		const bool ok = mqtt.publish(topic, payload, retain);
		if (!ok)
		{
			LOGF("MQTT publish to %s failed (%u bytes)", topic, static_cast<unsigned>(strlen(payload)));
		}
		return ok;
	}
}
