#include "Storage.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <algorithm>
#include "roaster/Json.h"

namespace services {

using namespace roaster;

namespace {

bool readJson(const char* path, JsonDocument& doc) {
    File f = LittleFS.open(path, "r");
    if (!f) return false;
    const bool ok = !deserializeJson(doc, f);
    f.close();
    return ok;
}

bool writeJson(const char* path, const JsonDocument& doc) {
    // Write to a temporary file, then rename: a power cut never leaves half a file.
    const std::string tmp = std::string(path) + ".tmp";
    File f = LittleFS.open(tmp.c_str(), "w", true);
    if (!f) return false;
    const bool ok = serializeJson(doc, f) > 0;
    f.close();
    if (!ok) return false;
    LittleFS.remove(path);
    return LittleFS.rename(tmp.c_str(), path);
}

std::string profilePath(const std::string& id) { return "/profiles/" + id + ".json"; }

std::vector<std::string> dirNames(const char* dir) {
    std::vector<std::string> out;
    File d = LittleFS.open(dir);
    if (!d || !d.isDirectory()) return out;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        std::string n = f.name();
        if (n.size() > 5 && n.compare(n.size() - 5, 5, ".json") == 0) out.push_back(n.substr(0, n.size() - 5));
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace

bool Storage::begin() {
    if (!LittleFS.begin(true)) return false;
    LittleFS.mkdir("/profiles");
    LittleFS.mkdir("/logs");
    if (listProfiles().empty()) {
        std::string err;
        for (const Profile& p : Profile::builtins()) saveProfile(p, err);
    }
    return true;
}

bool Storage::loadSettings(Settings& s) {
    JsonDocument doc;
    if (!readJson("/settings.json", doc)) return false;
    std::string err;
    return json::read(doc.as<JsonObjectConst>(), s, err);
}

bool Storage::saveSettings(const Settings& s) {
    JsonDocument doc;
    json::write(s, doc.to<JsonObject>());
    return writeJson("/settings.json", doc);
}

std::vector<ProfileInfo> Storage::listProfiles() {
    std::vector<ProfileInfo> out;
    for (const std::string& id : dirNames("/profiles")) {
        JsonDocument doc;
        if (!readJson(profilePath(id).c_str(), doc)) continue;
        out.push_back({id, doc["name"] | id.c_str()});
    }
    return out;
}

bool Storage::loadProfile(const std::string& id, Profile& p, std::string& err) {
    if (!validProfileId(id)) {
        err = "bad profile id";
        return false;
    }
    JsonDocument doc;
    if (!readJson(profilePath(id).c_str(), doc)) {
        err = "no such profile";
        return false;
    }
    Profile n;
    if (!json::read(doc.as<JsonObjectConst>(), n, err)) return false;
    n.id = id;
    p = n;
    return true;
}

bool Storage::saveProfile(const Profile& p, std::string& err) {
    err = p.validate();
    if (!err.empty()) return false;
    JsonDocument doc;
    json::write(p, doc.to<JsonObject>());
    if (!writeJson(profilePath(p.id).c_str(), doc)) {
        err = "write failed (flash full?)";
        return false;
    }
    return true;
}

bool Storage::deleteProfile(const std::string& id) { return validProfileId(id) && LittleFS.remove(profilePath(id).c_str()); }

std::string Storage::selectedProfile() {
    JsonDocument doc;
    if (!readJson("/state.json", doc)) return {};
    return doc["profile"] | "";
}

void Storage::setSelectedProfile(const std::string& id) {
    JsonDocument doc;
    doc["profile"] = id;
    writeJson("/state.json", doc);
}

std::vector<std::string> Storage::listLogs() { return dirNames("/logs"); }

bool Storage::saveLog(const RoastLog& log, std::string& name) {
    std::vector<std::string> logs = listLogs();
    int next = 1;
    if (!logs.empty()) next = atoi(logs.back().c_str()) + 1;
    while (int(logs.size()) >= kMaxLogs) {
        LittleFS.remove(("/logs/" + logs.front() + ".json").c_str());
        logs.erase(logs.begin());
    }
    char buf[16];
    snprintf(buf, sizeof buf, "%05d", next);
    name = buf;
    JsonDocument doc;
    json::write(log, doc.to<JsonObject>());
    return writeJson(("/logs/" + name + ".json").c_str(), doc);
}

bool Storage::readFile(const std::string& path, std::string& out) {
    File f = LittleFS.open(path.c_str(), "r");
    if (!f) return false;
    out.resize(f.size());
    f.read(reinterpret_cast<uint8_t*>(out.data()), out.size());
    f.close();
    return true;
}

size_t Storage::usedBytes() { return LittleFS.usedBytes(); }
size_t Storage::totalBytes() { return LittleFS.totalBytes(); }

}  // namespace services
