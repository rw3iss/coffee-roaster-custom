// Simulator storage: the built-in profiles in memory; settings in sim-settings.json (working folder).
#include "services/Storage.h"
#include <ArduinoJson.h>
#include <fstream>
#include <sstream>
#include "roaster/Json.h"

using namespace roaster;

namespace services {

namespace {
const char* kSettingsFile = "sim-settings.json";
std::vector<Profile>& profiles() {
    static std::vector<Profile> p = Profile::builtins();
    return p;
}
std::string gSelected;
}  // namespace

bool Storage::begin() { return true; }

bool Storage::loadSettings(Settings& s) {
    std::ifstream f(kSettingsFile);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    JsonDocument doc;
    if (deserializeJson(doc, ss.str())) return false;
    std::string err;
    return json::read(doc.as<JsonObjectConst>(), s, err);
}

bool Storage::saveSettings(const Settings& s) {
    JsonDocument doc;
    json::write(s, doc.to<JsonObject>());
    std::string out;
    serializeJsonPretty(doc, out);
    std::ofstream f(kSettingsFile);
    f << out;
    return bool(f);
}

std::vector<ProfileInfo> Storage::listProfiles() {
    std::vector<ProfileInfo> out;
    for (const Profile& p : profiles()) out.push_back({p.id, p.name});
    return out;
}

bool Storage::loadProfile(const std::string& id, Profile& p, std::string& err) {
    for (const Profile& q : profiles())
        if (q.id == id) {
            p = q;
            return true;
        }
    err = "no such profile";
    return false;
}

std::string Storage::selectedProfile() { return gSelected; }
void Storage::setSelectedProfile(const std::string& id) { gSelected = id; }
size_t Storage::usedBytes() { return 96 * 1024; }
size_t Storage::totalBytes() { return 6 * 1024 * 1024; }

}  // namespace services
