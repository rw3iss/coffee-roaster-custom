#include "Settings.h"

#include <cstring>

namespace roaster {

const char* beanModeName(BeanMode m) {
    switch (m) {
    case BeanMode::Bean1: return "bean1";
    case BeanMode::Bean2: return "bean2";
    default: return "average";
    }
}

bool beanModeFromName(const char* s, BeanMode& out) {
    if (!s) return false;
    if (std::strcmp(s, "average") == 0) out = BeanMode::Average;
    else if (std::strcmp(s, "bean1") == 0) out = BeanMode::Bean1;
    else if (std::strcmp(s, "bean2") == 0) out = BeanMode::Bean2;
    else return false;
    return true;
}

const char* tileModeName(TileMode m) { return m == TileMode::Value ? "value" : "percent"; }

bool tileModeFromName(const char* s, TileMode& out) {
    if (!s) return false;
    if (std::strcmp(s, "percent") == 0) out = TileMode::Percent;
    else if (std::strcmp(s, "value") == 0) out = TileMode::Value;
    else return false;
    return true;
}

std::string Settings::validate() const {
    if (deviceName.empty() || deviceName.size() > 24) return "deviceName: 1-24 characters";
    if (pid.kp < 0 || pid.ki < 0 || pid.kd < 0) return "pid gains must be >= 0";
    if (heatWindowSec < 0.5f || heatWindowSec > 10) return "heatWindowSec: 0.5..10";
    if (heaterCount < 1 || heaterCount > 2) return "heaterCount: 1 or 2";
    if (beanProbes < 1 || beanProbes > 2) return "beanProbes: 1 or 2";
    if (beanMode != BeanMode::Average && beanMode != BeanMode::Bean1 && beanMode != BeanMode::Bean2)
        return "beanMode: average, bean1 or bean2";
    if (maxHeatPct < 10 || maxHeatPct > 100) return "maxHeatPct: 10..100";
    if (maxBt < 150 || maxBt > 270 || maxEt < 150 || maxEt > 320) return "maxBt 150..270, maxEt 150..320";
    if (noEffectSec < 20) return "noEffectSec: >= 20";
    if (sound.volume < 0 || sound.volume > 100) return "sound.volume: 0..100";
    for (const SoundSettings::TempAlert& a : sound.alerts)
        if (a.temp < 0 || a.temp > 300) return "sound.alerts: temp 0..300";
    const DisplaySettings& d = display;
    if (d.airMaxRpm < 0 || d.drumMaxRpm < 0 || d.convMaxRpm < 0 || d.airMaxRpm > 20000 || d.drumMaxRpm > 20000 ||
        d.convMaxRpm > 20000)
        return "display: max rpm 0..20000";
    if (d.refreshMs != 100 && d.refreshMs != 250 && d.refreshMs != 500 && d.refreshMs != 1000)
        return "display.refreshMs: 100, 250, 500 or 1000";
    if (d.fontScale < 0 || d.fontScale > 2) return "display.fontScale: 0..2";
    if (d.brightness < 10 || d.brightness > 100) return "display.brightness: 10..100";
    if (d.chartMinutes != 10 && d.chartMinutes != 15 && d.chartMinutes != 20) return "display.chartMinutes: 10, 15 or 20";
    if (d.dimAfterMin < 0 || d.dimAfterMin > 120) return "display.dimAfterMin: 0..120";
    if (d.tempDecimals < 0 || d.tempDecimals > 1) return "display.tempDecimals: 0 or 1";
    if (resumeLimitSec != 0 && (resumeLimitSec < 60 || resumeLimitSec > 300)) return "resumeLimitSec: 0 or 60..300";
    return {};
}

}  // namespace roaster
