/*
Payload.h - bounded builder for outgoing JSON payloads.

Replaces addToPayload(), which did sprintf(buf, "%s%s", buf, addition) - source and destination
overlapping is undefined behaviour - and re-measured the whole buffer with strlen() on every
append.  This tracks its length, never writes past capacity, and handles commas and string
escaping so callers can't produce invalid JSON.

Usage:
	Payload& p = sharedPayload();
	p.beginObject();
	p.addString("responseStatus", "ok");
	p.addUInt("rawDataSize", 4);
	p.endObject();
	if (!p.overflowed()) publish(topic, p.c_str());
*/
#pragma once

#include <Arduino.h>

class Payload
{
public:
	Payload(char* buffer, size_t capacity);

	void clear();
	const char* c_str() const { return _buf; }
	size_t length() const { return _len; }
	size_t capacity() const { return _cap; }
	bool overflowed() const { return _overflow; }

	bool append(const char* text);
	bool appendf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));

	// Minimal JSON object writer.  One level of nesting is all Alpha2MQTT needs.
	void beginObject();
	void endObject();
	void addRaw(const char* key, const char* rawJsonValue);		// value already valid JSON (number, true...)
	void addString(const char* key, const char* value);			// value is quoted and escaped
	void addInt(const char* key, int32_t value);
	void addUInt(const char* key, uint32_t value);
	void beginArray(const char* key);
	void addArrayUInt(uint32_t value);
	void endArray();

	// Replace whatever has been built with an error object, e.g. when the buffer filled up.
	void replaceWithError(const char* message);

private:
	void key(const char* name);
	void appendEscaped(const char* text);

	char* _buf;
	size_t _cap;
	size_t _len = 0;
	bool _overflow = false;
	bool _needComma = false;
};

// The single payload buffer (MQTT_PAYLOAD_SIZE).  Only used from the main loop context:
// either a schedule or an incoming command, never both at once.
Payload& sharedPayload();
