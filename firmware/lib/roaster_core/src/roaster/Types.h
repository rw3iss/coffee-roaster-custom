// Shared types of the roast logic. No Arduino or ESP-IDF headers here: this library also builds on a PC
// (pio test -e native) and its JSON shapes match protocol/PROTOCOL.md and the TypeScript SDK.
#pragma once
#include <cstdint>

namespace roaster {

using Millis = uint32_t;

enum class Phase : uint8_t {
    Idle,      // everything off
    Preheat,   // drum + heater toward the profile's charge temperature
    Ready,     // at charge temperature, waiting for the beans (Charge)
    Roasting,  // following the profile curves
    Dropping,  // eject door open, beans leave the drum
    Cooling,   // cooling tray stirs + fan
    Done,      // roast finished; log kept until the next start
    Manual,    // direct control of every output (safety still applies)
    Fault,     // heater locked off until reset
    Stopped,   // roast paused: heater off, drum + exhaust keep running, clock runs; Resume within the limit
    EStop,     // emergency stop: every output off; Resume within the limit
};

enum class Fault : uint8_t {
    None,
    SensorBt,        // bean probe open / shorted
    SensorEt,        // environment probe open / shorted
    OverTempBt,
    OverTempEt,
    HeaterStuckOn,   // current flows with every heater output off (SSR / triac shorted)
    HeaterNoCurrent, // heater on but no current (element, wiring, thermal cut-off)
    HeaterNoEffect,  // full power for a long time without a temperature rise
    Watchdog,        // the control loop stalled
};

enum class Probe : uint8_t { Bt, Et };

// Roast events marked by the user (or detected).
enum class Mark : uint8_t { Charge, DryEnd, FirstCrack, FirstCrackEnd, SecondCrack, Drop, Count };

// Sounds the controller asks for (App plays them on a speaker; boards with a buzzer use Outputs::buzzer).
enum class SoundEvent : uint8_t { None, PreheatDone, DropReady, RoastEnd, Alert1, Alert2, Alert3, Stopped, Resumed, EStop, Fault, Beep };

// Thermocouple channels. A board reads up to three; Settings::beanProbes says whether bean 2 is fitted.
enum ProbeIndex : uint8_t { kBean1 = 0, kBean2 = 1, kEnv = 2, kProbeCount = 3 };

// One reading of every sensor (Celsius, amps RMS).
struct Readings {
    float probe[kProbeCount] = {0, 0, 0};       // raw, per channel
    bool probeOk[kProbeCount] = {false, false, false};
    // Derived by the controller: BT = bean probe(s) per Settings::beanMode, ET = environment probe.
    float bt = 0, et = 0;
    bool btOk = false, etOk = false;
    float heaterAmps = 0;
    bool ampsOk = false;   // a CT is fitted and read
    float boardTemp = 0;   // cold junction / board
};

// Everything the controller drives. Percentages are 0..100; an output the board can only switch is on above 0
// (Board::Caps says which outputs have speed control).
struct Outputs {
    bool heat1 = false, heat2 = false;  // already time-proportioned (on / off right now)
    bool master = false;                // heater supply relay (LITE); Rev A ignores it
    uint8_t drum = 0;                   // drum motor
    uint8_t coolMotor = 0;              // cooling tray stirrer
    bool eject = false;                 // cooling tray / eject door
    bool aux = false;                   // spare mains output
    uint8_t exhaustFan = 0, coolFan = 0, convectionFan = 0, light = 0;
    bool buzzer = false;
    float heatPct = 0;                  // the heater demand behind heat1 / heat2 (for display)
};

const char* phaseName(Phase p);
const char* faultName(Fault f);
const char* markName(Mark m);
const char* soundName(SoundEvent e);  // "preheatDone", ... ("" for None)
bool phaseFromName(const char* s, Phase& out);
bool markFromName(const char* s, Mark& out);
bool soundFromName(const char* s, SoundEvent& out);

}  // namespace roaster
