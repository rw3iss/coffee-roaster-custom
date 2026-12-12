#include "Settings.h"

namespace roaster {

std::string Settings::validate() const {
    if (deviceName.empty() || deviceName.size() > 24) return "deviceName: 1-24 characters";
    if (pid.kp < 0 || pid.ki < 0 || pid.kd < 0) return "pid gains must be >= 0";
    if (heatWindowSec < 0.5f || heatWindowSec > 10) return "heatWindowSec: 0.5..10";
    if (heaterCount < 1 || heaterCount > 2) return "heaterCount: 1 or 2";
    if (beanProbes < 1 || beanProbes > 2) return "beanProbes: 1 or 2";
    if (maxHeatPct < 10 || maxHeatPct > 100) return "maxHeatPct: 10..100";
    if (maxBt < 150 || maxBt > 270 || maxEt < 150 || maxEt > 320) return "maxBt 150..270, maxEt 150..320";
    if (noEffectSec < 20) return "noEffectSec: >= 20";
    return {};
}

}  // namespace roaster
