### Setup:

#### Requirements:
arduino-cli

#### Install Arduino libraries:
```
arduino-cli lib install ArduinoSTL TFT_HX8357 "MAX6675 library"  "SD" ArduinoJson OneButton
```
If you can't install the TFT lib above, install it manually into your global Arduino libraries directory from here: https://github.com/Bodmer/TFT_HX8357

It also depends on libraries MAX6675 and OneButton, though these are included (can be overridden).s


##### Note about ArduinoSTL (v1.3.3) (as of 11-5-22):
Using this library is throwing the error:
```
new.cpp.o (symbol from plugin): In function `operator new(unsigned int)':
(.text+0x0): multiple definition of `std::nothrow'
arduino-app/build/libraries/ArduinoSTL/new_handler.cpp.o (symbol from plugin):(.text+0x0): first defined here
```
To get around this, you must comment line ~22 in ArduinoSTL/src/new_handler.cpp:
`// const std::nothrow_t std::nothrow = { };`

This should allow arduino-cli to compile the program.

#### Build the Arduino sketch:
`./build.sh`

#### Upload to Arduino sketch:
Edit upload.sh to specify your board's correct COM port, then run:
`./upload.sh`T

#### Monitor the serial output:
`./monitor.sh`



# BOARD STRUCTURE:

- Main control board (Arduino with auxiliary ribbon/connection board)
- Button panel board (ribbon connect to arduino)
- LCD panel board (ribbon connect to arduino)
- Relay board (ribbon connect to arduino)


# PIN ASSIGNMENTS:
```
// Motor:
int PIN_MOTOR = 2;  // 120v relay
int PIN_MOTOR_BTN = 8;

// Heater:
int PIN_HEATER = 3;  // 120v relay
int PIN_HEATER_BTN = 11;

// Eject:
int PIN_EJECT = 4;  // 120v relay
int PIN_EJECT_BTN = 12;

// Temp up/down:
int PIN_TEMP_UP_BTN = 9;
int PIN_TEMP_DOWN_BTN = 10;
int PIN_PROGRAM_BTN = 10;

// Temp encoder:
int PIN_TEMP_POT = 59;  // out A = CLK (A5)
// int PIN_TEMP_DT = 60; // out B = DTs
// int PIN_TEMP_SW = 61;

// Exhaust:
int PIN_EXHAUST = 58;  // 12v
int PIN_EXHAUST_BTN = 7;

// Cooling:
int PIN_COOLING_MOTOR = 5;  // 120v relay
int PIN_COOLING_FAN = 6;    // 12v dc relay
int PIN_COOLING_BTN = 13;

// Heat thermo:
int8_t PIN_THERMO_SCK = 54;  // SCLK (A0)
int8_t PIN_THERMO_DT = 56;   // CS (A2) (A1 is broken)
int8_t PIN_THERMO_SO = 57;   // MISO (A3)

int TEMP_POLL_MS = 1000;
int HEAT_SWITCH_MIN_MS = 1000;

int PIN_SD_CS = 65;
```
---

> **Status:** this firmware targets the original Arduino Mega 2560 build
> (HX8357 parallel TFT, MAX6675, relay module). The new boards in `../hardware/`
> use an ESP32-S3; the port is the next step. Run the scripts from this folder
> (`./scripts/build.sh`).
