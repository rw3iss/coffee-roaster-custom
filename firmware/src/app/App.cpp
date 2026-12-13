#include "App.h"
#include <Arduino.h>
#include <esp_task_wdt.h>
#include "services/Api.h"

using namespace roaster;

namespace {
constexpr uint32_t kControlPeriodMs = 100;

class Locked {
public:
    explicit Locked(SemaphoreHandle_t m) : m_(m) { xSemaphoreTakeRecursive(m_, portMAX_DELAY); }
    ~Locked() { xSemaphoreGiveRecursive(m_); }

private:
    SemaphoreHandle_t m_;
};
}  // namespace

App& App::instance() {
    static App app;
    return app;
}

void App::begin() {
    lock_ = xSemaphoreCreateRecursiveMutex();
    board_.begin();
    storage_.begin();

    Settings s;
    storage_.loadSettings(s);  // defaults when missing
    ctl_.setSettings(s);
    Profile p;
    std::string err;
    const std::string id = storage_.selectedProfile();
    if (!id.empty() && storage_.loadProfile(id, p, err)) ctl_.setProfile(p);
    else if (auto list = storage_.listProfiles(); !list.empty() && storage_.loadProfile(list.front().id, p, err)) ctl_.setProfile(p);

    for (services::Link* l : links_) l->begin();
    xTaskCreatePinnedToCore(controlTask, "control", 8192, this, 5, nullptr, 1);
}

void App::controlTask(void* self) {
    App& app = *static_cast<App*>(self);
    esp_task_wdt_add(nullptr);  // a stalled control loop resets the chip (every output then falls off)
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        app.controlStep();
        esp_task_wdt_reset();
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(kControlPeriodMs));
    }
}

void App::controlStep() {
    Readings r;
    const Settings s = settings();
    board_.read(r, s);
    Outputs o;
    {
        Locked l(lock_);
        ctl_.tick(r, millis());
        o = ctl_.outputs();
        const Phase ph = ctl_.phase();
        if (ph == Phase::Done && lastPhase_ != Phase::Done) saveLog_ = true;
        lastPhase_ = ph;
    }
    board_.apply(o);
    board_.feedWatchdog();
}

namespace {
constexpr uint32_t kAlarmRepeatMs = 5000;
}  // namespace

void App::loop() {
    for (services::Link* l : links_) l->poll();
    // Status pushes to subscribed links.
    const uint32_t now = millis();
    for (services::Link* l : links_) {
        if (!l->statusEveryMs || !l->connected() || now - l->lastStatusMs < l->statusEveryMs) continue;
        l->lastStatusMs = now;
        l->send(services::Api::statusEvent());
    }
    // Sounds queued by the controller.
    for (;;) {
        SoundEvent e;
        {
            Locked l(lock_);
            e = ctl_.takeSound();
        }
        if (e == SoundEvent::None) break;
        playSound(e);
        if (e == SoundEvent::Fault || e == SoundEvent::EStop || e == SoundEvent::DropReady) {
            alarmSound_ = e;
            alarmAt_ = now;
        }
    }
    // Alarms repeat on the speaker (like the buzzer) until Silence or the alarm clears.
    if (alarmSound_ != SoundEvent::None) {
        bool alarming;
        {
            Locked l(lock_);
            alarming = ctl_.alarming();
        }
        if (!alarming) alarmSound_ = SoundEvent::None;
        else if (now - alarmAt_ >= kAlarmRepeatMs) {
            alarmAt_ = now;
            playSound(alarmSound_);
        }
    }
    if (saveLog_) {
        saveLog_ = false;
        RoastLog copy;
        withLog([&](const RoastLog& log) { copy = log; });
        std::string name;
        if (!copy.samples.empty() && storage_.saveLog(copy, name)) lastLog_ = name;
    }
}

void App::playSound(SoundEvent e) {
    if (!sound_ || e == SoundEvent::None) return;
    sound_->play(e, settings().sound);
}

bool App::command(const Command& c, std::string& why) {
    Locked l(lock_);
    return ctl_.handle(c, why);
}

void App::snapshot(Snapshot& s) {
    Locked l(lock_);
    ctl_.snapshot(s);
}

void App::withLog(const std::function<void(const RoastLog&)>& fn) {
    Locked l(lock_);
    fn(ctl_.log());
}

Profile App::profile() {
    Locked l(lock_);
    return ctl_.profile();
}

bool App::selectProfile(const std::string& id, std::string& why) {
    Profile p;
    if (!storage_.loadProfile(id, p, why)) return false;
    {
        Locked l(lock_);
        const Phase ph = ctl_.phase();
        if (ph != Phase::Idle && ph != Phase::Done && ph != Phase::Manual) {
            why = "finish the roast first";
            return false;
        }
        ctl_.setProfile(p);
    }
    storage_.setSelectedProfile(id);
    profilesChanged();
    return true;
}

void App::profileSaved(const Profile& p) {
    profilesChanged();
    Locked l(lock_);
    const Phase ph = ctl_.phase();
    if (ctl_.profile().id == p.id && (ph == Phase::Idle || ph == Phase::Done || ph == Phase::Manual)) ctl_.setProfile(p);
}

Settings App::settings() {
    Locked l(lock_);
    return ctl_.settings();
}

bool App::updateSettings(const Settings& s, std::string& why) {
    why = s.validate();
    if (!why.empty()) return false;
    {
        Locked l(lock_);
        ctl_.setSettings(s);
    }
    if (!storage_.saveSettings(s)) {
        why = "saved in memory, but the flash write failed";
        return false;
    }
    return true;
}
