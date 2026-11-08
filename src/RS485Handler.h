/*
Name:		RS485Handler.h
Created:	24/Aug/2022
Author:		Daniel Young

This file is part of Alpha2MQTT (A2M) which is released under GNU GENERAL PUBLIC LICENSE.
See file LICENSE or go to https://choosealicense.com/licenses/gpl-3.0/ for full license details.

Notes

Modbus RTU transport over RS485 using ESP32 UART2 and a MAX3485/MAX485 transceiver.
*/
#ifndef _RS485Handler_h
#define _RS485Handler_h

#include <Arduino.h>
#include <HardwareSerial.h>
#include "Definitions.h"

class RS485Handler
{
	private:
		HardwareSerial _serial;
		uint32_t _baudRate = 9600;

		void flushRS485();
		modbusRequestAndResponseStatusValues listenResponse(modbusRequestAndResponse* resp);
		bool waitForByte();
		void outputFrameToSerial(bool transmit, const uint8_t frame[], size_t frameSize);

	public:
		RS485Handler();
		void begin(uint32_t baudRate);
		void setBaudRate(uint32_t baudRate);
		uint32_t baudRate() const { return _baudRate; }

		// frame must end with two placeholder bytes, which are overwritten with the CRC.
		modbusRequestAndResponseStatusValues sendModbus(uint8_t frame[], size_t frameSize, modbusRequestAndResponse* resp);

		static uint16_t crc16(const uint8_t* data, size_t length);
		static bool checkCRC(const uint8_t frame[], size_t frameSize);
		static void calcCRC(uint8_t frame[], size_t frameSize);
};

#endif
