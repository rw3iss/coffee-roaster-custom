#include "app/App.h"
#include <cmath>
#include <cstdio>

using namespace roaster;

App& App::instance() {
    static App app;
    return app;
}

void App::begin() {
    storage_.begin();
    Settings s;
    storage_.loadSettings(s);  // sim-settings.json in the working folder, else defaults
    ctl_.setSettings(s);
    Profile p;
    std::string err;
    if (auto list = storage_.listProfiles(); !list.empty() && storage_.loadProfile(list.front().id, p, err)) ctl_.setProfile(p);
}

void App::step(uint32_t simMs) {
    now_ += simMs;
    const float t = float(now_) / 1000.0f;
    ctl_.tick(plant_.read(t), now_);
    const Phase ph = ctl_.phase();
    if (ph == Phase::Roasting && lastPhase_ == Phase::Ready) {  // Charge: cold beans into the hot drum
        plant_.bt = plant_.ambient;
        plant_.et -= 25;
    }
    if (ph == Phase::Done && lastPhase_ != Phase::Done) {
        char name[24];
        snprintf(name, sizeof name, "%d.json", ++logs_);
        lastLog_ = name;
    }
    lastPhase_ = ph;
    plant_.step(ctl_.outputs(), ph, float(simMs) / 1000.0f);

    // Sounds, as App::loop does on the board (alarms repeat every 5 s of simulated time).
    for (SoundEvent e; (e = ctl_.takeSound()) != SoundEvent::None;) {
        playSound(e);
        if (e == SoundEvent::Fault || e == SoundEvent::EStop || e == SoundEvent::DropReady) {
            alarmSound_ = e;
            alarmAt_ = now_;
        }
    }
    if (alarmSound_ != SoundEvent::None) {
        if (!ctl_.alarming()) alarmSound_ = SoundEvent::None;
        else if (now_ - alarmAt_ >= 5000) {
            alarmAt_ = now_;
            playSound(alarmSound_);
        }
    }
}

bool App::command(const Command& c, std::string& why) { return ctl_.handle(c, why); }

bool App::selectProfile(const std::string& id, std::string& why) {
    Profile p;
    if (!storage_.loadProfile(id, p, why)) return false;
    const Phase ph = ctl_.phase();
    if (ph != Phase::Idle && ph != Phase::Done && ph != Phase::Manual) {
        why = "finish the roast first";
        return false;
    }
    ctl_.setProfile(p);
    storage_.setSelectedProfile(id);
    return true;
}

bool App::updateSettings(const Settings& s, std::string& why) {
    why = s.validate();
    if (!why.empty()) return false;
    ctl_.setSettings(s);
    storage_.saveSettings(s);
    return true;
}

void App::playSound(SoundEvent e) {
    if (e == SoundEvent::None) return;
    const SoundSettings& snd = ctl_.settings().sound;
    printf("[sound] %s (volume %d%%, %s)\n", soundName(e), snd.volume, snd.enabled ? "on" : "muted");
    fflush(stdout);
}

// ------------------------------------------------------------------ plant

void Plant::step(const Outputs& o, Phase ph, float dt) {
    const float power = (o.heat1 ? 6.0f : 0.0f) + (o.heat2 ? 3.0f : 0.0f);  // C/s into the drum air
    const float loss = 0.02f + 0.012f * o.exhaustFan / 100.0f + 0.004f * o.convectionFan / 100.0f;
    et += (power - (et - ambient) * loss) * dt;
    if (ph == Phase::Cooling || ph == Phase::Done) bt += (ambient - bt) * 0.03f * dt;  // beans in the tray
    else bt += (et - bt) * (o.drum ? 0.05f : 0.02f) * dt;
}

Readings Plant::read(float t) const {
    Readings r;
    r.probe[kBean1] = bt - 0.6f + 0.8f * std::sin(t / 40);
    r.probe[kBean2] = bt + 1.4f + 0.6f * std::sin(t / 25);
    r.probe[kEnv] = et + 0.3f * std::sin(t / 7);
    for (int i = 0; i < kProbeCount; ++i) r.probeOk[i] = probeOk[i];
    r.boardTemp = 30;
    return r;
}
