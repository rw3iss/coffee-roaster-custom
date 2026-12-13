// Machine settings (stored on the board, edited from the screen or the apps). JSON: protocol/PROTOCOL.md "Settings".
#pragma once
#include <cstdint>
#include <string>
#include "Types.h"

namespace roaster {

struct PidGains {
    float kp = 4.0f;   // % heater per C of error
    float ki = 0.05f;  // % per C per s
    float kd = 20.0f;  // % per C/s
};

// How BT comes from two bean probes (Settings::beanProbes == 2). A probe that fails: BT from the other one.
enum class BeanMode : uint8_t { Average, Bean1, Bean2 };
const char* beanModeName(BeanMode m);
bool beanModeFromName(const char* s, BeanMode& out);

// Speaker / buzzer sounds. Faults and e-stop always sound.
struct SoundSettings {
    bool enabled = true;
    int volume = 70;           // 0..100
    bool voice = true;         // play an uploaded clip (/sounds/<event>.wav) when one exists, else a tone
    bool roastEnd = true;      // cooling finished
    bool dropReady = true;     // drop temperature / time reached
    bool preheatDone = true;   // ready for the beans
    bool coolDone = false;     // alias of roastEnd for now
    bool stopResume = true;    // stop / resume confirmations
    // Fires once per roast when the probe rises through temp while roasting.
    struct TempAlert {
        bool enabled = false;
        float temp = 0;
        Probe probe = Probe::Bt;
    } alerts[3];
};

// Bottom tiles on the screen: percent, or a value (heat: setpoint; air / drum / conv: rpm from the calibration).
enum class TileMode : uint8_t { Percent, Value };
const char* tileModeName(TileMode m);
bool tileModeFromName(const char* s, TileMode& out);

struct DisplaySettings {
    TileMode heat = TileMode::Percent, air = TileMode::Percent, drum = TileMode::Percent, conv = TileMode::Percent;
    float airMaxRpm = 0, drumMaxRpm = 0, convMaxRpm = 0;  // rpm at 100 %; 0 = unknown ("--" in value mode)
    int refreshMs = 250;      // screen + status push: 100, 250, 500 or 1000
    int fontScale = 1;        // 0 small, 1 normal, 2 large
    int brightness = 100;     // 10..100 %
    int chartMinutes = 15;    // 10, 15 or 20
    int dimAfterMin = 0;      // 0 = never; else dim to 20 % after N idle minutes (not while roasting)
    int tempDecimals = 1;     // 0 or 1
};

struct Settings {
    std::string deviceName = "Roaster";  // Bluetooth name
    bool fahrenheit = false;             // display only; everything is stored in Celsius
    PidGains pid;
    float heatWindowSec = 2.0f;          // time-proportional window of the heater (zero-cross switching)
    int heaterCount = 1;                 // LITE: 2 = second heater on HEAT2
    int beanProbes = 1;                  // 2: bean probe 2 is fitted
    BeanMode beanMode = BeanMode::Average;  // with 2 bean probes: BT = average, bean 1 or bean 2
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

    SoundSettings sound;
    DisplaySettings display;
    int resumeLimitSec = 120;            // after Stop / E-stop: 0 = no limit, else 60..300 s

    std::string validate() const;
};

}  // namespace roaster
