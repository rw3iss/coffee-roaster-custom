// Machine settings (stored on the board, edited from the screen or the apps). JSON: protocol/PROTOCOL.md "Settings".
#pragma once
#include <string>

namespace roaster {

struct PidGains {
    float kp = 4.0f;   // % heater per C of error
    float ki = 0.05f;  // % per C per s
    float kd = 20.0f;  // % per C/s
};

struct Settings {
    std::string deviceName = "Roaster";  // Bluetooth name
    bool fahrenheit = false;             // display only; everything is stored in Celsius
    PidGains pid;
    float heatWindowSec = 2.0f;          // time-proportional window of the heater (zero-cross switching)
    int heaterCount = 1;                 // LITE: 2 = second heater on HEAT2
    int beanProbes = 1;                  // 2: bean probe 2 is fitted (BT = the average of both)
    float beanMismatch = 15;             // C: two bean probes further apart than this: notice
    float maxHeatPct = 100;              // limit of the heater demand

    // Safety
    float maxBt = 240, maxEt = 280;      // C: over this the heater locks off (fault)
    bool currentSensor = false;          // a CT is fitted (J8 / J19): heater current checks on
    float ctAmpsPerVolt = 20;            // SCT-013-020: 20 A per 1 V RMS
    float heaterMinAmps = 3;             // heater on: at least this much
    float heaterOffMaxAmps = 1;          // heater off: at most this much
    float noEffectSec = 90;              // full power this long with < noEffectRise C rise: fault
    float noEffectRise = 3;
    float noEffectBelow = 120;           // C: the check runs only below this

    // Probe calibration (added to the reading, C)
    float offset[3] = {0, 0, 0};         // bean 1, bean 2, environment

    std::string validate() const;
};

}  // namespace roaster
