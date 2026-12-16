// Simulator App: the same methods the UI calls on the firmware's App (firmware/src/app/App.h), backed by the
// real roaster::Controller and a simulated roaster (Plant). Single-threaded: no locks.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "board/Board.h"
#include "roaster/Controller.h"
#include "services/Link.h"
#include "services/Storage.h"

// Simple heat model of the Hottop (ET follows the heater, BT follows ET; the fan cools).
struct Plant {
    float bt = 24, et = 26, ambient = 24;
    bool probeOk[roaster::kProbeCount] = {true, true, true};
    bool charged = false;
    void step(const roaster::Outputs& o, roaster::Phase ph, float dt);
    roaster::Readings read(float t) const;
};

class App {
public:
    static App& instance();
    void begin();
    void step(uint32_t simMs);  // one control step (100 ms of simulated time)

    bool command(const roaster::Command& c, std::string& why);
    void snapshot(roaster::Snapshot& s) const { ctl_.snapshot(s); }
    void withLog(const std::function<void(const roaster::RoastLog&)>& fn) const { fn(ctl_.log()); }

    roaster::Profile profile() const { return ctl_.profile(); }
    bool selectProfile(const std::string& id, std::string& why);
    roaster::Settings settings() const { return ctl_.settings(); }
    bool updateSettings(const roaster::Settings& s, std::string& why);
    void playSound(roaster::SoundEvent e);

    services::Storage& storage() { return storage_; }
    board::Board& board() { return board_; }
    const std::vector<services::Link*>& links() const { return links_; }
    uint32_t profilesVersion() const { return 1; }
    std::string lastLogName() const { return lastLog_; }
    Plant& plant() { return plant_; }

    static constexpr const char* kFirmwareVersion = "0.1.0-sim";

private:
    App() = default;
    board::Board board_;
    roaster::Controller ctl_;
    services::Storage storage_;
    std::vector<services::Link*> links_;
    Plant plant_;
    roaster::Phase lastPhase_ = roaster::Phase::Idle;
    roaster::SoundEvent alarmSound_ = roaster::SoundEvent::None;
    uint32_t alarmAt_ = 0, now_ = 1000;
    int logs_ = 0;
    std::string lastLog_;
};
