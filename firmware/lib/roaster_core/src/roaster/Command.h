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
    Stop,          // everything off (Idle)
    Reset,         // clear a fault (only when its cause is gone)
    MarkEvent,     // mark: dry end, first crack, ...
    Manual,        // enter manual mode (value: 1) or leave it (0)
    SetHeat,       // manual: heater % (value)
    SetFan,        // manual: exhaust fan %
    SetCoolFan,    // manual: cooling fan %
    SetDrum,       // manual: drum %
    SetCoolMotor,  // manual: cooling tray stirrer %
    SetEject,      // manual: open (value != 0)
    SetLight,      // window light %, any phase
    SetConvection, // manual: convection fan %
    SetAux,        // spare mains output (K4 / relay 4), any phase
    AdjustSetpoint,// roasting: shift the curve by value C (relative)
    Silence,       // stop the alarm beeps
};

struct Command {
    CommandType type = CommandType::Stop;
    float value = 0;
    Mark mark = Mark::FirstCrack;
};

}  // namespace roaster
