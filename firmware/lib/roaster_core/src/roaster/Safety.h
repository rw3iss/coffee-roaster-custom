// Safety checks run every control tick. A fault locks the heater off until the user resets it.
#pragma once
#include "Settings.h"
#include "Types.h"

namespace roaster {

class Safety {
public:
    struct Input {
        Readings in;
        bool heaterOn = false;    // a heater output is on right now
        float heatPct = 0;        // demand
        bool heating = false;     // the phase may heat (sensor faults matter)
        Probe controlProbe = Probe::Bt;
    };

    void reset();
    // dt: s since the last call. Returns the first fault found, or Fault::None.
    Fault check(const Input& x, const Settings& s, float dt);

private:
    float offHighSec_ = 0;              // heater off but current flows
    float blockSec_ = 0, blockOnSec_ = 0, blockOnAmps_ = 0;  // 5 s blocks of heater on-time
    float fullSec_ = 0, fullStart_ = 0; // full power without effect
};

}  // namespace roaster
