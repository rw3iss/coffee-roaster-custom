#include "RoastLog.h"

namespace roaster {

void RoastLog::clear() {
    samples.clear();
    profileId.clear();
    profileName.clear();
    chargeAt = -1;
    for (float& m : marks) m = -1;
}

}  // namespace roaster
