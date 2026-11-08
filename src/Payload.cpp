#include "Payload.h"
#include <stdarg.h>
#include "config.h"

Payload::Payload(char* buffer, size_t capacity) : _buf(buffer), _cap(capacity)
{
	clear();
}

void Payload::clear()
{
	_len = 0;
	_overflow = false;
	_needComma = false;
	if (_cap)
	{
		_buf[0] = '\0';
	}
}

bool Payload::append(const char* text)
{
	if (_overflow)
	{
		return false;
	}
	const size_t add = strlen(text);
	if (_len + add >= _cap)
	{
		_overflow = true;
		return false;
	}
	memcpy(_buf + _len, text, add + 1);
	_len += add;
	return true;
}

bool Payload::appendf(const char* fmt, ...)
{
	if (_overflow)
	{
		return false;
	}
	va_list args;
	va_start(args, fmt);
	const int written = vsnprintf(_buf + _len, _cap - _len, fmt, args);
	va_end(args);
	if (written < 0 || _len + static_cast<size_t>(written) >= _cap)
	{
		_buf[_len] = '\0';	// Discard the partial write
		_overflow = true;
		return false;
	}
	_len += written;
	return true;
}

void Payload::appendEscaped(const char* text)
{
	char esc[8];
	for (const char* c = text; *c && !_overflow; c++)
	{
		const unsigned char ch = static_cast<unsigned char>(*c);
		if (ch == '"' || ch == '\\')
		{
			esc[0] = '\\';
			esc[1] = static_cast<char>(ch);
			esc[2] = '\0';
			append(esc);
		}
		else if (ch < 0x20)
		{
			snprintf(esc, sizeof(esc), "\\u%04x", ch);
			append(esc);
		}
		else
		{
			esc[0] = static_cast<char>(ch);
			esc[1] = '\0';
			append(esc);
		}
	}
}

void Payload::beginObject()
{
	append("{");
	_needComma = false;
}

void Payload::endObject()
{
	append("}");
	_needComma = true;
}

void Payload::key(const char* name)
{
	if (_needComma)
	{
		append(",");
	}
	append("\"");
	appendEscaped(name);
	append("\":");
	_needComma = true;
}

void Payload::addRaw(const char* name, const char* rawJsonValue)
{
	key(name);
	append(rawJsonValue);
}

void Payload::addString(const char* name, const char* value)
{
	key(name);
	append("\"");
	appendEscaped(value);
	append("\"");
}

void Payload::addInt(const char* name, int32_t value)
{
	key(name);
	appendf("%ld", static_cast<long>(value));
}

void Payload::addUInt(const char* name, uint32_t value)
{
	key(name);
	appendf("%lu", static_cast<unsigned long>(value));
}

void Payload::beginArray(const char* name)
{
	key(name);
	append("[");
	_needComma = false;
}

void Payload::addArrayUInt(uint32_t value)
{
	if (_needComma)
	{
		append(",");
	}
	appendf("%lu", static_cast<unsigned long>(value));
	_needComma = true;
}

void Payload::endArray()
{
	append("]");
	_needComma = true;
}

void Payload::replaceWithError(const char* message)
{
	clear();
	beginObject();
	addString("mqttError", message);
	endObject();
}

Payload& sharedPayload()
{
	static char buffer[MQTT_PAYLOAD_SIZE];
	static Payload payload(buffer, sizeof(buffer));
	return payload;
}
