#ifndef IOConfig_h
#define IOConfig_h

using namespace std;

int SCREEN_ROTATION = 0;

// push button logic:
int UP = HIGH;   // == 1 (not pressed)
int DOWN = LOW;  // == 0 (pressed)

int RELAY_OFF = LOW;
int RELAY_ON = HIGH;

/////////////////////////////////////////////////////////////
// see https://www.electronicshub.org/arduino-mega-pinout/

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

#endif