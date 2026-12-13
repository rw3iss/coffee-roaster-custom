// Commands to the roast controller. The screen, the panel buttons, USB and Bluetooth all send these
// (JSON names in protocol/PROTOCOL.md "Control commands").
#pragma once
#include "Types.h"

namespace roaster {

enum class CommandType : uint8_t {
    Preheat,       // start: drum + heater to the profile's charge temperature
    Charge,        // beans are in: the roast clock starts
    Drop,          // open the eject door, then cool
    Cool,          // skip to cooling
    Stop,          // roasting: pause (Stopped, heater off); otherwise everything off (Idle)
    EStop,         // emergency stop: every output off at once
    Resume,        // Stopped / EStop -> Roasting (within Settings::resumeLimitSec)
    Reset,         // clear a fault (only when its cause is gone)
    MarkEvent,     // mark: dry end, first crack, ...
    Manual,        // enter manual mode (value: 1) or leave it (0)
    SetHeat,       // manual (or HeatMode 1): heater % (value)
    SetFan,        // manual: exhaust fan %; preheat / ready / roasting / stopped: override until the phase changes
    SetCoolFan,    // manual: cooling fan %; override as SetFan
    SetDrum,       // manual: drum %; override as SetFan
    SetCoolMotor,  // manual: cooling tray stirrer %; override as SetFan
    SetEject,      // manual: open (value != 0)
    SetLight,      // window light %, any phase
    SetConvection, // manual: convection fan %; override as SetFan
    SetAux,        // spare mains output (K4 / relay 4), any phase
    AdjustSetpoint,// roasting: shift the curve by value C (relative)
    Silence,       // stop the alarm beeps
    HeatMode,      // preheat / roast: heater by hand (value 1, then SetHeat) or back to the PID (0)
    FollowProfile, // drop every live override (heat mode, fan, drum, ...): back to the profile
};

struct Command {
    CommandType type = CommandType::Stop;
    float value = 0;
    Mark mark = Mark::FirstCrack;
};

}  // namespace roaster
