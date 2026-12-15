# Alpha2MQTT (A2M) - v2 (work in progress)
## A smart home interface for AlphaESS solar and battery inverters.

> ### 🚧 This is the v2 development branch - not yet built or tested on hardware
> It compiles, but has **not** been run on a real ESP32 or inverter yet, and things will change.
> **To build a working Alpha2MQTT today, use [v1.27](https://github.com/dxoverdy/Alpha2MQTT/tree/v1.27)** (the `master` branch).
>
> Feedback, testing reports and pull requests against this `v2` branch are welcome - please open an [issue](https://github.com/dxoverdy/Alpha2MQTT/issues) first for anything large.

> ### Already built an Alpha2MQTT? Looking for the original v1?
> The original ESP8266 / ESP32 Arduino IDE version (v1.27), with its build guide, Home Assistant and Node-RED files, is preserved unchanged:
> **[Alpha2MQTT v1.27 - browse the code and guide](https://github.com/dxoverdy/Alpha2MQTT/tree/v1.27)** · [download v1.27](https://github.com/dxoverdy/Alpha2MQTT/releases/tag/v1.27) · branch [`v1`](https://github.com/dxoverdy/Alpha2MQTT/tree/v1)
>
> v1 devices keep working exactly as they are.  v2's MQTT messages are **not** compatible with v1.

> **Prefer Modbus TCP?** [AlphaRTU2TCP](https://github.com/dxoverdy/AlphaRTU2TCP) is the sister project: a box powered by the inverter that turns its RS485 port into Modbus TCP over WiFi (for Home Assistant Modbus integrations and similar), keeps the inverter's cloud connection going over WiFi, and adds a front panel display.  Alpha2MQTT remains the choice for ready-named, ready-scaled values over MQTT.

_**NEW!** For a complete accompanying guide to integrating your Alpha2MQTT with Home Assistant on a Raspberry Pi or Virtual Machine, check [here](https://github.com/dxoverdy/Integrating-Alpha2MQTT-with-Home-Assistant)._

### Supported devices are:
```
SMILE5,
SMILE-B3,
SMILE-T10,
Storion T30,
SMILE-B3-PLUS (Confirmed by a user of Alpha2MQTT.)
*Others are likely to work too.
```
![Alpha2MQTT](Pics/Normal.jpg)


Watch the video of the boot up sequence here:

[![Watch the boot up sequence](https://img.youtube.com/vi/3hRjaeRWqJ4/0.jpg)](https://youtu.be/3hRjaeRWqJ4)

Alpha2MQTT (A2M) is a remote control interface for AlphaESS inverters which support Modbus via RS485.

It allows full remote control of the inverter (i.e. forcibly charge the battery from the grid on demand / forcibly discharge the battery to the grid on demand / return to normal mode on demand / setting date / time / PV capacity as displayed on the Alpha Cloud / and a **lot** more and can report various information based on repeating schedules of every 10 seconds, every 1 minute, every 5 minutes, every hour and every day.

Communication with Alpha2MQTT is via MQTT and can be driven by home integration solutions such as [Home Assistant](https://www.home-assistant.io/), [Node-Red](https://nodered.org/) and anything else which is MQTT compatible.

It runs on an ESP32 microcontroller with a TTL to RS485 module such as the MAX3485, and an optional 1.3" SH1106 128x64 OLED.  Firmware is built with [PlatformIO](https://platformio.org/) and, after the first USB flash, updated over WiFi - no more trailing a cable out to the inverter.

> **Version 2 is in development.**  It drops ESP8266 support, moves to PlatformIO, and adds over-the-air updates.  MQTT topics and payloads are being revised and **are not compatible with v1.x** - see [What's changed in v2](#whats-changed-in-v2).  v1.27 (ESP8266 or ESP32) remains on `master`.

Alpha2MQTT honours 1.23 AlphaESS Modbus documentation:

[AlphaESS Modbus Documentation](https://alphaess.de/Public/Uploads/uploadfile/files/20230926/AlphaESS-Handbuch_SMILE_ModBus_RTU_TCP_V21.pdf)

[AlphaESS Register List](https://alphaess.de/Public/Uploads/uploadfile/files/20230926/AlphaESS_Register_Parameter_List.pdf)


[Alternate AlphaESS Modbus Documentation Link](Pics/AlphaESS-Handbuch_SMILET30_ModBus_RTU_V123-DE.pdf)

It is only available in German however Google offers PDF translation which I have used to good effect for English.


## What's changed in v2
Phase 1 (ESP32 conversion and critical fixes):
- ESP32 only.  All ESP8266 code, pins and libraries removed.  Built with PlatformIO.
- Over-the-air firmware updates (ArduinoOTA), available even when the inverter or MQTT broker can't be reached.  A safe mode starts WiFi + OTA only if the firmware crashes repeatedly at boot.
- Credentials moved to `include/secrets.h` (git-ignored).  Settings in `include/config.h`, GPIOs in `include/pins.h`.
- Network hostname is now set correctly (it previously showed as `esp32-xxxxxx`), and the device is reachable as `Alpha2MQTT.local`.
- SH1106G 128x64 display support with a larger layout; the screen now shows Charge / Discharge / Hold correctly while dispatching.
- Nothing blocks forever: WiFi, MQTT and the baud rate search all retry in the background.
- Fixed several buffer overflows that a malformed MQTT request or a corrupt inverter reply could trigger, timers that misfired near the 49.7 day `millis()` rollover, and the forced restart calculation.
- Fixed system fault bits 13-16 being reported against the wrong description on AL-prefixed systems, and dispatch SOC being reported as garbage.
- New `Alpha2MQTT/status` topic: `online` / `offline` (retained, via MQTT last will) / `updating`.
- Payloads are now compact JSON (no whitespace) and the `"end": "true"` field has been removed from responses.
- Every schedule now publishes immediately once the inverter is found, rather than after one full interval (the daily schedule used to wait 24 hours after a reboot).
- Requests are validated, and a rejected request explains why in `failureDetail`.

Since phase 1:
- Dispatch (force charge / discharge) is sent as one nine-register write, per AlphaESS's dispatch guide, instead of five nested writes with pauses.
- Calculated registers (load, total solar, grid current) read the six PV strings in one request and are no longer deeply nested.  Grid current is now to 0.1A.
- Raw reads accept up to 125 registers (the Modbus maximum; previously the receive buffer limited this to about 29, unchecked).

## Availability
Alpha2MQTT publishes its state to `Alpha2MQTT/status` (retained): `online` when connected, `updating` while receiving a firmware update, and `offline` (set by the broker via MQTT last will) if it drops off the network.

## States
To receive information from any of the repeating schedules, subscribe your MQTT client to:
```
Alpha2MQTT/state/second/ten
Alpha2MQTT/state/minute/one
Alpha2MQTT/state/minute/five
Alpha2MQTT/state/hour/one
Alpha2MQTT/state/day/one
```

Each of the schedules can be customised to report a number* / any combination of register values.  Alpha2MQTT has been developed this way to give flexibility.  For example, there is probably no need to report grid voltage every ten seconds, instead once every five minutes and in doing so we are limiting network traffic over MQTT and onward processing in software such as Home Assistant.


### By default

#### Every ten seconds:
```
Battery State Of Charge (%)
Battery Power (+/-) (W)
Battery Voltage (V)
Battery Current (A)
Battery Temp (DegC)
Grid Power (+/-) (W)
Grid Current (+/-) (A)
PV Power (+/-) (W)
Inverter Current (Phase A) (A)
Inverter Power (W)
Inverter Temp (DegC)
Load (W)

Dispatch Start (description as per documentation)
Dispatch Mode (description as per documentation)
Dispatch Power (W) (32000 Offset, < 32000 charge, > 32000 discharge)
Dispatch SOC (%)
Dispatch Time (S)

PV1 Power (+/-) (W) - Hybrid Inverters Only
PV2 Power (+/-) (W) - Hybrid Inverters Only
PV3 Power (+/-) (W) - Hybrid Inverters Only
PV4 Power (+/-) (W) - Hybrid Inverters Only
PV5 Power (+/-) (W) - Hybrid Inverters Only
PV6 Power (+/-) (W) - Hybrid Inverters Only

Total Solar Power (+/-) (W) - Sum of PV Power (CT gathered) and Hybrid PV Power gathered
```

#### Every minute:
```
Grid Voltage (Phase A) (V)
PV Voltage (Phase A) (V)
Inverter Voltage (Phase A) (V)
```

#### Every five minutes:
```
Battery Total Charge (kWh)
Battery Total Discharge (kWh)
Battery Total Charged From Grid (kWh)
```

#### Every one hour:
```
Grid Frequency (Hz)
PV Frequency (Hz)
Inverter Frequency (Hz)
System Fault (description as per documentation)
Battery Fault (description as per documentation)
```

#### Every one day:
```
Total System PV Energy Generated (kWh)
Total Energy Fed To Grid (kWh)
Total Energy Consumed From Grid (kWh)
Total PV Energy Generated (kWh)
Total PV Energy Consumed (kWh)
```

You can customise the schedules by editing `src/Schedules.cpp` and adding or removing registers from each list.  The supported registers are listed in `src/Definitions.h`.  A register name which contains _R_ is read only, one which contains _RW_ is read/write, and one which contains _W_ is write only.

An example response for any subscribed state is a compact JSON object of name/value pairs, for example:
```
{"REG_BATTERY_HOME_R_BATTERY_POWER":2845,"REG_INVERTER_HOME_R_VOLTAGE_L1":238.4}
```
If the inverter stops answering part way through, the readings gathered so far are still published.

## Advanced Read Registers
Appreciating that some people may want to take inverter values in raw form with extra information, Alpha2MQTT supports request and responses for individual registers.  It does this by offering two ways, handled and raw.  A handled register and raw register is essentially the same request to the inverter, however when requesting via the handled route, checks, calculations and balances are done in Alpha2MQTT and the response includes both raw and formatted (as per Modbus documentation) data and information.  For example, where the Modbus documentation indicated a number should undergo manipulation to return something of value, i.e. frequency which needs to be multiplied by 0.01 to return Hz, then a handled read request will return the raw data, as well as the formatted data which underwent calculations.  A handled request for the EMS serial number (ALxxxxxxxxxxxxxxx) will return just that, rather than a series of numbers which need manipulation by you.

### Handled Read
Publish MQTT messages to:
```
Alpha2MQTT/request/read/register/handled
```

With the following JSON
```
{
    "registerAddress": "0x0010"
}
```
where
registerAddress is the hex address of the register as per the documentation, and where the register is a handled register in `src/Definitions.h`

Alpha2MQTT will do the rest and will return the response via the following topic which you can subscribe to:
```
Alpha2MQTT/response/read/register/handled
```

An example response for the above request could be:
```
{
    "responseStatus": "readDataRegisterSuccess",
    "registerAddress": "0x0010",
    "functionCode": 3,
    "registerName": "REG_GRID_METER_R_TOTAL_ENERGY_FEED_TO_GRID_1",
    "dataType": "unsignedInt",
    "dataValue": 123515,
    "formattedDataValue": 12351.50,
    "rawDataSize": 4,
    "rawData": [0,1,226,123]
}
```

* If a request is rejected, `responseStatus` is `invalidMQTTPayload` and `failureDetail` says why, e.g. `"registerAddress must be a hex string such as \"0x0102\""`.

* If the register returns a character dataType then dataValue and formattedDataValue will be in double quotes.

* If the register is a lookup, i.e. 0x1000 (REG_SAFETY_TEST_RW_GRID_REGULATION) Grid_Regulation, formattedDataValue will bring back the appropriate textual lookup, i.e dataValue of 8, formattedDataValue of "CEB".

* 0x0743 (REG_SYSTEM_INFO_R_EMS_SN_BYTE_1_2) EMS SN byte1-2 is the only register which undergoes custom processing in Alpha2MQTT different to spec.  It returns the full 15 character ALxxxxxxxxxxxxxxx serial number in characterValue in one go, and the remaining EMS SN byte-x-y registers are not implemented as they are essentially pointless.

* There is a custom handled register address of 0xFFFF (REG_CUSTOM_SYSTEM_DATE_TIME) which returns the full system date/time in UK dd/MMM/yyyy HH:mm:ss format in formattedDataValue.

* There is a custom handled register address of 0xFFFE (REG_CUSTOM_LOAD) which returns current consumption, also known as load.  It returns in watts.


### Raw Read
Alpha2MQTT supports over 200 registers via the handled route, however it does not cater for registers in the Safety TEST, ATE TEST, CT calibration and Battery - INDUSTRY series categories (with the exception of 0x1000 Grid_Regulation.)  This is because there are many more hundreds of registers in these categories, they are rather niche and on my inverter (SMILE B3) most I cannot query and test.  As such, by providing a raw read functionality Alpha2MQTT can expose any of these registers to advanced users and it will return the raw data bytes for onward processing as you see fit.

Publish MQTT messages to:
```
Alpha2MQTT/request/read/register/raw
```
With the following JSON
```
{
    "registerAddress": "0x0743",
    "dataBytes": 2
}
```
where

registerAddress is the hex address of the register as per the documentation.

dataBytes is the number of bytes to request, as per the Data format column in the Alpha documentation.  Usually follow the documentation, however for registers such as serial numbers / date times you can actually pass more and the Alpha system will duly return more.  For example, the documentation for EMS SN byte1-2 (0x0743) is two bytes
however you can request 16.
```
{
    "registerAddress": "0x0743",
    "dataBytes": 16
}
```

Alpha2MQTT will do the rest and will return the response via the following topic which you can subscribe to:
```
Alpha2MQTT/response/read/register/raw
```

An example response for the above request could be:
```
{
    "responseStatus": "readDataRegisterSuccess",
    "registerAddress": "0x0743",
    "functionCode": 3,
    "rawDataSize": 16,
    "rawData": [65,76,55,48,48,49,48,50,49,48,54,48,51,50,49,0]
}
```

## Writing
The AlphaESS documentation mentions two methods to write to registers, "Write Single Register" and "Write Data Register."  Alpha2MQTT supports both.  That said, when I started developing Alpha2MQTT I presumed Write Single Register was an easier way to write a two-byte register, requiring only a value, however my inverter never responds to any Write Single Register request.  The documentation on how to make a request and obtain the response is below, however it is only provided as *Guidance*.  Write Data Register works with any two or four byte register and so for me, for my Smile B3 at least, is the go-to function.

### Write Raw Single Register
Publish MQTT messages to:
```
Alpha2MQTT/request/write/register/raw/single
```
With the following JSON
```
{
    "registerAddress": "0x084F",
    "value": 1
}
```
where

registerAddress is the hex address of the register as per the documentation.

value is the base 10 integer you wish to write to the register.  For example, the above will write 1 to the Time period control flag register and Enable charge time period control and disable discharge time period control.

Alpha2MQTT will do the rest and will return the response via the following topic which you can subscribe to:
```
Alpha2MQTT/response/write/register/raw/single
```

An example response for the above request could be:
```
{
    "responseStatus": "writeSingleRegisterSuccess",
    "registerAddress": "0x084F",
    "functionCode": 6,
    "rawDataSize": 4,
    "rawData": [8,79,0,1]
}
```

In reality, you will probably only ever get the following back:
```
{
    "responseStatus": "noResponse",
    "registerAddress": "0x084F"
}
```
In raw data, the Alpha documentation says byte one is the high byte of the register address, byte two is the low byte of the register address, byte three is the high byte of the value and byte four is the low byte of the value.
Again, for me, this function does nothing and I only provide the above as guidance as to how it should work.  Instead, I recommend just using Write Raw Data Register as documented below.


### Write Raw Data Register
Publish MQTT messages to:
```
Alpha2MQTT/request/write/register/raw/data
```
With the following JSON
```
{
    "registerAddress": "0x0881",
    "dataBytes": 4,
    "value": 30000
}
```
where

registerAddress is the hex address of the register as per the documentation.

dataBytes is the number of bytes to write as appropriate for the register in question as per the Data Format column.

value is the base 10 integer you wish to write to the register.  For example, the above will write 30000 to the Dispatch active power register to essentially set battery charging to 2000W.

* If the register has documentation which suggests values are in hex, keep in mind they need to be written in a single base 10 value (standard numbers you count with) regardless of whether you are writing to a single two-byte register or a double four-byte register.  And all hex values are read out in base 10 bytes, each between 0 and 255.  What does this mean exactly?  Take register 0x080F, the Modbus address.  The documentation refers to the value being 0x55 in hex.  This is true, however this will be read out in rawData as 0, 85.  If you wanted to change the Modbus address to 0x56, you would use a value of 86.  This would be read out in rawData as 0, 86.

* There is a hex starter for ten contained in the README.txt file.


Alpha2MQTT will do the rest and will return the response via the following topic which you can subscribe to:
```
Alpha2MQTT/response/write/register/raw/data
```

An example response for the above request could be:
```
{
    "responseStatus": "writeDataRegisterSuccess",
    "registerAddress": "0x0881",
    "functionCode": 16,
    "rawDataSize": 4,
    "rawData": [8,129,0,2]
}
```
In raw data, the Alpha documentation says byte one is the high byte of the register address, byte two is the low byte of the register address, byte three is the high byte of the number of registers and byte four is the low byte of the number of registers.  As this was a four byte register, in reality this is a double register, hence 2 in the last byte.

You can technically be smart and write two registers at once if they are next to each other, but things are complex enough as they are so I advise you don't.

If you take registerAddress of 0x0851 (Discharge Start Time 1,) it is next to registerAddress 0x0852 (Discharge Stop Time 1) and they are two bytes each.  So technically you can get away with writing a single value in to four dataBytes.

If done individually:
```
{
    "registerAddress": "0x0851",
    "value":1,
    "dataBytes":2
}
```
```
{
    "registerAddress": "0x0852",
    "value":4,
    "dataBytes":2
}
```
These two instructions will set start time 1 to 01:00 and stop time 1 to 04:00 respectively.

But combined:
```
{
    "registerAddress": "0x0851",
    "value":65540,
    "dataBytes":4
}
```

Why 65540?
```

                1AM             4AM
00000000 00000001 00000000 00000100 = 65540 in base 10 decimal
```

# WARNING
Double and triple check the dataBytes you send corresponds to the register in the Alpha Documentation.  Writing more or less may have unexpected outcomes!

Double and triple check the value you send.  Writing an invalid or incompatible value may have unexpected outcomes!

I have written to most of the R/W registers where I have had an interest in doing so, and it appears AlphaESS have developed this to be pretty robust where it just disregards junk requests, however please, employ discretion at all times!


## Slave Errors
If the request and response was successful, but the inverter failed to carry out the task for some reason, it will return a slave error.  The response to any request above will be of the following format if so:
```
{
    "responseStatus": "slaveError",
    "functionCode": 16,
    "slaveErrorCode": 3
}
```
where

slaveErrorCode is an unknown number.  Note that slave errors are not covered in the AlphaESS documentation, and not having received a slave error response I cannot give guidance as to what would cause errors, or what potential slaveErrorCodes could be.




## How dispatch works
Force charge and force discharge use the inverter's **dispatch** function.  AlphaESS's *Modbus/Server API Guide* (dispatch, V1.0 EN, 2022-11-11) defines it as nine registers written together in one Modbus request:

| Register | Meaning | Value |
|---|---|---|
| 0x0880 | Status | 1 = dispatch on, 0 = off |
| 0x0881-0x0882 | Active power (32 bit) | 32000 + watts to discharge, 32000 - watts to charge |
| 0x0883-0x0884 | Reactive power (32 bit) | 0 |
| 0x0885 | Mode | 2 = state of charge control (run until the SOC is reached) |
| 0x0886 | SOC to stop | SOC / 0.4, so 250 = 100% (measured nearer 0.392%/bit on a SMILE-B3) |
| 0x0887-0x0888 | Time (32 bit) | seconds, after which the inverter takes back control |

v1 wrote these one or two at a time in five separate requests with pauses between them.  v2 sends the whole block at once, exactly as the AlphaESS guide's example does, so the inverter never sees a half-written command (a SMILE-B3 has been reported to ignore dispatch values written while dispatch is off).  Stopping writes 0 to 0x0880.  If you drive dispatch yourself with Write Raw Data Register, write the full block the same way.

## Force Charge From Grid
As we now have nifty functionality to command the inverter as we see fit, Alpha2MQTT has some MQTT topics to send messages to to instruct it to charge from the grid.  It sends the inverter a single dispatch command (see [How dispatch works](#how-dispatch-works)).

Publish MQTT messages to:
```
Alpha2MQTT/request/set/charge
```

With the following JSON
```
{
    "watts": 2500,
    "socPercent": 100,
    "duration": 14400
}
```
where

watts is the power at which you want to charge the batteries with.  You can specify a number greater than the inverter/battery supports, the system will limit accordingly.  They provide this functionality in case you don't want to hammer your batteries at full power.  Note that it will charge at this rate utilising PV power too.  As such, if you set watts to 2500 and PV is generating 1000, it will pull 1500 from the grid.  As I suspect this will be largely used during the night when electricity rates are cheaper (such as Octopus Go / Economy 7) then this is largely irrelevant.

socPercent is where you want charging to stop.  If you want to stop charging at 80% as you believe the weather tomorrow will do the rest, set this to 80.  Otherwise, usually it'll be 100.

duration is how long in seconds to put the inverter in this mode.  Charging from the grid uses 'Dispatch' mode where an external device ala Alpha2MQTT can, for a specified time period, instruct what it does, however I believe for safety Alpha require you to specify how long it'll be in dispatch mode so it can always end up back in the inverter's control.  As such, just put a duration in seconds for how long usually it takes to charge the battery.  If you set to 14400 (4 hours) that'll cover off most domestic systems.  Ultimately it's a calculation based on kWh of battery capacity divided by the rate you want to charge plus some tolerance, say 5%.  For my 11.47kWh B3 which can charge at circa 3000W I am going to be utilising 3000 as the watts and duration as (11000 / 2800 (allowing for usable capacity / actual max charge)) + 5% for 3.92 hours + 5% = 4.125 hours = 15000 seconds.  After the 15000 seconds control will be released and the battery will be able to discharge to the load of the house.  You can alternatively write 0 to register 0x0880 to turn off dispatch mode manually using Write Data Register when you have read an SOC of 100 via register 0x0102 using the Read Handled Register functionality of Alpha2MQTT via some periodically driven automated process in Node Red or Home Assistant.


Alpha2MQTT will do the rest and will return the response via the following topic which you can subscribe to:
```
Alpha2MQTT/response/set/charge
```

An example response for the above request could be:
```
{
    "responseStatus": "setChargeSuccess",
    "failureDetail": ""
}
```
where

failureDetail names the register write that failed, if any (`REG_DISPATCH_RW_DISPATCH_START`, as the whole command is one write), and responseStatus gives the reason, e.g. `noResponse`.


## Force Discharge To Grid
As we now have nifty functionality to command the inverter as we see fit, Alpha2MQTT has some MQTT topics to send messages to to instruct it to discharge to the grid.  It sends the inverter a single dispatch command (see [How dispatch works](#how-dispatch-works)).

Publish MQTT messages to:
```
Alpha2MQTT/request/set/discharge
```

With the following JSON
```
{
    "watts": 2500,
    "socPercent": 10,
    "duration": 1800
}
```
where

watts is the power at which you want to discharge the batteries with.  You can specify a number greater than the inverter/battery supports, the system will limit accordingly.  They provide this functionality in case you don't want to hammer your batteries at full power.

socPercent is where you want discharging to stop.  If you want to stop discharging at 80% as you want to retain the bulk of your stored power, set this to 80.

duration is how long in seconds to put the inverter in this mode.  Discharging to the grid uses 'Dispatch' mode so carries the same caveat as described above in Force Charge From Grid.  I suspect this mode will be leveraged for certain times of day where payments per kWh can be quite rewarding.  I suspect setting a duration in the order of an hour or two will do for the bulk, however I would fully expect Dispatch mode to be terminated by writing 0 to register 0x0880 manually using Write Data Register at the moment you want charging to stop.  It is up to you.


Alpha2MQTT will do the rest and will return the response via the following topic which you can subscribe to:
```
Alpha2MQTT/response/set/discharge
```

An example response for the above request could be:
```
{
    "responseStatus": "setDishargeSuccess",
    "failureDetail": ""
}
```
where

failureDetail names the register write that failed, if any (`REG_DISPATCH_RW_DISPATCH_START`, as the whole command is one write), and responseStatus gives the reason, e.g. `noResponse`.


## Force Back To Normal
And if you want to come out of Force Charge From Grid / Force Discharge To Grid / Any other Dispatch mode, Alpha2MQTT has a similar topic you can leverage.  This topic essentially does a Write to register 0x0880 with value 0, to stop dispatch.

Publish MQTT messages to:
```
Alpha2MQTT/request/set/normal
```

With the following JSON
```
{
    "void": 0
}
```
where

void is nothing, it just ensures there is some JSON to parse.


Alpha2MQTT will do the rest and will return the response via the following topic which you can subscribe to:
```
Alpha2MQTT/response/set/normal
```

An example response for the above request could be:
```
{
    "responseStatus": "setNormalSuccess",
    "failureDetail": ""
}
```
where

failureDetail names the register write that failed, if any (`REG_DISPATCH_RW_DISPATCH_START`, as the whole command is one write), and responseStatus gives the reason, e.g. `noResponse`.


## Read All Handled Registers
Finally, an option similar to state, however done on a request/response basis, is to request every handled register in one go.  This takes several seconds, so only use it when you need it.

Publish MQTT messages to:
```
Alpha2MQTT/request/read/register/handled/all
```

With an empty JSON object to get everything:
```
{}
```
or optionally a range:
```
{
    "start": 0,
    "end": 70
}
```
where start and end are the (inclusive) indexes of the first and last registers in the handled register list (`ALL_HANDLED_REGISTERS` in `src/Schedules.cpp`).  They start at zero and end around 200; an end beyond the last register is fine.

Alpha2MQTT will do the rest and will return the response via the following topic which you can subscribe to:
```
Alpha2MQTT/response/read/register/handled/all
```

An example response:
```
{"REG_GRID_METER_RW_GRID_METER_CT_ENABLE":0,"REG_GRID_METER_RW_GRID_METER_CT_RATE":0, ... }
```

## Buffer Problems
Payloads can be up to `MQTT_PAYLOAD_SIZE` bytes (16KB by default, in `include/config.h`), which holds every handled register.  If a schedule or request would exceed it you will receive:
```
{"mqttError":"Payload exceeds 16383 bytes - increase MQTT_PAYLOAD_SIZE"}
```



I will endeavour to help you if you are struggling.  Try email or [Facebook](https://www.facebook.com/mydan100/).

(c) Daniel Young 2022 [daniel@mydan.com](daniel@mydan.com)


Thanks to Colin McGerty's (colin@mcgerty.co.uk) work on Sofar2MQTT which brought about my intrigue and on which some of Alpha2MQTT's program logic and circuitry is based.

Thanks to the AlphaESS DE Team (https://www.alpha-ess.de/) for latest Modbus documentation and email support.

calcCRC by angelo.compagnucci@gmail.com and jpmzometa@gmail.com


# How To Build
## Parts List
1. An ESP32 development board (NodeMCU-32S / ESP32-DevKitC style)

2. MAX3485 or MAX485 TTL to RS485 board*

3. 1.3" 128x64 SH1106 I2C OLED, 4-pin (optional)

4. A small project board

5. A few wires and a little solder


*The MAX3485 (red) is preferred as it is much more stable because it uses 3.3v logic, just like the ESP32. The MAX485 (blue) uses 5v logic but is somewhat tolerant of 3.3v and is generally cheaper and more widely available.  I use a MAX3485 and I recommend you do too.  MAX3485 boards do not have DR and RE flow control pins, so there are two circuit diagrams below to show wiring of each.


![Prototyping Board](Pics/PrototypingBoard.png)

I bought [this prototyping board](https://www.ebay.co.uk/itm/265235487263)


![MAX3485](Pics/MAX3485.png)

I bought [this MAX3845](https://www.ebay.co.uk/itm/403668533766)


![Wire](Pics/Wire.png)

For wire I suggest you strip a standard network cable and use wires from that.  You will probably have plenty of 1m cables spare which came with your broadband router, there are plenty of colours to choose from and it is a thin robust wire which will bend easily - and you can source them from the offcuts of the RS485 cable you'll be making - more on that later.

## Steps
### Cut the project board to a convenient size if you like.  I kept mine at 5cm x 7cm
### Wire the components as follows.

The pins are defined in `include/pins.h` if you need to change them.

| ESP32 | MAX3485 | MAX485 |
|---|---|---|
| 3.3V | VCC | VCC (or 5V with a level shifter - see below) |
| GND | GND | GND |
| GPIO17 (TX2) | RXD | DI |
| GPIO16 (RX2) | TXD | RO |
| GPIO33 | EN | DE and RE (tied together) |

| ESP32 | SH1106 OLED |
|---|---|
| 3.3V | VCC |
| GND | GND |
| GPIO22 | SCL |
| GPIO21 | SDA |

The circuit diagrams below were drawn for the original Wemos D1 mini build; the transceiver side is unchanged, and the D1 mini's D5 / D6 / D7 correspond to GPIO33 / GPIO16 / GPIO17 above.

![WiringDiagramMAX3485](Pics/MAX3485Circuit.PNG)

![WiringDiagramMAX485](Pics/MAX485Circuit.PNG)

If using the MAX485, you may want a 3.3V <-> 5V bi-directional logic level shifter between the ESP32 and the transceiver so that its 5V levels are within tolerance.  If you do use a logic shifter, power the MAX485 from 5V, not 3.3V.

I don't recommend soldering anything permanently to the prototyping board besides headers and wiring.  This way, if you want to transfer the boards elsewhere it is just a case of unplugging them.


Here's how it looks when completed.  I ended up using an RJ45 socket and soldered the appropriate pair directly to the MAX3845 RX and TX pins so that I could simply plug/unplug the ethernet cable, without needing to unscrew/screw terminals on the MAX3845 every time.

![Finished](Pics/Connecting.jpg)
![Finished](Pics/Underside.jpg)

If you are not comfortable soldering, appreciating the rather insignificant cost of the parts involved, for a small fee I will happily build and post you a working unit, and it will be a lot nicer looking than my tesbed unit!

# Flashing
## Software
1. Install [Visual Studio Code](https://code.visualstudio.com/) and the **PlatformIO IDE** extension (VS Code will suggest it when you open this folder).
2. If your computer doesn't recognise the board's USB port, install the driver for its USB chip: [CP210x](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers) or [CH340](https://www.wch-ic.com/downloads/CH341SER_ZIP.html).

PlatformIO downloads the ESP32 toolchain and all libraries (Adafruit SH110X, PubSubClient, ArduinoJson) automatically on the first build.

## Configuration
1. Copy `include/secrets.h.example` to `include/secrets.h` and fill in your WiFi details, MQTT broker details, and an OTA password of your choosing.  `secrets.h` is git-ignored, so your passwords never end up in the repository.
2. Review `include/config.h`.  Most people won't need to change anything, but this is where you set:
   - `DEVICE_NAME` - the network hostname and the start of every MQTT topic.  This document assumes Alpha2MQTT.
   - `ALPHA_SLAVE_ID` - 0x55 unless you have changed it on the inverter.
   - `ALPHA_BAUD_RATE` - 0 to search automatically, or fix it once you know it.
   - `RS485_INTER_REQUEST_DELAY_MS` - for systems that give sporadic NO-RSP at 115200 baud.
   - `FORCE_RESTART_HOURS` - periodic restart for routers whose leases silently stop traffic.
   - Register multipliers, if some readings look out by a decimal place.
3. If your wiring differs from the table above, change `include/pins.h`.

## First flash (USB)
The board needs OTA-capable firmware on it before it can be updated over WiFi, so the first upload is over USB.  Select the `esp32` environment in the PlatformIO status bar and press Upload, or:
```
pio run -e esp32 -t upload
pio device monitor
```
The serial monitor (115200 baud) shows WiFi, MQTT and inverter progress.  You should see the display connect to WiFi and MQTT, then search baud rates until it finds the inverter.

## Updating over WiFi (OTA)
From then on, select the `esp32-ota` environment and Upload, or:
```
pio run -e esp32-ota -t upload
```
This sends the firmware to `Alpha2MQTT.local` using the OTA password from `secrets.h`.  If you changed `DEVICE_NAME`, update `upload_port` in `platformio.ini` to match (an IP address also works if mDNS is unreliable on your network).  The display shows a progress bar and the device restarts when done.

**Safe mode:** if new firmware crashes three times in a row shortly after starting, Alpha2MQTT comes up in safe mode with only WiFi and OTA running, and the display shows SAFE MODE.  Upload a fixed build over WiFi as normal.

## Connecting to your AlphaESS
You now need a suitable wire to connect to your AlphaESS system.  Luckily, all documented systems in the Modbus documentation indicate that it is a standard RJ45 (the same port you find on your broadband router) and my Smile B3 was no exception.

![B3 Ports](Pics/B3Circuitry.jpg)

In the Modbus documentation it indicates that the CAN/RS485 port uses a twisted pair (will always be a pair for insulation) of A+/B- pins, and the Installation manual indicates pins 3 and 6 for RS485, with no indication of which is + and which is negative.  I took wires 3 and 6 as per standard RJ45 below (Green White / Green), plugged them in... and got nothing.  I reversed them around (not knowing which is + or -) and got... nothing.

![RJ45](Pics/RJ45Pinout.PNG)

At first there were lots of questions.

Do Alpha enable Modbus out of the box?

Is my coding right?

Is my circuit wired up right?

After lots of checking and debugging, for my B3, I took a spare network cable from my router box, and cut off one end and trimmed back the sheath.  I split the pairs into Orange White + Orange / Green White + Green / Blue White + Blue / Brown White + Brown, and plugged the other end in the inverter.  I used a multi-meter against all of the pairs to see which one (if any) brought back a voltage.  I found a steady voltage (4.6V) across the Blue White + Blue pins, with Blue White being positive.  For clarity, Blue (Pin 4) was B-, Blue White (Pin 5) was A+.
I cannot guarantee this is the same for every model, but it *probably* is.

So what I ended up with was a hybrid cable looking like so:

![Cable](Pics/B3cable.jpg)

Connect the Alpha2MQTT unit to the 5v micro USB power supply you just found.  Connect the RJ45 to the CAN/RS485 port on your inverter and connect Blue White to A+ and Blue to B-.  (If your inverter used a different set of colours, please let me know so I can update the documentation.)


# Troubleshooting
## Screen blank
Check the four OLED wires, particularly SDA (GPIO21) and SCL (GPIO22).  The serial monitor logs `OLED not found at 0x3C` if the display doesn't respond; Alpha2MQTT carries on working without it.  This firmware expects an SH1106 controller - an SSD1306 display will need the driver changing in `src/Display.cpp`.

## No communication
Check A+/B- are correct using your hybrid cable.  The colours used will always be a pair for shielding, so you could always try individual pairs one at a time, and if it doesn't work one way, swap them around and see if it works the other.

Make sure the Slave IDs match.  Alpha systems use 0x55 by default but if you have changed it on an inverter with an on device interface, change `ALPHA_SLAVE_ID` in `include/config.h`.

## OTA upload fails
- `No response from device`: check the device is online (the display shows its IP on the bottom line) and try the IP address as `upload_port` instead of `Alpha2MQTT.local`.
- `Authentication Failed`: `OTA_PASSWORD` in `include/secrets.h` must match the password the running firmware was built with.  If you've changed it, flash once more over USB.

# OLED Screen
Here's what the 128x64 display tells you:

```
Alpha2MQTT       *WM     <- status bar
------------------------
Normal                   <- line 1: Normal / Charge / Discharge / Hold / Dispatch
Battery: -1250W          <- line 2: battery power (-charging, +discharging)
SOC: 64.5%               <- line 3: battery state of charge
                         <- line 4: last communication error, if any
192.168.1.50             <- network: IP address, or WiFi/MQTT connecting...
```

## Status bar
A flashing asterisk (*) shows the firmware is running, a steady W shows WiFi is connected and a steady M shows MQTT is connected.

## During start up
- `Test baud` and a rate while searching for the inverter, with the reason for the last failure (e.g. `NO-RSP`) underneath.
- `Hello` and the inverter serial number once communication is established.

## Errors
If a reply from the inverter fails its checksum, line 4 shows `RSP-BADCRC`.  This could be caused by a loose or bad RS485 wire or by unsupported features.  A few of these is normal, a lot could indicate a problem.  `NO-RSP` means the inverter didn't answer at all.

## Firmware updates
During an OTA update the whole screen shows a progress bar.

### Alpha2MQTTs Around The World
If you have your own Alpha2MQTT, be sure to send me a picture of it in action so I can add it to this page!



AC from UK - Even got a box sorted for it!

<img src="Pics/AC.jpg" width="500"/>



GS from UK - Wall mounted using grips!

<img src="Pics/GS.jpg" width="500"/>



DS from UK - Used his Alpha2MQTT together with a self-build ePaper device to report stats in his house in real time!

<img src="Pics/DSUK1.jpg" width="500"/>

<img src="Pics/DSUK2.jpg" width="500"/>



MK from AU - Very much a minimalist build, but demonstrates that just two cheap components can get a unit up and running!

<img src="Pics/MK.png" width="500"/>



DC from UK - Built using an ESP32!  Thanks for your input regardings stubborn Smile 5 debugging!

<img src="Pics/dc1.jpg" width="500"/>
<img src="Pics/dc2.jpg" width="500"/>
<img src="Pics/dc3.jpg" width="500"/>



DM from UK!

<img src="Pics/dm.jpg" width="500"/>



PN from CR!

<img src="Pics/pn1.jpg" width="500"/>
<img src="Pics/pn2.jpg" width="500"/>
<img src="Pics/pn3.jpg" width="500"/>
