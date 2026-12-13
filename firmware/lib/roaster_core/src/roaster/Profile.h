// Roast profiles: what to do before, during and after a roast. JSON shape: protocol/schema/profile.schema.json.
#pragma once
#include <string>
#include <vector>
#include "Types.h"

namespace roaster {

// A value over time (seconds since charge), straight lines between points, flat before the first and after the last.
struct CurvePoint {
    float t = 0;  // s
    float v = 0;
};

class Curve {
public:
    std::vector<CurvePoint> points;

    float at(float t, float fallback = 0) const;
    void sort();
    bool empty() const { return points.empty(); }
    float endTime() const { return points.empty() ? 0 : points.back().t; }
};

struct Profile {
    std::string id;     // file name on the board: a-z, 0-9, '-' and '_'
    std::string name;
    std::string notes;
    Probe controlProbe = Probe::Bt;  // the probe the temperature curve is compared with
    float fcTemp = 0;                // expected first-crack bean temperature, C (0 = no first-crack estimate)

    struct Preheat {
        float temp = 200;     // C: charge temperature
        Probe probe = Probe::Bt;
        float holdSec = 30;   // s held at temperature before Ready
        float maxSec = 1200;  // s: Ready anyway after this (with a warning beep)
        float fan = 15;       // % exhaust
        float drum = 100;     // % drum speed
    } preheat;

    Curve temp;        // C setpoint during the roast
    Curve fan;         // % exhaust fan during the roast
    Curve drum;        // % drum speed (empty: preheat.drum)
    Curve convection;  // % convection fan (empty: off)

    struct Drop {
        float temp = 0;        // C on the control probe: drop here (0 = off)
        float maxSec = 900;    // s since charge: drop at the latest here
        bool autoDrop = false; // false: beep and wait for the user at temp / maxSec
        float ejectSec = 10;   // s the eject door stays open
    } drop;

    struct Cool {
        float seconds = 240;   // s of cooling
        float untilTemp = 0;   // C on BT: stop early below this (0 = off)
        float fan = 100;       // % cooling tray fan
        float motor = 100;     // % cooling tray stirrer
    } cool;

    // A ready-to-use medium roast (also the fallback when no profile is stored).
    static Profile defaults();
    // Starting points stored on a new board: light, medium, dark.
    static std::vector<Profile> builtins();
    // Empty string when usable, else the first problem found.
    std::string validate() const;
    float setpointAt(float t) const { return temp.at(t, preheat.temp); }
    float fanAt(float t) const { return fan.at(t, preheat.fan); }
    float drumAt(float t) const { return drum.at(t, preheat.drum); }
    float convectionAt(float t) const { return convection.at(t, 0); }
};

bool validProfileId(const std::string& id);

}  // namespace roaster
