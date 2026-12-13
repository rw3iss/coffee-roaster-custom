// Wires everything together and owns the tasks:
//   control (10 Hz, core 1): sensors -> Controller -> outputs, watchdog
//   ui      (core 0):        LVGL screen, touch, front panel
//   loop()  (Arduino loop):  USB / Bluetooth links, file writes
// Every other module talks to the roast through App's thread-safe methods.
#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include "app/SoundSink.h"
#include "board/Board.h"
#include "roaster/Controller.h"
#include "services/Link.h"
#include "services/Storage.h"

class App {
public:
    static App& instance();
    void begin();
    void loop();

    // Thread-safe access to the roast.
    bool command(const roaster::Command& c, std::string& why);
    void snapshot(roaster::Snapshot& s);
    void withLog(const std::function<void(const roaster::RoastLog&)>& fn);

    roaster::Profile profile();
    bool selectProfile(const std::string& id, std::string& why);
    void profileSaved(const roaster::Profile& p);    // re-loads it when it is the active one
    roaster::Settings settings();
    bool updateSettings(const roaster::Settings& s, std::string& why);

    // Sounds: the controller's events are played through the sink (none: buzzer only).
    void setSoundSink(SoundSink* s) { sound_ = s; }
    SoundSink* soundSink() const { return sound_; }
    void playSound(roaster::SoundEvent e);  // plays now with the current sound settings (sound.test, UI)

    services::Storage& storage() { return storage_; }
    board::Board& board() { return board_; }
    void addLink(services::Link* l) { links_.push_back(l); }
    const std::vector<services::Link*>& links() const { return links_; }
    uint32_t profilesVersion() const { return profilesVersion_; }  // bumps on every profile change (UI refresh)
    void profilesChanged() { ++profilesVersion_; }
    std::string lastLogName() const { return lastLog_; }

    static constexpr const char* kFirmwareVersion = "0.1.0";

private:
    App() = default;
    static void controlTask(void*);
    void controlStep();

    board::Board board_;
    roaster::Controller ctl_;
    services::Storage storage_;
    SemaphoreHandle_t lock_ = nullptr;
    std::vector<services::Link*> links_;
    std::atomic<bool> saveLog_{false};
    roaster::Phase lastPhase_ = roaster::Phase::Idle;
    std::atomic<uint32_t> profilesVersion_{1};
    std::string lastLog_;
    SoundSink* sound_ = nullptr;
    roaster::SoundEvent alarmSound_ = roaster::SoundEvent::None;  // repeats while the controller alarms
    uint32_t alarmAt_ = 0;
};
