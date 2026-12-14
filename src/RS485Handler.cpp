/*
Name:		RS485Handler.cpp
Created:	24/Aug/2022
Author:		Daniel Young

This file is part of Alpha2MQTT (A2M) which is released under GNU GENERAL PUBLIC LICENSE.
See file LICENSE or go to https://choosealicense.com/licenses/gpl-3.0/ for full license details.

Notes

Modbus RTU transport over RS485 using ESP32 UART2 and a MAX3485/MAX485 transceiver.
*/
#include "RS485Handler.h"
#include "Log.h"
#include "pins.h"

namespace
{
	constexpr uint8_t RS485_TX = HIGH;	// DE/RE high: driver enabled, transmit
	constexpr uint8_t RS485_RX = LOW;	// DE/RE low: receive

	bool isExceptionFunctionCode(uint8_t fn)
	{
		return fn != MODBUS_FN_READDATAREGISTER && fn != MODBUS_FN_WRITEDATAREGISTER && fn != MODBUS_FN_WRITESINGLEREGISTER;
	}
}

RS485Handler::RS485Handler() : _serial(RS485_UART_NUM)
{
}

void RS485Handler::begin(uint32_t baudRate)
{
	pinMode(PIN_RS485_DE_RE, OUTPUT);
	digitalWrite(PIN_RS485_DE_RE, RS485_RX);
	_baudRate = baudRate;
	_serial.begin(_baudRate, SERIAL_8N1, PIN_RS485_RX, PIN_RS485_TX);
}

/*
setBaudRate()

Changes speed without re-initialising the UART.  The original called begin(baud) with no pins,
which falls back to the UART's default pins - it only worked because UART2's are 16/17.
*/
void RS485Handler::setBaudRate(uint32_t baudRate)
{
	_serial.flush();
	_baudRate = baudRate;
	_serial.updateBaudRate(_baudRate);
}

/*
flushRS485

Wait for anything outgoing to finish, then discard anything sitting in the receive buffer.
*/
void RS485Handler::flushRS485()
{
	_serial.flush();
	while (_serial.available())
	{
		_serial.read();
	}
}

/*
sendModbus

Calculates the CRC for the frame, sends it, then synchronously listens for the response.
*/
modbusRequestAndResponseStatusValues RS485Handler::sendModbus(uint8_t frame[], size_t frameSize, modbusRequestAndResponse* resp)
{
	calcCRC(frame, frameSize);

	if (RS485_INTER_REQUEST_DELAY_MS > 0)
	{
		delay(RS485_INTER_REQUEST_DELAY_MS);
	}

	flushRS485();

	digitalWrite(PIN_RS485_DE_RE, RS485_TX);
#ifdef A2M_DEBUG_TX_RX
	outputFrameToSerial(true, frame, frameSize);
#endif
	_serial.write(frame, frameSize);
	_serial.flush();	// Blocks until the last bit has left the UART
	// Release the bus immediately so the inverter's reply isn't missed.
	digitalWrite(PIN_RS485_DE_RE, RS485_RX);

	return listenResponse(resp);
}

/*
outputFrameToSerial

Hex dump of a frame to assist with debugging.
*/
void RS485Handler::outputFrameToSerial(bool transmit, const uint8_t frame[], size_t frameSize)
{
	char line[8 + MODBUS_MAX_FRAME_BYTES * 3];
	size_t pos = snprintf(line, sizeof(line), "%s: ", transmit ? "Tx" : "Rx");

	if (frameSize == 0)
	{
		snprintf(line + pos, sizeof(line) - pos, "Nothing");
	}
	for (size_t i = 0; i < frameSize && pos < sizeof(line); i++)
	{
		pos += snprintf(line + pos, sizeof(line) - pos, i ? " %02X" : "%02X", frame[i]);
	}
	Serial.println(line);
}

/*
listenResponse

Reads a response frame.  The expected length depends on the function code:
	read success:	id, fn, byteCount, data[byteCount], crcLo, crcHi
	write success:	id, fn, addrHi, addrLo, valHi, valLo, crcLo, crcHi
	exception:		id, fn, code, crcLo, crcHi   (a two byte code is also tolerated)

Every write into inFrame / resp->data is bounds checked, so a corrupt byte count from the line
or an over-sized request can no longer overrun the stack.
*/
modbusRequestAndResponseStatusValues RS485Handler::listenResponse(modbusRequestAndResponse* resp)
{
	uint8_t inFrame[MODBUS_MAX_FRAME_BYTES];
	size_t received = 0;
	size_t expected = MODBUS_MIN_FRAME_BYTES;
	bool timedOut = false;
	bool oversized = false;

	static modbusRequestAndResponse dummy;	// Static: the struct is ~600 bytes, too big to waste stack on
	if (!resp)
	{
		resp = &dummy;
	}
	resp->dataSize = 0;
	resp->functionCode = 0;

	while (received < expected)
	{
		if (!waitForByte())
		{
			timedOut = true;
			break;
		}
		const uint8_t inByte = static_cast<uint8_t>(_serial.read());

		// Synchronise on our slave id; skip any line noise before it.
		if (received == 0 && inByte != ALPHA_SLAVE_ID)
		{
			LOGF2("Skipping byte 0x%02X while waiting for slave id", inByte);
			continue;
		}

		inFrame[received++] = inByte;

		if (received == FRAME_POSITION_FUNCTION_CODE + 1)
		{
			resp->functionCode = inByte;
			if (isExceptionFunctionCode(inByte))
			{
				expected = MODBUS_MIN_FRAME_BYTES;
			}
			else if (inByte == MODBUS_FN_READDATAREGISTER)
			{
				expected = 3;	// Need the byte count before the full length is known
			}
			else
			{
				expected = MODBUS_WRITE_RESPONSE_BYTES;
			}
		}
		else if (received == 3 && resp->functionCode == MODBUS_FN_READDATAREGISTER)
		{
			expected = 3 + static_cast<size_t>(inByte) + 2;
			if (expected > MODBUS_MAX_FRAME_BYTES)
			{
				oversized = true;
				break;
			}
		}
		else if (received == expected && isExceptionFunctionCode(resp->functionCode) && !checkCRC(inFrame, received)
				 && received < MODBUS_MIN_FRAME_BYTES + 1)
		{
			// The original firmware wasn't sure whether exception codes were one or two bytes.
			// If a 5 byte exception doesn't pass CRC, allow one more byte and try again.
			expected = MODBUS_MIN_FRAME_BYTES + 1;
		}
	}

#ifdef A2M_DEBUG_TX_RX
	outputFrameToSerial(false, inFrame, received);
#endif

	if (oversized)
	{
		flushRS485();
		LOGF("Modbus response claimed %u bytes, more than the %u byte frame buffer", (unsigned)expected, (unsigned)MODBUS_MAX_FRAME_BYTES);
		strcpy(resp->statusMqttMessage, MODBUS_REQUEST_AND_RESPONSE_INVALID_FRAME_MQTT_DESC);
		strcpy(resp->displayMessage, MODBUS_REQUEST_AND_RESPONSE_INVALID_FRAME_DISPLAY_DESC);
		return modbusRequestAndResponseStatusValues::invalidFrame;
	}

	if (received == 0)
	{
		strcpy(resp->statusMqttMessage, MODBUS_REQUEST_AND_RESPONSE_NO_RESPONSE_MQTT_DESC);
		strcpy(resp->displayMessage, MODBUS_REQUEST_AND_RESPONSE_NO_RESPONSE_DISPLAY_DESC);
		return modbusRequestAndResponseStatusValues::noResponse;
	}

	if (timedOut && received < expected)
	{
		// Exception with a single byte code that we gave an extra byte's grace: judge the 5 we have.
		const bool shortException = isExceptionFunctionCode(resp->functionCode) && received == MODBUS_MIN_FRAME_BYTES;
		if (!shortException)
		{
			LOGF("Modbus response too short: %u of %u bytes", (unsigned)received, (unsigned)expected);
			strcpy(resp->statusMqttMessage, MODBUS_REQUEST_AND_RESPONSE_RESPONSE_TOO_SHORT_MQTT_DESC);
			strcpy(resp->displayMessage, MODBUS_REQUEST_AND_RESPONSE_RESPONSE_TOO_SHORT_DISPLAY_DESC);
			return modbusRequestAndResponseStatusValues::responseTooShort;
		}
	}

	if (!checkCRC(inFrame, received))
	{
		strcpy(resp->statusMqttMessage, MODBUS_REQUEST_AND_RESPONSE_INVALID_FRAME_MQTT_DESC);
		strcpy(resp->displayMessage, MODBUS_REQUEST_AND_RESPONSE_INVALID_FRAME_DISPLAY_DESC);
		return modbusRequestAndResponseStatusValues::invalidFrame;
	}

	// Copy the payload portion out of the frame.
	const size_t dataStart = (resp->functionCode == MODBUS_FN_READDATAREGISTER) ? 3 : 2;
	const size_t dataLength = received - dataStart - 2;
	resp->dataSize = static_cast<uint8_t>(dataLength);
	memcpy(resp->data, &inFrame[dataStart], dataLength);

	switch (resp->functionCode)
	{
	case MODBUS_FN_WRITEDATAREGISTER:
		strcpy(resp->statusMqttMessage, MODBUS_REQUEST_AND_RESPONSE_WRITE_DATA_REGISTER_SUCCESS_MQTT_DESC);
		strcpy(resp->displayMessage, MODBUS_REQUEST_AND_RESPONSE_WRITE_DATA_REGISTER_SUCCESS_DISPLAY_DESC);
		return modbusRequestAndResponseStatusValues::writeDataRegisterSuccess;
	case MODBUS_FN_WRITESINGLEREGISTER:
		strcpy(resp->statusMqttMessage, MODBUS_REQUEST_AND_RESPONSE_WRITE_SINGLE_REGISTER_SUCCESS_MQTT_DESC);
		strcpy(resp->displayMessage, MODBUS_REQUEST_AND_RESPONSE_WRITE_SINGLE_REGISTER_SUCCESS_DISPLAY_DESC);
		return modbusRequestAndResponseStatusValues::writeSingleRegisterSuccess;
	case MODBUS_FN_READDATAREGISTER:
		strcpy(resp->statusMqttMessage, MODBUS_REQUEST_AND_RESPONSE_READ_DATA_REGISTER_SUCCESS_MQTT_DESC);
		strcpy(resp->displayMessage, MODBUS_REQUEST_AND_RESPONSE_READ_DATA_REGISTER_SUCCESS_DISPLAY_DESC);
		return modbusRequestAndResponseStatusValues::readDataRegisterSuccess;
	default:
		strcpy(resp->statusMqttMessage, MODBUS_REQUEST_AND_RESPONSE_ERROR_MQTT_DESC);
		strcpy(resp->displayMessage, MODBUS_REQUEST_AND_RESPONSE_ERROR_DISPLAY_DESC);
		return modbusRequestAndResponseStatusValues::slaveError;
	}
}

/*
crc16

Modbus CRC-16 (polynomial 0xA001, initial 0xFFFF).
Based on https://github.com/angeloc/simplemodbusng/blob/master/SimpleModbusMaster/SimpleModbusMaster.cpp
*/
uint16_t RS485Handler::crc16(const uint8_t* data, size_t length)
{
	uint16_t crc = 0xFFFF;
	for (size_t i = 0; i < length; i++)
	{
		crc ^= data[i];
		for (uint8_t bit = 0; bit < 8; bit++)
		{
			const bool lsb = crc & 0x0001;
			crc >>= 1;
			if (lsb)
			{
				crc ^= 0xA001;
			}
		}
	}
	return crc;
}

/*
checkCRC

Compares the CRC in the last two bytes against one calculated over the rest.  Unlike the original,
this no longer overwrites the received CRC bytes while checking.
*/
bool RS485Handler::checkCRC(const uint8_t frame[], size_t frameSize)
{
	if (frameSize < 3)
	{
		return false;
	}
	const uint16_t calculated = crc16(frame, frameSize - 2);
	return frame[frameSize - 2] == (calculated & 0xFF) && frame[frameSize - 1] == (calculated >> 8);
}

/*
calcCRC

Writes the CRC into the last two bytes of the frame (low byte first, as Modbus requires).
*/
void RS485Handler::calcCRC(uint8_t frame[], size_t frameSize)
{
	const uint16_t crc = crc16(frame, frameSize - 2);
	frame[frameSize - 2] = crc & 0xFF;
	frame[frameSize - 1] = crc >> 8;
}

/*
waitForByte

Returns true once a byte is available, false if none arrives within RS485_BYTE_TIMEOUT_MS.
*/
bool RS485Handler::waitForByte()
{
	const uint32_t start = millis();
	while (!_serial.available())
	{
		if (millis() - start >= RS485_BYTE_TIMEOUT_MS)
		{
			return false;
		}
		delay(1);
	}
	return true;
}
