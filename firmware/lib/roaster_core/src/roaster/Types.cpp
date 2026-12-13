#include "Types.h"
#include <cstring>

namespace roaster {

namespace {
const char* const kPhases[] = {"idle", "preheat", "ready", "roasting", "dropping", "cooling", "done", "manual", "fault", "stopped", "estop"};
const char* const kFaults[] = {"none",           "sensor_bt",         "sensor_et",        "over_temp_bt", "over_temp_et",
                               "heater_stuck_on", "heater_no_current", "heater_no_effect", "watchdog"};
const char* const kSounds[] = {"",        "preheatDone", "dropReady", "roastEnd", "alert1", "alert2",
                                "alert3",  "stopped",     "resumed",   "estop",    "fault",  "beep"};
const char* const kMarks[] = {"charge", "dry_end", "first_crack", "first_crack_end", "second_crack", "drop"};

template <size_t N, class E>
bool fromName(const char* const (&names)[N], const char* s, E& out) {
    if (!s) return false;
    for (size_t i = 0; i < N; ++i)
        if (std::strcmp(names[i], s) == 0) {
            out = E(i);
            return true;
        }
    return false;
}
}  // namespace

const char* phaseName(Phase p) { return kPhases[size_t(p)]; }
const char* faultName(Fault f) { return kFaults[size_t(f)]; }
const char* markName(Mark m) { return kMarks[size_t(m)]; }
const char* soundName(SoundEvent e) { return kSounds[size_t(e)]; }
bool phaseFromName(const char* s, Phase& out) { return fromName(kPhases, s, out); }
bool markFromName(const char* s, Mark& out) { return fromName(kMarks, s, out); }
bool soundFromName(const char* s, SoundEvent& out) { return s && *s && fromName(kSounds, s, out); }

}  // namespace roaster
