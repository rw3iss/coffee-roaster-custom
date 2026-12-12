// Files on the board's flash (LittleFS):
//   /settings.json          machine settings
//   /state.json             the selected profile
//   /profiles/<id>.json     roast profiles
//   /logs/<n>.json          finished roasts (the newest kMaxLogs kept)
#pragma once
#include <string>
#include <vector>
#include "roaster/Profile.h"
#include "roaster/RoastLog.h"
#include "roaster/Settings.h"

namespace services {

struct ProfileInfo {
    std::string id, name;
};

class Storage {
public:
    static constexpr int kMaxLogs = 50;

    bool begin();  // mounts (formats on first use) and adds the built-in profiles when there are none

    bool loadSettings(roaster::Settings& s);
    bool saveSettings(const roaster::Settings& s);

    std::vector<ProfileInfo> listProfiles();
    bool loadProfile(const std::string& id, roaster::Profile& p, std::string& err);
    bool saveProfile(const roaster::Profile& p, std::string& err);
    bool deleteProfile(const std::string& id);
    std::string selectedProfile();
    void setSelectedProfile(const std::string& id);

    std::vector<std::string> listLogs();  // names, oldest first
    bool saveLog(const roaster::RoastLog& log, std::string& name);
    bool readFile(const std::string& path, std::string& out);

    size_t usedBytes();
    size_t totalBytes();
};

}  // namespace services
