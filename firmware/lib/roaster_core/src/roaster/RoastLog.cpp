#include "RoastLog.h"

namespace roaster {

const char* logEventName(LogEventKind k) {
    switch (k) {
    case LogEventKind::EStop: return "estop";
    case LogEventKind::Resume: return "resume";
    default: return "stop";
    }
}

void RoastLog::clear() {
    samples.clear();
    events.clear();
    profileId.clear();
    profileName.clear();
    chargeAt = -1;
    for (float& m : marks) m = -1;
}

}  // namespace roaster
