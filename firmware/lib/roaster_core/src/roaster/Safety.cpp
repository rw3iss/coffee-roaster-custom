#include "Safety.h"

namespace roaster {

void Safety::reset() { *this = Safety{}; }

Fault Safety::check(const Input& x, const Settings& s, float dt) {
    const Readings& r = x.in;
    // Over-temperature counts whenever a probe reads.
    if (r.btOk && r.bt > s.maxBt) return Fault::OverTempBt;
    if (r.etOk && r.et > s.maxEt) return Fault::OverTempEt;
    // The control probe must read while the phase heats.
    if (x.heating) {
        if (x.controlProbe == Probe::Bt && !r.btOk) return Fault::SensorBt;
        if (x.controlProbe == Probe::Et && !r.etOk) return Fault::SensorEt;
    }

    // Heater current (only with a CT fitted).
    if (s.currentSensor && r.ampsOk) {
        offHighSec_ = (!x.heaterOn && r.heaterAmps > s.heaterOffMaxAmps) ? offHighSec_ + dt : 0;
        if (offHighSec_ >= 2.0f) return Fault::HeaterStuckOn;
        blockSec_ += dt;
        if (x.heaterOn) {
            blockOnSec_ += dt;
            blockOnAmps_ += r.heaterAmps * dt;
        }
        if (blockSec_ >= 5.0f) {
            const bool enoughOn = blockOnSec_ >= 2.5f;
            const float meanOn = blockOnSec_ > 0 ? blockOnAmps_ / blockOnSec_ : 0;
            blockSec_ = blockOnSec_ = blockOnAmps_ = 0;
            if (enoughOn && meanOn < s.heaterMinAmps) return Fault::HeaterNoCurrent;
        }
    }

    // Full power for a long time without a temperature rise while still cool (an open heater without a CT).
    const bool ctlOk = x.controlProbe == Probe::Bt ? r.btOk : r.etOk;
    const float ctl = x.controlProbe == Probe::Bt ? r.bt : r.et;
    if (x.heatPct >= 95 && ctlOk && ctl < s.noEffectBelow) {  // hot: a plateau at full power is normal
        if (fullSec_ == 0) fullStart_ = ctl;
        fullSec_ += dt;
        if (fullSec_ >= s.noEffectSec) {
            if (ctl - fullStart_ < s.noEffectRise) return Fault::HeaterNoEffect;
            fullSec_ = 0;  // it heats: look at the next stretch
        }
    } else {
        fullSec_ = 0;
    }
    return Fault::None;
}

}  // namespace roaster
